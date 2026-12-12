param(
    [string]$ToolchainRoot = 'C:\msys64\ucrt64',
    [switch]$Package
)
$ErrorActionPreference = 'Stop'
$bin = Join-Path $ToolchainRoot 'bin'
$env:Path = "$bin;$env:Path"
$cmake = Join-Path $bin 'cmake.exe'
foreach ($tool in @('cmake.exe', 'ninja.exe', 'g++.exe', 'windeployqt6.exe')) {
    if (!(Test-Path (Join-Path $bin $tool))) { throw "Missing tool: $bin\$tool" }
}
$build = Join-Path $PSScriptRoot 'build-win-ucrt64'
& $cmake -S $PSScriptRoot -B $build -G Ninja "-DCMAKE_BUILD_TYPE=Release" "-DCMAKE_CXX_COMPILER=$bin\g++.exe" "-DCMAKE_MAKE_PROGRAM=$bin\ninja.exe" "-DQt6_ROOT=$ToolchainRoot"
if ($LASTEXITCODE -ne 0) { throw 'CMake configure failed' }
& $cmake --build $build --parallel 4
if ($LASTEXITCODE -ne 0) { throw 'Build failed' }
if (!$Package) { exit 0 }

# 每次生成独立发布目录，避免旧 DLL 混进新版本。
$stamp = Get-Date -Format 'yyyyMMdd-HHmmss'
$release = Join-Path $PSScriptRoot "releases\CardDuel-Windows-x64-$stamp"
New-Item -ItemType Directory -Path $release -Force | Out-Null
Copy-Item (Join-Path $build 'card_duel_qt.exe'),(Join-Path $build 'card_duel_cli.exe') $release
Push-Location $release
try {
    & (Join-Path $bin 'windeployqt6.exe') --release --no-translations --no-system-d3d-compiler --no-opengl-sw '.\card_duel_qt.exe'
    if ($LASTEXITCODE -ne 0) { throw 'Qt deployment failed' }
} finally { Pop-Location }

# MSYS2 的 Qt 还依赖第三方 DLL。递归检查导入表，补全同一工具链的依赖。
$queue = [Collections.Generic.Queue[string]]::new()
Get-ChildItem $release -Recurse -File | Where-Object Extension -In '.exe','.dll' | ForEach-Object { $queue.Enqueue($_.FullName) }
$visited = [Collections.Generic.HashSet[string]]::new([StringComparer]::OrdinalIgnoreCase)
while ($queue.Count) {
    $file = $queue.Dequeue()
    if (!$visited.Add($file)) { continue }
    Push-Location (Split-Path -Parent $file)
    try {
        $imports = & (Join-Path $bin 'objdump.exe') -p ('.\' + (Split-Path -Leaf $file))
        if ($LASTEXITCODE -ne 0) { throw "Cannot inspect $file" }
    } finally { Pop-Location }
    foreach ($line in $imports) {
        if ($line -match 'DLL Name:\s*(\S+)') {
            $dll = $Matches[1]
            $source = Join-Path $bin $dll
            $destination = Join-Path $release $dll
            if (Test-Path $source) {
                if (!(Test-Path $destination)) { Copy-Item -LiteralPath $source -Destination $destination }
                $queue.Enqueue($destination)
            } elseif (!(Test-Path (Join-Path "$env:SystemRoot\System32" $dll)) -and $dll -notmatch '^(api-ms-|ext-ms-)') {
                throw "Unresolved dependency: $dll (from $file)"
            }
        }
    }
}
Set-Content -LiteralPath (Join-Path $release 'qt.conf') -Encoding ASCII -Value "[Paths]`nPrefix=.`nPlugins=."
Copy-Item (Join-Path $PSScriptRoot 'Windows-PLAY.txt') $release
$licenses = Join-Path $ToolchainRoot 'share\licenses'
if (Test-Path $licenses) { Copy-Item -LiteralPath $licenses -Destination (Join-Path $release 'licenses') -Recurse }
Compress-Archive -LiteralPath $release -DestinationPath "$release.zip" -CompressionLevel Optimal
Set-Content -LiteralPath (Join-Path $PSScriptRoot 'Play-Windows.cmd') -Encoding ASCII -Value @('@echo off', 'powershell.exe -NoProfile -ExecutionPolicy Bypass -File "%~dp0Launch-Windows.ps1"', 'if errorlevel 1 pause')
Write-Host "Release folder: $release"
Write-Host "ZIP: $release.zip"
