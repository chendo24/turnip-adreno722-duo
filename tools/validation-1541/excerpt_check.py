#!/usr/bin/env python3
# SPDX-License-Identifier: MIT
"""Check launcher selection and bounded driver records independently."""

from pathlib import Path
import runpy

clean = runpy.run_path(str(Path(__file__).resolve().parents[1] / "duo-logs" / "extract.py"))["clean"]
start = "[nxlaunch] env DM_VK_DRIVER=/private/app/gpu_drivers/Turnip_Duo_v"
for version in ("15.2", "15.2.1", "15.3", "15.4", "15.4.1"):
    assert clean(start + version + "\r\n") == "[Peanuts] selected=" + version
    for event in ("queue", "sample", "cp"):
        record = f"[TurnipDuo] v={version} t_ms=10 event={event} ctx=25"
        assert clean(record + " /private/game.bin title=sensitive") == record
for version in ("15.4.10", "15.4.1-secret", "15.4.1/secret", "15.4-debug", "15x4"):
    assert clean(start + version) is None
    assert clean(f"[TurnipDuo] v={version} t_ms=10 event=sample") is None
assert clean("[TurnipDuo] v=15.4.1 t_ms=10 event=unknown") is None
print("PASS 15.4 and 15.4.1 log versions, private text and unrelated versions")
