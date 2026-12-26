import json
from pathlib import Path
p = Path("build/Lab/Library")
v = json.loads((p/"Application Support/Vela/Library-v2.json").read_text())
assert v["games"][0]["fpsLimit"] == 0
assert v["games"][0]["nativePanels"] is True
f = max((p/"Logs/Vela/test-trace/Reports").glob("*/Report.json"))
r = json.loads(f.read_bytes())
assert float(r["summary"]["fps"]) == 60 and r["summary"]["count"] == 240
assert r["summary"]["peakMS"] == 34 and r["summary"]["seconds"] == 4
h = f.with_suffix(".html").read_text()
assert "__VELA_REPORT__" not in h and "Test </script>" not in h
print("Verified saved preferences and standalone reports")
