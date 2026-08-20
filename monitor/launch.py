#!/usr/bin/env python3
"""Create an isolated Qt environment when needed, then open the monitor."""

from __future__ import annotations

import importlib.util
import os
import subprocess
import sys
import venv
from pathlib import Path


MONITOR_ROOT = Path(__file__).resolve().parent
PROJECT_ROOT = MONITOR_ROOT.parent
ENVIRONMENT_ROOT = PROJECT_ROOT / ".venv-monitor"


def environment_python() -> Path:
    if os.name == "nt":
        return ENVIRONMENT_ROOT / "Scripts" / "python.exe"
    return ENVIRONMENT_ROOT / "bin" / "python"


def ensure_environment() -> Path:
    if importlib.util.find_spec("PySide6") is not None:
        return Path(sys.executable)

    python = environment_python()
    if not python.exists():
        print("Creating the isolated monitor environment…", flush=True)
        venv.EnvBuilder(with_pip=True).create(ENVIRONMENT_ROOT)
    probe = subprocess.run(
        [str(python), "-c", "import PySide6"],
        stdout=subprocess.DEVNULL,
        stderr=subprocess.DEVNULL,
        check=False,
    )
    if probe.returncode != 0:
        print("Installing the Qt desktop dependency…", flush=True)
        subprocess.run(
            [str(python), "-m", "pip", "install", "-r", str(MONITOR_ROOT / "requirements.txt")],
            check=True,
        )
    return python


def main() -> None:
    python = ensure_environment()
    arguments = [str(python), str(MONITOR_ROOT / "app.py"), *sys.argv[1:]]
    os.execv(str(python), arguments)


if __name__ == "__main__":
    main()
