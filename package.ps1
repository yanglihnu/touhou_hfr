param([string]$Version='0.14-test',[string]$Compiler='',
    [switch]$IncludeExperimental64,[string]$Compiler64='')
$ErrorActionPreference='Stop'
if($Version -notmatch '^[A-Za-z0-9.-]+$'){throw 'Invalid version'}
& (Join-Path $PSScriptRoot 'build.ps1') -Compiler $Compiler
if($IncludeExperimental64){& (Join-Path $PSScriptRoot 'build64.ps1') -Compiler $Compiler64}

$stage=Join-Path $PSScriptRoot ("build/package-"+[guid]::NewGuid().ToString('N'))
$pkg32=Join-Path $stage 'x86'
$pkg64=Join-Path $stage 'x64'
try {
    New-Item -ItemType Directory -Path (Join-Path $pkg32 'shaders') -Force | Out-Null
    New-Item -ItemType Directory -Path (Join-Path $PSScriptRoot 'releases') -Force | Out-Null

    $cnIniSrc = Join-Path $PSScriptRoot 'build/touhou_hfr_cn.ini'
    if (-not (Test-Path -LiteralPath $cnIniSrc -PathType Leaf)) {
        $cnIniSrc = Join-Path $PSScriptRoot 'touhou_hfr_cn.ini'
    }

    # 32-bit game-directory deployment archive (TH07, TH08, TH10-TH16, TH18, TH20):
    # extract directly into the game directory beside thXX.exe.
    foreach($file in @('dinput8.dll','touhou_hfr.dll','touhou_hfr.exe','touhou_hfr_cn.exe','touhou_hfr.ini')) {
        Copy-Item -LiteralPath (Join-Path $PSScriptRoot "build/$file") -Destination $pkg32
    }
    Copy-Item -LiteralPath $cnIniSrc -Destination $pkg32
    foreach($shader in Get-ChildItem -LiteralPath (Join-Path $PSScriptRoot 'shaders') -File) {
        if ($shader.Extension -eq '.hlsl' -or $shader.Name -eq 'README.md') {
            Copy-Item -LiteralPath $shader.FullName -Destination (Join-Path $pkg32 'shaders')
        }
    }
    # d3d8to9 is linked into the 32-bit runtime; BSD-2-Clause wants its licence with the binary.
    Copy-Item -LiteralPath (Join-Path $PSScriptRoot 'third_party/d3d8to9/LICENSE.md') -Destination (Join-Path $pkg32 'D3D8TO9_LICENSE.md')

    $archive32=Join-Path $PSScriptRoot "releases/touhou_hfr_v$Version.zip"
    if (Test-Path -LiteralPath $archive32) { Remove-Item -LiteralPath $archive32 -Force }
    $items32 = @(Get-ChildItem -LiteralPath $pkg32 | ForEach-Object { $_.FullName })
    Compress-Archive -LiteralPath $items32 -DestinationPath $archive32 -Force
    Write-Output "Release: $archive32"

    if($IncludeExperimental64) {
        # 64-bit game-directory deployment archive (TH06 New Classic only):
        # extract directly into the game directory beside th06nc.exe (no 32-bit DLLs).
        New-Item -ItemType Directory -Path $pkg64 -Force | Out-Null
        foreach($file in @('dxgi.dll','touhou_hfr64.dll','touhou_hfr64.exe','touhou_hfr_cn.exe','touhou_hfr.ini')) {
            Copy-Item -LiteralPath (Join-Path $PSScriptRoot "build/$file") -Destination $pkg64
        }
        Copy-Item -LiteralPath $cnIniSrc -Destination $pkg64

        $archive64=Join-Path $PSScriptRoot "releases/touhou_hfr64_th06nc_v$Version.zip"
        if (Test-Path -LiteralPath $archive64) { Remove-Item -LiteralPath $archive64 -Force }
        $items64 = @(Get-ChildItem -LiteralPath $pkg64 | ForEach-Object { $_.FullName })
        Compress-Archive -LiteralPath $items64 -DestinationPath $archive64 -Force
        Write-Output "Release64: $archive64"
    }
} finally {
    Remove-Item -LiteralPath $stage -Recurse -Force -ErrorAction SilentlyContinue
}
