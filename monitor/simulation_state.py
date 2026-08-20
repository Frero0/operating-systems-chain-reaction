"""Typed representation of the snapshot published by the C master process."""

from __future__ import annotations

from dataclasses import dataclass, field
from typing import Any


def _integer(mapping: dict[str, Any], key: str) -> int:
    value = mapping.get(key, 0)
    if isinstance(value, bool) or not isinstance(value, int):
        raise ValueError(f"{key} must be an integer")
    return value


@dataclass(frozen=True)
class InhibitorState:
    enabled: bool = False
    block_percent: int = 0
    absorb_percent: int = 0
    adjustments: int = 0

    @classmethod
    def from_dict(cls, data: dict[str, Any]) -> "InhibitorState":
        enabled = data.get("enabled", False)
        if not isinstance(enabled, bool):
            raise ValueError("inhibitor.enabled must be a boolean")
        return cls(
            enabled=enabled,
            block_percent=_integer(data, "blockPercent"),
            absorb_percent=_integer(data, "absorbPercent"),
            adjustments=_integer(data, "adjustments"),
        )


@dataclass(frozen=True)
class IntervalState:
    activations: int = 0
    fissions: int = 0
    waste: int = 0
    produced: int = 0
    consumed: int = 0
    absorbed: int = 0

    @classmethod
    def from_dict(cls, data: dict[str, Any]) -> "IntervalState":
        return cls(**{name: _integer(data, name) for name in cls.__dataclass_fields__})


@dataclass(frozen=True)
class TotalState:
    atoms: int = 0
    activations: int = 0
    fissions: int = 0
    waste: int = 0
    produced: int = 0
    consumed: int = 0
    absorbed: int = 0
    blocked: int = 0

    @classmethod
    def from_dict(cls, data: dict[str, Any]) -> "TotalState":
        return cls(**{name: _integer(data, name) for name in cls.__dataclass_fields__})


@dataclass(frozen=True)
class SimulationState:
    status: str = "waiting"
    elapsed_seconds: int = 0
    active_atoms: int = 0
    available_energy: int = 0
    inhibitor: InhibitorState = field(default_factory=InhibitorState)
    last_second: IntervalState = field(default_factory=IntervalState)
    totals: TotalState = field(default_factory=TotalState)

    @property
    def is_running(self) -> bool:
        return self.status == "running"

    @property
    def has_ended(self) -> bool:
        return self.status not in {"running", "waiting", "ready"}

    @classmethod
    def from_dict(cls, data: dict[str, Any]) -> "SimulationState":
        status = data.get("status", "waiting")
        if not isinstance(status, str):
            raise ValueError("status must be a string")
        return cls(
            status=status,
            elapsed_seconds=_integer(data, "elapsedSeconds"),
            active_atoms=_integer(data, "activeAtoms"),
            available_energy=_integer(data, "availableEnergy"),
            inhibitor=InhibitorState.from_dict(data.get("inhibitor", {})),
            last_second=IntervalState.from_dict(data.get("lastSecond", {})),
            totals=TotalState.from_dict(data.get("totals", {})),
        )
