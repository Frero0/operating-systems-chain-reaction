"""Animated reactor visualization rendered with QPainter."""

from __future__ import annotations

import math
import random
import time
from dataclasses import dataclass

from PySide6.QtCore import QPointF, QRectF, Qt, QTimer
from PySide6.QtGui import QColor, QFont, QFontDatabase, QLinearGradient, QPainter, QPen, QRadialGradient
from PySide6.QtWidgets import QWidget

from simulation_state import SimulationState
from theme import ACTIVE, BACKGROUND, LINE, PRIMARY, SECONDARY, accent_color


@dataclass
class Particle:
    orbit: int
    phase: float
    speed: float
    size: float
    drift: float


class ReactorWidget(QWidget):
    def __init__(self, parent: QWidget | None = None) -> None:
        super().__init__(parent)
        self.setMinimumSize(620, 470)
        self._state = SimulationState()
        self._particles: list[Particle] = []
        self._clock_origin = time.monotonic()
        self._animation = QTimer(self)
        self._animation.setInterval(16)
        self._animation.setTimerType(Qt.TimerType.PreciseTimer)
        self._animation.timeout.connect(self.update)
        self._animation.start()
        self._sync_particles()

    def set_state(self, state: SimulationState) -> None:
        self._state = state
        self._sync_particles()
        self.update()

    def _sync_particles(self) -> None:
        visible_count = min(max(self._state.active_atoms, 5), 110)
        generator = random.Random(0x534F + visible_count)
        self._particles = [
            Particle(
                orbit=index % 4,
                phase=generator.random() * math.tau,
                speed=(0.055 + generator.random() * 0.04) * (-1 if index % 2 else 1),
                size=1.6 + generator.random() * 2.7,
                drift=generator.random() * math.tau,
            )
            for index in range(visible_count)
        ]

    def paintEvent(self, event: object) -> None:  # noqa: N802 - Qt API
        del event
        painter = QPainter(self)
        painter.setRenderHint(QPainter.RenderHint.Antialiasing)
        painter.fillRect(self.rect(), BACKGROUND)
        self._draw_background(painter)
        self._draw_orbits(painter)
        self._draw_particles(painter)
        self._draw_energy_core(painter)
        self._draw_labels(painter)
        painter.end()

    def _draw_background(self, painter: QPainter) -> None:
        accent = accent_color(self._state.status, self._state.inhibitor.enabled)
        gradient = QRadialGradient(self.rect().center(), self.width() * 0.58)
        glow = QColor(accent)
        glow.setAlpha(18)
        gradient.setColorAt(0, glow)
        gradient.setColorAt(0.48, QColor(BACKGROUND))
        gradient.setColorAt(1, QColor(BACKGROUND))
        painter.fillRect(self.rect(), gradient)

        edge = QLinearGradient(0, 0, 0, self.height())
        edge.setColorAt(0, QColor(255, 255, 255, 5))
        edge.setColorAt(0.5, QColor(255, 255, 255, 0))
        edge.setColorAt(1, QColor(0, 0, 0, 38))
        painter.fillRect(self.rect(), edge)

    def _draw_orbits(self, painter: QPainter) -> None:
        center = QPointF(self.width() / 2, self.height() / 2)
        painter.setPen(QPen(LINE, 0.7))
        for orbit in range(4):
            radius = 138 + orbit * 62
            painter.drawEllipse(
                QRectF(center.x() - radius, center.y() - radius * 0.61,
                       radius * 2, radius * 1.22)
            )

    def _draw_particles(self, painter: QPainter) -> None:
        center = QPointF(self.width() / 2, self.height() / 2)
        elapsed = time.monotonic() - self._clock_origin
        pulse_count = min(self._state.last_second.fissions, 14)
        accent = accent_color(self._state.status, self._state.inhibitor.enabled)

        for index, particle in enumerate(self._particles):
            base_radius = 140 + particle.orbit * 62
            angle = particle.phase + elapsed * particle.speed
            drift = math.sin(elapsed * 0.7 + particle.drift) * 9
            x = center.x() + math.cos(angle) * (base_radius + drift)
            y = center.y() + math.sin(angle) * (base_radius * 0.61 + drift)
            is_pulsing = index < pulse_count
            size = particle.size + (0.8 if is_pulsing else 0)

            if is_pulsing:
                halo = QColor(accent)
                halo.setAlpha(48)
                painter.setPen(QPen(halo, 1))
                painter.setBrush(Qt.BrushStyle.NoBrush)
                painter.drawEllipse(QPointF(x, y), size + 5, size + 5)
                painter.setBrush(accent)
            else:
                painter.setPen(Qt.PenStyle.NoPen)
                painter.setBrush(QColor(PRIMARY.red(), PRIMARY.green(), PRIMARY.blue(), 150))
            painter.drawEllipse(QPointF(x, y), size, size)

    def _draw_energy_core(self, painter: QPainter) -> None:
        center = QPointF(self.width() / 2, self.height() / 2)
        accent = accent_color(self._state.status, self._state.inhibitor.enabled)
        radius = min(self.width(), self.height()) * 0.16

        halo = QRadialGradient(center, radius * 1.8)
        halo_color = QColor(accent)
        halo_color.setAlpha(24)
        halo.setColorAt(0, halo_color)
        halo.setColorAt(0.65, QColor(9, 11, 13, 160))
        halo.setColorAt(1, QColor(9, 11, 13, 0))
        painter.setPen(Qt.PenStyle.NoPen)
        painter.setBrush(halo)
        painter.drawEllipse(center, radius * 1.8, radius * 1.8)

        core = QRadialGradient(center, radius)
        core.setColorAt(0, QColor(20, 24, 27, 245))
        core.setColorAt(1, QColor(9, 11, 13, 232))
        painter.setBrush(core)
        painter.setPen(QPen(QColor(accent.red(), accent.green(), accent.blue(), 72), 1))
        painter.drawEllipse(center, radius, radius)

        dash_pen = QPen(QColor(accent.red(), accent.green(), accent.blue(), 48), 1)
        dash_pen.setStyle(Qt.PenStyle.DashLine)
        painter.setPen(dash_pen)
        painter.setBrush(Qt.BrushStyle.NoBrush)
        painter.drawEllipse(center, radius + 13, radius + 13)

        mono = QFontDatabase.systemFont(QFontDatabase.SystemFont.FixedFont)
        mono.setPixelSize(10)
        mono.setWeight(QFont.Weight.DemiBold)
        painter.setFont(mono)
        painter.setPen(SECONDARY)
        painter.drawText(QRectF(center.x() - 120, center.y() - 52, 240, 22),
                         Qt.AlignmentFlag.AlignCenter, "STORED ENERGY")

        mono.setPixelSize(48)
        mono.setWeight(QFont.Weight.Medium)
        painter.setFont(mono)
        painter.setPen(PRIMARY)
        painter.drawText(QRectF(center.x() - 150, center.y() - 24, 300, 68),
                         Qt.AlignmentFlag.AlignCenter, f"{self._state.available_energy:,}")

        mono.setPixelSize(9)
        mono.setWeight(QFont.Weight.Normal)
        painter.setFont(mono)
        painter.setPen(SECONDARY)
        painter.drawText(QRectF(center.x() - 120, center.y() + 42, 240, 20),
                         Qt.AlignmentFlag.AlignCenter, "UNITS AVAILABLE")

    def _draw_labels(self, painter: QPainter) -> None:
        mono = QFontDatabase.systemFont(QFontDatabase.SystemFont.FixedFont)
        mono.setPixelSize(10)
        mono.setWeight(QFont.Weight.DemiBold)
        painter.setFont(mono)
        painter.setPen(SECONDARY)
        painter.drawText(30, 42, "SHARED MEMORY TELEMETRY")

        display = QFontDatabase.systemFont(QFontDatabase.SystemFont.GeneralFont)
        display.setPixelSize(34)
        display.setWeight(QFont.Weight.Medium)
        painter.setFont(display)
        painter.setPen(PRIMARY)
        painter.drawText(29, 83, "Reactor field")

        mono.setPixelSize(9)
        mono.setWeight(QFont.Weight.Medium)
        painter.setFont(mono)
        painter.setPen(SECONDARY)
        painter.drawText(30, self.height() - 48, "ELAPSED")
        painter.drawText(self.width() - 115, self.height() - 48, "INHIBITOR")

        mono.setPixelSize(13)
        mono.setWeight(QFont.Weight.DemiBold)
        painter.setFont(mono)
        painter.setPen(PRIMARY)
        minutes, seconds = divmod(self._state.elapsed_seconds, 60)
        painter.drawText(30, self.height() - 27, f"{minutes:02d}:{seconds:02d}")
        inhibitor = "ON" if self._state.inhibitor.enabled else "OFF"
        painter.drawText(self.width() - 115, self.height() - 27, inhibitor)
