"""Assemble the allowlisted app resources and validate the production bundle."""
from pathlib import Path
import argparse
import os
import shutil
from architectures import verify_arm64
from graphics import NATIVE, PE, WINDOWS
from locales import DIRECTORIES, FILES, validate
from deps import BASE, DLLS, SPARKLE_LICENSE, STEAMCMD, STEAMCMD_URL, STEAMCMD_ZIP, digest, verify

STATIC = (
    "Compatibility.json", "Components.txt", "window.html", "report.html",
    "DXVK-Fence.patch", "DXVK-LICENSE.txt", "DXVK-NOTICE.txt",
)
NOTICES = ("LICENSE", "THIRD_PARTY.md")
LICENSES = ("DXMT.txt", "Graphics.txt", "LGPL-2.1.txt", "Mach9.txt", "Teyra.txt",
            "Wine.txt", "mtld3d.txt")
GENERATED = (
    "AppIcon.icns", "VelaRun.exe", "VelaSetup.exe",
    "OriginalDXVK64.dll", "VelaDXVK64.dll", "d3d10core.dll",
)
ENGINES = ("wine", "TextureLayer")
GRAPHICS = (*PE, *WINDOWS, *NATIVE)


def check_graphics(folder):
    if not folder.is_dir() or folder.is_symlink():
        raise SystemExit("Missing graphics layer")
    expected = {*GRAPHICS, *(str(Path(name).parent) for name in GRAPHICS)}
    if {p.relative_to(folder).as_posix() for p in folder.rglob("*")} != expected:
        raise SystemExit("Unexpected graphics layer contents")
    for name in GRAPHICS:
        path = folder / name
        if path.resolve() != path or not path.is_file():
            raise SystemExit("Invalid graphics layer member")
        # Upstream PE files embed the upstream CI account's Cargo paths.
        # This can be the same generic account as our hosted runner. Verify
        # those copies byte for byte. Scan both locally built drivers.
        if name in PE:
            verify(path, PE[name][1])
        elif name in WINDOWS:
            verify(path, WINDOWS[name])
        else:
            check_paths(path)


def copy_file(src, target):
    if not src.is_file() or src.resolve() != src or target.is_symlink():
        raise SystemExit(f"Invalid resource: {src.name}")
    shutil.copyfile(src, target)
    target.chmod(0o644)


def bundle(dst, generated):
    if dst.resolve() != dst or not dst.is_dir():
        raise SystemExit("Expected an empty resource directory")
    validate()
    for language in DIRECTORIES:
        directory = dst / language
        if directory.is_symlink():
            raise SystemExit("Invalid localization directory")
        directory.mkdir(exist_ok=True)
        for name in FILES:
            copy_file(BASE / "locales" / language / name, directory / name)
    for name in STATIC:
        copy_file(BASE / "assets" / name, dst / name)
    for name in NOTICES:
        copy_file(BASE / name, dst / name)
    directory = dst / "licenses"
    if directory.is_symlink():
        raise SystemExit("Invalid license directory")
    directory.mkdir(exist_ok=True)
    for name in LICENSES:
        copy_file(BASE / "licenses" / name, directory / name)
    verify(generated / "licenses/Sparkle.txt", SPARKLE_LICENSE)
    copy_file(generated / "licenses/Sparkle.txt", directory / "Sparkle.txt")
    for name in GENERATED:
        copy_file(generated / name, dst / name)


def header(folder, out):
    # The patched DLL varies across toolchains. Bind its digest to this build
    # before signing. Never accept the digest of a DLL found in a game folder.
    official = {target: expected for target, expected in DLLS.values()}
    for name, expected in official.items():
        verify(folder / name, expected)
    hashes = {"PATCHED": "VelaDXVK64.dll", "STOCK": "OriginalDXVK64.dll",
              "CORE": "d3d10core.dll"}
    if digest(folder / hashes["PATCHED"]) == official[hashes["STOCK"]]:
        raise SystemExit("Expected a separate patched D3D11 build")
    driver, window = (folder / "TextureLayer" / name for name in NATIVE)
    window_digest = digest(window) if window.is_file() else ""
    out.write_text("".join(f'#define VELA_{key}_SHA256 @"{digest(folder / name)}"\n'
                           for key, name in hashes.items())
                   + f'#define VELA_RENDER_SHA256 @"{digest(driver)}"\n'
                   + f'#define VELA_WINDOW_SHA256 @"{window_digest}"\n'
                   + f'#define VELA_STEAMCMD_URL @"{STEAMCMD_URL}"\n'
                   + f'#define VELA_STEAMCMD_ZIP_SHA256 @"{STEAMCMD_ZIP}"\n'
                   + f'#define VELA_STEAMCMD_SHA256 @"{STEAMCMD}"\n', encoding="ascii")


