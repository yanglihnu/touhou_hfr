<#
.SYNOPSIS
    东方 Project 高帧率补丁（Touhou HFR）简体中文配置与安装脚本。
.DESCRIPTION
    支持单作品目录配置（-GameDirectory）或整个东方合集目录批量配置（-RootDirectory），
    无任何本机绝对路径依赖，完整支持三大中文使用场景（可通过 -LaunchMode 指定或自动识别）：
      - thcrap     ：自动探测 .\thcrap / ..\thcrap / ..\..\thcrap / .lnk 快捷方式 / APPDATA，
                     兼容 bin\thcrap_loader.exe 与根目录 thcrap_loader.exe，自动扫描任意中文 .js 配置，
                     同盘符始终写入相对路径以便自由移动游戏目录。
      - standalone ：独立汉化模式（支持 th15c/th16c/th18c 独立汉化内核、社区自定义汉化启动器/外壳
                     -ChineseExe、静态汉化 EXE、.dat 替换独立汉化直启以及 Steam TH20 独立汉化包）。
      - official   ：官方汉化/多语言模式（支持 TH06 New Classic x64、Steam 加密官方版 dinput8.dll 直启、
                     以及非加密官方中文直启）。
    内置原子备份与失败自动回滚、运行中进程保护、SHA256 校验、用户 INI 配置保留，
    并全程使用 -LiteralPath 与 ProcessStartInfo，完整兼容含方括号 [thXX] 与中文路径的目录。
#>
[CmdletBinding()]
param(
    [string]$GameDirectory,
    [string]$RootDirectory,
    [ValidateSet('auto', 'thcrap', 'standalone', 'official')]
    [string]$LaunchMode = 'auto',
    [string]$ChineseExe,
    [string]$ThcrapDirectory,
    [string]$ThcrapProfile,
    [string]$Th20Archive,
    [string]$SourceDirectory,
    [ValidateSet('auto', 'zh-cn', 'en')]
    [string]$Language = 'zh-cn',
    [switch]$OverwriteIni,
    [switch]$DryRun,
    [switch]$SkipVerify,
    [switch]$Interactive
)

$ErrorActionPreference = 'Stop'

# 确保控制台输入输出中文不乱码（静默跳过无控制台宿主场景）
try {
    $utf8NoBom = New-Object System.Text.UTF8Encoding($false)
    [Console]::OutputEncoding = $utf8NoBom
    [Console]::InputEncoding = $utf8NoBom
    $OutputEncoding = $utf8NoBom
} catch { }

$script:TH20_STEAM_SHA256 = 'b0b5847b5f6dc43d51535ed9903a85485547b27dc053587544aac0f148ea4eaf'
$script:THCRAP_DEFAULT_PROFILES = @(
    'lang_zh-hans-base_tasofro-base_tsa-taso-tsa',
    'lang_zh-hans',
    'zh-hans',
    'zh-hant',
    'lang_zh-hant'
)
$script:X86_GAME_EXES = @(
    'th07.exe', 'th07e.exe',
    'th08.exe', 'th08e.exe',
    'th10.exe', 'th10e.exe',
    'th11.exe', 'th11e.exe',
    'th12.exe', 'th12e.exe',
    'th13.exe', 'th13e.exe',
    'th14.exe', 'th14e.exe',
    'th15.exe', 'th15e.exe',
    'th16.exe', 'th16e.exe',
    'th18.exe', 'th18e.exe',
    'th20.exe', 'th20e.exe'
)
$script:KNOWN_UNSUPPORTED_EXES = @(
    'th06.exe', 'th09.exe', 'th095.exe', 'th125.exe', 'th128.exe', 'th143.exe', 'th165.exe', 'th17.exe', 'th185.exe', 'th19.exe'
)
$script:STANDALONE_CN_SUFFIXES = @(
    'c.exe', 'cn.exe', '_cn.exe', 'chs.exe', '_chs.exe', 'cht.exe', '_cht.exe', '_zh.exe'
)

