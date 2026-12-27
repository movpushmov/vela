"""Render the two static pages with only the Python standard library."""
from argparse import ArgumentParser
from hashlib import sha256
from html import escape
import json
from pathlib import Path
import re
from string import Template

SITE = Path(__file__).resolve().parent
REPO = "https://github.com/movpushmov/vela"
HOME = "https://movpushmov.dev/vela/"
# Known good fallback for offline viewing, no JS, or GitHub rate limits.
VERSION = "2.8.1"
IMAGES = ("orbital", "slipstream", "before", "after")
FONTS = ("latin", "cyrillic")


def read(name):
    return (SITE / name).read_text(encoding="utf-8")


def render():
    """Only these named assets can enter the web root. Return paths relative to /vela/."""
    files = {}

    def asset(name, data):
        path = "assets/" + name
        files[path] = data
        return path + "?v=" + sha256(data).hexdigest()[:12]

    fonts = {name: asset(f"manrope-{name}.woff2", (SITE / f"fonts/manrope-{name}.woff2").read_bytes())
             for name in FONTS}
    paths = {name: asset(name + ".webp", (SITE / f"art/{name}.webp").read_bytes()) for name in IMAGES}
    paths.update(fonts)
    css = Template(read("screen.css")).substitute({name: path.removeprefix("assets/")
                                                   for name, path in paths.items()})
    paths.update(css=asset("screen.css", css.encode()), script=asset("main.js", read("main.js").encode()),
                 icon=asset("icon.png", (SITE.parent / "docs/icon.png").read_bytes()))
    files["assets/OFL.txt"] = (SITE / "fonts/OFL.txt").read_bytes()

    template = read("template.html")
    symbols = read("symbols.svg")
    ids = set(re.findall(r'<symbol id="icon-([\w-]+)"', symbols))
    if ids != set(re.findall(r'@([\w-]+)@', template)):
        raise ValueError("Missing or unused SVG symbol")
    template = re.sub(r'@([\w-]+)@',
                      r'<svg class="ic ic-\1" aria-hidden="true"><use href="#icon-\1"/></svg>', template)
    keys = set(re.findall(r'\$t_([a-z_]+)', template))
    for lang, folder, root in (("ru", "", "./"), ("en", "en/", "../")):
        copy = json.loads(read(lang + ".json"))
        if keys != copy.keys():
            raise ValueError(f"Unmatched {lang} copy: {keys ^ copy.keys()}")
        screenshot = f"library.{lang}.png"
        page = Template(template).substitute(
            library=root + asset(screenshot, (SITE.parent / "docs" / screenshot).read_bytes()),
            lang=lang, root=root, canonical=HOME + folder, home=HOME,
            preview=HOME + paths["orbital"], symbols=symbols, repo=REPO,
            guide=REPO + ("/blob/master/docs/Guide.ru.md" if lang == "ru" else "#getting-started"),
            version=VERSION, release=f"{REPO}/releases/tag/v{VERSION}",
            archive=f"{REPO}/releases/download/v{VERSION}/Vela-{VERSION}-macOS-arm64.zip",
            **{name: root + path for name, path in paths.items()},
            **{"t_" + key: escape(text) for key, text in copy.items()})
        files[folder + "index.html"] = page.encode()
    return files


def main():
    parser = ArgumentParser(description=__doc__)
    parser.add_argument("--output", type=Path, default=SITE.parent / "build/site")
    destination = parser.parse_args().output
    files = render()
    if destination.is_symlink() or (destination.exists() and any(destination.iterdir())):
        raise SystemExit("Choose an empty output directory")
    for name, data in files.items():
        path = destination / name
        path.parent.mkdir(parents=True, exist_ok=True)
        path.write_bytes(data)
    print(f"Built {len(files)} static files in {destination}")


if __name__ == "__main__":
    main()
