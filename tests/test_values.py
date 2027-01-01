"""Tests for reading the bridge state payload."""
from __future__ import annotations

import pytest

from custom_components.sve_bridge import values

SAMPLE = {
    "inverter_connected": True,
    "serial": "1234",
    "fw": "sve-s3 0.9",
    "inverter": {
        "valid_mask": (1 << 3) | (1 << 12) | (1 << 28) | (1 << 32) | (1 << 34),
        "grid_voltage": 237.1,
        "grid_freq": 50.0,
        "work_mode": 1,
        "temperature": -30,
        "pv_power": float("nan"),
        "grid_connected": True,
    },
    "battery": {"soc": 39, "soh": 97, "temp": 25.0},
}


def test_nested_walks_mappings_and_stops_on_missing_steps() -> None:
    """Nested values are read through mappings, otherwise None."""
    assert values.nested(SAMPLE, ("battery", "soc")) == 39
    assert values.nested(SAMPLE, ("battery", "soh")) == 97
    assert values.nested(SAMPLE, ("battery", "missing", "deeper")) is None
    assert values.nested(SAMPLE, ("fw", "deeper")) is None
    assert values.nested(None, ("battery", "soc")) is None


def test_as_number_filters_booleans_non_numbers_and_non_finite_values() -> None:
    """Number reads reject booleans, non-numbers, NaN, and infinities."""
    assert values.as_number(SAMPLE, ("inverter", "grid_voltage")) == 237.1
    assert values.as_number(SAMPLE, ("inverter", "temperature")) == -30
    assert values.as_number(SAMPLE, ("inverter", "pv_power")) is None
    assert values.as_number(SAMPLE, ("inverter", "missing")) is None
    assert values.as_number({"value": True}, ("value",)) is None
    assert values.as_number({"value": "12"}, ("value",)) is None
    assert values.as_number({"value": float("inf")}, ("value",)) is None


def test_text_and_bool_reads() -> None:
    """Text and boolean reads enforce exact types and non-empty text."""
    assert values.as_text(SAMPLE, ("fw",)) == "sve-s3 0.9"
    assert values.as_text({"value": ""}, ("value",)) is None
    assert values.as_text({"value": 12}, ("value",)) is None
    assert values.as_bool(SAMPLE, ("inverter", "grid_connected")) is True
    assert values.as_bool({"value": False}, ("value",)) is False
    assert values.as_bool({"value": 1}, ("value",)) is None


def test_source_connected() -> None:
    """A source is connected only when its flag is literally true."""
    assert values.source_connected(SAMPLE, "inverter") is True
    assert values.source_connected({"inverter_connected": False}, "inverter") is False
    assert values.source_connected({"inverter_connected": 1}, "inverter") is False
    assert values.source_connected(None, "inverter") is False


def test_mask_allows_variants() -> None:
    """Masks support top-level and inverter-level masks with safe fallbacks."""
    assert values.mask_allows(SAMPLE, 1 << 3) is True
    assert values.mask_allows(SAMPLE, 1 << 4) is False
    assert values.mask_allows(SAMPLE, None) is True
    assert values.mask_allows(None, 1) is False
    assert values.mask_allows({"no_mask": True}, 1 << 4) is True
    assert values.mask_allows({"valid_mask": 1 << 4}, 1 << 4) is True
    assert values.mask_allows({"valid_mask": 0}, 1) is False
    assert values.mask_allows({"valid_mask": True}, 1) is True
    assert values.mask_allows({"valid_mask": "bad"}, 1) is True
    assert values.mask_allows({"inverter": {"valid_mask": 0}}, 1) is False


def test_read_value_kinds() -> None:
    """All supported read kinds map to their typed helper."""
    assert values.read_value(SAMPLE, ("inverter", "grid_voltage"), "number") == 237.1
    assert values.read_value(SAMPLE, ("fw",), "text") == "sve-s3 0.9"
    assert values.read_value(SAMPLE, ("inverter", "grid_connected"), "bool") is True
    assert values.read_value(SAMPLE, ("inverter", "work_mode"), "work_mode") == 1
    assert (
        values.read_value(
            {"inverter": {"work_mode": 255}}, ("inverter", "work_mode"), "work_mode"
        )
        is None
    )
    with pytest.raises(ValueError):
        values.read_value(SAMPLE, ("battery", "soc"), "unknown")