function Format-Win32Arg {
    param([string]$Arg)
    if ($null -eq $Arg -or $Arg -eq '') { return '""' }
    if ($Arg -notmatch '[\s"]') { return $Arg }
    $sb = New-Object System.Text.StringBuilder
    [void]$sb.Append('"')
    $slashes = 0
    for ($i = 0; $i -lt $Arg.Length; $i++) {
        $ch = $Arg[$i]
        if ($ch -eq '\') {
            $slashes++
        } elseif ($ch -eq '"') {
            [void]$sb.Append('\', $slashes * 2 + 1)
            [void]$sb.Append('"')
            $slashes = 0
        } else {
            if ($slashes -gt 0) {
                [void]$sb.Append('\', $slashes)
                $slashes = 0
            }
            [void]$sb.Append($ch)
        }
    }
    if ($slashes -gt 0) {
        [void]$sb.Append('\', $slashes * 2)
    }
    [void]$sb.Append('"')
    return $sb.ToString()
}

function Decode-ProcessBytes {
    param([byte[]]$Bytes)
    if (-not $Bytes -or $Bytes.Length -eq 0) { return '' }
    try {
        $strictUtf8 = New-Object System.Text.UTF8Encoding($false, $true)
        return $strictUtf8.GetString($Bytes)
    } catch {
        try {
            $acp = [System.Globalization.CultureInfo]::CurrentCulture.TextInfo.ANSICodePage
            if ($acp -le 0) { $acp = 936 }
            try { [System.Text.Encoding]::RegisterProvider([System.Text.CodePagesEncodingProvider]::Instance) } catch { }
            return [System.Text.Encoding]::GetEncoding($acp).GetString($Bytes)
        } catch {
            return [System.Text.Encoding]::Default.GetString($Bytes)
        }
    }
}

function Invoke-LiteralProcess {
    param(
        [Parameter(Mandatory = $true)][string]$FilePath,
        [string[]]$Arguments = @(),
        [string]$WorkingDirectory = ''
    )
    $psi = New-Object System.Diagnostics.ProcessStartInfo
    $psi.FileName = $FilePath
    $psi.Arguments = (($Arguments | ForEach-Object { Format-Win32Arg $_ }) -join ' ')
    if ($WorkingDirectory) {
        $psi.WorkingDirectory = $WorkingDirectory
    }
    $psi.UseShellExecute = $false
    $psi.CreateNoWindow = $true
    $psi.RedirectStandardOutput = $true
    $psi.RedirectStandardError = $true

    $proc = New-Object System.Diagnostics.Process
    $proc.StartInfo = $psi
    $outMem = New-Object System.IO.MemoryStream
    $errMem = New-Object System.IO.MemoryStream
    try {
        [void]$proc.Start()
        $outTask = $proc.StandardOutput.BaseStream.CopyToAsync($outMem)
        $errTask = $proc.StandardError.BaseStream.CopyToAsync($errMem)
        $proc.WaitForExit()
        $outTask.GetAwaiter().GetResult()
        $errTask.GetAwaiter().GetResult()
        return [PSCustomObject]@{
            ExitCode = $proc.ExitCode
            StdOut   = (Decode-ProcessBytes $outMem.ToArray())
            StdErr   = (Decode-ProcessBytes $errMem.ToArray())
        }
    } finally {
        $outMem.Dispose()
        $errMem.Dispose()
        $proc.Dispose()
    }
}

function Test-IsSingleGameDir {
    param([string]$DirPath)
    if (-not $DirPath -or -not (Test-Path -LiteralPath $DirPath -PathType Container)) { return $false }
    foreach ($n in ($script:X86_GAME_EXES + @('th06nc.exe'))) {
        if (Test-Path -LiteralPath (Join-Path $DirPath $n) -PathType Leaf) { return $true }
    }
    $cnFile = Get-ChildItem -LiteralPath $DirPath -File -ErrorAction SilentlyContinue |
        Where-Object { $_.Name -match '^th\d{2}(c|cn|_cn|chs|_chs|cht|_cht|_zh)\.exe$' } |
        Select-Object -First 1
    return ($null -ne $cnFile)
}

function Read-PromptLine {
    param([string]$Prompt)
    if ([Console]::IsInputRedirected) {
        Write-Host -NoNewline "${Prompt}: "
        return [Console]::In.ReadLine()
    }
    return (Read-Host $Prompt)
}

function Clean-InteractivePath {
    param([string]$Raw)
    if ($null -eq $Raw) { return '' }
    $v = $Raw.Trim().Trim('"').Trim()
    while ($v.Length -gt 3 -and $v.EndsWith('\')) {
        $v = $v.Substring(0, $v.Length - 1)
    }
    return $v
}

function Normalize-FullDir {
    param([string]$PathValue)
    $trimmed = $PathValue.Trim().Trim('"')
    if (-not $trimmed) { throw '路径不能为空。' }
    if (-not (Test-Path -LiteralPath $trimmed -PathType Container)) {
        throw "目录不存在：$trimmed"
    }
    return ([IO.Path]::GetFullPath((Get-Item -LiteralPath $trimmed).FullName)).TrimEnd('\')
}

function Get-RelativePathSafe {
    param(
        [Parameter(Mandatory = $true)][string]$FromDir,
        [Parameter(Mandatory = $true)][string]$ToDir
    )
    $fromFull = ([IO.Path]::GetFullPath($FromDir)).TrimEnd('\')
    $toFull = ([IO.Path]::GetFullPath($ToDir)).TrimEnd('\')
    $fromRoot = [IO.Path]::GetPathRoot($fromFull)
    $toRoot = [IO.Path]::GetPathRoot($toFull)
    if ($fromRoot -ine $toRoot) {
        return [PSCustomObject]@{ Path = $toFull; IsRelative = $false }
    }
    $fromParts = @($fromFull.Substring($fromRoot.Length).Split('\') | Where-Object { $_ -ne '' })
    $toParts = @($toFull.Substring($toRoot.Length).Split('\') | Where-Object { $_ -ne '' })
    $common = 0
    while ($common -lt $fromParts.Count -and $common -lt $toParts.Count -and ($fromParts[$common] -ieq $toParts[$common])) {
        $common++
    }
    $upCount = $fromParts.Count - $common
    $relParts = New-Object System.Collections.Generic.List[string]
    for ($i = 0; $i -lt $upCount; $i++) { [void]$relParts.Add('..') }
    for ($j = $common; $j -lt $toParts.Count; $j++) { [void]$relParts.Add($toParts[$j]) }
    if ($relParts.Count -eq 0) {
        return [PSCustomObject]@{ Path = '.'; IsRelative = $true }
    }
    $joined = ($relParts -join '\')
    if ($upCount -eq 0) {
        $joined = '.\' + $joined
    }
    return [PSCustomObject]@{ Path = $joined; IsRelative = $true }
}

function Test-SteamWrappedPe {
    param([string]$ExePath)
    if (-not (Test-Path -LiteralPath $ExePath -PathType Leaf)) { return $false }
    $fs = $null
    try {
        $fs = [IO.File]::OpenRead($ExePath)
        $buf = New-Object byte[] 4096
        $n = $fs.Read($buf, 0, $buf.Length)
        if ($n -lt 0x100) { return $false }
        if ($buf[0] -ne 0x4D -or $buf[1] -ne 0x5A) { return $false } # MZ
        $lfanew = [BitConverter]::ToInt32($buf, 0x3C)
        if ($lfanew -lt 0 -or ($lfanew + 0xF8) -gt $n) { return $false }
        if ($buf[$lfanew] -ne 0x50 -or $buf[$lfanew + 1] -ne 0x45 -or $buf[$lfanew + 2] -ne 0 -or $buf[$lfanew + 3] -ne 0) { return $false }
        $machine = [BitConverter]::ToUInt16($buf, $lfanew + 4)
        $numSec = [BitConverter]::ToUInt16($buf, $lfanew + 6)
        $optSize = [BitConverter]::ToUInt16($buf, $lfanew + 20)
        $optOff = $lfanew + 24
        if ($machine -ne 0x014C -or $optSize -lt 0x60) { return $false } # i386 PE32
        $magic = [BitConverter]::ToUInt16($buf, $optOff)
        if ($magic -ne 0x010B) { return $false }
        $entry = [BitConverter]::ToUInt32($buf, $optOff + 16)
        $secOff = $optOff + $optSize
        if ($numSec -eq 0 -or $numSec -gt 96 -or ($secOff + $numSec * 40) -gt $n) { return $false }
        for ($i = 0; $i -lt $numSec; $i++) {
            $o = $secOff + $i * 40
            $nameBytes = $buf[$o..($o + 7)]
            $name = ([Text.Encoding]::ASCII.GetString($nameBytes)).TrimEnd([char]0)
            if ($name -ceq '.bind') { return $true }
            $vsize = [BitConverter]::ToUInt32($buf, $o + 8)
            $vaddr = [BitConverter]::ToUInt32($buf, $o + 12)
            if ($entry -ge $vaddr -and ($entry - $vaddr) -lt $vsize -and $name -cne '.text') {
                return $true
            }
        }
        return $false
    } catch {
        return $false
    } finally {
        if ($fs) { $fs.Dispose() }
    }
}

function Read-IniValue {
    param(
        [Parameter(Mandatory = $true)][string]$IniPath,
        [Parameter(Mandatory = $true)][string]$Section,
        [Parameter(Mandatory = $true)][string]$Key
    )
    if (-not (Test-Path -LiteralPath $IniPath -PathType Leaf)) { return '' }
    $raw = [IO.File]::ReadAllText($IniPath, [Text.Encoding]::UTF8)
    if ($raw.Length -gt 0 -and $raw[0] -eq [char]0xFEFF) { $raw = $raw.Substring(1) }
    $lines = $raw -split "\r?\n"
    $inSection = $false
    foreach ($line in $lines) {
        $trimmed = $line.Trim()
        if ($trimmed -match '^\[([^\]]+)\]$') {
            $inSection = ($Matches[1].Trim() -ieq $Section)
            continue
        }
        if (-not $inSection) { continue }
        if ($trimmed -eq '' -or $trimmed.StartsWith(';') -or $trimmed.StartsWith('#')) { continue }
        if ($trimmed -match '^([^=]+?)=(.*)$') {
            if ($Matches[1].Trim() -ieq $Key) {
                $val = $Matches[2]
                $semi = $val.IndexOf(';')
                $hash = $val.IndexOf('#')
                $cut = -1
                if ($semi -ge 0) { $cut = $semi }
                if ($hash -ge 0 -and ($cut -lt 0 -or $hash -lt $cut)) { $cut = $hash }
                if ($cut -ge 0) { $val = $val.Substring(0, $cut) }
                return $val.Trim()
            }
        }
    }
    return ''
}

function Update-IniText {
    param(
        [Parameter(Mandatory = $true)][string]$Content,
        [Parameter(Mandatory = $true)][object[]]$Updates
    )
    $text = $Content
    if ($text.Length -gt 0 -and $text[0] -eq [char]0xFEFF) { $text = $text.Substring(1) }
    $eol = if ($text.Contains("`r`n")) { "`r`n" } else { "`n" }
    $lines = New-Object System.Collections.Generic.List[string]
    foreach ($l in ($text -split "\r?\n")) { [void]$lines.Add($l) }
    $hadTrailingNewline = ($text.EndsWith("`n"))
    if ($hadTrailingNewline -and $lines.Count -gt 0 -and $lines[$lines.Count - 1] -eq '') {
        $lines.RemoveAt($lines.Count - 1)
    }

    foreach ($u in $Updates) {
        $sec = [string]$u.Section
        $key = [string]$u.Key
        $val = [string]$u.Value

        $secStart = -1
        $secEnd = $lines.Count
        for ($i = 0; $i -lt $lines.Count; $i++) {
            $t = $lines[$i].Trim()
            if ($t -match '^\[([^\]]+)\]$') {
                if ($secStart -ge 0) {
                    $secEnd = $i
                    break
                }
                if ($Matches[1].Trim() -ieq $sec) {
                    $secStart = $i
                }
            }
        }

        if ($secStart -lt 0) {
            if ($lines.Count -gt 0 -and $lines[$lines.Count - 1].Trim() -ne '') {
                [void]$lines.Add('')
            }
            [void]$lines.Add("[$sec]")
            [void]$lines.Add("$key=$val")
            continue
        }

        $keyIdx = -1
        $insertAfter = $secStart
        for ($i = $secStart + 1; $i -lt $secEnd; $i++) {
            $t = $lines[$i].Trim()
            if ($t -ne '') {
                if (-not $t.StartsWith(';') -and -not $t.StartsWith('#') -and $t -match '^([^=]+?)=(.*)$') {
                    if ($Matches[1].Trim() -ieq $key) {
                        $keyIdx = $i
                        break
                    }
                    $insertAfter = $i
                }
            }
        }

        if ($keyIdx -ge 0) {
            $lines[$keyIdx] = "$key=$val"
        } else {
            $lines.Insert($insertAfter + 1, "$key=$val")
        }
    }

    return (($lines.ToArray() -join $eol) + $eol)
}

function Test-LocalizationKernel {
    param([string]$ExePath)
    if (-not (Test-Path -LiteralPath $ExePath -PathType Leaf)) { return $false }
    try {
        $info = [Diagnostics.FileVersionInfo]::GetVersionInfo($ExePath)
        return ($info.InternalName -ceq 'Touhou localization kernel')
    } catch {
        return $false
    }
}

function Resolve-ThcrapLayout {
    param(
        [string]$CandidateDir,
        [switch]$RequireConfigDir
    )
    if (-not $CandidateDir) { return $null }
    if (-not (Test-Path -LiteralPath $CandidateDir -PathType Container)) { return $null }
    $full = ([IO.Path]::GetFullPath((Get-Item -LiteralPath $CandidateDir).FullName)).TrimEnd('\')

    $binLoader = Join-Path $full 'bin\thcrap_loader.exe'
    $rootLoader = Join-Path $full 'thcrap_loader.exe'
    $ownConfig = Join-Path $full 'config'

    if (Test-Path -LiteralPath $binLoader -PathType Leaf) {
        if ($RequireConfigDir -and -not (Test-Path -LiteralPath $ownConfig -PathType Container)) { return $null }
        return [PSCustomObject]@{ Root = $full; Loader = $binLoader; ConfigDir = $ownConfig }
    }

    if (Test-Path -LiteralPath $rootLoader -PathType Leaf) {
        # 若用户传入的是 ...\thcrap\bin，自动规范化到父目录 ...\thcrap
        $parent = Split-Path -Parent $full
        if ($parent -and -not (Test-Path -LiteralPath $ownConfig -PathType Container)) {
            $parentConfig = Join-Path $parent 'config'
            if (Test-Path -LiteralPath $parentConfig -PathType Container) {
                return [PSCustomObject]@{ Root = $parent.TrimEnd('\'); Loader = $rootLoader; ConfigDir = $parentConfig }
            }
        }
        if ($RequireConfigDir -and -not (Test-Path -LiteralPath $ownConfig -PathType Container)) { return $null }
        return [PSCustomObject]@{ Root = $full; Loader = $rootLoader; ConfigDir = $ownConfig }
    }
    return $null
}

function Extract-ProfileFromThcrapArgs {
    param([string]$ArgString)
    if (-not $ArgString) { return '' }
    $trimmed = $ArgString.Trim()
    if (-not $trimmed) { return '' }
    $token = ''
    if ($trimmed.StartsWith('"')) {
        $endQuote = $trimmed.IndexOf('"', 1)
        if ($endQuote -gt 1) {
            $token = $trimmed.Substring(1, $endQuote - 1)
        }
    } else {
        $sp = $trimmed.IndexOfAny(@(' ', "`t"))
        $token = if ($sp -gt 0) { $trimmed.Substring(0, $sp) } else { $trimmed }
    }
    if (-not $token) { return '' }
    $leaf = [IO.Path]::GetFileName($token)
    if ($leaf.EndsWith('.js', [StringComparison]::OrdinalIgnoreCase)) {
        $leaf = $leaf.Substring(0, $leaf.Length - 3)
    }
    if ($leaf -match '^(config|games)$') { return '' }
    return $leaf
}

function Find-ThcrapFromLnkShortcuts {
    param([string]$GamePath)
    $lnkFiles = @(Get-ChildItem -LiteralPath $GamePath -File -ErrorAction SilentlyContinue | Where-Object { $_.Extension -ieq '.lnk' } | Sort-Object Name)
    if ($lnkFiles.Count -eq 0) { return $null }
    $shell = $null
    try {
        $shell = New-Object -ComObject WScript.Shell
        foreach ($lnk in $lnkFiles) {
            try {
                $sc = $shell.CreateShortcut($lnk.FullName)
                $target = [string]$sc.TargetPath
                if (-not $target) { continue }
                $leaf = [IO.Path]::GetFileName($target)
                if ($leaf -ine 'thcrap_loader.exe' -and $leaf -ine 'thcrap_loader_64.exe') { continue }
                $targetDir = Split-Path -Parent $target
                $layout = Resolve-ThcrapLayout -CandidateDir $targetDir
                if ($layout) {
                    $prof = Extract-ProfileFromThcrapArgs ([string]$sc.Arguments)
                    if ($prof -and -not (Test-Path -LiteralPath (Join-Path $layout.ConfigDir ($prof + '.js')) -PathType Leaf)) {
                        $prof = ''
                    }
                    return [PSCustomObject]@{
                        Layout  = $layout
                        Profile = $prof
                        LnkName = $lnk.Name
                    }
                }
            } catch { }
        }
    } catch {
        return $null
    } finally {
        if ($shell) {
            try { [void][Runtime.InteropServices.Marshal]::ReleaseComObject($shell) } catch { }
        }
    }
    return $null
}

function Find-ThcrapDiscovery {
    param(
        [string]$GamePath,
        [string]$ExplicitThcrap,
        [string]$RootDir
    )
    # 1. 显式指定的 -ThcrapDirectory
    if ($ExplicitThcrap) {
        $resolved = $ExplicitThcrap.Trim().Trim('"')
        if (-not [IO.Path]::IsPathRooted($resolved)) {
            $resolved = Join-Path $GamePath $resolved
        }
        $resolved = ([IO.Path]::GetFullPath($resolved)).TrimEnd('\')
        $layout = Resolve-ThcrapLayout -CandidateDir $resolved
        if ($layout) {
            return [PSCustomObject]@{ Layout = $layout; LnkProfile = ''; Source = '参数 -ThcrapDirectory' }
        }
        throw "指定的 thcrap 目录无效（未找到 thcrap_loader.exe 或 bin\thcrap_loader.exe）：$resolved"
    }

    # 2. 现有 touhou_hfr.ini 中的 [launcher] thcrap_dir
    $iniPath = Join-Path $GamePath 'touhou_hfr.ini'
    $existing = Read-IniValue -IniPath $iniPath -Section 'launcher' -Key 'thcrap_dir'
    if ($existing) {
        $p = if ([IO.Path]::IsPathRooted($existing)) { $existing } else { Join-Path $GamePath $existing }
        try {
            $layout = Resolve-ThcrapLayout -CandidateDir ([IO.Path]::GetFullPath($p))
            if ($layout) {
                return [PSCustomObject]@{ Layout = $layout; LnkProfile = ''; Source = '现有 touhou_hfr.ini' }
            }
        } catch { }
    }

    # 3. 解析游戏目录内指向 thcrap_loader*.exe 的 .lnk 快捷方式
    $fromLnk = Find-ThcrapFromLnkShortcuts -GamePath $GamePath
    if ($fromLnk) {
        return [PSCustomObject]@{ Layout = $fromLnk.Layout; LnkProfile = $fromLnk.Profile; Source = "快捷方式 $($fromLnk.LnkName)" }
    }

    # 4. 相对路径优先探测（.\thcrap -> ..\thcrap -> ..\..\thcrap -> <Root>\thcrap -> <Root>\..\thcrap）
    $relCandidates = New-Object System.Collections.Generic.List[string]
    [void]$relCandidates.Add((Join-Path $GamePath 'thcrap'))
    $parent = Split-Path -Parent $GamePath
    if ($parent) {
        [void]$relCandidates.Add((Join-Path $parent 'thcrap'))
        $grand = Split-Path -Parent $parent
        if ($grand) {
            [void]$relCandidates.Add((Join-Path $grand 'thcrap'))
        }
    }
    if ($RootDir) {
        [void]$relCandidates.Add((Join-Path $RootDir 'thcrap'))
        $rootParent = Split-Path -Parent $RootDir
        if ($rootParent) {
            [void]$relCandidates.Add((Join-Path $rootParent 'thcrap'))
        }
    }

    $seen = @{}
    foreach ($c in $relCandidates) {
        if (-not $c) { continue }
        $key = $c.ToLowerInvariant()
        if ($seen.ContainsKey($key)) { continue }
        $seen[$key] = $true
        $layout = Resolve-ThcrapLayout -CandidateDir $c
        if ($layout) {
            return [PSCustomObject]@{ Layout = $layout; LnkProfile = ''; Source = '相对路径自动探测' }
        }
    }

    # 5. 可选回退：%APPDATA%\thcrap、%LOCALAPPDATA%\thcrap（必须同时包含 thcrap_loader.exe 与 config\）
    foreach ($envBase in @($env:APPDATA, $env:LOCALAPPDATA)) {
        if (-not $envBase) { continue }
        $cand = Join-Path $envBase 'thcrap'
        $key = $cand.ToLowerInvariant()
        if ($seen.ContainsKey($key)) { continue }
        $seen[$key] = $true
        $layout = Resolve-ThcrapLayout -CandidateDir $cand -RequireConfigDir
        if ($layout) {
            return [PSCustomObject]@{ Layout = $layout; LnkProfile = ''; Source = '用户目录自动探测' }
        }
    }

    return $null
}

function Find-ShortcutMarkerForGame {
    param(
        [string]$GamePath,
        [string]$GamePrefix,
        [string]$ConfigDir
    )
    if (-not $GamePrefix) { return $null }
    $pattern = "^$([regex]::Escape($GamePrefix))\s+\((.+)\)\.exe$"
    $files = Get-ChildItem -LiteralPath $GamePath -File -ErrorAction SilentlyContinue | Sort-Object Name
    foreach ($f in $files) {
        if ($f.Name -match $pattern) {
            $prof = $Matches[1].Trim()
            if ($ConfigDir -and (Test-Path -LiteralPath (Join-Path $ConfigDir ($prof + '.js')) -PathType Leaf)) {
                return [PSCustomObject]@{ FileName = $f.Name; Profile = $prof }
            }
        }
    }
    return $null
}

function Find-ThcrapProfile {
    param(
        [object]$Layout,
        [string]$ExplicitProfile,
        [string]$GamePath,
        [string]$GamePrefix,
        [string]$LnkProfile
    )
    if (-not $Layout -or -not $Layout.ConfigDir) { return '' }
    $configDir = $Layout.ConfigDir
    if (-not (Test-Path -LiteralPath $configDir -PathType Container)) { return '' }

    # 1. 显式 -ThcrapProfile
    if ($ExplicitProfile) {
        $clean = $ExplicitProfile.Trim()
        if ($clean.EndsWith('.js', [StringComparison]::OrdinalIgnoreCase)) {
            $clean = $clean.Substring(0, $clean.Length - 3)
        }
        $cfgFile = Join-Path $configDir ($clean + '.js')
        if (Test-Path -LiteralPath $cfgFile -PathType Leaf) {
            return $clean
        }
        throw "在 thcrap 配置目录中未找到指定的配置文件：$cfgFile"
    }

    # 2. 现有 touhou_hfr.ini 中的 [launcher] thcrap_profile
    $iniPath = Join-Path $GamePath 'touhou_hfr.ini'
    $existing = Read-IniValue -IniPath $iniPath -Section 'launcher' -Key 'thcrap_profile'
    if ($existing) {
        $clean = $existing.Trim()
        if ($clean.EndsWith('.js', [StringComparison]::OrdinalIgnoreCase)) {
            $clean = $clean.Substring(0, $clean.Length - 3)
        }
        if (Test-Path -LiteralPath (Join-Path $configDir ($clean + '.js')) -PathType Leaf) {
            return $clean
        }
    }

    # 3. 游戏目录内匹配 thXX (<profile>).exe 快捷方式标记
    $marker = Find-ShortcutMarkerForGame -GamePath $GamePath -GamePrefix $GamePrefix -ConfigDir $configDir
    if ($marker) {
        return $marker.Profile
    }

    # 4. .lnk 快捷方式参数提取的 profile
    if ($LnkProfile -and (Test-Path -LiteralPath (Join-Path $configDir ($LnkProfile + '.js')) -PathType Leaf)) {
        return $LnkProfile
    }

    # 5. 标准中文配置文件名
    foreach ($p in $script:THCRAP_DEFAULT_PROFILES) {
        if (Test-Path -LiteralPath (Join-Path $configDir ($p + '.js')) -PathType Leaf) {
            return $p
        }
    }

    # 6. 动态扫描 config\*.js（跳过 config.js / games.js）：先匹配文件名，再匹配 JSON 内容中的中文补丁栈
    $jsFiles = @(Get-ChildItem -LiteralPath $configDir -File -ErrorAction SilentlyContinue |
        Where-Object { $_.Extension -ieq '.js' -and $_.BaseName -inotmatch '^(config|games)$' } |
        Sort-Object Name)

    foreach ($f in $jsFiles) {
        if ($f.BaseName -imatch '(zh[-_]?hans|zh[-_]?hant|lang_zh|zh[-_]?cn)') {
            return $f.BaseName
        }
    }
    foreach ($f in $jsFiles) {
        try {
            $raw = [IO.File]::ReadAllText($f.FullName, [Text.Encoding]::UTF8)
            if ($raw -imatch '(zh[-_]?hans|zh[-_]?hant|lang_zh)') {
                return $f.BaseName
            }
        } catch { }
    }
    return ''
}

function Find-StandaloneChineseExe {
    param(
        [string]$GamePath,
        [string]$GamePrefix,
        [string]$X86Checker,
        [switch]$AllowUnverifiedLoader
    )
    if (-not $GamePrefix) { return $null }
    # 优先检查 thXXc.exe（独立汉化内核或签名校验通过的直启 EXE）
    $kernelName = "${GamePrefix}c.exe"
    $kernelPath = Join-Path $GamePath $kernelName
    if (Test-Path -LiteralPath $kernelPath -PathType Leaf) {
        $isKernel = Test-LocalizationKernel $kernelPath
        $isDirect = $false
        if (-not $isKernel -and $X86Checker) {
            $chk = Invoke-LiteralProcess -FilePath $X86Checker -Arguments @('--check', $kernelPath)
            $isDirect = ($chk.ExitCode -eq 0)
        }
        if ($isKernel) {
            return [PSCustomObject]@{ FileName = $kernelName; Kind = 'kernel' }
        }
        if ($isDirect) {
            return [PSCustomObject]@{ FileName = $kernelName; Kind = 'direct' }
        }
        if ($AllowUnverifiedLoader) {
            return [PSCustomObject]@{ FileName = $kernelName; Kind = 'loader' }
        }
    }

    # 检查常见静态汉化 / 社区独立汉化命名（thXXcn / thXX_cn / thXXchs / thXX_chs / thXXcht / thXX_cht / thXX_zh）
    $fallbackLoader = $null
    foreach ($suf in ($script:STANDALONE_CN_SUFFIXES | Where-Object { $_ -ne 'c.exe' })) {
        $name = "${GamePrefix}${suf}"
        $path = Join-Path $GamePath $name
        if (-not (Test-Path -LiteralPath $path -PathType Leaf)) { continue }
        if (Test-LocalizationKernel $path) {
            return [PSCustomObject]@{ FileName = $name; Kind = 'kernel' }
        }
        if ($X86Checker) {
            $chk = Invoke-LiteralProcess -FilePath $X86Checker -Arguments @('--check', $path)
            if ($chk.ExitCode -eq 0) {
                return [PSCustomObject]@{ FileName = $name; Kind = 'direct' }
            }
        }
        if ($AllowUnverifiedLoader -and -not $fallbackLoader) {
            $fallbackLoader = [PSCustomObject]@{ FileName = $name; Kind = 'loader' }
        }
    }
    return $fallbackLoader
}

function Find-PythonCommand {
    foreach ($cmd in @('python', 'python3', 'py')) {
        $found = Get-Command $cmd -ErrorAction SilentlyContinue
        if ($found) {
            if ($cmd -eq 'py') {
                return @{ Exe = $found.Source; PrefixArgs = @('-3') }
            }
            return @{ Exe = $found.Source; PrefixArgs = @() }
        }
    }
    return $null
}

function Find-Th20PrepScript {
    foreach ($rel in @('tools\prepare_th20_zh_hans.py', 'source\tools\prepare_th20_zh_hans.py')) {
        $cand = Join-Path $PSScriptRoot $rel
        if (Test-Path -LiteralPath $cand -PathType Leaf) {
            return $cand
        }
    }
    return ''
}

function Get-RunningGameProcesses {
    param([string]$GamePath)
    $hits = @()
    foreach ($proc in Get-Process) {
        $p = $null
        try { $p = $proc.Path } catch { $p = $null }
        if ($p) {
            $dir = ([IO.Path]::GetDirectoryName($p)).TrimEnd('\')
            if ($dir -ieq $GamePath) {
                $hits += $proc.ProcessName
            }
        }
    }
    return $hits
}

function Get-RelativeSubFiles {
    param([string]$BaseDir)
    $result = @()
    if (-not $BaseDir -or -not (Test-Path -LiteralPath $BaseDir -PathType Container)) { return $result }
    foreach ($f in (Get-ChildItem -LiteralPath $BaseDir -File -ErrorAction SilentlyContinue)) {
        if ($f.Extension -ieq '.hlsl' -or $f.Name -ieq 'README.md') {
            $result += $f
        }
    }
    return $result
}

function Configure-SingleGame {
    param(
        [Parameter(Mandatory = $true)][string]$GamePath,
        [Parameter(Mandatory = $true)][hashtable]$Ctx
    )

    $dirName = Split-Path -Leaf $GamePath
    $x86Checker = $Ctx.X86Checker
    $x64Checker = $Ctx.X64Checker
    $mode = $Ctx.LaunchMode

    # 1. 检测目录内受支持的可执行文件（含原版 x86、Steam 加密壳 x86、TH06NC x64）
    $matchedX86 = @()
    $wrappedX86 = @()
    $unverifiedX86 = @()
    foreach ($name in $script:X86_GAME_EXES) {
        $exePath = Join-Path $GamePath $name
        if (Test-Path -LiteralPath $exePath -PathType Leaf) {
            if ($x86Checker) {
                $res = Invoke-LiteralProcess -FilePath $x86Checker -Arguments @('--check', $exePath)
                if ($res.ExitCode -eq 0) {
                    if (Test-SteamWrappedPe $exePath) {
                        $wrappedX86 += $name
                    } else {
                        $matchedX86 += $name
                    }
                } elseif (Test-SteamWrappedPe $exePath) {
                    $wrappedX86 += $name
                } else {
                    $unverifiedX86 += $name
                }
            } elseif (Test-SteamWrappedPe $exePath) {
                $wrappedX86 += $name
            } else {
                $unverifiedX86 += $name
            }
        }
    }

    $matchedX64 = $false
    $unverifiedX64 = $false
    $th06ncPath = Join-Path $GamePath 'th06nc.exe'
    if (Test-Path -LiteralPath $th06ncPath -PathType Leaf) {
        $checker = if ($x64Checker) { $x64Checker } else { $x86Checker }
        if ($checker) {
            $res = Invoke-LiteralProcess -FilePath $checker -Arguments @('--check', $th06ncPath)
            if ($res.ExitCode -eq 0) { $matchedX64 = $true } else { $unverifiedX64 = $true }
        } else {
            $unverifiedX64 = $true
        }
    }

    # 若用户指定了 -ChineseExe，校验该文件本身
    $explicitCnName = ''
    $explicitCnDirect = $false
    $explicitCnKernel = $false
    if ($Ctx.ChineseExe) {
        $explicitCnName = $Ctx.ChineseExe.Trim().Trim('"')
        $explicitCnPath = Join-Path $GamePath $explicitCnName
        if (-not (Test-Path -LiteralPath $explicitCnPath -PathType Leaf)) {
            throw "指定的 -ChineseExe 在目标目录中不存在：$explicitCnPath"
        }
        $explicitCnKernel = Test-LocalizationKernel $explicitCnPath
        if ($x86Checker) {
            $chk = Invoke-LiteralProcess -FilePath $x86Checker -Arguments @('--check', $explicitCnPath)
            $explicitCnDirect = ($chk.ExitCode -eq 0)
        }
    }

    $hasAnyRecognized = ($matchedX86.Count -gt 0) -or $matchedX64 -or ($wrappedX86.Count -gt 0) -or $explicitCnDirect
    if (-not $hasAnyRecognized) {
        if ($unverifiedX86.Count -gt 0 -or $unverifiedX64) {
            $bad = @($unverifiedX86)
            if ($unverifiedX64) { $bad += 'th06nc.exe' }
            return [PSCustomObject]@{
                Directory = $dirName
                Game      = ($bad -join ', ')
                Route     = '-'
                Status    = '跳过（原版校验未通过）'
                Detail    = '存在可执行文件但未通过原版签名校验（可能为魔改版或不受支持版本；请保留未修改原版 EXE，详见 README_ZH.md）'
                Success   = $false
                Skipped   = $true
            }
        }
        $unsupportedFound = @()
        foreach ($u in $script:KNOWN_UNSUPPORTED_EXES) {
            if (Test-Path -LiteralPath (Join-Path $GamePath $u) -PathType Leaf) {
                $unsupportedFound += $u
            }
        }
        if ($unsupportedFound.Count -gt 0) {
            return [PSCustomObject]@{
                Directory = $dirName
                Game      = ($unsupportedFound -join ', ')
                Route     = '-'
                Status    = '跳过（暂不支持）'
                Detail    = '当前 Touhou HFR 暂不支持该作'
                Success   = $true
                Skipped   = $true
            }
        }
        $orphanCn = Get-ChildItem -LiteralPath $GamePath -File -ErrorAction SilentlyContinue |
            Where-Object { $_.Name -match '^th\d{2}(c|cn|_cn|chs|_chs)\.exe$' } |
            Select-Object -First 1
        if ($orphanCn) {
            return [PSCustomObject]@{
                Directory = $dirName
                Game      = $orphanCn.Name
                Route     = '独立汉化(缺少原版EXE)'
                Status    = '跳过（缺少原版EXE）'
                Detail    = "仅发现 $($orphanCn.Name)，缺少未修改的原版日文 EXE（例如 $($orphanCn.Name -replace '(c|cn|_cn|chs|_chs)\.exe$','.exe')），请先放回原版 EXE"
                Success   = $false
                Skipped   = $true
            }
        }
        return $null
    }

    # 2. 按 -LaunchMode（auto / thcrap / standalone / official）决定路由与 INI 变更
    $routeName = ''
    $primaryExe = ''
    $iniUpdates = New-Object System.Collections.Generic.List[object]
    $warnings = New-Object System.Collections.Generic.List[string]
    $notes = New-Object System.Collections.Generic.List[string]
    $canVerifyResolve = $false
    $isX64 = $false
    $isSteamWrapped = $false
    $needTh20Prep = $false

    $primaryX86 = ($matchedX86 | Where-Object { $_ -notmatch 'e\.exe$' } | Select-Object -First 1)
    if (-not $primaryX86 -and $matchedX86.Count -gt 0) { $primaryX86 = $matchedX86[0] }
    $wrappedPrimary = if ($wrappedX86.Count -gt 0) { $wrappedX86[0] } else { '' }
    $gamePrefix = if ($primaryX86) { ($primaryX86 -replace 'e?\.exe$', '').ToLowerInvariant() }
                  elseif ($wrappedPrimary) { ($wrappedPrimary -replace 'e?\.exe$', '').ToLowerInvariant() }
                  else { '' }

    # 决定实际生效的模式
    $effectiveMode = $mode
    if ($effectiveMode -eq 'auto') {
        if ($explicitCnName) {
            $effectiveMode = 'standalone'
        } elseif ($matchedX64 -and -not $primaryX86) {
            $effectiveMode = 'official'
        } elseif ($gamePrefix -eq 'th20' -and ($primaryX86 -or $wrappedPrimary)) {
            $effectiveMode = 'th20-steam'
        } elseif ($primaryX86) {
            $autoCn = Find-StandaloneChineseExe -GamePath $GamePath -GamePrefix $gamePrefix -X86Checker $x86Checker
            if ($autoCn) {
                $effectiveMode = 'standalone'
            } else {
                $autoThcrap = Find-ThcrapDiscovery -GamePath $GamePath -ExplicitThcrap $Ctx.ThcrapDirectory -RootDir $Ctx.RootDir
                if ($autoThcrap) {
                    $effectiveMode = 'thcrap'
                } else {
                    $effectiveMode = 'auto-unconfigured'
                }
            }
        } elseif ($wrappedPrimary) {
            $effectiveMode = 'official'
        }
    }

    switch ($effectiveMode) {
        'th20-steam' {
            $primaryExe = if ($primaryX86) { $primaryX86 } else { $wrappedPrimary }
            $routeName = '独立汉化 (TH20 Steam)'
            [void]$iniUpdates.Add([PSCustomObject]@{ Section = 'video'; Key = 'language'; Value = $Ctx.Language })
            $th20Cfg = Join-Path $GamePath 'th20_hfr_zh-hans\config\zh-hans.js'
            $th20Dll = Join-Path $GamePath 'th20_hfr_zh-hans\bin\thcrap.dll'
            if ($Ctx.Th20Archive) {
                $needTh20Prep = $true
                $canVerifyResolve = $true
                [void]$notes.Add("将通过 prepare_th20_zh_hans.py 解包：$($Ctx.Th20Archive)")
            } elseif ((Test-Path -LiteralPath $th20Cfg -PathType Leaf) -and (Test-Path -LiteralPath $th20Dll -PathType Leaf)) {
                $canVerifyResolve = $true
                [void]$notes.Add('已检测到 th20_hfr_zh-hans 简体中文数据')
            } else {
                [void]$warnings.Add('未检测到 th20_hfr_zh-hans 汉化数据：请使用 -Th20Archive 指定 2025-09-06 独立汉化 ZIP，或参考 README_ZH.md 运行 tools/prepare_th20_zh_hans.py')
            }
        }
        'official' {
            if ($matchedX64 -and -not $primaryX86 -and -not $wrappedPrimary) {
                $isX64 = $true
                $primaryExe = 'th06nc.exe'
                $routeName = '官方汉化 (TH06NC x64)'
                [void]$iniUpdates.Add([PSCustomObject]@{ Section = 'video'; Key = 'language'; Value = $Ctx.Language })
                if (Test-Path -LiteralPath (Join-Path $GamePath 'dinput8.dll') -PathType Leaf) {
                    [void]$warnings.Add('检测到目录中已有 dinput8.dll：TH06 New Classic 为 64 位程序，切勿放置 32 位 HFR dinput8.dll')
                }
                if ($Ctx.HasCnLauncher -and $Ctx.HasX64Launcher) {
                    $canVerifyResolve = $true
                    [void]$notes.Add('已安装 dxgi.dll + touhou_hfr64.dll + touhou_hfr_cn.exe（可从 Steam 或双击 touhou_hfr_cn.exe 启动）')
                } else {
                    [void]$notes.Add('已安装 dxgi.dll + touhou_hfr64.dll，请直接从 Steam 启动游戏')
                }
            } elseif ($wrappedPrimary -and -not $primaryX86) {
                $isSteamWrapped = $true
                $primaryExe = $wrappedPrimary
                $routeName = '官方汉化 (Steam 加密版)'
                [void]$iniUpdates.Add([PSCustomObject]@{ Section = 'video'; Key = 'language'; Value = $Ctx.Language })
                [void]$notes.Add("Steam 官方加密版：已安装 dinput8.dll + touhou_hfr.dll + language=$($Ctx.Language)，请直接从 Steam 客户端启动游戏，HFR 与中文 F11 菜单将自动生效")
            } elseif ($primaryX86) {
                $primaryExe = $primaryX86
                $routeName = "官方汉化直启 ($primaryExe)"
                [void]$iniUpdates.Add([PSCustomObject]@{ Section = 'launcher'; Key = 'cn_exe'; Value = $primaryExe })
                [void]$iniUpdates.Add([PSCustomObject]@{ Section = 'video'; Key = 'language'; Value = $Ctx.Language })
                $canVerifyResolve = $true
                [void]$notes.Add("直启官方中文版：cn_exe=$primaryExe，language=$($Ctx.Language)")
            } else {
                throw "official 模式未找到受支持的官方可执行文件（TH06NC / Steam 加密版 / 原版 thXX.exe）：$GamePath"
            }
        }
        'standalone' {
            if ($gamePrefix -eq 'th20' -and ($primaryX86 -or $wrappedPrimary) -and -not $explicitCnName) {
                $primaryExe = if ($primaryX86) { $primaryX86 } else { $wrappedPrimary }
                $routeName = '独立汉化 (TH20 Steam)'
                [void]$iniUpdates.Add([PSCustomObject]@{ Section = 'video'; Key = 'language'; Value = $Ctx.Language })
                $th20Cfg = Join-Path $GamePath 'th20_hfr_zh-hans\config\zh-hans.js'
                $th20Dll = Join-Path $GamePath 'th20_hfr_zh-hans\bin\thcrap.dll'
                if ($Ctx.Th20Archive) {
                    $needTh20Prep = $true
                    $canVerifyResolve = $true
                    [void]$notes.Add("将通过 prepare_th20_zh_hans.py 解包：$($Ctx.Th20Archive)")
                } elseif ((Test-Path -LiteralPath $th20Cfg -PathType Leaf) -and (Test-Path -LiteralPath $th20Dll -PathType Leaf)) {
                    $canVerifyResolve = $true
                    [void]$notes.Add('已检测到 th20_hfr_zh-hans 简体中文数据')
                } else {
                    [void]$warnings.Add('未检测到 th20_hfr_zh-hans 汉化数据：请使用 -Th20Archive 指定 2025-09-06 独立汉化 ZIP，或参考 README_ZH.md')
                }
            } else {
                $selectedCn = ''
                $selectedKind = ''
                if ($explicitCnName) {
                    $selectedCn = $explicitCnName
                    $selectedKind = if ($explicitCnKernel) { 'kernel' } elseif ($explicitCnDirect) { 'direct' } else { 'loader' }
                } elseif ($gamePrefix) {
                    $found = Find-StandaloneChineseExe -GamePath $GamePath -GamePrefix $gamePrefix -X86Checker $x86Checker -AllowUnverifiedLoader
                    if ($found) {
                        $selectedCn = $found.FileName
                        $selectedKind = $found.Kind
                    }
                }

                if (-not $selectedCn -and $primaryX86) {
                    # .dat 替换独立汉化（原版代码签名未变，直接以 cn_exe=thXX.exe 启动）
                    $selectedCn = $primaryX86
                    $selectedKind = 'dat-direct'
                }

                if (-not $selectedCn) {
                    throw "standalone 模式未找到可用的独立汉化可执行文件；请通过 -ChineseExe 指定汉化程序名（如 th15c.exe / th12_chs.exe），或确认原版 thXX.exe 存在。"
                }

                $primaryExe = if ($primaryX86) { $primaryX86 } elseif ($wrappedPrimary) { $wrappedPrimary } else { $selectedCn }
                $kindLabel = switch ($selectedKind) {
                    'kernel'     { "独立汉化内核 ($selectedCn)" }
                    'direct'     { "独立汉化直启 ($selectedCn)" }
                    'loader'     { "独立汉化启动器 ($selectedCn)" }
                    'dat-direct' { "独立汉化 .dat 直启 ($selectedCn)" }
                    default      { "独立汉化 ($selectedCn)" }
                }
                $routeName = $kindLabel
                [void]$iniUpdates.Add([PSCustomObject]@{ Section = 'launcher'; Key = 'cn_exe'; Value = $selectedCn })
                [void]$iniUpdates.Add([PSCustomObject]@{ Section = 'video'; Key = 'language'; Value = $Ctx.Language })
                $canVerifyResolve = $true
                [void]$notes.Add("独立汉化入口：cn_exe=$selectedCn")
            }
        }
        'thcrap' {
            if (-not $primaryX86) {
                throw "thcrap 模式需要未修改的原版日文 EXE（thXX.exe），当前目录未检测到：$GamePath"
            }
            $primaryExe = $primaryX86
            $routeName = 'thcrap 汉化'
            $disc = Find-ThcrapDiscovery -GamePath $GamePath -ExplicitThcrap $Ctx.ThcrapDirectory -RootDir $Ctx.RootDir
            if ($disc) {
                $layout = $disc.Layout
                $relInfo = Get-RelativePathSafe -FromDir $GamePath -ToDir $layout.Root
                $thcrapIniVal = $relInfo.Path
                if (-not $relInfo.IsRelative) {
                    [void]$notes.Add("跨盘符提示：thcrap 与游戏不在同一盘符，已写入绝对路径（若需跨机便携移动，建议将 thcrap 放在同一盘符下）")
                }
                $foundProfile = Find-ThcrapProfile -Layout $layout -ExplicitProfile $Ctx.ThcrapProfile -GamePath $GamePath -GamePrefix $gamePrefix -LnkProfile $disc.LnkProfile

                [void]$iniUpdates.Add([PSCustomObject]@{ Section = 'launcher'; Key = 'thcrap_dir'; Value = $thcrapIniVal })
                if ($foundProfile) {
                    [void]$iniUpdates.Add([PSCustomObject]@{ Section = 'launcher'; Key = 'thcrap_profile'; Value = $foundProfile })
                    $exactShortcut = "$gamePrefix ($foundProfile).exe"
                    $hasExactShortcut = (Test-Path -LiteralPath (Join-Path $GamePath $exactShortcut) -PathType Leaf)
                    $anyMarker = Find-ShortcutMarkerForGame -GamePath $GamePath -GamePrefix $gamePrefix -ConfigDir $layout.ConfigDir
                    if ($hasExactShortcut) {
                        [void]$iniUpdates.Add([PSCustomObject]@{ Section = 'launcher'; Key = 'cn_exe'; Value = $exactShortcut })
                        [void]$notes.Add("来源=$($disc.Source), thcrap_dir=$thcrapIniVal, profile=$foundProfile, 快捷方式=$exactShortcut")
                    } else {
                        if ($anyMarker -and $anyMarker.Profile -ine $foundProfile) {
                            [void]$iniUpdates.Add([PSCustomObject]@{ Section = 'launcher'; Key = 'cn_exe'; Value = '' })
                        }
                        [void]$notes.Add("来源=$($disc.Source), thcrap_dir=$thcrapIniVal, profile=$foundProfile")
                    }
                    $canVerifyResolve = $true
                } else {
                    [void]$warnings.Add("已找到 thcrap（$($layout.Root)），但未在 config\ 下扫描到中文 .js 配置；请在 thcrap 中安装中文补丁栈或用 -ThcrapProfile 指定配置名（详见 README_ZH.md）")
                }
            } else {
                [void]$warnings.Add('未找到本地 thcrap（已依次探测 .\thcrap、..\thcrap、..\..\thcrap、.lnk 快捷方式及用户目录）；请用 -ThcrapDirectory 指定路径，或参考 README_ZH.md')
            }
            [void]$iniUpdates.Add([PSCustomObject]@{ Section = 'video'; Key = 'language'; Value = $Ctx.Language })
        }
        'auto-unconfigured' {
            $primaryExe = $primaryX86
            $routeName = '待选择中文启动方式'
            [void]$iniUpdates.Add([PSCustomObject]@{ Section = 'video'; Key = 'language'; Value = $Ctx.Language })
            [void]$warnings.Add('未自动检测到 thXXc.exe 或本地 thcrap：若使用 thcrap 请传 -ThcrapDirectory；若为 .dat/自定义独立汉化请传 -LaunchMode standalone（可选 -ChineseExe）；若为官方中文直启请传 -LaunchMode official（详见 README_ZH.md）')
        }
    }

    # 3. 确定需安装的文件清单（绝不给 x64 游戏装 32 位 dinput8.dll / touhou_hfr.dll）
    $fileMap = [ordered]@{}
    if ($isX64) {
        if (-not $Ctx.HasX64Files) {
            throw "检测到 TH06 New Classic（th06nc.exe），但构建目录缺少 dxgi.dll 或 touhou_hfr64.dll（请先运行 build64.ps1）：$($Ctx.SourcePath)"
        }
        $fileMap['dxgi.dll'] = Join-Path $Ctx.SourcePath 'dxgi.dll'
        $fileMap['touhou_hfr64.dll'] = Join-Path $Ctx.SourcePath 'touhou_hfr64.dll'
        if ($Ctx.HasX64Launcher) {
            $fileMap['touhou_hfr64.exe'] = Join-Path $Ctx.SourcePath 'touhou_hfr64.exe'
        }
        if ($Ctx.HasCnLauncher -and $Ctx.HasX64Launcher) {
            $fileMap['touhou_hfr_cn.exe'] = Join-Path $Ctx.SourcePath 'touhou_hfr_cn.exe'
        }
    } else {
        if (-not $Ctx.HasX86Files) {
            throw "构建目录缺少 x86 运行时或启动器文件（touhou_hfr.dll / touhou_hfr.exe / touhou_hfr_cn.exe），请先运行 build.ps1：$($Ctx.SourcePath)"
        }
        $dllSrc = Join-Path $Ctx.SourcePath 'touhou_hfr.dll'
        $fileMap['dinput8.dll'] = $dllSrc
        $fileMap['touhou_hfr.dll'] = $dllSrc
        $fileMap['touhou_hfr.exe'] = Join-Path $Ctx.SourcePath 'touhou_hfr.exe'
        $fileMap['touhou_hfr_cn.exe'] = Join-Path $Ctx.SourcePath 'touhou_hfr_cn.exe'

        foreach ($legacyGame in @('th10', 'th11', 'th12')) {
            foreach ($ext in @('dll', 'exe')) {
                $legacyName = "${legacyGame}_hfr.$ext"
                if (Test-Path -LiteralPath (Join-Path $GamePath $legacyName) -PathType Leaf) {
                    $fileMap[$legacyName] = Join-Path $Ctx.SourcePath "touhou_hfr.$ext"
                }
            }
        }

        foreach ($sf in $Ctx.ShaderFiles) {
            $fileMap["shaders\$($sf.Name)"] = $sf.FullName
        }
    }

    # 4. 预览模式（-DryRun）：绝不写入任何文件
    $iniDest = Join-Path $GamePath 'touhou_hfr.ini'
    $iniExisted = Test-Path -LiteralPath $iniDest -PathType Leaf
    $iniAction = if ($iniExisted -and -not $Ctx.OverwriteIni) {
        '保留现有设置并更新 [launcher]/[video]'
    } elseif ($iniExisted) {
        '以中文模板覆盖并写入检测项 (-OverwriteIni)'
    } else {
        '新建 touhou_hfr.ini（基于中文模板）'
    }

    if ($Ctx.DryRun) {
        $updDesc = ($iniUpdates | ForEach-Object { "[$($_.Section)] $($_.Key)=$($_.Value)" }) -join '; '
        $detailParts = @("将安装 $($fileMap.Count) 个文件", $iniAction, $updDesc)
        if ($notes.Count -gt 0) { $detailParts += ($notes -join '; ') }
        if ($warnings.Count -gt 0) { $detailParts += ('注意: ' + ($warnings -join '; ')) }
        $statusText = if ($warnings.Count -gt 0) { '预览（待补齐汉化）' } else { '预览（就绪）' }
        return [PSCustomObject]@{
            Directory = $dirName
            Game      = $primaryExe
            Route     = $routeName
            Status    = $statusText
            Detail    = ($detailParts -join ' | ')
            Success   = $true
            Skipped   = $false
        }
    }

    # 5. 检查目标目录内是否有正在运行的游戏进程
    $running = Get-RunningGameProcesses -GamePath $GamePath
    if ($running.Count -gt 0) {
        throw "安装前请先关闭正在运行的游戏进程（$($running -join ', ')），目录：$GamePath"
    }

    # 6. 若为 TH20 且指定了 -Th20Archive，先准备汉化数据包
    if ($needTh20Prep) {
        $prepScript = Find-Th20PrepScript
        if (-not $prepScript) {
            throw '未找到 tools\prepare_th20_zh_hans.py，无法解包 TH20 汉化 ZIP。'
        }
        $py = Find-PythonCommand
        if (-not $py) {
            throw '未在 PATH 中检测到 Python 3（python / python3 / py），无法运行 tools\prepare_th20_zh_hans.py。'
        }
        $archiveFull = ([IO.Path]::GetFullPath($Ctx.Th20Archive.Trim().Trim('"')))
        if (-not (Test-Path -LiteralPath $archiveFull -PathType Leaf)) {
            throw "指定的 TH20 汉化压缩包不存在：$archiveFull"
        }
        $pyArgs = @($py.PrefixArgs) + @($prepScript, $archiveFull, $GamePath)
        $prepRes = Invoke-LiteralProcess -FilePath $py.Exe -Arguments $pyArgs -WorkingDirectory $GamePath
        if ($prepRes.ExitCode -ne 0) {
            $errMsg = ($prepRes.StdErr + ' ' + $prepRes.StdOut).Trim()
            throw "TH20 汉化包解包失败（退出码 $($prepRes.ExitCode)）：$errMsg"
        }
    }

    # 7. 创建原子备份（hfr-backups\<timestamp>-cn\manifest.json）
    $backupDir = Join-Path $GamePath ('hfr-backups\' + (Get-Date -Format 'yyyyMMdd-HHmmss-fff') + '-cn')
    New-Item -ItemType Directory -Path $backupDir -Force | Out-Null

    $shadersDir = Join-Path $GamePath 'shaders'
    $shadersDirExisted = Test-Path -LiteralPath $shadersDir -PathType Container
    $records = New-Object System.Collections.Generic.List[object]

    foreach ($relName in $fileMap.Keys) {
        $dest = Join-Path $GamePath $relName
        $exists = Test-Path -LiteralPath $dest -PathType Leaf
        [void]$records.Add([PSCustomObject]@{ name = $relName; existed = $exists })
        if ($exists) {
            $bDest = Join-Path $backupDir $relName
            $bParent = Split-Path -Parent $bDest
            if (-not (Test-Path -LiteralPath $bParent -PathType Container)) {
                New-Item -ItemType Directory -Path $bParent -Force | Out-Null
            }
            Copy-Item -LiteralPath $dest -Destination $bDest -Force
        }
    }

    [void]$records.Add([PSCustomObject]@{ name = 'touhou_hfr.ini'; existed = $iniExisted })
    if ($iniExisted) {
        Copy-Item -LiteralPath $iniDest -Destination (Join-Path $backupDir 'touhou_hfr.ini') -Force
    }

    $manifestObj = [ordered]@{
        gameDirectory     = $GamePath
        game              = $primaryExe
        route             = $routeName
        timestamp         = (Get-Date -Format 'o')
        createdShadersDir = ((-not $isX64) -and (-not $shadersDirExisted) -and ($Ctx.ShaderFiles.Count -gt 0))
        files             = $records.ToArray()
    }
    $utf8NoBom = New-Object System.Text.UTF8Encoding($false)
    [IO.File]::WriteAllText((Join-Path $backupDir 'manifest.json'), ($manifestObj | ConvertTo-Json -Depth 5), $utf8NoBom)

    # 8. 执行写入与 SHA256 校验，任意失败均原子回滚
    try {
        foreach ($relName in $fileMap.Keys) {
            $src = $fileMap[$relName]
            $dest = Join-Path $GamePath $relName
            $dParent = Split-Path -Parent $dest
            if (-not (Test-Path -LiteralPath $dParent -PathType Container)) {
                New-Item -ItemType Directory -Path $dParent -Force | Out-Null
            }
            Copy-Item -LiteralPath $src -Destination $dest -Force
        }

        $baseIniText = if ($iniExisted -and -not $Ctx.OverwriteIni) {
            [IO.File]::ReadAllText($iniDest, [Text.Encoding]::UTF8)
        } else {
            [IO.File]::ReadAllText($Ctx.IniTemplatePath, [Text.Encoding]::UTF8)
        }
        $updatedIniText = Update-IniText -Content $baseIniText -Updates $iniUpdates.ToArray()
        [IO.File]::WriteAllText($iniDest, $updatedIniText, $utf8NoBom)

        foreach ($relName in $fileMap.Keys) {
            $expectedHash = (Get-FileHash -LiteralPath $fileMap[$relName] -Algorithm SHA256).Hash
            $actualHash = (Get-FileHash -LiteralPath (Join-Path $GamePath $relName) -Algorithm SHA256).Hash
            if ($actualHash -ne $expectedHash) {
                throw "SHA256 校验失败：$relName（预期 $expectedHash，实际 $actualHash）"
            }
        }
        if (-not (Test-Path -LiteralPath $iniDest -PathType Leaf)) {
            throw 'touhou_hfr.ini 写入校验失败。'
        }
    } catch {
        $origErr = $_.Exception.Message
        $rbWarnings = New-Object System.Collections.Generic.List[string]
        foreach ($rec in $records) {
            $dest = Join-Path $GamePath $rec.name
            try {
                if ($rec.existed) {
                    $bSrc = Join-Path $backupDir $rec.name
                    if (Test-Path -LiteralPath $bSrc -PathType Leaf) {
                        $needRestore = $true
                        if (Test-Path -LiteralPath $dest -PathType Leaf) {
                            try {
                                $h1 = (Get-FileHash -LiteralPath $bSrc -Algorithm SHA256).Hash
                                $h2 = (Get-FileHash -LiteralPath $dest -Algorithm SHA256).Hash
                                if ($h1 -eq $h2) { $needRestore = $false }
                            } catch { }
                        }
                        if ($needRestore) {
                            $dParent = Split-Path -Parent $dest
                            if (-not (Test-Path -LiteralPath $dParent -PathType Container)) {
                                New-Item -ItemType Directory -Path $dParent -Force | Out-Null
                            }
                            Copy-Item -LiteralPath $bSrc -Destination $dest -Force
                        }
                    }
                } elseif (Test-Path -LiteralPath $dest -PathType Leaf) {
                    Remove-Item -LiteralPath $dest -Force
                }
            } catch {
                [void]$rbWarnings.Add("$($rec.name): $($_.Exception.Message)")
            }
        }
        if ($manifestObj.createdShadersDir -and (Test-Path -LiteralPath $shadersDir -PathType Container)) {
            $remaining = Get-ChildItem -LiteralPath $shadersDir -Force -ErrorAction SilentlyContinue
            if (-not $remaining) {
                Remove-Item -LiteralPath $shadersDir -Force -ErrorAction SilentlyContinue
            }
        }
        $rbNote = if ($rbWarnings.Count -gt 0) { "；部分文件回滚提示：$($rbWarnings -join '; ')" } else { '' }
        throw "配置 $dirName 失败（已自动回滚至备份 $backupDir$rbNote）：$origErr"
    }

    # 9. 安装后校验启动路由（默认执行 touhou_hfr_cn.exe --resolve）
    $verifyDetail = ''
    $finalStatus = '已完成'
    if ($isSteamWrapped) {
        $verifyDetail = ($notes -join '; ')
    } elseif ($Ctx.SkipVerify) {
        $verifyDetail = "已跳过 --resolve 校验（备份：$backupDir）"
    } elseif ($isX64 -and -not $canVerifyResolve) {
        $verifyDetail = ($notes -join '; ') + "（备份：$backupDir）"
    } elseif (-not $canVerifyResolve) {
        $finalStatus = '已安装（待补齐汉化）'
        $verifyDetail = ($warnings -join '; ')
    } else {
        $cnLauncher = Join-Path $GamePath 'touhou_hfr_cn.exe'
        $resolveRes = Invoke-LiteralProcess -FilePath $cnLauncher -Arguments @('--resolve') -WorkingDirectory $GamePath
        if ($resolveRes.ExitCode -eq 0) {
            $resolvedLine = ($resolveRes.StdOut.Trim() -replace "\t", ' -> ')
            $verifyDetail = "路由校验通过：$resolvedLine"
            if ($notes.Count -gt 0) {
                $extraNotes = @($notes | Where-Object { $_ -match '跨盘符|Steam' })
                if ($extraNotes.Count -gt 0) { $verifyDetail = "$verifyDetail | $($extraNotes -join '; ')" }
            }
        } else {
            $finalStatus = if ($isX64) { '已完成（Steam 直启就绪）' } else { '已安装（路由校验未通过）' }
            $errInfo = ($resolveRes.StdErr + ' ' + $resolveRes.StdOut).Trim()
            if (-not $errInfo) { $errInfo = "touhou_hfr_cn.exe --resolve 退出码 $($resolveRes.ExitCode)" }
            $verifyDetail = if ($isX64) {
                "已安装 dxgi.dll + touhou_hfr64.dll，请从 Steam 启动或更新至新版 touhou_hfr_cn.exe（$errInfo）"
            } else {
                "$errInfo（请核对汉化文件或使用最新构建的 touhou_hfr_cn.exe，详见 README_ZH.md）"
            }
        }
    }

    if ($warnings.Count -gt 0 -and $finalStatus -eq '已完成') {
        $finalStatus = '已完成（有提示）'
        $verifyDetail = "$verifyDetail | 注意: $($warnings -join '; ')"
    }

    return [PSCustomObject]@{
        Directory = $dirName
        Game      = $primaryExe
        Route     = $routeName
        Status    = $finalStatus
        Detail    = $verifyDetail
        Success   = $true
        Skipped   = $false
    }
}

# ==============================================================================
# 主入口（含 setup_cn.bat 调用的交互 / 拖拽模式）
# ==============================================================================
if ($Interactive) {
    $dropped = Clean-InteractivePath $env:HFR_SETUP_TARGET
    if ($dropped) {
        if (-not (Test-Path -LiteralPath $dropped -PathType Container)) {
            throw "拖入或传入的目标不是有效文件夹：$dropped"
        }
        if (Test-IsSingleGameDir $dropped) {
            Write-Host "检测到单个游戏目录：$dropped" -ForegroundColor Cyan
            $GameDirectory = $dropped
        } else {
            Write-Host "检测到东方游戏合集根目录：$dropped" -ForegroundColor Cyan
            $RootDirectory = $dropped
        }
    } else {
        $chosen = $false
        while (-not $chosen) {
            Write-Host ''
            Write-Host '============================================================' -ForegroundColor Cyan
            Write-Host '  东方 Project 高帧率补丁（Touhou HFR）简体中文配置工具' -ForegroundColor Cyan
            Write-Host '============================================================' -ForegroundColor Cyan
            Write-Host '  [1] 配置单个游戏目录（支持 thcrap / 独立汉化 / 官方汉化）'
            Write-Host '  [2] 批量配置整个东方游戏合集目录'
            Write-Host '  [3] 仅检测预览 (DryRun，不写入任何文件)'
            Write-Host '  [4] 退出'
            Write-Host '============================================================' -ForegroundColor Cyan
            $choice = Read-PromptLine '请输入选项编号 [1-4] 并按回车'
            if ($null -eq $choice) { exit 0 }
            $choice = $choice.Trim()
            switch ($choice) {
                '1' {
                    $p = Clean-InteractivePath (Read-PromptLine '请输入或拖入单个游戏目录路径')
                    if (-not $p) { Write-Warning '未输入目录路径。'; continue }
                    $mChoice = Read-PromptLine '可选：汉化启动模式 [直接回车=自动识别, 1=thcrap, 2=独立汉化, 3=官方汉化]'
                    if ($null -eq $mChoice) { $mChoice = '' }
                    switch ($mChoice.Trim()) {
                        '1' { $LaunchMode = 'thcrap' }
                        '2' { $LaunchMode = 'standalone' }
                        '3' { $LaunchMode = 'official' }
                        default { $LaunchMode = 'auto' }
                    }
                    if ($LaunchMode -in @('auto', 'thcrap')) {
                        $t = Clean-InteractivePath (Read-PromptLine '可选：自定义 thcrap 根目录（直接回车则自动探测相对路径与快捷方式）')
                        if ($t) { $ThcrapDirectory = $t }
                    } elseif ($LaunchMode -eq 'standalone') {
                        $ce = Read-PromptLine '可选：自定义独立汉化 EXE 名称（如 th15c.exe / th12_chs.exe，直接回车则自动检测）'
                        if ($ce -and $ce.Trim()) { $ChineseExe = $ce.Trim() }
                    }
                    $GameDirectory = $p
                    $chosen = $true
                }
                '2' {
                    $p = Clean-InteractivePath (Read-PromptLine '请输入或拖入东方游戏合集根目录路径（例如 C:\Games\Touhou）')
                    if (-not $p) { Write-Warning '未输入目录路径。'; continue }
                    $t = Clean-InteractivePath (Read-PromptLine '可选：自定义 thcrap 根目录（直接回车则自动探测相对路径与快捷方式）')
                    $RootDirectory = $p
                    if ($t) { $ThcrapDirectory = $t }
                    $chosen = $true
                }
                '3' {
                    $p = Clean-InteractivePath (Read-PromptLine '请输入或拖入要预览检测的游戏目录或合集根目录')
                    if (-not $p) { Write-Warning '未输入目录路径。'; continue }
                    $DryRun = $true
                    if (Test-IsSingleGameDir $p) { $GameDirectory = $p } else { $RootDirectory = $p }
                    $chosen = $true
                }
                '4' {
                    exit 0
                }
                default {
                    Write-Warning '无效选项，请输入 1、2、3 或 4。'
                }
            }
        }
    }
}

if (-not $GameDirectory -and -not $RootDirectory) {
    Write-Host '用法示例：' -ForegroundColor Cyan
    Write-Host '  单游戏自动配置：.\install_cn.ps1 -GameDirectory "<游戏目录>"'
    Write-Host '  整库批量配置：  .\install_cn.ps1 -RootDirectory "C:\Games\Touhou"'
    Write-Host '  仅预览不写入：  .\install_cn.ps1 -RootDirectory "C:\Games\Touhou" -DryRun'
    Write-Host '  thcrap 场景：   .\install_cn.ps1 -GameDirectory "<游戏目录>" -LaunchMode thcrap -ThcrapDirectory "..\thcrap" -ThcrapProfile "zh-hans"'
    Write-Host '  独立汉化场景：  .\install_cn.ps1 -GameDirectory "<游戏目录>" -LaunchMode standalone -ChineseExe "th12_chs.exe"'
    Write-Host '  官方汉化场景：  .\install_cn.ps1 -GameDirectory "<游戏目录>" -LaunchMode official'
    Write-Host '  TH20 汉化包：   .\install_cn.ps1 -GameDirectory "<TH20目录>" -Th20Archive "<th20_zh_hans.zip>"'
    throw '请指定 -GameDirectory（单个游戏目录）或 -RootDirectory（东方合集根目录）。'
}
if ($GameDirectory -and $RootDirectory) {
    throw '-GameDirectory 与 -RootDirectory 不能同时指定，请二选一。'
}

# 解析构建源目录（优先 build/，其次脚本所在目录）
if (-not $SourceDirectory) {
    if (Test-Path -LiteralPath (Join-Path $PSScriptRoot 'build\touhou_hfr.dll') -PathType Leaf) {
        $SourceDirectory = Join-Path $PSScriptRoot 'build'
    } else {
        $SourceDirectory = $PSScriptRoot
    }
}
$sourcePath = Normalize-FullDir $SourceDirectory

# 查找 INI 中文模板（优先 sourcePath，再回退脚本根目录与英文模板）
$iniTemplate = ''
foreach ($cand in @(
    (Join-Path $sourcePath 'touhou_hfr_cn.ini'),
    (Join-Path $PSScriptRoot 'touhou_hfr_cn.ini'),
    (Join-Path $sourcePath 'touhou_hfr.ini'),
    (Join-Path $PSScriptRoot 'touhou_hfr.ini')
)) {
    if (Test-Path -LiteralPath $cand -PathType Leaf) {
        $iniTemplate = $cand
        break
    }
}
if (-not $iniTemplate) {
    throw "未找到配置模板 touhou_hfr_cn.ini 或 touhou_hfr.ini（已搜索：$sourcePath 与 $PSScriptRoot）。"
}

# 查找 shaders/ 目录
$shaderDir = ''
foreach ($cand in @(
    (Join-Path $sourcePath 'shaders'),
    (Join-Path $PSScriptRoot 'shaders')
)) {
    if (Test-Path -LiteralPath $cand -PathType Container) {
        $shaderDir = $cand
        break
    }
}
$shaderFiles = Get-RelativeSubFiles -BaseDir $shaderDir

$hasX86 = (
    (Test-Path -LiteralPath (Join-Path $sourcePath 'touhou_hfr.dll') -PathType Leaf) -and
    (Test-Path -LiteralPath (Join-Path $sourcePath 'touhou_hfr.exe') -PathType Leaf) -and
    (Test-Path -LiteralPath (Join-Path $sourcePath 'touhou_hfr_cn.exe') -PathType Leaf)
)
$hasX64 = (
    (Test-Path -LiteralPath (Join-Path $sourcePath 'touhou_hfr64.dll') -PathType Leaf) -and
    (Test-Path -LiteralPath (Join-Path $sourcePath 'dxgi.dll') -PathType Leaf)
)
$hasCnLauncher = Test-Path -LiteralPath (Join-Path $sourcePath 'touhou_hfr_cn.exe') -PathType Leaf
$hasX64Launcher = Test-Path -LiteralPath (Join-Path $sourcePath 'touhou_hfr64.exe') -PathType Leaf

if (-not $hasX86 -and -not $hasX64) {
    throw "构建目录 $sourcePath 缺少运行时文件（请先运行 build.ps1 或 build64.ps1）。"
}

$x86Checker = if (Test-Path -LiteralPath (Join-Path $sourcePath 'touhou_hfr.exe') -PathType Leaf) { Join-Path $sourcePath 'touhou_hfr.exe' } else { '' }
$x64Checker = if ($hasX64Launcher) { Join-Path $sourcePath 'touhou_hfr64.exe' } else { '' }

$targetDirs = New-Object System.Collections.Generic.List[string]
$resolvedRoot = ''
if ($GameDirectory) {
    [void]$targetDirs.Add((Normalize-FullDir $GameDirectory))
} else {
    $resolvedRoot = Normalize-FullDir $RootDirectory
    if (Test-IsSingleGameDir $resolvedRoot) {
        [void]$targetDirs.Add($resolvedRoot)
    }
    foreach ($sub in (Get-ChildItem -LiteralPath $resolvedRoot -Directory | Sort-Object Name)) {
        [void]$targetDirs.Add($sub.FullName.TrimEnd('\'))
    }
}

$ctx = @{
    SourcePath      = $sourcePath
    IniTemplatePath = $iniTemplate
    ShaderFiles     = $shaderFiles
    HasX86Files     = $hasX86
    HasX64Files     = $hasX64
    HasCnLauncher   = $hasCnLauncher
    HasX64Launcher  = $hasX64Launcher
    X86Checker      = $x86Checker
    X64Checker      = $x64Checker
    LaunchMode      = $LaunchMode
    ChineseExe      = $ChineseExe
    ThcrapDirectory = $ThcrapDirectory
    ThcrapProfile   = $ThcrapProfile
    Th20Archive     = $Th20Archive
    RootDir         = $resolvedRoot
    Language        = $Language
    OverwriteIni    = [bool]$OverwriteIni
    DryRun          = [bool]$DryRun
    SkipVerify      = [bool]$SkipVerify
}

Write-Host '======================================================================' -ForegroundColor Cyan
if ($DryRun) {
    Write-Host '  东方 HFR 简体中文配置向导 [仅检测预览 -DryRun，不会修改任何文件]' -ForegroundColor Yellow
} else {
    Write-Host '  东方 HFR 简体中文配置向导' -ForegroundColor Cyan
}
Write-Host "  构建来源：$sourcePath"
Write-Host "  启动模式：$LaunchMode | 菜单语言：[video] language=$Language"
Write-Host '======================================================================' -ForegroundColor Cyan

$results = New-Object System.Collections.Generic.List[object]
$hardFailures = 0

foreach ($dir in $targetDirs) {
    try {
        $r = Configure-SingleGame -GamePath $dir -Ctx $ctx
        if ($null -ne $r) {
            [void]$results.Add($r)
            if (-not $r.Success -and $GameDirectory) {
                $hardFailures++
            }
        } elseif ($GameDirectory) {
            throw "在目录中未检测到受支持的东方游戏可执行文件：$dir（详见 README_ZH.md）"
        }
    } catch {
        if ($GameDirectory) {
            throw
        }
        $hardFailures++
        [void]$results.Add([PSCustomObject]@{
            Directory = (Split-Path -Leaf $dir)
            Game      = '-'
            Route     = '-'
            Status    = '失败'
            Detail    = $_.Exception.Message
            Success   = $false
            Skipped   = $false
        })
    }
}

Write-Host ''
if ($results.Count -eq 0) {
    Write-Warning '未在目标目录中发现任何东方游戏文件夹。'
} else {
    Write-Host '配置结果汇总：' -ForegroundColor Green
    $results | Format-Table -Property @(
        @{ Label = '目录'; Expression = { $_.Directory } },
        @{ Label = '游戏'; Expression = { $_.Game } },
        @{ Label = '汉化方案'; Expression = { $_.Route } },
        @{ Label = '状态'; Expression = { $_.Status } },
        @{ Label = '启动校验 / 说明'; Expression = { $_.Detail } }
    ) -AutoSize -Wrap | Out-String -Width 240 | Write-Host
}

if (-not $DryRun -and $results.Count -gt 0) {
    $configured = @($results | Where-Object { -not $_.Skipped -and $_.Success }).Count
    Write-Host "已完成配置：$configured 个游戏目录。常规中文版请双击 touhou_hfr_cn.exe 启动（Steam 加密版请直接从 Steam 客户端启动）。" -ForegroundColor Cyan
    Write-Host '详细汉化说明与常见排错请查阅 README_ZH.md。' -ForegroundColor DarkGray
}

if ($hardFailures -gt 0) {
    exit 1
}
