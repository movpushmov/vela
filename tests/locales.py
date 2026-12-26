"""Test first launch, live switching, relaunch and standalone reports via Vela Lab."""
from pathlib import Path
import json
import os
import re
import subprocess

app = Path("build/Vela Lab.app/Contents/MacOS/Vela")
lab = Path("build/LocaleLab")
lab.mkdir(exist_ok=True)
root = lab / "Library/Application Support/Vela"
root.mkdir(parents=True, exist_ok=True)
library = root / "Library-v2.json"
preference = lab / "Language.txt"
if preference.is_file():
    preference.unlink()
g = dict(id="frames", name="Играть & Save", path=str(Path("build/Lab/Vela Frames.exe").resolve()),
         bottleID="lab", engine="По профилю", renderer="По профилю", profile="Авто",
         sourceLabel="Другой источник", measure=True, meta=dict(bits=64, api=11, valid=True))
b = dict(id="lab", name="Lab", path=str(root.resolve() / "Bottles/Staging"), wine="bundled")
library.write_text(json.dumps(dict(games=[g], bottles=[b], selected="frames", syncStores=False)))
original = library.read_bytes()

for preferred, system, initial, start, mode, target in (
    ("de-DE,ru-RU,en-GB", "ru", "auto", "ru", "en", "en"),
    ("ru", "ru", "en", "en", "ru", "ru"),
    ("en_GB,ru", "en", "ru", "ru", "auto", "en"),
    ("fr-CA", "en", "auto", "en", "auto", "en"),
    ("ru-RU", "ru", "auto", "ru", "auto", "ru"),
):
    env = dict(os.environ, VELA_TEST_LANGUAGES=preferred, TEST_SYSTEM=system, TEST_INITIAL=initial,
               TEST_START=start, TEST_MODE=mode, TEST_TARGET=target)
    reports = lab / "Library/Logs/Vela/test-trace/Reports"
    previous = set(reports.glob("*/Report.html"))
    subprocess.run([str(app), "--check-views", "--check-locale"], env=env, timeout=20, check=True)
    assert library.read_bytes() == original and preference.read_text() == mode
    new = set(reports.glob("*/Report.html")) - previous
    assert len(new) == 1
    html = new.pop().read_text()
    assert "__VELA_" not in html and "Test </script>" not in html
    labels = json.loads(re.search(r"const locale=(.*?),msg=key=>", html).group(1))
    assert labels["lang"] == target
    assert labels["strings"]["report.avg"] == ("Average FPS" if target == "en" else "Средний FPS")
    print(f"{preferred} / {initial} → {mode} ({target}): UI, menu, HUD, report and library OK", flush=True)
