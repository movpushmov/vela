"""Prepare, sign and verify the files for a manual Vela release."""
import argparse
import base64
import hashlib
import os
from pathlib import Path
import plistlib
import re
import shutil
import subprocess
import sys
import tempfile
import xml.etree.ElementTree as ET
from zipfile import ZipFile

from deps import BASE, SPARKLE, digest
import source

REPO = "movpushmov/vela"
RELEASES = f"https://github.com/{REPO}/releases"
FEED = f"{RELEASES}/latest/download/appcast.xml"
NAMESPACE = "{http://www.andymatuschak.org/xml-namespaces/sparkle}"
VERSION = re.compile(r"[1-9][0-9]?\.(?:0|[1-9][0-9]?)\.(?:0|[1-9][0-9]?)")
PROJECT = BASE / "build/release/Vela"
DIST = BASE / "dist"
# Mach9's wine/share is a symlink. ZipFile indexes the physical entry only.
MACH9_NOTICE = "Contents/Resources/wine/wine.app/Contents/SharedSupport/wine/share/licenses/SOURCES.md"
INFO = plistlib.loads((BASE / "Info.plist").read_bytes())


def require(ok, message):
    if not ok:
        raise SystemExit(message)


def numbers(version):
    require(VERSION.fullmatch(version), "Expected a stable version such as 2.8.1, with components from 0 to 99")
    return tuple(map(int, version.split(".")))


def build_number(version):
    # Preserve ordering across major/minor changes and legacy builds 1 through 33.
    major, minor, patch = numbers(version)
    return f"{major * 100 + minor}.{patch}"


def choose_version(requested, tags, base):
    require(all(isinstance(tag, str) for tag in tags), "Invalid release tags")
    previous = max((numbers(tag[1:]) for tag in tags if tag.startswith("v") and
                    VERSION.fullmatch(tag[1:])), default=(0, 0, 0))
    minimum = numbers(base)
    if requested:
        version = requested.removeprefix("v")
    elif previous < minimum:
        version = base
    else:
        major, minor, patch = previous
        if patch == 99:
            raise SystemExit("Specify the next minor or major release")
        version = f"{major}.{minor}.{patch + 1}"
    require(numbers(version) >= minimum and numbers(version) > previous,
            "Version must be at least the source version and newer than all stable tags")
    return version


def app_name(version):
    return f"Vela-{version}-macOS-arm64.zip"


def dmg_name(version):
    return f"Vela-{version}-macOS-arm64.dmg"


def source_name(version):
    return f"Vela-{version}-source.zip"


def expected_assets(version):
    return {app_name(version), dmg_name(version), source_name(version), "appcast.xml", "Mach9-SOURCES.md"}


def output(key, value):
    if os.getenv("GITHUB_OUTPUT"):
        with open(os.environ["GITHUB_OUTPUT"], "a", encoding="utf-8") as channel:
            print(f"{key}={value}", file=channel)


def stamped_sources(version, originals):
    base = INFO["CFBundleShortVersionString"]
    files = dict(originals)
    # Stamp the distributable sources only. Use that exact ZIP for the build.
    info = dict(INFO, CFBundleShortVersionString=version, CFBundleVersion=build_number(version))
    files["Info.plist"] = plistlib.dumps(info, sort_keys=False)
    for path in ("README.md", "README.ru.md", "assets/Components.txt"):
        files[path] = files[path].replace(f"Vela {base}".encode(), f"Vela {version}".encode())
        files[path] = files[path].replace(f"badge/source-{base}-".encode(), f"badge/source-{version}-".encode())
    return files


def prepare(requested):
    tags = subprocess.check_output(["git", "tag", "--list"], cwd=BASE, text=True).splitlines()
    base = INFO["CFBundleShortVersionString"]
    version = choose_version(requested, tags, base)
    print(f"Preparing Vela {version} (build {build_number(version)})", flush=True)
    require(not DIST.exists() and not DIST.is_symlink() and not PROJECT.parent.exists()
            and PROJECT.parent.resolve() == PROJECT.parent, "Use a clean release workspace")
    files = source.read_sources()
    source.check_index(files)
    files = stamped_sources(version, files)
    package = DIST / source_name(version)
    source.archive(package, files)
    PROJECT.parent.mkdir(parents=True)
    subprocess.run(["unzip", "-q", str(package), "-d", str(PROJECT.parent)], check=True)
    require(all((PROJECT / name).read_bytes() == data for name, data in files.items()),
            "Unexpected file in unpacked source")
    output("version", version)


def verify_plist(info, version):
    require(info["CFBundleShortVersionString"] == version and info["CFBundleVersion"] == build_number(version),
            "Inconsistent app version")
    for key in ("SUPublicEDKey", "CFBundleIdentifier", "LSMinimumSystemVersion"):
        require(info[key] == INFO[key], f"Unexpected {key}")
    require(info["SUFeedURL"] == FEED and info["SURequireSignedFeed"] is True
            and info["SUVerifyUpdateBeforeExtraction"] is True
            and info["SUAllowsKeyRotationBeforeExtraction"] is False
            and info["SUAllowsAutomaticUpdates"] is False and info["SUAutomaticallyUpdate"] is False
            and info["SUEnableAutomaticChecks"] is True and info["SUScheduledCheckInterval"] == 86400
            and info["SUSendProfileInfo"] is False, "Invalid Sparkle settings")


