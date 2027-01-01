"""Pure helpers for reading the bridge's /api/state payload."""
from __future__ import annotations

import math
from collections.abc import Mapping
from typing import Any, Literal

type ValueKind = Literal["number", "text", "bool", "work_mode"]


def nested(data: Mapping[str, Any] | None, path: tuple[str, ...]) -> Any:
    """Return a nested mapping value, or None when any step is missing."""
    cur: Any = data
    for key in path:
        if not isinstance(cur, Mapping):
            return None
        cur = cur.get(key)
    return cur


def as_number(data: Mapping[str, Any] | None, path: tuple[str, ...]) -> int | float | None:
    value = nested(data, path)
    if isinstance(value, bool) or not isinstance(value, (int, float)):
        return None
    if not math.isfinite(value):
        return None
    return value


def as_text(data: Mapping[str, Any] | None, path: tuple[str, ...]) -> str | None:
    value = nested(data, path)
    if isinstance(value, str) and value:
        return value
    return None


def as_bool(data: Mapping[str, Any] | None, path: tuple[str, ...]) -> bool | None:
    value = nested(data, path)
    if isinstance(value, bool):
        return value
    return None


def source_connected(data: Mapping[str, Any] | None, source: str) -> bool:
    return isinstance(data, Mapping) and data.get(f"{source}_connected") is True


def mask_allows(data: Mapping[str, Any] | None, bitmask: int | None) -> bool:
    """True when valid_mask is absent or the requested validity bit is set."""
    if bitmask is None:
        return True
    if not isinstance(data, Mapping):
        return False
    # The headless firmware exposes the unified telemetry mask inside the
    # inverter object (`inverter.valid_mask`); accept a top-level mask too for
    # older or alternate bridge payloads.
    inverter = data.get("inverter")
    mask = inverter.get("valid_mask") if isinstance(inverter, Mapping) else None
    if mask is None:
        mask = data.get("valid_mask")
    if isinstance(mask, bool) or not isinstance(mask, int):
        return True
    return bool(mask & bitmask)


def read_value(
    data: Mapping[str, Any] | None, path: tuple[str, ...], kind: str
) -> Any:
    if kind == "number":
        return as_number(data, path)
    if kind == "text":
        return as_text(data, path)
    if kind == "bool":
        return as_bool(data, path)
    if kind == "work_mode":
        value = as_number(data, path)
        if value == 255:
            return None
        return value
    raise ValueError(f"unknown value kind: {kind}")
