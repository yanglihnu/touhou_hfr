# Requires an i686 MinGW-w64 cross compiler (gcc and g++). One build carries every
# game adapter. The runtime is C; only the in-game menu and Dear ImGui are C++.
param([string]$Compiler='')
$ErrorActionPreference='Stop'

function Resolve-MinGW32Compiler([string]$Requested) {
    if ($Requested) {
        return (Get-Command $Requested -ErrorAction Stop).Source
    }
    foreach ($name in @('i686-w64-mingw32-gcc.exe','i686-w64-mingw32-gcc')) {
        $cmd = Get-Command $name -ErrorAction SilentlyContinue
        if ($cmd) { return $cmd.Source }
    }
    foreach ($name in @('gcc.exe','gcc')) {
        $cmd = Get-Command $name -ErrorAction SilentlyContinue
        if ($cmd) {
            $machine = (& $cmd.Source -dumpmachine 2>$null | Out-String).Trim()
            if ($machine -match '^(i[3-6]86|mingw32)') { return $cmd.Source }
        }
    }
    foreach ($fallback in @('C:\msys64\mingw32\bin\gcc.exe','C:\msys64\ucrt32\bin\gcc.exe')) {
        if (Test-Path -LiteralPath $fallback -PathType Leaf) { return $fallback }
    }
    throw 'No 32-bit i686 MinGW-w64 gcc compiler found on PATH or in standard locations (e.g. C:\msys64\mingw32\bin\gcc.exe). Install i686-w64-mingw32-gcc or pass -Compiler <path>.'
}

function Resolve-SiblingCxx([string]$CcPath) {
    $dir = Split-Path -Parent $CcPath
    $leaf = Split-Path -Leaf $CcPath
    $paired = $leaf -replace 'gcc(\.exe)?$', 'g++$1'
    foreach ($cand in @((Join-Path $dir $paired), (Join-Path $dir 'g++.exe'), (Join-Path $dir 'g++'))) {
        if (Test-Path -LiteralPath $cand -PathType Leaf) { return $cand }
    }
    throw "Matching C++ compiler (g++) not found next to $CcPath."
}

$compilerPath = Resolve-MinGW32Compiler $Compiler
$cxxPath = Resolve-SiblingCxx $compilerPath
$savedPath=$env:PATH
$env:PATH="$(Split-Path -Parent $compilerPath);$savedPath"
Push-Location $PSScriptRoot
try {
    New-Item -ItemType Directory -Force build/obj | Out-Null
    $objects=@('build/obj/hfr.o')
    & $compilerPath -std=gnu11 -O2 -msse2 -mfpmath=sse -mstackrealign -Wall -Wextra -Wno-unused-function -Wno-unused-parameter -c src/hfr.c -o $objects[0]
    if($LASTEXITCODE){throw 'Runtime compilation failed'}
    $menuSources=@('third_party/imgui/imgui.cpp','third_party/imgui/imgui_draw.cpp',
        'third_party/imgui/imgui_tables.cpp','third_party/imgui/imgui_widgets.cpp',
        'third_party/imgui/backends/imgui_impl_dx9.cpp','third_party/imgui/backends/imgui_impl_win32.cpp',
        'src/ui/menu.cpp','src/ui/menu_dx9.cpp','src/backends/d3d8_bridge.cpp')
    $menuSources += Get-ChildItem third_party/d3d8to9/source/*.cpp | Where-Object Name -ne 'd3d8to9.cpp' | ForEach-Object FullName
    foreach($source in $menuSources) {
        $object='build/obj/'+[IO.Path]::GetFileNameWithoutExtension($source)+'.o'
        & $cxxPath -std=gnu++17 -O2 -msse2 -mfpmath=sse -mstackrealign -fno-exceptions -fno-rtti -fno-strict-aliasing -DD3D8TO9NOLOG -Wall -Wno-unused-parameter -Wno-delete-non-virtual-dtor -Wno-unknown-pragmas -Ithird_party/imgui -c $source -o $object
        if($LASTEXITCODE){throw "Menu compilation failed: $source"}
        $objects += $object
    }
    & $cxxPath -shared -static -static-libgcc -static-libstdc++ -o build/touhou_hfr.dll @objects -ld3d9 -lwinmm -lgdi32 -ldwmapi -lpsapi '-Wl,--kill-at'
    if($LASTEXITCODE){throw 'Unified DLL build failed'}
    $launcherFlags=@('-std=gnu11','-O2','-msse2','-mfpmath=sse','-Wall','-Wextra','-Wno-unused-function','-s','-mwindows','-static-libgcc')
    & $compilerPath @launcherFlags src/launcher.c -o build/touhou_hfr.exe -lbcrypt -lversion
    if($LASTEXITCODE){throw 'Unified launcher build failed'}
    & $compilerPath @launcherFlags -DHFR_CHINESE_LAUNCHER=1 src/launcher.c -o build/touhou_hfr_cn.exe -lbcrypt -lversion
    if($LASTEXITCODE){throw 'Simplified Chinese launcher build failed'}
    Copy-Item -LiteralPath build/touhou_hfr.dll -Destination build/dinput8.dll
    Copy-Item -LiteralPath touhou_hfr.ini -Destination build/touhou_hfr.ini
    if (Test-Path -LiteralPath touhou_hfr_cn.ini -PathType Leaf) {
        Copy-Item -LiteralPath touhou_hfr_cn.ini -Destination build/touhou_hfr_cn.ini
    }
    foreach ($script in @('install_cn.ps1', 'setup_cn.bat')) {
        if (Test-Path -LiteralPath $script -PathType Leaf) {
            Copy-Item -LiteralPath $script -Destination (Join-Path 'build' $script)
        }
    }
    New-Item -ItemType Directory -Force build/shaders | Out-Null
    Copy-Item shaders/*.hlsl,shaders/README.md -Destination build/shaders
    Write-Output 'Built the shared runtime, in-game menu, launcher, and shaders.'
} finally {Pop-Location;$env:PATH=$savedPath}
