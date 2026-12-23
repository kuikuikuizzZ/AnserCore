# SPDX-FileCopyrightText: 2026 ECOS Team <ecos-all@ict.ac.cn>
# SPDX-License-Identifier: MulanPSL-2.0

"""Run clang-tidy with each top's real generated include directories."""
from concurrent.futures import ThreadPoolExecutor
import json
import os
from pathlib import Path
import subprocess
import sys

build = Path(sys.argv[1]).resolve()
root = Path(__file__).resolve().parents[1]
inputs = sorted({Path(entry["file"]).resolve() for entry in
                 json.loads((build / "compile_commands.json").read_text())
                 if entry["file"].endswith(".cpp") and
                 Path(entry["file"]).resolve().is_relative_to(root) and
                 (not entry["file"].endswith("/dramsim3.cpp") or
                  "-DEMU_DRAMSIM3" in entry["command"])})


def check(source):
    return subprocess.run([os.environ.get("CLANG_TIDY", "clang-tidy"),
                           "--quiet", "-p", build, source], check=False).returncode


if not inputs:
    raise SystemExit("No C++ compilation commands")
with ThreadPoolExecutor(max_workers=int(sys.argv[2])) as pool:
    failures = sum(code != 0 for code in pool.map(check, inputs))
print(f"Checked {len(inputs)} simulator sources, {failures} failures")
sys.exit(int(failures != 0))
