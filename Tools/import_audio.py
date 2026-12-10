"""Imports the sounds written by make_sounds.py into Content/KeepersLight/Audio.

    python Tools/make_sounds.py Saved/ArtSource/sounds
    UnrealEditor.exe KeepersLight.uproject -ExecutePythonScript=<absolute path>/Tools/import_audio.py

Safe to run again: sounds already in the project are replaced.
"""
import glob
import os

import unreal

PROJECT = os.path.abspath(unreal.Paths.project_dir())
SOURCE = os.path.join(PROJECT, "Saved", "ArtSource", "sounds")
TARGET = "/Game/KeepersLight/Audio"


def is_loop(name):
    return name.startswith("amb_") or name.endswith("_loop")


def main():
    files = sorted(glob.glob(os.path.join(SOURCE, "*.wav")))
    # KEEPER_AUDIO_ONLY=name,name imports just those and leaves the rest untouched.
    only = [name for name in os.environ.get("KEEPER_AUDIO_ONLY", "").split(",") if name]
    if only:
        files = [path for path in files if os.path.splitext(os.path.basename(path))[0] in only]
    if not files:
        raise RuntimeError("No sounds in %s; run Tools/make_sounds.py first" % SOURCE)
    tools = unreal.AssetToolsHelpers.get_asset_tools()
    library = unreal.EditorAssetLibrary
    for path in files:
        task = unreal.AssetImportTask()
        task.set_editor_property("filename", path)
        task.set_editor_property("destination_path", TARGET)
        task.set_editor_property("automated", True)
        task.set_editor_property("replace_existing", True)
        task.set_editor_property("save", True)
        tools.import_asset_tasks([task])

        name = os.path.splitext(os.path.basename(path))[0]
        sound = library.load_asset(TARGET + "/" + name)
        if sound is None:
            raise RuntimeError("Did not import " + path)
        sound.set_editor_property("looping", is_loop(name))
        library.save_loaded_asset(sound)
    unreal.log("KEEPER_AUDIO_IMPORTED %d" % len(files))


main()
