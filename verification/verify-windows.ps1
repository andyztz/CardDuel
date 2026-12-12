param([string]$ToolchainRoot = 'C:\msys64\ucrt64')
$ErrorActionPreference = 'Stop'
$env:Path = "$ToolchainRoot\bin;$env:Path"
$build = Join-Path $PSScriptRoot 'build-win'
& "$ToolchainRoot\bin\cmake.exe" -S $PSScriptRoot -B $build -G Ninja "-DQt6_ROOT=$ToolchainRoot" "-DCMAKE_CXX_COMPILER=$ToolchainRoot\bin\g++.exe" "-DCMAKE_MAKE_PROGRAM=$ToolchainRoot\bin\ninja.exe" -DCMAKE_BUILD_TYPE=Release
if ($LASTEXITCODE -ne 0) { throw 'Verification configure failed' }
& "$ToolchainRoot\bin\cmake.exe" --build $build --target windows_smoke --parallel 4
if ($LASTEXITCODE -ne 0) { throw 'Verification build failed' }
Push-Location $PSScriptRoot
try {
    & "$build\windows_smoke.exe" 2>&1 | Tee-Object -FilePath 'windows-smoke.log'
    if ($LASTEXITCODE -ne 0) { throw 'Windows smoke checks failed' }
    & "$build\windows_smoke.exe" --reload 2>&1 | Tee-Object -FilePath 'windows-reload.log'
    if ($LASTEXITCODE -ne 0) { throw 'Restart persistence checks failed' }
} finally { Pop-Location }
