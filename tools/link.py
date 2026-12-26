"""Build Vela's arm64 executable without exporting private Teyra module names."""
from pathlib import Path
import os
import shutil
import subprocess
import sys
import tempfile

from resources import BASE, check_paths

TARGET = "arm64-apple-macosx27.0"


def link(compiler, destination):
    # The pinned Teyra compiler encodes source filenames inside exported
    # identifiers. Stripping local symbols still leaves paths in the export
    # trie. Vela has no public executable ABI: it loads its platform library
    # and passes a function pointer directly to that library.
    if (destination.exists() or destination.is_symlink()
            or not destination.parent.is_dir() or destination.resolve() != destination):
        raise SystemExit("Expected a fresh executable path inside the build")
    compiler = shutil.which(compiler)
    if not compiler:
        raise SystemExit("Missing Teyra compiler")
    compiler = str(Path(compiler).absolute())
    # Compile a fresh module tree, never object files from an editor cache.
    with tempfile.TemporaryDirectory(dir=destination.parent, prefix=".teyra-") as tmp:
        root = Path(tmp)
        src = root / "src"
        src.mkdir()
        for source in (BASE / "src").glob("*.te"):
            if source.is_symlink() or not source.is_file() or source.resolve() != source:
                raise SystemExit("Unexpected Teyra source")
            shutil.copyfile(source, src / source.name)
        subprocess.run([compiler, "build", "src/main.te", "--prod", "--target", TARGET,
                        "-o", str(root / "Vela")], cwd=root, check=True)
        native = src / ".teyra/build/.entry-0/native"
        objects = [native / name for name in ("ffi.o", "program.o", "runtime.o")]
        if (set(native.glob("*.o")) != set(objects)
                or any(p.resolve() != p or not p.is_file() for p in objects)):
            raise SystemExit("Unexpected Teyra object layout. Check the pinned compiler.")
        out = root / "private"
        subprocess.run(["xcrun", "clang", "-target", TARGET, "-Wl,-dead_strip",
                        "-Wl,-no_exported_symbols", *objects, "-o", out], check=True)
        subprocess.run(["xcrun", "strip", "-S", "-x", out], check=True)
        if subprocess.check_output(["xcrun", "nm", "-gjU", out]).strip():
            raise SystemExit("Unexpected global definitions in the application executable")
        check_paths(out)
        os.replace(out, destination)


if __name__ == "__main__":
    if len(sys.argv) != 3:
        raise SystemExit("Usage: tools/link.py compiler output")
    link(sys.argv[1], Path(sys.argv[2]).absolute())
