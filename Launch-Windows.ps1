param([switch]$CheckOnly)
$ErrorActionPreference = 'Stop'
# Locate a complete release package, including after its parent folder is renamed.
$candidates = @(Get-ChildItem -LiteralPath $PSScriptRoot -Filter card_duel_qt.exe -File -Recurse |
    Where-Object { Test-Path -LiteralPath (Join-Path $_.DirectoryName 'Qt6Widgets.dll') } |
    Sort-Object LastWriteTime -Descending)
if (!$candidates.Count) { throw 'No complete Windows release found inside CardDuel.' }
$game = $candidates[0]
if ($CheckOnly) { Write-Output $game.FullName; exit 0 }
Start-Process -FilePath $game.FullName -WorkingDirectory $game.DirectoryName
