"""Offline checks for the public manifest, leak filters and deterministic archive."""
import contextlib
import io
from pathlib import Path
import re
import runpy
import sys
import tempfile
from unittest.mock import patch
from urllib.parse import urljoin, urlsplit
from zipfile import ZipFile

sys.path.insert(0, str(Path(__file__).resolve().parents[1] / "tools"))
import source
import resources


def reject(call, *args):
    try:
        call(*args)
    except SystemExit:
        return
    raise AssertionError("Expected validation to fail")


def check_readmes(sources):
    """Keep the language switch, preview and local links usable in the ZIP."""
    for language, name, other in (("en", "README.md", "README.ru.md"),
                                  ("ru", "README.ru.md", "README.md")):
        text = sources[name].decode()
        for url in (other, "docs/icon.png", f"docs/library.{language}.png"):
            assert f'"{url}"' in text, (name, url)
        for url in re.findall(r'(?:href="|src="|\]\()([^")]+)', text):
            if url.startswith("https://"):
                continue
            path, _, anchor = url.partition("#")
            path = path or name
            if not anchor and any(item.startswith(path + "/") for item in sources):
                continue
            assert path in sources, (name, url)
            if anchor:
                headers = re.findall(r"^#+ (.+)$", sources[path].decode(), re.MULTILINE)
                assert anchor in {re.sub(r"[^\w -]", "", h.lower()).replace(" ", "-")
                                  for h in headers}, (name, url)


def check_site(tree):
    """The exported source ZIP must build both pages offline without Vela.app."""
    build = runpy.run_path(str(tree / "site" / "build.py"))
    files = build["render"]()
    assert files == build["render"]()
    assert set(files) == {"index.html", "en/index.html", "assets/OFL.txt", "assets/icon.png",
                          "assets/main.js", "assets/screen.css", "assets/library.ru.png", "assets/library.en.png",
                          *(name.replace("site/art/", "assets/").replace("site/fonts/", "assets/")
                            for name in source.SITE_ASSETS)}
    for lang, name in (("ru", "index.html"), ("en", "en/index.html")):
        page = files[name].decode()
        assert f'<html lang="{lang}">' in page
        assert page.count("data-download") == 3
        assert 'id="compare"' in page and 'id="speed"' not in page and 'id="play"' not in page
        assert f"library.{lang}.png?v=" in page
        assert all(f"{shot}.webp?v=" in page for shot in ("before", "after"))
        assert "prototype" not in page.lower() and "прототип" not in page.lower()
        version = build["VERSION"]
        archive = f'https://github.com/movpushmov/vela/releases/download/v{version}/Vela-{version}-macOS-arm64.zip'
        assert page.count(f'href="{archive}"') == 4
        assert page.count("<h1 ") == 1
        ids = re.findall(r'\sid="([^"]+)"', page)
        assert len(set(ids)) == len(ids)
        for anchor in re.findall(r'(?:href="#|for="|aria-controls="|aria-labelledby=")([^"]+)"', page):
            assert anchor in ids, (lang, anchor)
        for url in re.findall(r'(?:href|src)="([^"]+)"', page):
            if url.startswith("https://"):
                assert urlsplit(url).hostname in ("github.com", "movpushmov.dev")
            else:
                path = urlsplit(urljoin("/vela/" + name, url)).path
                assert path.startswith("/vela/")
                if path.endswith("/"):
                    path += "index.html"
                assert path.removeprefix("/vela/") in files, (lang, path)
    for url in re.findall(r'url\("([^"]+)"\)', files["assets/screen.css"].decode()):
        assert "assets/" + urlsplit(url).path in files


