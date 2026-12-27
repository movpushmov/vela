"""Offline release and publishing tests. No token or private key needed."""
import base64
import hashlib
from pathlib import Path
import os
import plistlib
import sys
import tempfile
import unittest
from zipfile import ZipFile, ZipInfo
from unittest.mock import patch

sys.path.insert(0, str(Path(__file__).resolve().parents[1] / "tools"))
import publish
import releases as release

VERSION = "2.8.1"
SHA = "1" * 40
EVENT = {"GITHUB_EVENT_NAME": "workflow_dispatch", "GITHUB_REPOSITORY": release.REPO,
         "GITHUB_REF": "refs/heads/master", "GITHUB_SHA": SHA,
         "VELA_MODE": "publish", "VELA_VERSION": VERSION,
         "VELA_DMG_SHA256": hashlib.sha256(release.dmg_name(VERSION).encode()).hexdigest()}


class Releases(unittest.TestCase):
    def test_order(self):
        self.assertEqual(release.choose_version("", [], VERSION), VERSION)
        self.assertEqual(release.choose_version("", ["v2.8.1"], "2.9.0"), "2.9.0")
        self.assertEqual(release.choose_version("", ["v2.9.0"], "2.9.0"), "2.9.1")
        self.assertEqual(release.choose_version("", ["v2.8.9", "v3.0.0-rc1"], VERSION), "2.8.10")
        self.assertEqual(release.choose_version("v2.9.0", ["v2.8.99"], VERSION), "2.9.0")
        self.assertEqual(release.build_number("2.8.10"), "208.10")
        self.assertEqual(release.build_number("2.9.0"), "209.0")
        for bad in ("v2.8.1", "2.7.9", "2.08.2", "2.8.2-beta", "2.8.2\n", "v2.8.3/foo",
                    "2.100.0", "2.8.100", "2.8.$(date)", "2.8.3;true", "-1", "foo"):
            with self.subTest(bad), self.assertRaises(SystemExit):
                release.choose_version(bad, ["v2.8.1"], VERSION)

    def test_settings(self):
        info = release.INFO
        version = info["CFBundleShortVersionString"]
        release.verify_plist(info, version)
        self.assertEqual(len(base64.b64decode(info["SUPublicEDKey"], validate=True)), 32)
        for key, value in (("SURequireSignedFeed", False), ("SUVerifyUpdateBeforeExtraction", False),
                           ("SUAllowsAutomaticUpdates", True), ("SUFeedURL", "https://example.invalid")):
            with self.subTest(key), self.assertRaises(SystemExit):
                release.verify_plist(dict(info, **{key: value}), version)

    def test_stamped_source(self):
        original = release.source.read_sources()
        stamped = release.stamped_sources("9.10.11", original)
        release.verify_plist(plistlib.loads(stamped["Info.plist"]), "9.10.11")
        self.assertIn(b"Vela 9.10.11", stamped["assets/Components.txt"])
        for path in ("README.md", "README.ru.md"):
            self.assertIn(b"badge/source-9.10.11-", stamped[path])
        self.assertEqual(original, release.source.read_sources())

    def test_mach9_notice_in_update_archive(self):
        # Reproduce ditto's layout. Files below the share symlink are only
        # stored inside wine.app. The ZIP reader must not follow any link.
        version = release.INFO["CFBundleShortVersionString"]
        files = release.stamped_sources(version, release.source.read_sources())
        with tempfile.TemporaryDirectory() as tmp, patch.object(release, "DIST", Path(tmp)):
            folder = Path(tmp)
            with ZipFile(folder / release.source_name(version), "w") as src:
                for name, contents in files.items():
                    src.writestr("Vela/" + name, contents)
            root = "Vela.app/Contents/Resources/wine/"
            target = "wine.app/Contents/SharedSupport/wine/share"
            member = root + target + "/licenses/SOURCES.md"
            link = ZipInfo(root + "share")
            link.create_system = 3
            link.external_attr = 0o120777 << 16
            notice = folder / "Mach9-SOURCES.md"
            notice.write_bytes(b"upstream notice")
            for path in (member, root + "share/licenses/SOURCES.md"):
                with ZipFile(folder / release.app_name(version), "w") as app:
                    app.writestr("Vela.app/Contents/Info.plist", files["Info.plist"])
                    app.writestr(link, target)
                    app.writestr(path, b"upstream notice")
                if path == member:
                    release.verify_archives(version)
                    notice.write_bytes(b"modified")
                    with self.assertRaisesRegex(SystemExit, "Mach9 source notice"):
                        release.verify_archives(version)
                    notice.write_bytes(b"upstream notice")
                else:
                    with self.assertRaisesRegex(SystemExit, "Mach9 source notice"):
                        release.verify_archives(version)

    def test_feed(self):
        fake = base64.b64encode(bytes(64))
        xml = (f'<rss xmlns:sparkle="{release.NAMESPACE[1:-1]}"><channel>'
               f'<sparkle:bundleIdentifier>{release.INFO["CFBundleIdentifier"]}</sparkle:bundleIdentifier>'
               f'<item><sparkle:version>208.1</sparkle:version>'
               f'<sparkle:shortVersionString>{VERSION}</sparkle:shortVersionString>'
               f'<sparkle:minimumSystemVersion>{release.INFO["LSMinimumSystemVersion"]}</sparkle:minimumSystemVersion>'
               f'<enclosure length="123" url="{release.RELEASES}/download/v{VERSION}/{release.app_name(VERSION)}" '
               f'sparkle:edSignature="{fake.decode()}"/></item></channel></rss>').encode()
        signed = xml + b"<!-- sparkle-signatures:\nedSignature: " + fake + b"\nlength: %d\n-->\n" % len(xml)
        self.assertEqual(release.feed_signature(signed), (xml, bytes(64)))
        self.assertEqual(release.feed_item(xml, VERSION, 123), bytes(64))
        for bad in (xml, signed + b"junk", b"x" + signed):
            with self.assertRaises(SystemExit):
                release.feed_signature(bad)
        for old, new in ((b"github.com", b"example.invalid"), (b"208.1", b"208.2"),
                         (b"123", b"125"), (b"Vela-", b"Other-"), (b"arm64", b"x86_64"),
                         (b".zip", b".dmg"), (b"<item>", b"<item><sparkle:channel>beta</sparkle:channel>")):
            with self.subTest(old), self.assertRaises(SystemExit):
                release.feed_item(xml.replace(old, new), VERSION, 123)

    def test_installer_layout(self):
        with tempfile.TemporaryDirectory() as tmp:
            folder = Path(tmp)
            app = folder / "Vela.app"
            app.mkdir()
            executable = app / "Vela"
            executable.write_bytes(b"test")
            executable.chmod(0o755)
            shortcut = folder / "Applications"
            shortcut.symlink_to("/Applications")
            release.check_layout(folder)
            link = app / "Current"
            link.symlink_to("Vela")
            expected = release.bundle_contents(app)
            with patch.object(release.subprocess, "run") as run:
                executable.chmod(0o644)
                with self.assertRaises(SystemExit):
                    release.test_app(app, expected)
                executable.chmod(0o755)
                executable.write_bytes(b"edit")
                with self.assertRaises(SystemExit):
                    release.test_app(app, expected)
                executable.write_bytes(b"test")
                link.unlink()
                link.symlink_to("Other")
                with self.assertRaises(SystemExit):
                    release.test_app(app, expected)
                run.assert_not_called()
            (folder / "unexpected").touch()
            with self.assertRaises(SystemExit):
                release.check_layout(folder)
            (folder / "unexpected").unlink()
            shortcut.unlink()
            shortcut.symlink_to("/Library")
            with self.assertRaises(SystemExit):
                release.check_layout(folder)

    def test_release_assets(self):
        self.assertEqual(release.expected_assets(VERSION),
                         {f"Vela-{VERSION}-macOS-arm64.dmg", f"Vela-{VERSION}-macOS-arm64.zip",
                          f"Vela-{VERSION}-source.zip", "Mach9-SOURCES.md", "appcast.xml"})
        with tempfile.TemporaryDirectory() as tmp, patch.object(release, "DIST", Path(tmp)), \
                patch.dict(os.environ, EVENT, clear=True):
            for name in release.expected_assets(VERSION):
                (release.DIST / name).write_text(name)
            image = release.DIST / release.dmg_name(VERSION)
            sums = release.DIST / "SHA256SUMS"
            sums.write_text(release.checksums(VERSION))
            self.assertIn(f"{EVENT['VELA_DMG_SHA256']}  {image.name}\n", sums.read_text())
            image.write_bytes(b"different installer")
            with self.assertRaisesRegex(SystemExit, "checksum mismatch"):
                release.verify(VERSION)
            sums.write_text(release.checksums(VERSION))
            with self.assertRaisesRegex(SystemExit, "tested DMG"):
                release.verify(VERSION)
            image.unlink()
            with self.assertRaisesRegex(SystemExit, "Unexpected release assets"):
                release.verify(VERSION)

    def test_publishing_guards(self):
        for key, value in (("GITHUB_EVENT_NAME", "push"), ("VELA_MODE", "test"),
                           ("GITHUB_REF", "refs/heads/other"), ("GITHUB_REPOSITORY", "other/fork"),
                           ("VELA_VERSION", "2.8.1\nfoo"), ("GITHUB_SHA", "master"),
                           ("VELA_DMG_SHA256", ""), ("VELA_DMG_SHA256", "invalid")):
            with self.subTest(key), patch.dict(os.environ, dict(EVENT, **{key: value}), clear=True), \
                    patch.object(publish, "api") as api, self.assertRaises(SystemExit):
                try:
                    publish.publish()
                finally:
                    api.assert_not_called()

    def simulated_publish(self, directory, mismatch):
        names = release.expected_assets(VERSION) | {"SHA256SUMS"}
        for name in names:
            (directory / name).write_text(name)
        changes = []
        tag = f"v{VERSION}"

        def api(path, *args):
            if path == "releases":
                self.assertIn("draft=true", args)
                body = next(value for value in args if value.startswith("body="))
                self.assertIn(f"/download/{tag}/{release.dmg_name(VERSION)}", body)
                self.assertIn("Check for Updates", body)
                changes.append("draft")
                return {"id": 1}
            if path == "releases/1":
                if args:
                    self.assertIn("make_latest=true", args)
                    self.assertIn("draft=false", args)
                    changes.append("latest")
                    return {}
                assets = [{"name": n, "state": "uploaded", "digest": "sha256:" + publish.digest(directory / n)}
                          for n in names]
                if mismatch:
                    assets[-1]["digest"] = "mismatch"
                return {"draft": True, "prerelease": False, "tag_name": tag, "target_commitish": SHA,
                        "assets": assets}
            if path == "releases/latest":
                return {"id": 1}
            if path.startswith("git/ref/"):
                return {"object": {"sha": SHA}}
            if path.startswith(("git/matching-refs/", "releases?")):
                return []
            self.fail(path)

        def upload(*args):
            self.assertEqual(args[:3], ("release", "upload", tag))
            self.assertEqual({Path(p).name for p in args[3:]}, names)
            changes.append("upload")

        with patch.dict(os.environ, EVENT, clear=True), patch.object(publish, "api", api), \
                patch.object(publish, "gh", upload), patch.object(publish, "DIST", directory), \
                patch("builtins.print"):
            if mismatch:
                with self.assertRaises(SystemExit):
                    publish.publish()
            else:
                publish.publish()
        self.assertEqual(changes, ["draft", "upload"] if mismatch else ["draft", "upload", "latest"])

    def test_publishing_sequence(self):
        with tempfile.TemporaryDirectory() as tmp:
            self.simulated_publish(Path(tmp), True)
            self.simulated_publish(Path(tmp), False)


if __name__ == "__main__":
    unittest.main()
