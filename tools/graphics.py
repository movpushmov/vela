"""Fetch pinned source trees and assemble the opt-in Direct3D 9 drivers."""
import argparse
import hashlib
import os
from pathlib import Path
import shutil
import subprocess
import tarfile
import tempfile

from deps import BASE, PACKAGES, fetch, verify, write_checked

# Keep the path list explicit. Tar timestamps and modes vary with Git versions.
# Hash the ordered manifest of individual file digests instead.
TREES = {
    "mtld3d": ("mtld3d", "19efe9cec6632602e7e5a94e6f2ac409082988fa",
               ("LICENSE", "unix", "windows"),
               "29755afba75a16b5772adeabf23f9ed6cb3925d21cff6c2989bec10aa4a5994e"),
    "winemac": ("wine", "ba2c1c0c41e0c9d615c69dd25456b592c42849b7",
                ("include", "dlls/winemac.drv", "COPYING.LIB", "LICENSE"),
                "6a48f1ec4b9fa9f43b2ae964bb2e84e452f0fb89d7bd17f74fa4be9e76d336c0"),
}
PE = {
    "native/d3d9.dll": ("native/i386-windows/d3d9.dll", "07013fa1a5f932905404ad75cd88a75d5c6e4814b3950136fda63ec8c60d77ef"),
    "i386-windows/mtld3d.dll": ("wine/i386-windows/mtld3d.dll", "bbc7a1e89adecca32fc569283d0e8c18ebbd4f7fab89946a4d7a4a1a3da4d8ee"),
}
WINDOWS = {
    "aarch64-windows/winevela.drv": "e8b5e84762e360467397b9789cc4bebaad41fd5115e8591738492507432d74a8",
    "i386-windows/winevela.drv": "ed6abb7f0a52b498c97e248c799334e4f566b9eca1db8a8ea53a7631e18aed76",
}
NATIVE = ("aarch64-unix/mtld3d.so", "aarch64-unix/winevela.so")


def run(*args, **kwargs):
    subprocess.run(args, check=True, **kwargs)


def source_tree(name, path, dest=None):
    if path.is_symlink() or not path.is_file() or path.stat().st_size > 64 << 20:
        raise SystemExit(f"Invalid {name} source archive")
    with tarfile.open(path, "r:") as tar:
        files = {}
        for entry in tar:
            if entry.isdir():
                continue
            file = entry.name
            if (not entry.isfile() or file in files or Path(file).is_absolute()
                    or ".." in Path(file).parts or "\n" in file or not file):
                raise SystemExit(f"Invalid {name} source member")
            files[file] = tar.extractfile(entry).read()
    manifest = "".join(f"{hashlib.sha256(data).hexdigest()}  {file}\n"
                       for file, data in sorted(files.items()))
    if hashlib.sha256(manifest.encode()).hexdigest() != TREES[name][3]:
        raise SystemExit(f"{name} source digest mismatch")
    if dest:
        dest.mkdir()
        for file, data in files.items():
            output = dest / file
            output.parent.mkdir(parents=True, exist_ok=True)
            with output.open("xb") as stream:
                stream.write(data)


def sources(name, offline=False, dest=None):
    repo, revision, paths, _ = TREES[name]
    if PACKAGES.is_symlink():
        raise SystemExit("Invalid package cache")
    PACKAGES.mkdir(exist_ok=True)
    archive = PACKAGES / f"{name}-source.tar"
    if not archive.exists() and not archive.is_symlink() and not offline:
        with tempfile.TemporaryDirectory(dir=PACKAGES) as work:
            part = Path(work) / "source.tar"
            run("git", "init", "--quiet", "--bare", work)
            git = ("git", "--no-replace-objects", "-C", work)
            for attempt in range(3):
                try:
                    run(*git, "-c", "http.version=HTTP/1.1", "fetch", "--depth=1", "--no-tags",
                        f"https://github.com/athei/{repo}.git", revision, timeout=360)
                    break
                except (subprocess.CalledProcessError, subprocess.TimeoutExpired):
                    if attempt == 2:
                        raise
            run(*git, "archive", "--format=tar", f"--output={part}", revision, "--", *paths)
            source_tree(name, part)
            os.replace(part, archive)
    source_tree(name, archive, dest)
    print(f"Verified {name} sources at {revision}", flush=True)


def fetch_all(offline):
    for name in TREES:
        sources(name, offline)
    with tempfile.TemporaryDirectory(dir=PACKAGES) as work:
        src = Path(work) / "src"
        sources("mtld3d", True, src)
        run("cargo", "+stable", "fetch", "--locked", *(["--offline"] if offline else []),
            "--manifest-path", src / "unix/Cargo.toml", "--target", "aarch64-apple-darwin")


def assemble(stage):
    app = stage / "Vela.app"
    res = app / "Contents/Resources"
    layer = res / "TextureLayer"
    layer.mkdir()
    for sub in ("native", "aarch64-unix", "i386-windows", "aarch64-windows"):
        (layer / sub).mkdir()
    with tarfile.open(fetch("mtld3d.tar.xz", offline=True)) as tar:
        for name, (member, expected) in PE.items():
            entry = tar.getmember(member)
            if not entry.isfile():
                raise SystemExit("Invalid mtld3d PE module")
            write_checked(layer / name, tar.extractfile(entry).read(), expected)
    for name, expected in WINDOWS.items():
        original = res / "wine/lib/wine" / Path(name).parent / "winemac.drv"
        verify(original, expected)
        shutil.copyfile(original, layer / name)
    run(BASE / "tools/texture-driver.sh", "--cached", stage / "texture")
    run(BASE / "tools/window-driver.sh", "--cached", app, stage / "window")
    for name, src in zip(NATIVE, (stage / "texture/mtld3d.so", stage / "window/winemac.so")):
        shutil.copyfile(src, layer / name)
        run("codesign", "--verify", "--strict", layer / name)
    run("codesign", "--verify", "--deep", "--strict", res / "wine/wine.app")


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    modes = parser.add_mutually_exclusive_group(required=True)
    modes.add_argument("--fetch", action="store_true")
    modes.add_argument("--unpack", choices=TREES)
    modes.add_argument("--assemble", type=Path)
    parser.add_argument("--output", type=Path)
    parser.add_argument("--offline", action="store_true", default=os.getenv("VELA_OFFLINE") == "1")
    args = parser.parse_args()
    if args.fetch:
        fetch_all(args.offline)
    elif args.assemble:
        assemble(args.assemble.resolve())
    elif args.output:
        sources(args.unpack, True, args.output)
    else:
        parser.error("--unpack requires --output")
