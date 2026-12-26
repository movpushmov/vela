"""Refuse macOS launchers, helpers or libraries that require Rosetta."""
from pathlib import Path
import plistlib
import struct
import sys

ARM64 = 0x0100000C
# Header byte order and fat architecture record length, if applicable.
MAGIC = {
    b"\xce\xfa\xed\xfe": ("<", 0), b"\xcf\xfa\xed\xfe": ("<", 0),
    b"\xfe\xed\xfa\xce": (">", 0), b"\xfe\xed\xfa\xcf": (">", 0),
    b"\xca\xfe\xba\xbe": (">", 20), b"\xbe\xba\xfe\xca": ("<", 20),
    b"\xca\xfe\xba\xbf": (">", 32), b"\xbf\xba\xfe\xca": ("<", 32),
}


def mach_cpus(path):
    # Windows PE files run via Wine + FEX. Their architecture is independent
    # of the CPU slices macOS needs to run the host.
    with path.open("rb") as stream:
        magic = stream.read(4)
        if magic not in MAGIC:
            return None
        endian, width = MAGIC[magic]
        data = stream.read(4)
        if len(data) != 4:
            raise SystemExit(f"Incomplete Mach-O file: {path.name}")
        count = struct.unpack(endian + "I", data)[0]
        if not width:
            return {count}
        if not 1 <= count <= 64:
            raise SystemExit(f"Invalid universal header: {path.name}")
        table = stream.read(count * width)
        if len(table) != count * width:
            raise SystemExit(f"Incomplete universal file: {path.name}")
        return {struct.unpack_from(endian + "I", table, n * width)[0] for n in range(count)}


def verify_arm64(contents):
    def minimum(path):
        info = plistlib.loads(path.read_bytes())
        return tuple(map(int, info["LSMinimumSystemVersion"].split(".")))

    engine = contents / "Resources/wine/wine.app/Contents/Info.plist"
    if minimum(contents / "Info.plist") < minimum(engine):
        raise SystemExit("Vela advertises a lower macOS version than its runtime")
    required = ("MacOS/Vela", "Frameworks/VelaPlatform.dylib",
                "Resources/wine/bin/wine", "Resources/wine/bin/wineserver")
    for name in required:
        path = contents / name
        if not path.is_file() or ARM64 not in (mach_cpus(path) or set()):
            raise SystemExit(f"Missing arm64 host: {name}")
    checked = 0
    for path in contents.rglob("*"):
        if path.is_symlink() or not path.is_file():
            continue
        cpus = mach_cpus(path)
        if cpus is not None:
            if ARM64 not in cpus:
                raise SystemExit(f"Missing arm64 slice: {path.relative_to(contents)}")
            checked += 1
    print(f"Verified arm64 support in {checked} Mach-O files")


if __name__ == "__main__":
    verify_arm64(Path(sys.argv[1]) / "Contents")
