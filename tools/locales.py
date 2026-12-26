"""Check Vela's catalogs without a compiler, network access or a running app."""
import json
from pathlib import Path
import plistlib
import re

BASE = Path(__file__).resolve().parent.parent
LANGUAGES = ("en", "ru")
DIRECTORIES = tuple(f"{language}.lproj" for language in LANGUAGES)
FILES = ("Localizable.json", "InfoPlist.strings")
CALL = re.compile(r'''(?:\btr\("|\bL\(@"|\bmsg\(')([\w.]+)["']\)''')
FORMATS = {"error.programExit": ["%@", "%d"], "launch.exit": ["%d"],
           "dxvk.conflict": ["%@"]}


def unique(pairs):
    result = {}
    for key, value in pairs:
        if key in result:
            raise SystemExit(f"Duplicate localization key: {key}")
        result[key] = value
    return result


def validate():
    metadata = plistlib.loads((BASE / "Info.plist").read_bytes())
    if tuple(metadata["CFBundleLocalizations"]) != LANGUAGES or metadata["CFBundleDevelopmentRegion"] != "en":
        raise SystemExit("Check Info.plist language metadata")
    needed = set()
    for folder in ("assets", "src", "native"):
        for path in (BASE / folder).iterdir():
            if path.suffix in (".te", ".m", ".inc", ".html"):
                text = path.read_text(encoding="utf-8")
                needed.update(CALL.findall(text))
                if path.suffix == ".html" and text.count("__VELA_LOCALE__") != 1:
                    raise SystemExit(f"Missing language data: {path.name}")
    for directory in DIRECTORIES:
        folder = BASE / "locales" / directory
        data = json.loads((folder / FILES[0]).read_text(encoding="utf-8"), object_pairs_hook=unique)
        if needed != set(data):
            raise SystemExit(f"Check keys in {directory}: {sorted(needed ^ set(data))}")
        for key, text in data.items():
            if not isinstance(text, str) or not text.strip() or any(ch in text for ch in "<\0\r\n"):
                raise SystemExit(f"Expected plain text: {directory}/{key}")
            if key in FORMATS and re.findall(r"%.?", text) != FORMATS[key]:
                raise SystemExit(f"Invalid format string: {directory}/{key}")
        captions = (folder / FILES[1]).read_text(encoding="utf-8")
        for key in ("NSDocumentsFolderUsageDescription", "NSDownloadsFolderUsageDescription",
                    "Open Lobby in Windows Steam", "Windows application", "Windows Installer"):
            if not re.search(rf'^"{key}"\s*=\s*"[^"\n]+";', captions, re.M):
                raise SystemExit(f"Missing InfoPlist translation: {directory}/{key}")
    return len(needed)


if __name__ == "__main__":
    print(f"Verified {validate()} messages in {', '.join(LANGUAGES)}")
