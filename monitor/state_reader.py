"""Periodic reader for the master's atomically replaced JSON snapshot."""

from __future__ import annotations

import json
from pathlib import Path

from PySide6.QtCore import QObject, Qt, QTimer, Signal

from simulation_state import SimulationState


class StateReader(QObject):
    state_changed = Signal(object)
    connection_changed = Signal(str)

    def __init__(self, state_path: Path, interval_ms: int = 400) -> None:
        super().__init__()
        self._state_path = state_path
        self._last_payload: bytes | None = None
        self._timer = QTimer(self)
        self._timer.setInterval(interval_ms)
        self._timer.setTimerType(Qt.TimerType.CoarseTimer)
        self._timer.timeout.connect(self.reload)

    def start(self) -> None:
        self.reload()
        self._timer.start()

    def reload(self) -> None:
        try:
            payload = self._state_path.read_bytes()
            if payload == self._last_payload:
                return
            decoded = json.loads(payload)
            if not isinstance(decoded, dict):
                raise ValueError("snapshot root must be an object")
            state = SimulationState.from_dict(decoded)
        except FileNotFoundError:
            self.connection_changed.emit("waiting")
            if self._last_payload is not None:
                self._last_payload = None
                self.state_changed.emit(SimulationState())
            return
        except (OSError, json.JSONDecodeError, ValueError) as error:
            self.connection_changed.emit(f"error: {error}")
            return

        self._last_payload = payload
        self.connection_changed.emit("live")
        self.state_changed.emit(state)
