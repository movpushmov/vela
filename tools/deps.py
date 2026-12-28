"""Immutable inputs for local builds. Only pinned archives can be fetched."""
import argparse
import hashlib
import os
from pathlib import Path
import subprocess
import tarfile
import tempfile

BASE = Path(__file__).resolve().parent.parent
PACKAGES = BASE / "packages"
TAG = "v1.10.3-20230507-repack"
DXVK = "https://github.com/Gcenx/DXVK-macOS"
TEYRA_RELEASE = "v0.106.0-preview.7"
COMPILER = f"teyra-{TEYRA_RELEASE}-macos-arm64.tar.gz"
SPARKLE = "Sparkle-2.11.1.tar.xz"
SPARKLE_LICENSE = "389a4e4e9a32f059775b13a06e25a591445ba229d2838d26dd3e7c0c45127cfe"
ARCHIVES = {
    "mtld3d.tar.xz": (
        "https://github.com/athei/mtld3d/releases/download/v0.19.1/mtld3d.tar.xz",
        "2fba6cc8849ae568341da6a8887352857026cd0608b3468d78cf1e8b51d196f5",
    ),
    SPARKLE: (
        f"https://github.com/sparkle-project/Sparkle/releases/download/2.11.1/{SPARKLE}",
        "d1ab0b72bb04127d1bc3c530a65521a69399149c772d18937e4b5a18a73ade98",
    ),
    COMPILER: (
        f"https://movpushmov.dev/teyra-language/releases/{TEYRA_RELEASE}/teyra-macos-arm64.tar.gz",
        "86bfd3dc7de52f192deb200c442323b9644b78911619622e98e9751ddec071ec",
    ),
    "mach9.tar.xz": (
        "https://github.com/athei/mach9/releases/download/v0.8.1/wine-v0.8.1-macos-arm64.tar.xz",
        "8919bf14223fe977c82be975122d651f3c5d4e9508d28d2f9ad1a7598b933a25",
    ),
    "dxvk-source.tar.gz": (
        f"https://codeload.github.com/Gcenx/DXVK-macOS/tar.gz/refs/tags/{TAG}",
        "4fe89134b661c1c3ead044004c73bcbf5a5c4987736c0912d05929e3fe839b8b",
    ),
    "dxvk-runtime.tar.gz": (
        f"{DXVK}/releases/download/{TAG}/dxvk-macOS-async-{TAG}.tar.gz",
        "acd1520ad105d8ef124a09c8e11a259a5dc8bdc565ad18e0e52693f9807b2477",
    ),
}
DLLS = {
    "d3d11.dll": ("OriginalDXVK64.dll", "0ff0b0835dde29556bd01dfce7b1ae348d7f229cb1e1a37cc71ea1a028beeca4"),
    "d3d10core.dll": ("d3d10core.dll", "0fa08bba860c63e3abeeabfc96d0e7aa327411a975f8f23d2dc63594ef5f796e"),
}
# Valve's installer is downloaded by Vela on demand. Never put it in the ZIP.
STEAMCMD_URL = "https://steamcdn-a.akamaihd.net/client/installer/steamcmd.zip"
STEAMCMD_ZIP = "7669b170dee42db8ee2273775ed7dfb2d173bdba1b849f70d2c7b379290bce13"
STEAMCMD = "fc103a323d70caaac475ae1cfcacfd8eec4c6b1e130005c4793f2013b4b019f8"


def digest(path):
    h = hashlib.sha256()
    with path.open("rb") as stream:
        for block in iter(lambda: stream.read(1024 * 1024), b""):
            h.update(block)
    return h.hexdigest()


def verify(path, expected):
    if path.is_symlink() or not path.is_file() or digest(path) != expected:
        raise SystemExit(f"Invalid file or SHA-256 mismatch: {path.name}")


def fetch(name, offline=False):
    url, expected = ARCHIVES[name]
    if PACKAGES.is_symlink():
        raise SystemExit("The packages directory cannot be a symlink.")
    PACKAGES.mkdir(exist_ok=True)
    path = PACKAGES / name
    if path.is_symlink() or path.exists():
        verify(path, expected)
    elif offline:
        raise SystemExit(f"Offline build needs packages/{name}")
    else:
        print(f"Downloading {name}", flush=True)
        with tempfile.TemporaryDirectory(dir=PACKAGES) as tmp:
            part = Path(tmp) / name
            subprocess.run([
                "curl", "-q", "--http1.1", "--fail", "--location", "--show-error", "--silent",
                "--proto", "=https", "--proto-redir", "=https", "--retry", "2", "--retry-all-errors",
                "--connect-timeout", "30", "--speed-limit", "1024", "--speed-time", "45",
                "--max-time", "7200", "--output", str(part), url,
            ], check=True)
            verify(part, expected)
            os.replace(part, path)
    print(f"Verified {name}", flush=True)
    return path


def write_checked(dst, data, expected):
    if hashlib.sha256(data).hexdigest() != expected:
        raise SystemExit(f"Unexpected archive member: {dst.name}")
    with dst.open("xb") as out:
        out.write(data)


def unpack_compiler(dest):
    # The upstream tarball may include Finder metadata. Only extract the
    # executable and its SDK as regular files inside this private build.
    dest.mkdir()
    with tarfile.open(fetch(COMPILER, offline=True)) as archive:
        for entry in archive:
            rel = Path(entry.name)
            if entry.isdir() or rel.name.startswith("._"):
                continue
            if not entry.isfile() or not rel.parts or rel.parts[0] != "bin" or ".." in rel.parts:
                raise SystemExit("Unexpected Teyra archive entry")
            target = dest / rel
            target.parent.mkdir(parents=True, exist_ok=True)
            with target.open("xb") as f:
                f.write(archive.extractfile(entry).read())
            target.chmod(0o755 if entry.mode & 0o111 else 0o644)
    if not (dest / "bin/teyra").is_file():
        raise SystemExit("Missing Teyra executable")


def unpack_helpers(dest):
    if dest.is_symlink() or not dest.is_dir():
        raise SystemExit("Missing generated resource directory")
    with tarfile.open(fetch("dxvk-runtime.tar.gz", offline=True)) as runtime:
        for name, (target, checksum) in DLLS.items():
            entry = runtime.getmember(f"dxvk-macOS-async-{TAG}/x64/{name}")
            if not entry.isfile():
                raise SystemExit(f"Expected a regular file: {name}")
            write_checked(dest / target, runtime.extractfile(entry).read(), checksum)


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--offline", action="store_true", default=os.getenv("VELA_OFFLINE") == "1")
    parser.add_argument("--unpack-helpers", type=Path, metavar="DIR")
    parser.add_argument("--unpack-compiler", type=Path, metavar="DIR")
    args = parser.parse_args()
    if args.unpack_compiler:
        unpack_compiler(args.unpack_compiler)
    elif args.unpack_helpers:
        unpack_helpers(args.unpack_helpers)
    else:
        for package in ARCHIVES:
            if package != COMPILER or not os.getenv("TEYRA"):
                fetch(package, args.offline)
