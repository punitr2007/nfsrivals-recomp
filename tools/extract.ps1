# Unpacks your own Need for Speed Rivals (Xbox 360) disc image into .\extracted
#   powershell -ExecutionPolicy Bypass -File tools\extract.ps1 -Iso "D:\dumps\rivals.iso"
param(
  [Parameter(Mandatory)][string]$Iso,
  [string]$Rexglue
)
$ErrorActionPreference = "Stop"
$root = Split-Path $PSScriptRoot -Parent
if (-not $Rexglue) { $Rexglue = Join-Path $root "rexglue-sdk\out\install\win-amd64\bin\rexglue.exe" }
if (-not (Test-Path -LiteralPath $Rexglue)) { throw "rexglue.exe not found at $Rexglue. Build the SDK first (see README) or pass -Rexglue." }
if (-not (Test-Path -LiteralPath $Iso)) { throw "Disc image not found: $Iso" }
$game = Join-Path $root "extracted"
if ((Test-Path $game) -and (Get-ChildItem $game -Force)) { throw "$game is not empty. Move it away first." }

& $Rexglue vfs dump $Iso $game
if ($LASTEXITCODE -ne 0) { throw "Extraction failed (exit $LASTEXITCODE)." }

# The recompiled code belongs to exactly these files.
$files = @{
  "default.xex"          = "AEA6391E4A80F0A1F969528E64E71811C1DABF09B5073A75D252C45D0BE6B5C5"
  "race.splash.xex"      = "02CD043F12650762D500A7A39D4AA73FBF65952A75232FE3FA5655121A1AF103"
  "race.main.xex"        = "37A87D75C6B7F44853D9554D18CDA0A7C177DCDADB335B59AA0EE7D003A70C68"
  "engine.buildinfo.xex" = "AEC63D537DA3F001A487CEEA77FD9FFE3BA2BFA0CE0862A56B81A94380CEDE11"
}
foreach ($name in $files.Keys) {
  $file = Join-Path $game $name
  if (-not (Test-Path $file)) { throw "No $name in the dump. Is this the right disc image?" }
  if ((Get-FileHash $file).Hash -ne $files[$name]) { throw "$name is from another version of the disc. This project does not work with it." }
}
"Done: $game"
