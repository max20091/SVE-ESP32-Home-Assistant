"""Tests for model-derived capability helpers."""
from __future__ import annotations

import pytest

from custom_components.sve_bridge.capabilities import (
    entity_phase,
    phase_count_from_model,
)


@pytest.mark.parametrize(
    ("model", "expected"),
    [
        ("HB-SVE 1P/6K Plu", 1),
        ("HB-SVE 3P/12K Plus", 3),
        ("sve single-phase 6k", 1),
        ("SVE THREE PHASE", 3),
        ("SVE-TEST-MODEL", None),
        ("", None),
        (None, None),
    ],
)
def test_phase_count_from_model(model: object, expected: int | None) -> None:
    assert phase_count_from_model(model) == expected


@pytest.mark.parametrize(
    ("key", "expected"),
    [
        ("load_power_l1", 1),
        ("load_power_l2", 2),
        ("load_power_l3", 3),
        ("grid_voltage", None),
        ("pv2_voltage", None),
    ],
)
def test_entity_phase(key: str, expected: int | None) -> None:
    assert entity_phase(key) == expected