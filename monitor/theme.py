"""Shared visual constants for the desktop monitor."""

from PySide6.QtGui import QColor


BACKGROUND = QColor("#090B0D")
SURFACE = QColor("#101316")
PRIMARY = QColor("#F2F6EF")
SECONDARY = QColor("#858E92")
LINE = QColor(255, 255, 255, 28)
ACTIVE = QColor("#B8FF68")
INHIBITED = QColor("#73E6FF")
STOPPED = QColor("#FF6B57")


def accent_color(status: str, inhibitor_enabled: bool) -> QColor:
    if status not in {"waiting", "running"}:
        return QColor(STOPPED)
    return QColor(INHIBITED if inhibitor_enabled else ACTIVE)


APPLICATION_STYLE = """
QMainWindow, QWidget#root {
    background: #090B0D;
    color: #F2F6EF;
}
QWidget#header, QWidget#intervalStrip {
    background: rgba(16, 19, 22, 205);
}
QWidget#metricsRail {
    background: rgba(16, 19, 22, 145);
}
QLabel {
    color: #F2F6EF;
    background: transparent;
}
QLabel[muted="true"] {
    color: #858E92;
}
QLabel[eyebrow="true"] {
    color: #858E92;
    font-family: Menlo, "Cascadia Mono", "DejaVu Sans Mono", monospace;
    font-size: 10px;
    font-weight: 600;
    letter-spacing: 1px;
}
QLabel[value="true"] {
    font-family: Menlo, "Cascadia Mono", "DejaVu Sans Mono", monospace;
}
QFrame[separator="true"] {
    color: rgba(255, 255, 255, 28);
    background: rgba(255, 255, 255, 28);
    max-height: 1px;
}
"""
