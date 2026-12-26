"""Verify an isolated Texture Lab host without running any Windows software."""
from pathlib import Path
import json
import plistlib
import shutil
import subprocess
import sys
import tempfile

if len(sys.argv) not in (2, 3) or sys.argv[2:] not in ([], ["--require-model"]):
    raise SystemExit("Usage: python3 tests/texture_profiles.py App.app [--require-model]")
source = Path(sys.argv[1]).resolve(strict=True)
info = plistlib.loads((source / "Contents/Info.plist").read_bytes())
assert info["CFBundleIdentifier"] == "local.vela.texturelab"
assert info.get("SUEnableAutomaticChecks") is False
assert not set(info).intersection({"CFBundleDocumentTypes", "CFBundleURLTypes", "NSServices"})
with tempfile.TemporaryDirectory() as folder:
    trial = Path(folder).resolve()
    app = trial / "Test.app"
    # Copy only the planning host and resources. No renderer or Wine is executed.
    shutil.copytree(source, app, symlinks=True, ignore=shutil.ignore_patterns("wine"))
    res = app / "Contents/Resources"
    root = trial / "Test Data/Library/Application Support/Vela"
    games = root / "Games/Test"
    games.mkdir(parents=True)
    path = root / "Library-v2.json"
    rules = root / "Compatibility.json"
    exe = games / "PrototypeF.EXE"
    helper = res / "VelaRun.exe"
    shutil.copyfile(helper, exe)
    bottle = dict(id="lab", name="Lab", wine="bundled", path=str(root / "Bottles/Metal"))
    card = dict(id="fixture", name="Fixture", path=str(exe), bottleID="lab", profile="Авто",
                engine="По профилю", renderer="По профилю", autoSetup=True, measure=False,
                meta=dict(bits=32, api=0, unity=False))
    state = dict(games=[card], bottles=[bottle], selected=card["id"], syncStores=False)
    def audit():
        path.write_text(json.dumps(state))
        before = path.read_bytes()
        raw = subprocess.check_output([app / "Contents/MacOS/Vela", "--audit"],
                                      text=True, timeout=30)
        assert path.read_bytes() == before
        plan = json.loads(raw.splitlines()[-1])
        assert not plan.get("companions")
        return plan

    def ordinary(plan):
        assert not {"VELA_TEXTURE_DIR", "WINEDLLPATH"}.intersection(plan["env"])
        assert ";d3d9=n" not in plan["env"].get("WINEDLLOVERRIDES", "")

    spec = audit()
    assert spec["backend"] == "mtld3d"
    assert spec["prefix"] == str(root / "Bottles/Prototype")
    assert spec["args"] == [str(helper), "4", "display", exe.name]
    assert spec["windows"] == "win7" and spec["env"]["WINEMSYNC"] == "1"
    with_model = "VELA_TEXTURE_DIR" in spec["env"]
    if "--require-model" in sys.argv:
        assert with_model, "Apple image model not ready"
    if with_model:
        assert spec["env"]["VELA_TEXTURE_DIR"] == str(root / "TextureLab/fixture")
        assert spec["env"]["WINEDLLPATH"] == str(res / "TextureLayer")
        assert spec["env"]["WINEDLLOVERRIDES"].endswith(";d3d9=n")
    else:
        ordinary(spec)
    assert not (root / "TextureLab").exists() and not (root / "Bottles").exists()
    for prop in (dict(engine="Wine Staging"), dict(isolated=True),
                 dict(renderer="OpenGL"), dict(meta=dict(bits=64, api=9)),
                 dict(meta=dict(bits=32, api=11))):
        state["games"] = [dict(card, **prop)]
        ordinary(audit())
    state["games"] = [card]
    # A card with stale 32-bit metadata must never attach the 32-bit layer to a 64-bit PE.
    shutil.copyfile(res / "VelaSetup.exe", exe)
    ordinary(audit())
    shutil.copyfile(helper, exe)
    for alt in [trial / exe.name, root / "GamesOld" / exe.name, games / "unknown.exe"]:
        alt.parent.mkdir(exist_ok=True)
        shutil.copyfile(helper, alt)
        state["games"] = [dict(card, path=str(alt))]
        ordinary(audit())
    for aid, matched in [("10150", True), ("10180", False), ("123", False)]:
        ref = dict(source="Steam", appID=aid, available=True)
        state["games"] = [dict(card, store=ref)]
        plan = audit()
        ordinary(plan)
        assert (plan["backend"] == "mtld3d") == matched
        assert plan["args"][-2:] == ["-applaunch", aid]
        assert "profilePrefix" not in plan and "WINENCPU" not in plan["env"]
    state["games"] = [card]
    opts = dict(exe=exe.name, engine="staging", api=9)
    rules.write_text(json.dumps(dict(version=1, rules=[opts])))
    overridden = audit()
    ordinary(overridden)
    assert overridden["backend"] == "WineD3D" and overridden["args"] == [str(exe)]
    rules.write_text(json.dumps(dict(version=1, rules=[dict(opts, command="invalid")])))
    assert audit() == spec
    print("Profile selection, app ID, overrides, manual fallback, PE and path checks passed.",
          "Image model ready." if with_model else "No-model fallback verified.")
