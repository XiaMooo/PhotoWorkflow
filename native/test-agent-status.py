#!/usr/bin/env python3
"""CI stand-in for the Tauri --agent-files status endpoint only."""
import json
import os
import sys
from pathlib import Path

assert sys.argv[1:] == ["--agent-files"]
access = Path(os.environ["XDG_DATA_HOME"]) / "app.spektralab.desktop/Agents/access.json"
for line in sys.stdin:
    req = json.loads(line)
    assert req["method"] == "status"
    enabled = access.exists() and json.loads(access.read_text())["enabled"] is True
    print(json.dumps(dict(id=req["id"], ok=True, result=dict(enabled=enabled))), flush=True)
