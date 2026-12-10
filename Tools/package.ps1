<#
Builds the Windows game as players get it: a folder and a zip of it.

  powershell -File Tools\package.ps1 -Engine "D:\Epic Games\UE_5.8"

The result is <Output>\KeepersLight-Windows.zip.
#>
param(
    [string]$Engine = "C:\Program Files\Epic Games\UE_5.8",
    [string]$Output = ""
)
$ErrorActionPreference = "Stop"
$project = Split-Path $PSScriptRoot -Parent
if (-not $Output) { $Output = Join-Path (Split-Path $project -Parent) "KeepersLight-Builds\Shipping" }

& (Join-Path $Engine "Engine\Build\BatchFiles\RunUAT.bat") BuildCookRun "-project=$project\KeepersLight.uproject" `
    -platform=Win64 -clientconfig=Shipping -build -cook -stage -pak -iostore -prereqs `
    -archive "-archivedirectory=$Output" -noP4 -utf8output "-ubtargs=-WaitMutex"
if ($LASTEXITCODE -ne 0) { throw "Packaging failed." }

$game = Join-Path $Output "KeepersLight"
if (Test-Path $game) { Remove-Item -Recurse -Force $game }
Rename-Item (Join-Path $Output "Windows") "KeepersLight"

# Debug symbols and file lists are of no use to a player.
Get-ChildItem $game -Recurse -Filter *.pdb | Remove-Item -Force
Remove-Item (Join-Path $game "Manifest_*.txt")

Copy-Item (Join-Path $project "docs\PLAY.txt") (Join-Path $game "PLAY.txt")
Copy-Item (Join-Path $project "LICENSE") (Join-Path $game "LICENSE.txt")
$licenses = New-Item -ItemType Directory -Force (Join-Path $game "Licenses")
Copy-Item (Join-Path $project "Content\KeepersLight\Fonts\OFL-*.txt") $licenses
Copy-Item (Join-Path $project "docs\assets.md") $licenses

$zip = Join-Path $Output "KeepersLight-Windows.zip"
if (Test-Path $zip) { Remove-Item -Force $zip }
# The tar that comes with Windows writes zips and is much faster than Compress-Archive.
& "$env:SystemRoot\System32\tar.exe" -a -c -f $zip -C $Output "KeepersLight"
if ($LASTEXITCODE -ne 0) { throw "Zipping failed." }
"{0}  ({1:N0} MB)" -f $zip, ((Get-Item $zip).Length / 1MB)
