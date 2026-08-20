"""Main desktop window and its operational metric surfaces."""

from __future__ import annotations

from PySide6.QtCore import Qt
from PySide6.QtGui import QColor, QFont, QFontDatabase
from PySide6.QtWidgets import (
    QFrame,
    QHBoxLayout,
    QLabel,
    QMainWindow,
    QProgressBar,
    QSizePolicy,
    QVBoxLayout,
    QWidget,
)

from simulation_state import SimulationState
from state_reader import StateReader
from theme import ACTIVE, APPLICATION_STYLE, PRIMARY, SECONDARY, accent_color
from widgets.reactor import ReactorWidget


def separator(vertical: bool = False) -> QFrame:
    line = QFrame()
    line.setProperty("separator", True)
    line.setFrameShape(QFrame.Shape.VLine if vertical else QFrame.Shape.HLine)
    line.setFixedWidth(1) if vertical else line.setFixedHeight(1)
    return line


def label(text: str = "", *, muted: bool = False, eyebrow: bool = False, value: bool = False) -> QLabel:
    widget = QLabel(text)
    widget.setProperty("muted", muted)
    widget.setProperty("eyebrow", eyebrow)
    widget.setProperty("value", value)
    return widget


class MetricRow(QWidget):
    def __init__(self, title: str, primary: bool = False) -> None:
        super().__init__()
        self._primary = primary
        layout = QHBoxLayout(self)
        layout.setContentsMargins(0, 17 if not primary else 20, 0, 17 if not primary else 24)
        title_label = label(title, muted=not primary)
        title_label.setStyleSheet(f"font-size: {12 if primary else 11}px; font-weight: {600 if primary else 400};")
        self.value = label("0", value=True)
        self.value.setAlignment(Qt.AlignmentFlag.AlignRight | Qt.AlignmentFlag.AlignVCenter)
        self.value.setStyleSheet(
            f"font-size: {46 if primary else 21}px; font-weight: 500; color: #F2F6EF;"
        )
        layout.addWidget(title_label)
        layout.addStretch()
        layout.addWidget(self.value)

    def set_value(self, value: int, accent: QColor | None = None) -> None:
        self.value.setText(f"{value:,}")
        color = accent.name() if self._primary and accent is not None else PRIMARY.name()
        self.value.setStyleSheet(
            f"font-size: {46 if self._primary else 21}px; font-weight: 500; color: {color};"
        )


class BalanceGauge(QWidget):
    def __init__(self, title: str) -> None:
        super().__init__()
        layout = QVBoxLayout(self)
        layout.setContentsMargins(0, 0, 0, 0)
        layout.setSpacing(8)
        heading = QHBoxLayout()
        title_label = label(title, muted=True)
        title_label.setStyleSheet("font-size: 10px;")
        self.value_label = label("0%", value=True)
        self.value_label.setStyleSheet("font-size: 10px;")
        heading.addWidget(title_label)
        heading.addStretch()
        heading.addWidget(self.value_label)
        self.progress = QProgressBar()
        self.progress.setRange(0, 100)
        self.progress.setTextVisible(False)
        self.progress.setFixedHeight(2)
        layout.addLayout(heading)
        layout.addWidget(self.progress)
        self.set_value(0, QColor(ACTIVE))

    def set_value(self, value: int, accent: QColor) -> None:
        self.value_label.setText(f"{value}%")
        self.progress.setValue(max(0, min(value, 100)))
        self.progress.setStyleSheet(
            "QProgressBar { background: rgba(255,255,255,28); border: 0; }"
            f"QProgressBar::chunk {{ background: {accent.name()}; border: 0; }}"
        )


