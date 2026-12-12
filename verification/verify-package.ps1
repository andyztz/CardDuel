param([Parameter(Mandatory=$true)][string]$Archive)
$ErrorActionPreference = 'Stop'
$Archive = (Resolve-Path -LiteralPath $Archive).Path
$destination = Join-Path $PSScriptRoot ('package-check-' + (Get-Date -Format 'yyyyMMdd-HHmmss'))
Expand-Archive -LiteralPath $Archive -DestinationPath $destination
$package = (Get-ChildItem $destination -Directory | Select-Object -First 1).FullName
Copy-Item (Join-Path $PSScriptRoot 'build-win\windows_smoke.exe') $package
# 用解压后的 ZIP 验证，只允许系统目录进入 PATH。
$env:Path = "$env:SystemRoot\System32;$env:SystemRoot"
foreach ($name in @('QT_PLUGIN_PATH','QT_QPA_PLATFORM_PLUGIN_PATH','QTDIR','Qt6_ROOT','QT_QPA_PLATFORM')) {
    [Environment]::SetEnvironmentVariable($name, $null, 'Process')
}
Push-Location $package
try {
    # 此处需要可见游戏窗口，以检查窗口创建和正常关闭。
    $process = Start-Process -FilePath (Join-Path $package 'card_duel_qt.exe') -PassThru
    Start-Sleep -Seconds 3
    $process.Refresh()
    if ($process.HasExited -or $process.MainWindowHandle -eq 0) { throw 'Packaged GUI did not create a window' }
    Write-Output "PASS: packaged GUI window title: $($process.MainWindowTitle)"
    $foreignModules = @($process.Modules | Where-Object { !$_.FileName.StartsWith($package, [StringComparison]::OrdinalIgnoreCase) -and !$_.FileName.StartsWith($env:SystemRoot, [StringComparison]::OrdinalIgnoreCase) })
    if ($foreignModules.Count) { throw "Unexpected external DLLs: $($foreignModules.FileName -join ', ')" }
    Write-Output 'PASS: all loaded DLLs come from the package or Windows'
    $process.CloseMainWindow() | Out-Null
    if (!$process.WaitForExit(5000)) { throw 'Packaged GUI did not close normally' }
    if ($process.ExitCode -ne 0) { throw "GUI exited with code $($process.ExitCode)" }
    Write-Output 'PASS: packaged GUI closes normally'
    '0' | & '.\card_duel_cli.exe'
    if ($LASTEXITCODE -ne 0) { throw 'Packaged CLI failed' }
    & '.\windows_smoke.exe'
    if ($LASTEXITCODE -ne 0) { throw 'Packaged integration checks failed' }
    & '.\windows_smoke.exe' --reload
    if ($LASTEXITCODE -ne 0) { throw 'Packaged restart checks failed' }
    Write-Output 'ALL CLEAN-PATH PACKAGE CHECKS PASSED'
} finally { Pop-Location }