def bundle_contents(app):
    """Compare the complete payload including executable bits and framework links."""
    require(app.is_dir() and not app.is_symlink(), "Missing Vela.app")
    files = {}
    for path in app.rglob("*"):
        name = path.relative_to(app)
        if path.is_symlink():
            files[name] = ("link", os.readlink(path))
        elif path.is_file():
            files[name] = ("file", path.stat().st_mode & 0o7111, digest(path))
        else:
            require(path.is_dir(), "Unsupported entry in Vela.app")
            files[name] = ("directory",)
    return files


def test_app(app, expected):
    require(bundle_contents(app) == expected, "Packaged Vela.app differs from the signed build")
    subprocess.run(["codesign", "--verify", "--deep", "--strict", str(app)], check=True)
    subprocess.run([str(app / "Contents/MacOS/Vela"), "--self-test"], check=True)


def check_layout(folder):
    require({p.name for p in folder.iterdir()} == {"Vela.app", "Applications"},
            "Unexpected installer contents")
    link = folder / "Applications"
    require(link.is_symlink() and os.readlink(link) == "/Applications", "Invalid Applications shortcut")


def create_installer(stage, image, mount, expected):
    # Use the verified ZIP extraction so the installer and Sparkle ship the same app.
    (stage / "Applications").symlink_to("/Applications")
    check_layout(stage)
    subprocess.run(["diskutil", "image", "create", "from", "--format", "UDZO", "--volumeName",
                    "Vela", str(stage), str(image)], check=True)
    subprocess.run(["hdiutil", "verify", "-quiet", str(image)], check=True)
    subprocess.run(["diskutil", "image", "attach", "--readOnly", "--nobrowse", "--mountPoint",
                    str(mount), str(image)], check=True)
    try:
        require(os.path.ismount(mount) and os.statvfs(mount).f_flag & os.ST_RDONLY,
                "Installer did not mount read-only")
        check_layout(mount)
        test_app(mount / "Vela.app", expected)
    finally:
        subprocess.run(["diskutil", "eject", str(mount)], check=True)


def package(version):
    app = PROJECT / "build/Vela.app"
    verify_plist(plistlib.loads((app / "Contents/Info.plist").read_bytes()), version)
    target = DIST / app_name(version)
    image = DIST / dmg_name(version)
    require(all(not p.exists() and not p.is_symlink() for p in (target, image, DIST / "Mach9-SOURCES.md")),
            "Release files already exist")
    expected = bundle_contents(app)
    subprocess.run(["ditto", "-c", "-k", "--keepParent", "--norsrc", "--noextattr",
                    "--noacl", "--noqtn", str(app), str(target)], check=True)
    with tempfile.TemporaryDirectory() as tmp:
        stage = Path(tmp) / "installer"
        subprocess.run(["ditto", "-x", "-k", str(target), str(stage)], check=True)
        test_app(stage / "Vela.app", expected)
        create_installer(stage, image, Path(tmp) / "mounted", expected)
    # The Linux publisher cannot mount APFS. Pass the exact tested digest separately
    # from the artifact so replacing the DMG together with its checksums also fails.
    output("dmg_sha256", digest(image))
    shutil.copyfile(app / MACH9_NOTICE, DIST / "Mach9-SOURCES.md")
    verify_archives(version)


def signing_tools(folder):
    from deps import ARCHIVES, verify
    archive = PROJECT / "packages" / SPARKLE
    verify(archive, ARCHIVES[SPARKLE][1])
    subprocess.run(["tar", "-xJf", str(archive), "-C", str(folder),
                    "./Sparkle.framework", "./bin/generate_appcast"], check=True)
    return folder / "bin/generate_appcast"


def sign(version, key):
    require(key and len(base64.b64decode(key, validate=True)) == 32, "Missing or invalid VELA_SPARKLE_KEY")
    require(not (DIST / "appcast.xml").exists(), "Update feed already exists")
    with tempfile.TemporaryDirectory() as tmp:
        root = Path(tmp)
        tool = signing_tools(root)
        updates = root / "updates"
        updates.mkdir()
        # Only the app ZIP belongs in Sparkle, even when the DMG shares its version.
        shutil.copyfile(DIST / app_name(version), updates / app_name(version))
        subprocess.run([str(tool), "--ed-key-file", "-", "--maximum-deltas", "0",
                        "--maximum-versions", "1", "--download-url-prefix",
                        f"{RELEASES}/download/v{version}/", str(updates)], input=key, check=True)
        shutil.copyfile(updates / "appcast.xml", DIST / "appcast.xml")
    (DIST / "SHA256SUMS").write_text(checksums(version), encoding="ascii")


def checksums(version):
    return "".join(f"{digest(DIST / name)}  {name}\n" for name in sorted(expected_assets(version)))