class MetricsRail(QWidget):
    def __init__(self) -> None:
        super().__init__()
        self.setObjectName("metricsRail")
        self.setFixedWidth(310)
        layout = QVBoxLayout(self)
        layout.setContentsMargins(28, 28, 28, 25)
        layout.setSpacing(0)

        heading = QHBoxLayout()
        heading.addWidget(label("PROCESS TOPOLOGY", eyebrow=True))
        heading.addStretch()
        self.live_label = label("NO DATA", value=True)
        self.live_label.setStyleSheet("font-size: 9px; font-weight: 700;")
        heading.addWidget(self.live_label)
        layout.addLayout(heading)
        layout.addSpacing(20)

        self.active_atoms = MetricRow("Active atoms", primary=True)
        self.fissions = MetricRow("Total fissions")
        self.activations = MetricRow("Activations")
        self.waste = MetricRow("Waste atoms")
        for row in (self.active_atoms, self.fissions, self.activations, self.waste):
            layout.addWidget(separator())
            layout.addWidget(row)

        layout.addStretch(1)
        layout.addWidget(separator())
        layout.addSpacing(20)

        inhibitor_heading = QHBoxLayout()
        inhibitor_title = label("Adaptive inhibitor")
        inhibitor_title.setStyleSheet("font-size: 11px; font-weight: 600;")
        self.adjustments = label("0 adjustments", muted=True)
        self.adjustments.setStyleSheet("font-size: 9px;")
        inhibitor_heading.addWidget(inhibitor_title)
        inhibitor_heading.addStretch()
        inhibitor_heading.addWidget(self.adjustments)
        layout.addLayout(inhibitor_heading)
        layout.addSpacing(20)

        self.block_gauge = BalanceGauge("Split reduction")
        self.absorb_gauge = BalanceGauge("Energy absorption")
        layout.addWidget(self.block_gauge)
        layout.addSpacing(15)
        layout.addWidget(self.absorb_gauge)
        layout.addSpacing(18)

        blocked_row = QHBoxLayout()
        blocked_row.addWidget(label("Blocked fissions", muted=True))
        blocked_row.addStretch()
        self.blocked = label("0", value=True)
        blocked_row.addWidget(self.blocked)
        layout.addLayout(blocked_row)

    def update_state(self, state: SimulationState, connected: bool) -> None:
        accent = accent_color(state.status, state.inhibitor.enabled)
        if not connected:
            live_text = "NO DATA"
        elif state.has_ended:
            live_text = "FINAL SNAPSHOT"
        else:
            live_text = "IPC LIVE"
        self.live_label.setText(live_text)
        self.live_label.setStyleSheet(f"font-size: 9px; font-weight: 700; color: {accent.name()};")
        self.active_atoms.set_value(state.active_atoms, accent)
        self.fissions.set_value(state.totals.fissions)
        self.activations.set_value(state.totals.activations)
        self.waste.set_value(state.totals.waste)
        self.adjustments.setText(f"{state.inhibitor.adjustments} adjustments")
        self.block_gauge.set_value(state.inhibitor.block_percent, accent)
        self.absorb_gauge.set_value(state.inhibitor.absorb_percent, accent)
        self.blocked.setText(f"{state.totals.blocked:,}")


class IntervalValue(QWidget):
    def __init__(self, title: str, prefix: str) -> None:
        super().__init__()
        self._prefix = prefix
        layout = QVBoxLayout(self)
        layout.setContentsMargins(20, 0, 10, 0)
        layout.setSpacing(8)
        title_label = label(title, muted=True)
        title_label.setStyleSheet("font-size: 10px;")
        self.value = label(f"{prefix}0", value=True)
        self.value.setStyleSheet("font-size: 15px; font-weight: 600;")
        layout.addStretch()
        layout.addWidget(title_label)
        layout.addWidget(self.value)
        layout.addStretch()

    def set_value(self, value: int) -> None:
        self.value.setText(f"{self._prefix}{value:,}")


class IntervalStrip(QWidget):
    def __init__(self) -> None:
        super().__init__()
        self.setObjectName("intervalStrip")
        self.setFixedHeight(112)
        layout = QHBoxLayout(self)
        layout.setContentsMargins(28, 0, 28, 0)
        layout.setSpacing(0)
        heading = label("LAST SECOND", eyebrow=True)
        heading.setFixedWidth(130)
        layout.addWidget(heading)

        self.fissions = IntervalValue("Fissions", "+")
        self.produced = IntervalValue("Energy produced", "+")
        self.consumed = IntervalValue("Energy consumed", "−")
        self.absorbed = IntervalValue("Energy absorbed", "−")
        for cell in (self.fissions, self.produced, self.consumed, self.absorbed):
            layout.addWidget(separator(vertical=True))
            layout.addWidget(cell, 1)

        layout.addWidget(separator(vertical=True))
        note_container = QWidget()
        note_layout = QHBoxLayout(note_container)
        note_layout.setContentsMargins(20, 0, 0, 0)
        self.note_dot = QLabel("●")
        self.note_dot.setStyleSheet(f"font-size: 9px; color: {ACTIVE.name()};")
        self.note = label("Waiting for the master process.", muted=True)
        self.note.setWordWrap(True)
        self.note.setStyleSheet("font-size: 10px;")
        note_layout.addWidget(self.note_dot)
        note_layout.addWidget(self.note, 1)
        note_container.setFixedWidth(235)
        layout.addWidget(note_container)

    def update_state(self, state: SimulationState) -> None:
        accent = accent_color(state.status, state.inhibitor.enabled)
        self.fissions.set_value(state.last_second.fissions)
        self.produced.set_value(state.last_second.produced)
        self.consumed.set_value(state.last_second.consumed)
        self.absorbed.set_value(state.last_second.absorbed)
        self.note_dot.setStyleSheet(f"font-size: 9px; color: {accent.name()};")
        if state.status in {"waiting", "ready"}:
            message = "Waiting for the master process."
        elif state.has_ended:
            message = f"Simulation stopped because of {state.status}."
        else:
            message = f"{state.last_second.activations} activation messages delivered."
        self.note.setText(message)