def check_paths(path):
    raw = path.read_bytes()
    places = [str(BASE), str(Path.home()), os.getenv("TMPDIR", "")]
    for place in places:
        if len(place) <= 1:
            continue
        stem = place.rstrip("/")
        encoded = stem.encode().hex()
        if (any(stem.encode(codec) in raw for codec in ("utf-8", "utf-16le", "utf-16be"))
                or encoded.encode() in raw or encoded.upper().encode() in raw):
            raise SystemExit(f"Local build or home path in {path.name}")
    # Check the module-name prefix too, including archives from other builders.
    # The variable-length export trie can split the encoded filename.
    for marker in (b"@module:", b"/" + b"Users/", b"/" + b"home/"):
        pattern = marker.hex()
        if pattern.encode() in raw or pattern.upper().encode() in raw:
            raise SystemExit(f"Encoded module or home path in {path.name}")


def check_app(app):
    contents = app / "Contents"
    allowed = {"MacOS": {"Vela"}, "Frameworks": {"VelaPlatform.dylib", "Sparkle.framework"},
               "Resources": set(STATIC + GENERATED + NOTICES + ENGINES + DIRECTORIES) | {"licenses"}}
    if {p.name for p in contents.iterdir()} - {"Info.plist", "_CodeSignature"} != set(allowed):
        raise SystemExit("Unexpected bundle contents")
    for folder, names in allowed.items():
        base = contents / folder
        if {p.name for p in base.iterdir()} != names:
            raise SystemExit(f"Unexpected bundle layout: {folder}")
        for p in base.iterdir():
            if p.is_symlink() or (p.name not in ENGINES + DIRECTORIES + ("licenses", "Sparkle.framework") and not p.is_file()):
                raise SystemExit(f"Unexpected resource: {p.name}")
            if p.is_file():
                check_paths(p)
    if not (contents / "Frameworks/Sparkle.framework/Sparkle").is_file():
        raise SystemExit("Missing Sparkle updater")
    directory = contents / "Resources/licenses"
    verify(directory / "Sparkle.txt", SPARKLE_LICENSE)
    if {p.name for p in directory.iterdir()} != set(LICENSES) | {"Sparkle.txt"}:
        raise SystemExit("Unexpected license files")
    for name in LICENSES:
        verify(directory / name, digest(BASE / "licenses" / name))
    for language in DIRECTORIES:
        directory = contents / "Resources" / language
        if {p.name for p in directory.iterdir()} != set(FILES):
            raise SystemExit(f"Unexpected localization resources: {language}")
        for name in FILES:
            verify(directory / name, digest(BASE / "locales" / language / name))
            check_paths(directory / name)
    check_paths(contents / "Info.plist")
    for p in app.rglob("*"):
        if p.is_symlink() and (not p.exists() or app.resolve() not in p.resolve().parents):
            raise SystemExit(f"Broken or external link: {p.name}")
    check_graphics(contents / "Resources/TextureLayer")
    verify_arm64(contents)
    print("Verified release resources, build paths and bundle links")


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("stage", type=Path)
    parser.add_argument("--check", action="store_true")
    parser.add_argument("--lab", action="store_true")
    args = parser.parse_args()
    stage = args.stage.resolve()
    if args.check:
        check_app(stage)
    else:
        resources = stage / ("Vela Lab.app" if args.lab else "Vela.app") / "Contents/Resources"
        generated = BASE / "build/Vela.app/Contents/Resources" if args.lab else stage / "generated"
        if args.lab:
            check_graphics(generated / "TextureLayer")
            for name in GRAPHICS:
                part = resources / "TextureLayer" / name
                if part.resolve() != part:
                    raise SystemExit("Unexpected link in test resources")
                part.parent.mkdir(parents=True, exist_ok=True)
                copy_file(generated / "TextureLayer" / name, part)
        bundle(resources, generated)
        header(resources, stage / "VelaDigests.h")
