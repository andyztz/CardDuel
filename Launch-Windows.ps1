param([switch]$CheckOnly)
$ErrorActionPreference = 'Stop'
$devExe = Join-Path $PSScriptRoot 'build-win-ucrt64\card_duel_qt.exe'
if (Test-Path -LiteralPath $devExe) {
    if ($CheckOnly) { Write-Output $devExe; exit 0 }
    $env:Path = "C:\msys64\ucrt64\bin;$env:Path"
    Start-Process -FilePath $devExe -WorkingDirectory (Split-Path -Parent $devExe)
    exit 0
}
# Locate a complete release package, including after its parent folder is renamed.
$candidates = @(Get-ChildItem -LiteralPath $PSScriptRoot -Filter card_duel_qt.exe -File -Recurse |
    Where-Object { Test-Path -LiteralPath (Join-Path $_.DirectoryName 'Qt6Widgets.dll') } |
    Sort-Object LastWriteTime -Descending)
if (!$candidates.Count) { throw 'No complete Windows release found inside CardDuel.' }
$game = $candidates[0]
if ($CheckOnly) { Write-Output $game.FullName; exit 0 }
Start-Process -FilePath $game.FullName -WorkingDirectory $game.DirectoryName