def verify_signature(path, signature):
    # Independently verify against the public key in Vela, not the signing secret.
    # RFC 8410 SubjectPublicKeyInfo prefix for the 32-byte Ed25519 public key.
    public = base64.b64decode(INFO["SUPublicEDKey"], validate=True)
    require(len(public) == 32 and len(signature) == 64, "Invalid signature or public key")
    openssl = "openssl"
    if sys.platform == "darwin":
        openssl = str(Path(subprocess.check_output(
            ["brew", "--prefix", "openssl@3"], text=True).strip()) / "bin/openssl")
    with tempfile.TemporaryDirectory() as tmp:
        pub = Path(tmp) / "public.der"
        pub.write_bytes(bytes.fromhex("302a300506032b6570032100") + public)
        sig = Path(tmp) / "signature"
        sig.write_bytes(signature)
        subprocess.run([openssl, "pkeyutl", "-verify", "-rawin", "-pubin", "-keyform", "DER",
                        "-inkey", str(pub), "-sigfile", str(sig), "-in", str(path)], check=True)


def feed_signature(data):
    match = re.search(rb"<!-- sparkle-signatures:\nedSignature: ([A-Za-z0-9+/]{86}==)\nlength: ([0-9]+)\n-->\s*\Z", data)
    require(match and match.start() == int(match[2]), "Unsigned or incomplete Sparkle feed")
    return data[:match.start()], base64.b64decode(match[1], validate=True)


def feed_item(xml, version, size):
    channel = ET.fromstring(xml).find("channel")
    require(channel is not None and channel.findtext(NAMESPACE + "bundleIdentifier") == INFO["CFBundleIdentifier"],
            "Wrong update bundle")
    items = channel.findall("item")
    require(len(items) == 1, "Expected one stable update")
    item = items[0]
    for field, value in (("version", build_number(version)), ("shortVersionString", version),
                         ("minimumSystemVersion", INFO["LSMinimumSystemVersion"])):
        require(item.findtext(NAMESPACE + field) == value, f"Unexpected update {field}")
    require(item.find(NAMESPACE + "channel") is None and len(item.findall("enclosure")) == 1,
            "Unexpected Sparkle channel or enclosure")
    enclosure = item.find("enclosure")
    require(enclosure.get("url") == f"{RELEASES}/download/v{version}/{app_name(version)}"
            and enclosure.get("length") == str(size), "Unexpected update URL or size")
    return base64.b64decode(enclosure.attrib[NAMESPACE + "edSignature"], validate=True)


def verify(version):
    names = expected_assets(version) | {"SHA256SUMS"}
    require({p.name for p in DIST.iterdir()} == names and all(
        p.is_file() and not p.is_symlink() for p in DIST.iterdir()), "Unexpected release assets")
    require((DIST / "SHA256SUMS").read_text() == checksums(version), "Release checksum mismatch")
    image = DIST / dmg_name(version)
    if os.getenv("GITHUB_ACTIONS") or "VELA_DMG_SHA256" in os.environ:
        require(digest(image) == os.getenv("VELA_DMG_SHA256"), "Installer differs from the tested DMG")
    xml, signature = feed_signature((DIST / "appcast.xml").read_bytes())
    with tempfile.TemporaryDirectory() as tmp:
        payload = Path(tmp) / "payload.xml"
        payload.write_bytes(xml)
        verify_signature(payload, signature)
    app = DIST / app_name(version)
    verify_signature(app, feed_item(xml, version, app.stat().st_size))
    verify_archives(version)
    print(f"Verified Sparkle feed, update ZIP, installer DMG, source and SHA-256 checksums for Vela {version}")


def verify_archives(version):
    """Run before signing on macOS and again after downloading on the publisher."""
    with ZipFile(DIST / app_name(version)) as a, ZipFile(DIST / source_name(version)) as src:
        require(all(name.startswith("Vela.app/") and not name.lower().endswith("/steamcmd.exe")
                    and ".." not in Path(name).parts for name in a.namelist()), "Unexpected app archive contents")
        require(sorted(src.namelist()) == ["Vela/" + name for name in source.MANIFEST],
                "Unexpected source archive contents")
        expected = stamped_sources(version, source.read_sources())
        require(all(src.read("Vela/" + name) == data for name, data in expected.items()),
                "Release sources do not match this commit")
        notice = "Vela.app/" + MACH9_NOTICE
        require(a.namelist().count(notice) == 1 and a.read(notice) ==
                (DIST / "Mach9-SOURCES.md").read_bytes(), "Mach9 source notice differs from the app")
        info = a.read("Vela.app/Contents/Info.plist")
        require(info == src.read("Vela/Info.plist"), "App and source plists differ")
        verify_plist(plistlib.loads(info), version)


if __name__ == "__main__":
    secret = os.environ.pop("VELA_SPARKLE_KEY", "").strip().encode("ascii")
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("step", choices=["prepare", "package", "sign", "verify"])
    parser.add_argument("--version", default=os.getenv("VELA_VERSION", ""))
    args = parser.parse_args()
    if args.step == "prepare":
        prepare(args.version)
    else:
        numbers(args.version)
        if args.step == "package":
            package(args.version)
        elif args.step == "sign":
            sign(args.version, secret)
        else:
            verify(args.version)
