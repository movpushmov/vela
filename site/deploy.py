"""Send or receive one complete, bounded static site. No archive extraction or shell."""
from concurrent.futures import ThreadPoolExecutor
import fcntl
from hashlib import sha256
import os
from pathlib import Path
import re
import shutil
import struct
import sys
import tempfile
from urllib.request import Request, urlopen

FILES = ("index.html", "en/index.html", "assets/screen.css", "assets/main.js", "assets/icon.png",
         "assets/manrope-latin.woff2", "assets/manrope-cyrillic.woff2", "assets/OFL.txt",
         "assets/orbital.webp", "assets/slipstream.webp", "assets/library.en.png",
         "assets/library.ru.png", "assets/before.webp", "assets/after.webp")
LIMIT = 16 * 1024 * 1024
# The receiver chooses every path. Changing the file list requires an explicit
# receiver update and cannot silently map an image over another file.
FORMAT = sha256("\n".join(("vela-static-1", *FILES)).encode()).digest()
PUBLIC_URL = "https://movpushmov.dev/vela/"


def check(condition):
    if not condition:
        raise ValueError("Invalid site payload or directory")


def read_tree(tree):
    check(tree.is_dir() and not tree.is_symlink())
    paths = list(tree.rglob("*"))
    check(not any(p.is_symlink() for p in paths))
    check({p.relative_to(tree).as_posix() for p in paths} == set(FILES) | {"assets", "en"})
    check(all((tree / name).is_file() and (tree / name).stat().st_nlink == 1 for name in FILES))
    check(sum((tree / name).stat().st_size for name in FILES) <= LIMIT)
    return {name: (tree / name).read_bytes() for name in FILES}


def fingerprint(files):
    check(set(files) == set(FILES) and all(files.values()))
    check(sum(map(len, files.values())) <= LIMIT)
    for lang, name in (("ru", "index.html"), ("en", "en/index.html")):
        check(f'<html lang="{lang}">'.encode() in files[name] and b"</html>" in files[name])
    for name, data in files.items():
        if name.endswith(".webp"):
            check(data.startswith(b"RIFF") and data[8:12] == b"WEBP")
        elif name.endswith(".png"):
            check(data.startswith(b"\x89PNG\r\n\x1a\n"))
        elif name.endswith(".woff2"):
            check(data.startswith(b"wOF2"))
        else:
            check("\0" not in data.decode("utf-8"))
    return sha256(FORMAT + b"".join(sha256(files[name]).digest() for name in FILES)).digest()


def send(files, stream):
    stream.write(FORMAT + fingerprint(files))
    for name in FILES:
        data = files[name]
        stream.write(struct.pack(">I", len(data)))
        stream.write(data)


def receive(stream):
    check(stream.read(32) == FORMAT)
    expected = stream.read(32)
    result, left = {}, LIMIT
    for name in FILES:
        header = stream.read(4)
        check(len(header) == 4)
        length, = struct.unpack(">I", header)
        check(0 < length <= left)
        result[name] = stream.read(length)
        check(len(result[name]) == length)
        left -= length
    check(not stream.read(1) and fingerprint(result) == expected)
    return result


def activate(root, files):
    """Swap a relative symlink on one filesystem. Only replace managed releases."""
    check(root.is_dir() and root.resolve() == root)
    release = "v-" + fingerprint(files).hex()
    target = root / release
    live = root / "current"
    with (root / ".lock").open("a") as lock:
        fcntl.flock(lock, fcntl.LOCK_EX)
        if live.exists() or live.is_symlink():
            check(live.is_symlink())
        old = os.readlink(live) if live.is_symlink() else None
        if old == release:
            check(read_tree(target) == files)
            return release
        check(not target.is_symlink())
        with tempfile.TemporaryDirectory(prefix=".upload-", dir=root) as temp:
            stage = Path(temp) / "content"
            stage.mkdir(mode=0o755)
            for name, data in files.items():
                entry = stage / name
                entry.parent.mkdir(exist_ok=True, mode=0o755)
                with entry.open("xb") as output:
                    output.write(data)
            check(read_tree(stage) == files)
            if target.exists():
                check(read_tree(target) == files)
            else:
                stage.rename(target)
            pointer = Path(temp) / "next"
            pointer.symlink_to(release)
            os.replace(pointer, live)
        # A previous directory is eligible for removal only if its entire
        # contents still match the exact hash of a release we generated.
        if old and re.fullmatch(r"v-[0-9a-f]{64}", old):
            previous = root / old
            try:
                if old == "v-" + fingerprint(read_tree(previous)).hex():
                    shutil.rmtree(previous)
            except (OSError, ValueError):
                print("Preserved changed previous directory", file=sys.stderr)
    return release


def verify(files):
    def match(name):
        path = name.removesuffix("index.html") if name in ("index.html", "en/index.html") else name
        data = files[name]
        url = PUBLIC_URL + path + "?check=" + sha256(data).hexdigest()[:16]
        with urlopen(Request(url, headers={"Cache-Control": "no-cache"}), timeout=45) as response:
            check(response.status == 200 and response.url == url and response.read(len(data) + 1) == data)
        return name
    with ThreadPoolExecutor(max_workers=4) as pool:
        for name in pool.map(match, FILES):
            print(f"Verified {name} over HTTPS")


def main():
    if sys.argv[1:] == ["receive"]:
        # This is a root-owned copy outside the document root. OpenSSH forces
        # exactly this entry point under an unprivileged deployment account.
        check(os.geteuid() != 0 and os.environ.get("SSH_ORIGINAL_COMMAND") == "publish-vela-v1")
        os.umask(0o022)
        print(activate(Path(__file__).resolve().parent / "releases", receive(sys.stdin.buffer)))
    elif len(sys.argv) == 3 and sys.argv[1] in ("send", "verify"):
        files = read_tree(Path(sys.argv[2]))
        if sys.argv[1] == "send":
            send(files, sys.stdout.buffer)
        else:
            verify(files)
    else:
        raise SystemExit("Expected send DIR, verify DIR or receive")


if __name__ == "__main__":
    main()
