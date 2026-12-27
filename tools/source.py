"""Validate and package the public source tree without inheriting filesystem metadata."""
import argparse
import hashlib
import os
from pathlib import Path
import re
import subprocess
import tempfile
from urllib.parse import unquote
from zipfile import ZipFile, ZipInfo

from deps import BASE
from locales import DIRECTORIES, FILES, validate
from resources import LICENSES, NOTICES, STATIC, check_paths

# Only reviewed, metadata-free previews from Vela Lab and the app icon.
# A new screen capture must be reviewed before it can ship.
PUBLIC_IMAGES = {
    "docs/icon.png": "093c68612bc9a43aa4e43dff456258b6f3127b38382a57c2d836dc4430a06d04",
    "docs/library.en.png": "58898112d3e96ad37f23e0f5a8bbb5f4d402a7608fde46691ad3ce7c9c6c4ee6",
    "docs/library.ru.png": "92eb1a5025e4e6bc951f370ff681bcce21482ba03dc527bd69cebb749d3a3e18",
}

# The site has its own reviewed static assets. Never implicitly allow media.
SITE_ASSETS = {
    "site/art/before.webp": "a766493dbc75beddd6170d09ceede1391887286d31feaa19f969500ce87acbbc",
    "site/art/after.webp": "4c71c6b718d0266596f273fc834b766ae8bdd200ee4c8e8d245d55f9798801e1",
    "site/art/orbital.webp": "c09cfddfac4a3da9a286d6d162d312e326b4be7dc6cb537c78abb903b592169b",
    "site/art/slipstream.webp": "25fa9dca24f09a9b124c53a5df52b86cad299cc4b986ea7967bf99dab6839068",
    "site/fonts/manrope-cyrillic.woff2": "93bef303b8220d2f59dbe8db119891c9f38d94f48a26d373c28256fb2b50cba7",
    "site/fonts/manrope-latin.woff2": "8bd97e6bbbc1f602a8f791530eed1064c9a357d5731bbc76e3fc587fb068728f",
}

# Explicit entries protect the source archive even if a build, an IDE or a local
# Wine installation creates extra files alongside these sources.
GROUPS = {
    "": ".gitattributes .gitignore README.md README.ru.md CONTRIBUTING.md Info.plist build.sh".split() + list(NOTICES),
    ".github/workflows": ["release.yml", "site.yml"],
    "site": "README.md build.py deploy.py template.html screen.css main.js symbols.svg en.json ru.json".split(),
    "site/art": ["orbital.webp", "slipstream.webp", "before.webp", "after.webp"],
    "site/fonts": ["manrope-latin.woff2", "manrope-cyrillic.woff2", "OFL.txt"],
    "docs": ["Guide.ru.md", "TextureLab.md", *(Path(name).name for name in PUBLIC_IMAGES)],
    "src": """actions.te automatic.te base.te catalog.te companions.te compatibility.te
        installer.te launch.te library.te main.te overlay.te programs.te stores.te
        verification.te views.te""".split(),
    "native": """Automatic.inc Charts.inc Companions.inc Extras.inc Files.inc Folder.inc
        Folders.inc Installer.inc Inventory.inc LibraryArt.inc Locale.inc Panels.inc
        Picker.inc Platform.m PrefixUpgrade.inc Profiles.inc Session.inc Telemetry.inc TextureLab.inc Updates.inc Verification.inc
        run.c setup.c""".split(),
    "tests": """GraphicsChecks.inc InstallerChecks.inc LibraryChecks.inc LocaleChecks.inc PanelChecks.inc
        TraceChecks.inc UpgradeChecks.inc WindowChecks.inc auto.c automatic.py companion.c companions.py
        device.c deploy.py dialogs.c dialogs.py folders.c folders.py frames.c installer.c lab.py
        locales.py profiles.py releases.py results.py source.py interpolation.m texture_lab.m texture_profiles.py window_pointer.py""".split(),
    "tools": """architectures.py deps.py engines.sh fetch.sh graphics.py icon.m lab.sh link.py locales.py publish.py releases.py resources.py runtime.sh
        source.py test-folder.sh test-install.sh test-picker.sh test.sh texture-driver.sh texture-lab.sh window-driver.sh""".split(),
    "native/texturelab": ["TextureLab.m","Cache.inc","Scaler.inc","Color.inc",
                          "FrameGeneration.inc","FrameMetrics.inc","Interpolator.inc","Motion.metal","Preview.inc"],
    "assets": (*STATIC, "mtld3d-Texture.patch","winemac-background.patch"),
    "licenses": LICENSES,
    **{f"locales/{directory}": FILES for directory in DIRECTORIES},
}
MANIFEST = sorted((Path(folder) / name).as_posix()
                  for folder, names in GROUPS.items() for name in names)
STAMP = (2000, 1, 1, 0, 0, 0)

# Heuristics for accidental inclusions. Report only the file and category,
# since a build log must never repeat a private value.
RULES = {
    "personal path": r"(?i)(?:^|[^\w])(?:[a-z]:)?/+(?:Users|home|Volumes|private/(?:tmp|var)|var/folders|tmp)/+[^/\s]+|(?:^|[\s'\"(])~/",
    "mail address": r"(?i)[\w.+-]+@[\w-]+(?:\.[a-z0-9-]+)+\b",
    "credential in URL": r"(?i)https?://[^/\s:@]+:[^/\s]+@",
    "private key": r"-----BEGIN [A-Z0-9 ]*PRIVATE KEY-----",
    "access token": r"\b(?:gh[pousr]_[\w]{20,}|github_pat_[\w]{30,}|AKIA[A-Z0-9]{16}|sk-[\w-]{24,}|xox[baprs]-[\w-]{16,})\b",
    "embedded secret": r"""(?i)\b(?:api[_-]?key|secret|password|access[_-]?token|authorization)['"]?\s*[:=]\s*['"][^'"\s]{8,}['"]""",
    "Steam account or lobby": r"(?<!\d)(?:7656119\d{10}|10977524\d{10})(?!\d)",
    "device or library UUID": r"(?i)\b[a-f\d]{8}-(?:[a-f\d]{4}-){3}[a-f\d]{12}\b",
}


