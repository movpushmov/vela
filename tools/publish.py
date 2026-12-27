"""Publish only an explicit workflow dispatch. Never edit an existing release."""
import json
import os
import re
import subprocess

from deps import digest
from releases import DIST, REPO, RELEASES, VERSION, choose_version, dmg_name, expected_assets, require


def gh(*args):
    return subprocess.check_output(["gh", *args, "--repo", REPO], text=True).strip()


def api(endpoint, *params):
    result = subprocess.check_output(["gh", "api", f"repos/{REPO}/{endpoint}", *params], text=True)
    return json.loads(result)


def check_request(env):
    for name, value in (("GITHUB_EVENT_NAME", "workflow_dispatch"), ("GITHUB_REPOSITORY", REPO),
                        ("GITHUB_REF", "refs/heads/master"), ("VELA_MODE", "publish")):
        require(env.get(name) == value, "Publishing requires an explicit dispatch on master")
    version = env["VELA_VERSION"]
    require(VERSION.fullmatch(version) and re.fullmatch("[0-9a-f]{40}", env["GITHUB_SHA"]),
            "Invalid release parameters")
    require(re.fullmatch("[0-9a-f]{64}", env.get("VELA_DMG_SHA256", "")),
            "Missing verified installer digest")
    return version


def check_draft(release, tag, sha, expected):
    require(release["tag_name"] == tag and release["target_commitish"] == sha and
            release["draft"] and not release["prerelease"], "Unexpected release state")
    files = release["assets"]
    require(len(files) == len(expected) and
            {item["name"]: item["digest"] for item in files if item["state"] == "uploaded"} == expected,
            "Draft asset verification failed. Nothing was published.")


def publish():
    version = check_request(os.environ)
    tag = f"v{version}"
    sha = os.environ["GITHUB_SHA"]
    require(api("git/ref/heads/master")["object"]["sha"] == sha,
            "Master changed during the build. Run the workflow again.")
    refs = api("git/matching-refs/tags/v")
    choose_version(version, [item["ref"].removeprefix("refs/tags/") for item in refs], version)
    existing = api("releases?per_page=100")
    require(all(release["tag_name"] != tag for release in existing),
            "This version already has a draft or release. Review it before proceeding.")
    paths = sorted(DIST / name for name in expected_assets(version) | {"SHA256SUMS"})
    checksums = {path.name: "sha256:" + digest(path) for path in paths}
    require(checksums[dmg_name(version)] == "sha256:" + os.environ["VELA_DMG_SHA256"],
            "Installer changed after verification")
    notes = (f"**[Download Vela for Apple silicon]({RELEASES}/download/{tag}/{dmg_name(version)})** "
             "· macOS 27 or later\n\n"
             "Open the DMG, drag **Vela** to **Applications**, then eject the disk image. "
             "If you already have Vela, choose **Vela → Check for Updates…**. "
             "Sparkle downloads and verifies the macOS arm64 ZIP.\n\n"
             "This build uses ad hoc signing and has no Apple notarization. "
             f"[Third-party notices](https://github.com/{REPO}/blob/{tag}/THIRD_PARTY.md).")
    # An interrupted upload must never become the feed seen by existing clients.
    draft = api("releases", "--method", "POST", "-f", f"tag_name={tag}", "-f",
                f"target_commitish={sha}", "-f", f"name=Vela {version}", "-f", f"body={notes}",
                "-F", "draft=true", "-F", "prerelease=false", "-F", "generate_release_notes=true")
    resource = f"releases/{draft['id']}"
    gh("release", "upload", tag, *map(str, paths))
    check_draft(api(resource), tag, sha, checksums)
    require(api("git/ref/heads/master")["object"]["sha"] == sha, "Master changed. Review the draft.")
    require(not any(item["ref"] == f"refs/tags/{tag}" for item in api(f"git/matching-refs/tags/{tag}")),
            "Tag appeared while uploading. Review the draft.")
    api(resource, "--method", "PATCH", "-F", "draft=false", "-f", "make_latest=true")
    require(api("releases/latest")["id"] == draft["id"] and
            api(f"git/ref/tags/{tag}")["object"]["sha"] == sha,
            "Release published. Verify the latest release and tag on GitHub.")
    print(f"{RELEASES}/tag/{tag}")


if __name__ == "__main__":
    publish()