def main():
    sources = source.read_sources()
    check_readmes(sources)
    for value in (
        "/" + "Users" + "/example/Downloads",
        "file:" + "%2F%2F%2F" + "Users" + "%2Fexample",
        "C:" + "\\Users" + "\\example\\Documents",
        "test" + "@example.invalid",
        "https:" + "//user:example" + "@example.invalid",
        "ghp_" + "X" * 36,
        "password" + " = " + repr("example-only"),
        "-----BEGIN " + "PRIVATE KEY-----",
        "7656119" + "0" * 10,
        "10977524" + "1" * 10,
        "12345678" + "-abcd" * 3 + "-0123456789ab",
    ):
        reject(source.inspect_text, "fixture", value.encode())
    reject(source.inspect_text, "fixture", b"\x00\x01")
    reject(source.inspect_text, "fixture", b"\xff")

    with tempfile.TemporaryDirectory() as temp:
        tmp = Path(temp).resolve()
        probe = tmp / "binary"
        encoded = str(source.BASE).encode().hex()
        for pattern in (encoded, encoded.upper(), b"@module:".hex(),
                        (b"/" + b"Users/" + b"fixture").hex()):
            probe.write_bytes(b"symbol_" + pattern.encode() + b"\0")
            reject(source.check_paths, probe)
        probe.write_bytes(b"regular-symbol\0")
        source.check_paths(probe)

        # An unmodified PE can contain the same generic runner path as
        # the builder. A changed PE or a local driver with that path must fail.
        graphics = tmp / "Graphics"
        for name in resources.GRAPHICS:
            path = graphics / name
            path.parent.mkdir(parents=True, exist_ok=True)
            path.write_bytes(b"driver")
        pe = {name: (item[0], resources.digest(graphics / name)) for name, item in resources.PE.items()}
        windows = {name: resources.digest(graphics / name) for name in resources.WINDOWS}
        marker = str(source.BASE).encode()
        path = graphics / "native/d3d9.dll"
        path.write_bytes(marker)
        pe["native/d3d9.dll"] = ("upstream", resources.digest(path))
        with patch.object(resources, "PE", pe), patch.object(resources, "WINDOWS", windows):
            resources.check_graphics(graphics)
            for name in resources.GRAPHICS:
                file = graphics / name
                original = file.read_bytes()
                file.write_bytes(original + marker)
                reject(resources.check_graphics, graphics)
                file.write_bytes(original)
        first, second = tmp / "one.zip", tmp / "two.zip"
        with contextlib.redirect_stdout(io.StringIO()):
            source.archive(first, sources)
            source.archive(second, dict(reversed(list(sources.items()))))
        assert first.read_bytes() == second.read_bytes()
        with ZipFile(first) as archive:
            for item in archive.infolist():
                assert item.date_time == source.STAMP and not item.extra and not item.comment
                assert item.external_attr >> 16 == (0o100755 if item.filename.endswith(".sh") else 0o100644)
                assert not item.filename.endswith((".dll", ".exe", ".zip", ".log"))
                if item.filename.endswith(".png"):
                    assert item.filename.split("/", 1)[1] in source.PUBLIC_IMAGES
            archive.extractall(tmp)
        tree = tmp / "Vela"
        check_site(tree)
        with patch.object(source, "BASE", tree):
            assert source.read_sources(True) == sources
            image = tree / "docs/library.en.png"
            original = image.read_bytes()
            image.write_bytes(original + b"metadata")
            reject(source.read_sources)
            image.write_bytes(original)
            for name in source.SITE_ASSETS:
                asset = tree / name
                asset.write_bytes(sources[name] + b"metadata")
                reject(source.read_sources)
                asset.write_bytes(sources[name])
            extra = tree / "Library.json"
            extra.write_text("{}")
            reject(source.read_sources, True)
            assert source.read_sources() == sources
            readme = tree / "README.md"
            readme.unlink()
            readme.symlink_to(extra)
            reject(source.read_sources)
            readme.unlink()
            readme.write_text("ghp_" + "A" * 36)
            reject(source.read_sources)
    print(f"Verified {len(sources)} sources, README links, bilingual website, ZIP reproducibility, permissions and privacy checks")


if __name__ == "__main__":
    main()