def inspect_text(name, data):
    if b"\0" in data or len(data) > 2_000_000:
        raise SystemExit(f"Unexpected binary or large file: {name}")
    try:
        text = data.decode("utf-8")
    except UnicodeDecodeError:
        raise SystemExit(f"Expected UTF-8: {name}") from None
    normalized = unquote(text).replace("\\", "/")
    for category, pattern in RULES.items():
        if re.search(pattern, normalized):
            raise SystemExit(f"Potential {category} in {name}")


def read_sources(strict=False):
    if len(MANIFEST) != len(set(MANIFEST)):
        raise SystemExit("Duplicate public path")
    if strict:
        actual = set()
        for root, dirs, files in os.walk(BASE):
            if Path(root) == BASE and ".git" in dirs:
                dirs.remove(".git")
            if Path(root) == BASE and ".git" in files and not (BASE / ".git").is_symlink() and (BASE / ".git").is_file():
                files.remove(".git")  # A linked worktree uses a file for its Git metadata.
            for name in dirs:
                if (Path(root) / name).is_symlink():
                    raise SystemExit("Unexpected directory link in public tree")
            for name in files:
                actual.add((Path(root) / name).relative_to(BASE).as_posix())
        if actual != set(MANIFEST):
            raise SystemExit("Tree differs from the public manifest. Check for local or missing files.")
    sources = {}
    for name in MANIFEST:
        path = BASE / name
        if not path.is_file() or path.resolve() != path or BASE not in path.parents or path.stat().st_nlink != 1:
            raise SystemExit(f"Missing or linked file: {name}")
        data = path.read_bytes()
        if name in PUBLIC_IMAGES:
            if not data.startswith(b"\x89PNG\r\n\x1a\n") or hashlib.sha256(data).hexdigest() != PUBLIC_IMAGES[name]:
                raise SystemExit(f"Unreviewed documentation image: {name}")
        elif name in SITE_ASSETS:
            if hashlib.sha256(data).hexdigest() != SITE_ASSETS[name]:
                raise SystemExit(f"Unreviewed website asset: {name}")
        else:
            inspect_text(name, data)
        check_paths(path)
        sources[name] = data
    validate()
    return sources


def check_index(sources):
    def git(*args, data=None):
        return subprocess.run(["git", "-C", str(BASE), *args], input=data,
                              check=True, stdout=subprocess.PIPE).stdout

    if Path(os.fsdecode(git("rev-parse", "--show-toplevel").strip())).resolve() != BASE:
        raise SystemExit("Expected a separate Git repository for Vela")
    entries = {}
    for entry in git("ls-files", "--stage", "-z").split(b"\0"):
        if not entry:
            continue
        meta, path = entry.split(b"\t", 1)
        mode, blob, stage = meta.split()
        if stage != b"0":
            raise SystemExit("Resolve index conflicts first")
        entries[os.fsdecode(path)] = (mode, blob)
    if set(entries) != set(sources):
        raise SystemExit("Staged files differ from the public manifest")
    for name, data in sources.items():
        mode = b"100755" if name.endswith(".sh") else b"100644"
        if entries[name] != (mode, git("hash-object", "--stdin", data=data).strip()):
            raise SystemExit(f"Staged data or permissions differ: {name}")
    print("Verified the Git index against the public sources")


def archive(target, sources):
    if target.suffix.lower() != ".zip" or target.is_symlink():
        raise SystemExit("Choose a regular .zip destination")
    target.parent.mkdir(parents=True, exist_ok=True)
    with tempfile.TemporaryDirectory(dir=target.parent) as tmp:
        pending = Path(tmp) / "source.zip"
        with ZipFile(pending, "w") as output:
            for name, data in sorted(sources.items()):
                info = ZipInfo(f"Vela/{name}", STAMP)
                info.create_system = 3
                info.external_attr = (0o100755 if name.endswith(".sh") else 0o100644) << 16
                output.writestr(info, data)
        with ZipFile(pending) as check:
            if check.testzip() or check.namelist() != [f"Vela/{n}" for n in sorted(sources)]:
                raise SystemExit("Source ZIP verification failed")
            for item in check.infolist():
                if item.extra or item.comment or check.read(item) != sources[item.filename[5:]]:
                    raise SystemExit("Unexpected archive data")
        os.replace(pending, target)
    print(f"{hashlib.sha256(target.read_bytes()).hexdigest()}  {target.name}")


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("target", type=Path, nargs="?")
    parser.add_argument("--check", action="store_true", help="validate only")
    parser.add_argument("--strict", action="store_true", help="also reject extra files outside Git metadata")
    parser.add_argument("--index", action="store_true", help="compare every staged file and mode")
    args = parser.parse_args()
    if args.target and args.check:
        parser.error("Use --check or specify a ZIP destination")
    selected = read_sources(args.strict)
    print(f"Verified {len(selected)} public source files")
    if args.index:
        check_index(selected)
    if not args.check:
        archive(args.target or BASE / "build" / "Vela-source.zip", selected)
