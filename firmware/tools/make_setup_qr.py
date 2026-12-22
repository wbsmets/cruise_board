#!/usr/bin/env python3
"""Regenerate cruise_board/setup_qr.h, the QR code on the Wi-Fi setup screen.

Scanning it with a phone camera offers to join the setup network.
Run again whenever SETUP_AP_NAME changes:

    python3 firmware/tools/make_setup_qr.py "CruiseDeck Setup"

Needs: pip install segno
"""
import os
import sys

import segno

name = sys.argv[1] if len(sys.argv) > 1 else "CruiseDeck Setup"
out = sys.argv[2] if len(sys.argv) > 2 else os.path.join(
    os.path.dirname(__file__), "..", "cruise_board", "setup_qr.h")

payload = f"WIFI:T:nopass;S:{name};;"
qr = segno.make(payload, error="m", micro=False)
rows = ["".join("1" if dark else "0" for dark in row) for row in qr.matrix]

with open(out, "w") as f:
    f.write(f"// QR code for joining the setup network (generated from: {payload})\n")
    f.write("// Each string is one row of modules, '1' = dark. Regenerate if SETUP_AP_NAME changes:\n")
    f.write(f'//   python3 firmware/tools/make_setup_qr.py "{name}"\n')
    f.write("#pragma once\n")
    f.write(f"#define SETUP_QR_SIZE {len(rows)}\n")
    f.write("static const char *const SETUP_QR[SETUP_QR_SIZE] = {\n")
    for r in rows:
        f.write(f'    "{r}",\n')
    f.write("};\n")
print(f"{out}: {len(rows)} x {len(rows)} modules for {payload!r}")
