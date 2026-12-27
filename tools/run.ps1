# Starts the game. Extra arguments are settings for the game, see docs\settings.md.
#   powershell -ExecutionPolicy Bypass -File tools\run.ps1
#   powershell -ExecutionPolicy Bypass -File tools\run.ps1 -Quick road     on the road in about a minute, with a new career
#   powershell -ExecutionPolicy Bypass -File tools\run.ps1 -Quick race     the same, and then straight into a race
param(
  [ValidateSet("", "road", "race")][string]$Quick = "",
  [Parameter(ValueFromRemainingArguments)][string[]]$Settings = @()
)
$root = Split-Path $PSScriptRoot -Parent
$dir = Join-Path $root "project\out\build\win-amd64\Release"
$exe = Join-Path $dir "nfs_rivals.exe"
if (-not (Test-Path $exe)) { throw "Build the game first (see README): $exe" }
if (-not (Test-Path (Join-Path $root "extracted\default.xex"))) { throw "No game files in $root\extracted. Run tools\extract.ps1 first." }
if ($Quick) {
  # START leaves the splash screen, and A goes through what comes before the road. The profile is one of its own.
  $presses = @("5:start", "6.5:start", "8:start") + (15..27 | ForEach-Object { "$($_ * 2):a" })
  if ($Quick -eq "race") { $presses += "62:race" }
  $Settings = @("--app.user_root=`"$root\quick`"", "--rivals.start_in_world=true", "--rivals.skip_movies=true",
    "--rivals.skip_tutorial=true", "--rivals.script=$($presses -join ',')") + $Settings
}
$start = @{ FilePath = $exe; WorkingDirectory = $dir }
if ($Settings) { $start.ArgumentList = $Settings }
Start-Process @start
