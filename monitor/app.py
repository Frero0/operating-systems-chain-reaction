#!/usr/bin/env python3
"""Cross-platform desktop entry point for the chain-reaction monitor."""

from __future__ import annotations

import argparse
import signal
import sys
from pathlib import Path

from PySide6.QtCore import Qt
from PySide6.QtGui import QFontDatabase
from PySide6.QtWidgets import QApplication

from state_reader import StateReader
from widgets.main_window import MonitorWindow


def arguments() -> argparse.Namespace:
    project_root = Path(__file__).resolve().parent.parent
    parser = argparse.ArgumentParser(description="Open the native chain-reaction monitor.")
    parser.add_argument(
        "--state-path",
        type=Path,
        default=project_root / "runtime" / "state.json",
        help="path to the JSON snapshot written by master",
    )
    return parser.parse_args()


def main() -> int:
    options = arguments()
    QApplication.setHighDpiScaleFactorRoundingPolicy(
        Qt.HighDpiScaleFactorRoundingPolicy.PassThrough
    )
    application = QApplication(sys.argv)
    application.setApplicationName("Chain Reaction Monitor")
    application.setApplicationDisplayName("Chain Reaction Monitor")
    application.setOrganizationName("Operating Systems Project")
    application.setFont(QFontDatabase.systemFont(QFontDatabase.SystemFont.GeneralFont))
    signal.signal(signal.SIGINT, lambda _signal, _frame: application.quit())

    reader = StateReader(options.state_path.resolve())
    window = MonitorWindow(reader)
    window.show()
    window.raise_()
    window.activateWindow()
    reader.start()
    return application.exec()


if __name__ == "__main__":
    raise SystemExit(main())