class MonitorWindow(QMainWindow):
    def __init__(self, reader: StateReader) -> None:
        super().__init__()
        self._reader = reader
        self._state = SimulationState()
        self._connected = False
        self.setWindowTitle("Chain Reaction Monitor")
        self.setMinimumSize(1040, 700)
        self.resize(1180, 760)
        self.setStyleSheet(APPLICATION_STYLE)

        root = QWidget()
        root.setObjectName("root")
        root_layout = QVBoxLayout(root)
        root_layout.setContentsMargins(0, 0, 0, 0)
        root_layout.setSpacing(0)
        root_layout.addWidget(self._build_header())
        root_layout.addWidget(separator())

        workspace = QWidget()
        workspace_layout = QHBoxLayout(workspace)
        workspace_layout.setContentsMargins(0, 0, 0, 0)
        workspace_layout.setSpacing(0)
        self.reactor = ReactorWidget()
        self.metrics = MetricsRail()
        workspace_layout.addWidget(self.reactor, 1)
        workspace_layout.addWidget(separator(vertical=True))
        workspace_layout.addWidget(self.metrics)
        root_layout.addWidget(workspace, 1)
        root_layout.addWidget(separator())

        self.interval = IntervalStrip()
        root_layout.addWidget(self.interval)
        self.setCentralWidget(root)

        reader.state_changed.connect(self._update_state)
        reader.connection_changed.connect(self._update_connection)

    def _build_header(self) -> QWidget:
        header = QWidget()
        header.setObjectName("header")
        header.setFixedHeight(66)
        layout = QHBoxLayout(header)
        layout.setContentsMargins(28, 0, 28, 0)

        mark = QLabel("◉")
        mark.setStyleSheet(f"color: {ACTIVE.name()}; font-size: 19px;")
        brand = label("CHAIN / REACTION")
        brand.setStyleSheet("font-size: 12px; font-weight: 700; letter-spacing: 2px;")
        layout.addWidget(mark)
        layout.addSpacing(4)
        layout.addWidget(brand)
        layout.addStretch()

        self.status_dot = QLabel("●")
        self.status_dot.setStyleSheet(f"font-size: 10px; color: {ACTIVE.name()};")
        self.status_label = label("WAITING FOR MASTER", value=True)
        self.status_label.setStyleSheet("font-size: 10px; font-weight: 600; letter-spacing: 1px;")
        layout.addWidget(self.status_dot)
        layout.addSpacing(3)
        layout.addWidget(self.status_label)
        layout.addStretch()

        course = label("OPERATING SYSTEMS · LIVE PROCESS MONITOR", muted=True)
        course.setStyleSheet("font-size: 10px;")
        layout.addWidget(course)
        return header

    def _update_connection(self, connection: str) -> None:
        self._connected = connection == "live"
        self._refresh_header()
        self.metrics.update_state(self._state, self._connected)

    def _update_state(self, state: SimulationState) -> None:
        self._state = state
        self.reactor.set_state(state)
        self.metrics.update_state(state, self._connected)
        self.interval.update_state(state)
        self._refresh_header()

    def _refresh_header(self) -> None:
        accent = accent_color(self._state.status, self._state.inhibitor.enabled)
        if not self._connected:
            text = "WAITING FOR MASTER"
        elif self._state.status == "ready":
            text = "READY · WAITING FOR CONSOLE"
        elif self._state.is_running:
            text = "SIMULATION RUNNING"
        else:
            text = f"ENDED · {self._state.status.upper()}"
        self.status_dot.setStyleSheet(f"font-size: 10px; color: {accent.name()};")
        self.status_label.setText(text)
