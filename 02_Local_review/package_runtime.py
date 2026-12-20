"""Whitelist runtime-only files, verify, then safely swap the destination.

No previous installation is removed: an existing folder is renamed to a sibling
backup only after all assets and the newly built PE files have been validated.
"""
from pathlib import Path
from datetime import datetime
import argparse
import configparser
import shutil
import struct
import stat
import tempfile
import uuid

HERE = Path(__file__).resolve().parent
RUNTIME_DOCS = HERE / "runtime_docs"
DLLS = ("openxr_loader.dll", "amd_fidelityfx_vk.dll", "nvngx_dlss.dll")
EXE = "boxplorer2_vulkan.exe"

def copy_file(source, dest):
    if not source.is_file() or source.stat().st_size == 0:
        raise ValueError(f"Missing or empty required runtime file: {source}")
    dest.parent.mkdir(parents=True, exist_ok=True)
    shutil.copy2(source, dest)

def verify_pe_x64(path):
    with path.open("rb") as f:
        if f.read(2) != b"MZ":
            raise ValueError(f"Not a Windows executable: {path}")
        f.seek(0x3c)
        offset, = struct.unpack("<I", f.read(4))
        f.seek(offset)
        if f.read(4) != b"PE\0\0" or f.read(2) != b"d\x86":
            raise ValueError(f"Not a Windows x64 executable: {path}")

def copy_tree_filtered(source, dest, suffixes):
    if not source.is_dir():
        raise ValueError(f"Missing directory: {source}")
    dest.mkdir(parents=True, exist_ok=True)
    for path in sorted(source.rglob("*")):
        if path.is_file() and path.suffix.lower() in suffixes:
            copy_file(path, dest / path.relative_to(source))

def stage_runtime(build_root, stage, pe_check=verify_pe_x64):
    source = build_root / "source"
    compiled = build_root / "build-vulkan-unified" / "Release"
    for filename in (EXE, *DLLS):
        path = compiled / filename
        if not path.is_file():
            raise ValueError(f"Missing compiled binary: {path}")
        pe_check(path)
        copy_file(path, stage / filename)

    # Production code uses only the unsuffixed SPIR-V files. The *_stats,
    # *_legacy, *_nocache and *_cached probe variants never enter the VR/desktop
    # paths unless explicit diagnostic CLI switches are supplied.
    shader_names = sorted(p.name for p in (source / "shaders").iterdir()
                          if p.is_file() and p.suffix in (".vert", ".frag", ".comp"))
    if len(shader_names) != 165:
        raise ValueError(f"Expected 165 production shaders, got {len(shader_names)}")
    for name in shader_names:
        binary = compiled / "shaders" / (name + ".spv")
        with binary.open("rb") as f:
            if f.read(4) != b"\x03\x02\x23\x07" or binary.stat().st_size % 4:
                raise ValueError(f"Invalid SPIR-V: {binary}")
        copy_file(binary, stage / "shaders" / binary.name)

    copy_tree_filtered(compiled / "textures", stage / "textures", {".tga"})
    copy_tree_filtered(compiled / "presets", stage / "presets", {".cfg"})
    copy_tree_filtered(compiled / "previews", stage / "previews", {".jpg"})
    for filename in ("catalog.tsv", "scenes.tsv", "extra_params.tsv"):
        copy_file(compiled / filename, stage / filename)

    # The V1.06 factory library index is intentionally empty. Never copy source
    # GLSL from the library directory. The 77 built-in scenes are in scenes.tsv.
    library_index = compiled / "library" / "index.tsv"
    if not library_index.is_file():
        raise ValueError("Missing library index")
    if library_index.read_text(encoding="utf-8-sig").strip():
        raise ValueError("Unexpected imported library entries in a clean release build")
    (stage / "library").mkdir()
    shutil.copy2(library_index, stage / "library" / "index.tsv")

    copy_file(build_root / "boxplorer2_v106.ini", stage / "boxplorer2_v106.ini")
    copy_tree_filtered(build_root / "shader_profiles", stage / "shader_profiles",
                       {".ini", ".cfg", ".jpg", ".rgb888", ".rgb565"})
    # License notices are retained; all other development documents are omitted.
    copy_file(HERE / "LICENSE", stage / "LICENSE")
    for name in ("README.md", "RUN_VR.bat", "RUN_DESKTOP.bat"):
        copy_file(RUNTIME_DOCS / name, stage / name)
    for path in RUNTIME_DOCS.iterdir():
        if path.is_file() and path.name not in ("README.md", "RUN_VR.bat", "RUN_DESKTOP.bat"):
            copy_file(path, stage / "licenses" / path.name)

    counts = {"shaders": len(list((stage / "shaders").glob("*.spv"))),
              "textures": len(list((stage / "textures").glob("*.tga"))),
              "profiles": len(list((stage / "shader_profiles").glob("*/settings.ini"))),
              "states": len(list((stage / "presets" / "default_states").glob("*.cfg"))),
              "previews": len(list((stage / "previews").glob("*.jpg")))}
    if counts != {"shaders": 165, "textures": 17, "profiles": 77, "states": 21, "previews": 47}:
        raise ValueError(f"Incomplete release assets: {counts}")
    ini=configparser.ConfigParser(interpolation=None)
    ini.read(stage/"boxplorer2_v106.ini",encoding="utf-8-sig")
    if len(ini["hidden_shaders"]) != 38:
        raise ValueError("Factory hidden-shader state is incomplete")
    profile=configparser.ConfigParser(interpolation=None)
    profile.read(stage/"shader_profiles/reflectoids/settings.ini",encoding="utf-8-sig")
    if not (profile["graphics.spatial"]["aer_plus"]=="1"
            and profile["graphics.spatial"]["upscaler"]=="4"
            and all(profile["compatibility"][k]=="1" for k in ("fsr3","dlss","aer_plus","aer_temporal"))):
        raise ValueError("Reflectoids factory profile has unexpected values")
    bad = [p for p in stage.rglob("*") if p.is_file() and p.suffix.lower() in
           {".cpp",".h",".c",".hpp",".frag",".comp",".vert",".ps1",".py",".pdb",".obj",".lib",".zip",".png"}]
    if bad:
        raise ValueError(f"Development files leaked into runtime: {bad}")
    assert sorted(p.name for p in stage.glob("*.bat")) == ["RUN_DESKTOP.bat","RUN_VR.bat"]
    print("Runtime validation:", counts)
    return counts

