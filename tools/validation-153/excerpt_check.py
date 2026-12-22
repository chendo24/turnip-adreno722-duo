#!/usr/bin/env python3
# SPDX-License-Identifier: MIT
"""Check that the crash report tool recognizes 15.3 logs and still leaves out private text."""

from pathlib import Path
import runpy

tool = runpy.run_path(str(Path(__file__).resolve().parents[1] / "duo-logs" / "extract.py"))
clean = tool["clean"]
start = "[nxlaunch] env DM_VK_DRIVER=/private/app/gpu_drivers/Turnip_Duo_v"
for version in ("15.2.1", "15.3"):
    line = f"[TurnipDuo] v={version} t_ms=10 event=sample submits=4"
    assert clean(line) == line
    assert clean(line + " /private/game.bin name=private") == line
    assert clean(start + version) == "[Peanuts] selected=" + version
    assert clean(start + version + "-other") is None
assert clean("[TurnipDuo] v=15.31 event=sample") is None
assert clean("[TurnipDuo] v=15.3 event=unknown submits=4") is None
print("PASS 15.3 driver lines, selected driver and omitted text")
