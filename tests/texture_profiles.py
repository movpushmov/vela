"""Verify an isolated Vela MetalFX host without running any Windows software."""
from pathlib import Path
import json
import plistlib
import shutil
import subprocess
import sys
import tempfile

if len(sys.argv)<2 or set(sys.argv[2:]) - {"--require-model", "--require-spatial", "--require-window"}:
    raise SystemExit("Usage: python3 tests/texture_profiles.py App.app [--require-model] [--require-spatial] [--require-window]")
source = Path(sys.argv[1]).resolve(strict=True)
info = plistlib.loads((source / "Contents/Info.plist").read_bytes())
assert info["CFBundleIdentifier"] == "local.vela.metalfx"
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
        assert not {"VELA_TEXTURE_DIR", "WINEDLLPATH", "VELA_TEXTURE_INTERPOLATE", "VELA_TEXTURE_FRAMES_ONLY",
                    "VELA_TEXTURE_FOCUS", "VELA_TEXTURE_GAME"}.intersection(plan["env"])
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
    assert "MTLD3D_CONFIG" not in spec["env"]
    def config(**changes):
        state["games"] = [dict(card, **changes)]
        return audit()["env"].get("MTLD3D_CONFIG")
    def scale(pct):
        return f"render.scale=0.{pct};render.lodBias=true"
    spatial = config(renderScale=75) is not None
    if "--require-spatial" in sys.argv:
        assert spatial, "MetalFX Spatial unavailable"
    driver = res / "TextureLayer/aarch64-unix/winevela.so"
    window = driver.is_file()
    if "--require-window" in sys.argv:
        assert window, "Missing the optional window layer"
    assert "VELA_TEXTURE_FOCUS" not in spec["env"]
    assert config(keepRunning=True) is None
    focus = audit()["env"]
    if window:
        assert focus["VELA_TEXTURE_FOCUS"] == "keep"
        assert focus["VELA_TEXTURE_GAME"] == exe.name.lower()
        assert focus["WINEDLLPATH"] == str(res / "TextureLayer")
        assert "VELA_TEXTURE_INTERPOLATE" not in focus
        # Packaging is optional. A partial driver must not create a hidden window.
        driver.rename(driver.with_suffix(".off"))
        assert "VELA_TEXTURE_FOCUS" not in audit()["env"]
        driver.with_suffix(".off").rename(driver)
    else:
        assert "VELA_TEXTURE_FOCUS" not in focus
    for off in (False, "1", "true", 1, None):
        assert config(keepRunning=off) is None
        assert "VELA_TEXTURE_FOCUS" not in audit()["env"]
        assert config(frameGeneration=off) is None
        assert "VELA_TEXTURE_INTERPOLATE" not in audit()["env"]
    state["games"] = [dict(card, frameGeneration=True, keepRunning=True)]
    gen = audit()["env"]
    assert gen["VELA_TEXTURE_INTERPOLATE"]=="1"
    assert ("VELA_TEXTURE_FOCUS" in gen) == window
    assert ("VELA_TEXTURE_FRAMES_ONLY" in gen) != with_model
    assert gen["MTLD3D_CONFIG"]=="present.maxFrameLatency=2"
    assert config(frameAdaptive=True) is None
    assert "VELA_TEXTURE_INTERPOLATE" not in audit()["env"]
    for mode in (False,"1",True,1,None):
        assert config(frameGeneration=True,frameAdaptive=mode)=="present.maxFrameLatency=2"
        assert audit()["env"]["VELA_TEXTURE_INTERPOLATE"]==("2" if mode is True else "1")
    expected = (";" + scale(85)) if spatial else ""
    assert config(renderScale=85, frameGeneration=True, profile="Вручную", fpsLimit=90,
                  autoSetup=False)=="present.maxFps=90"+expected+";present.maxFrameLatency=2"
    assert config(renderScale=85,frameGeneration=True,frameAdaptive=True,profile="Вручную",
                  fpsLimit=90,autoSetup=False)=="present.maxFps=90"+expected+";present.maxFrameLatency=2"
    assert audit()["env"]["VELA_TEXTURE_INTERPOLATE"]=="2"
    for pct in (100, 0, -50, 49, 90, 125, None, True, "75;present.maxFps=10"):
        assert config(renderScale=pct) is None
    for pct in (85, 75, 50):
        assert config(renderScale=pct) == (scale(pct) if spatial else None)
        capped = config(renderScale=pct, profile="Вручную", fpsLimit=90, autoSetup=False)
        assert capped == "present.maxFps=90" + (";" + scale(pct) if spatial else "")
    assert config(renderScale=100, profile="Вручную", fpsLimit=90) == "present.maxFps=90"
    for invalid in (dict(engine="Wine Staging"), dict(renderer="OpenGL"),
                    dict(meta=dict(bits=32, api=11)),dict(meta=dict(bits=64,api=9)),
                    dict(meta=dict(bits=32,api=9,installer=True))):
        assert config(renderScale=85, **invalid) is None
    # A local D3D9 game without a database entry can request scaling
    # without inheriting the optional texture driver or a game profile.
    for name, allowed in (("fixture.exe", True), ("steam.exe", False),
                          ("EpicGamesLauncher.exe", False), ("setup.exe", False)):
        candidate = games / name
        shutil.copyfile(helper, candidate)
        state["games"] = [dict(card, path=str(candidate), keepRunning=True, frameGeneration=True, renderScale=75, meta=dict(bits=32, api=9))]
        ordinary_plan = audit()
        ordinary(ordinary_plan)
        assert ordinary_plan["env"].get("MTLD3D_CONFIG") == (scale(75) if spatial and allowed else None)
    state["games"] = [card]
    for prop in (dict(engine="Wine Staging"), dict(isolated=True),
                 dict(renderer="OpenGL"), dict(meta=dict(bits=64, api=9)),
                 dict(meta=dict(bits=32, api=11))):
        state["games"] = [dict(card, keepRunning=True, frameGeneration=True, **prop)]
        ordinary(audit())
    state["games"] = [card]
    # A card with stale 32-bit metadata must never attach the 32-bit layer to a 64-bit PE.
    shutil.copyfile(res / "VelaSetup.exe", exe)
    ordinary(audit())
    shutil.copyfile(helper, exe)
    for alt in [trial / exe.name, root / "GamesOld" / exe.name, games / "unknown.exe"]:
        alt.parent.mkdir(exist_ok=True)
        shutil.copyfile(helper, alt)
        state["games"] = [dict(card, frameGeneration=True, path=str(alt))]
        ordinary(audit())
    for aid, matched in [("10150", True), ("10180", False), ("123", False)]:
        ref = dict(source="Steam", appID=aid, available=True)
        state["games"] = [dict(card, keepRunning=True, frameGeneration=True, store=ref, renderScale=75)]
        plan = audit()
        ordinary(plan)
        assert "MTLD3D_CONFIG" not in plan["env"]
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