def install_runtime(build_root, destination):
    build_root = build_root.resolve()
    # Resolve only after checking for a link or Windows junction: never replace
    # a directory that actually redirects to some other installation.
    if destination.exists() or destination.is_symlink():
        attrs = getattr(destination.lstat(), "st_file_attributes", 0)
        if destination.is_symlink() or attrs & getattr(stat, "FILE_ATTRIBUTE_REPARSE_POINT", 0):
            raise ValueError(f"Destination is a link or junction: {destination}")
    destination = destination.resolve()
    if destination == build_root or destination in build_root.parents or build_root in destination.parents:
        raise ValueError("Build workspace and destination must be separate")
    destination.parent.mkdir(parents=True, exist_ok=True)
    if destination.exists() and not destination.is_dir():
        raise ValueError(f"Destination is not a directory: {destination}")
    stage=Path(tempfile.mkdtemp(prefix=".boxplorer_v106_runtime_", dir=destination.parent))
    backup=None
    try:
        stage_runtime(build_root,stage)
        if destination.exists():
            backup=destination.with_name(destination.name+"_backup_"+datetime.now().strftime("%Y%m%d_%H%M%S")+"_"+uuid.uuid4().hex[:6])
            destination.rename(backup)
        try:
            stage.rename(destination)
        except BaseException:
            if backup is not None:
                backup.rename(destination)
            raise
        if backup is not None:
            print(f"Previous folder preserved outside the release: {backup}")
        print(f"Release ready: {destination}")
    finally:
        if stage.exists():
            shutil.rmtree(stage)

if __name__=="__main__":
    parser=argparse.ArgumentParser()
    parser.add_argument("build_root",type=Path)
    parser.add_argument("destination",type=Path)
    args=parser.parse_args()
    install_runtime(args.build_root,args.destination)
