<#
Remodels the wreck, her reef and the sandbar, and imports them into Content\KeepersLight\Art\Wreck.
Nothing outside that folder is touched. Close the editor first; no window is opened.

  powershell -File Tools\build_wreck.ps1 -Engine "D:\Epic Games\UE_5.8"

Needs Blender 5.3, the game already built, and the art that Tools\rebuild_art.ps1 makes.
#>
param(
    [string]$Engine = "C:\Program Files\Epic Games\UE_5.8",
    [string]$Blender = "C:\Program Files\Blender Foundation\Blender 5.3\blender.exe",
    [string]$UserDir = ""
)
$ErrorActionPreference = "Stop"
$project = Split-Path $PSScriptRoot -Parent
$source = Join-Path $project "Saved\ArtSource\wreck"

& $Blender --background --python-exit-code 1 --python (Join-Path $PSScriptRoot "blender\build_wreck.py") -- $source
if ($LASTEXITCODE -ne 0) { throw "Blender failed." }

# Materials cannot be rebuilt in place, so the folder is made anew.
$folder = Join-Path $project "Content\KeepersLight\Art\Wreck"
if (Test-Path $folder) { Remove-Item -Recurse -Force $folder }

$log = Join-Path $project "Saved\Logs\import_wreck.log"
$arguments = @(
    (Join-Path $project "KeepersLight.uproject"),
    "-run=pythonscript",
    "-script=$((Join-Path $PSScriptRoot 'import_wreck.py').Replace('\','/'))",
    "-unattended", "-nullrhi", "-nosplash", "-nosound", "-abslog=$log")
if ($UserDir) { $arguments += "-userdir=$UserDir" }
& (Join-Path $Engine "Engine\Binaries\Win64\UnrealEditor-Cmd.exe") $arguments | Out-Null
# The log is the verdict: the editor's exit code is not reliable after a script run.
if (-not (Select-String -Path $log -Pattern "KEEPER_WRECK_IMPORTED" -Quiet)) { throw "Import failed, see $log" }
Write-Host "Wreck imported"
