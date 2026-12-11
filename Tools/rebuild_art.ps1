<#
Rebuilds all generated art and the island map from scratch. Close the editor first.

  powershell -File Tools\rebuild_art.ps1 -Engine "D:\Epic Games\UE_5.8"

Needs Python 3 and Blender 5.3. Downloads about 300 MB of CC0 assets on the first run.
-Only effects rebuilds just the fire, smoke and beam materials.
The flipbooks they use come from Tools\blender\build_vfx.py and are kept in the repository.
#>
param(
    [string]$Engine = "C:\Program Files\Epic Games\UE_5.8",
    [string]$Blender = "C:\Program Files\Blender Foundation\Blender 5.3\blender.exe",
    [ValidateSet("", "effects")]
    [string]$Only = ""
)
$ErrorActionPreference = "Stop"
$project = Split-Path $PSScriptRoot -Parent
$source = Join-Path $project "Saved\ArtSource"

if (Get-Process UnrealEditor* -ErrorAction SilentlyContinue) {
    throw "Close the Unreal editor first."
}

function Invoke-EditorScript($Name, $Marker) {
    $log = Join-Path $project "Saved\Logs\$Name.log"
    $arguments = @(
        "`"$(Join-Path $project 'KeepersLight.uproject')`"",
        "-ExecutePythonScript=`"$((Join-Path $PSScriptRoot "$Name.py").Replace('\','/'))`"",
        "-unattended", "-nosplash", "-nosound", "-abslog=`"$log`"")
    Start-Process (Join-Path $Engine "Engine\Binaries\Win64\UnrealEditor.exe") -ArgumentList $arguments -WindowStyle Minimized -Wait
    # The log is the verdict: the editor's exit code is not reliable after a script run.
    if (-not (Select-String -Path $log -Pattern $Marker -Quiet)) { throw "$Name failed, see $log" }
    Write-Host "$Name done"
}

function Remove-Generated($Folder) {
    $path = Join-Path $project "Content\KeepersLight\Art\$Folder"
    if (Test-Path $path) { Remove-Item -Recurse -Force $path }
}

if ($Only -eq "effects") {
    Remove-Generated "Effects"
    Invoke-EditorScript "build_effects" "KEEPER_EFFECTS_BUILT"
    return
}

python (Join-Path $PSScriptRoot "fetch_assets.py") (Join-Path $source "polyhaven")
if ($LASTEXITCODE -ne 0) { throw "Download failed." }

foreach ($script in "build_models.py", "build_creature.py", "build_props.py", "build_vessels.py") {
    & $Blender --background --python-exit-code 1 --python (Join-Path $PSScriptRoot "blender\$script") -- (Join-Path $source "models")
    if ($LASTEXITCODE -ne 0) { throw "Blender failed in $script." }
}

# The editor cannot overwrite these while its classes hold them, so they are made anew.
foreach ($folder in "Materials", "Meshes", "Creature", "Effects", "Vessels") {
    Remove-Generated $folder
}

Invoke-EditorScript "import_art" "KEEPER_ART_IMPORTED"
Invoke-EditorScript "import_vessels" "KEEPER_VESSELS_IMPORTED"
Invoke-EditorScript "build_effects" "KEEPER_EFFECTS_BUILT"
Invoke-EditorScript "build_island" "KEEPER_ISLAND_BUILT"
# The wreck's materials stand on M_PBR and the weather above, so she is made again too.
& (Join-Path $PSScriptRoot "build_wreck.ps1") -Engine $Engine -Blender $Blender
