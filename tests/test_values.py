"""Tests for reading the bridge state payload."""
from __future__ import annotations

import importlib
import sys
import types
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
PKG_DIR = ROOT / "custom_components" / "sve_bridge"
PKG_NAME = "sve_bridge_test_values"
pkg = types.ModuleType(PKG_NAME)
pkg.__path__ = [str(PKG_DIR)]
sys.modules[PKG_NAME] = pkg

values = importlib.import_module(PKG_NAME + ".values")

SAMPLE = {
    "inverter_connected": True,
    "serial": "1234",
    "fw": "sve-s3 0.9",
    "inverter": {
        "valid_mask": (1 << 3) | (1 << 12) | (1 << 28) | (1 << 32),
        "grid_voltage": 237.1,
        "grid_freq": 50.0,
        "work_mode": 1,
        "temperature": -30,
        "pv_power": float("nan"),
        "grid_connected": True,
    },
    "battery": {"soc": 39, "temp": 25.0},
}


class ValueTests(unittest.TestCase):
    def test_nested(self) -> None:
        self.assertEqual(values.nested(SAMPLE, ("battery", "soc")), 39)

    def test_number(self) -> None:
        self.assertEqual(values.as_number(SAMPLE, ("inverter", "grid_voltage")), 237.1)
        self.assertIsNone(values.as_number(SAMPLE, ("inverter", "pv_power")))
        self.assertIsNone(values.as_number(SAMPLE, ("inverter", "missing")))

    def test_text_and_bool(self) -> None:
        self.assertEqual(values.as_text(SAMPLE, ("fw",)), "sve-s3 0.9")
        self.assertTrue(values.as_bool(SAMPLE, ("inverter", "grid_connected")))

    def test_source_connected(self) -> None:
        self.assertTrue(values.source_connected(SAMPLE, "inverter"))
        self.assertFalse(values.source_connected({"inverter_connected": False}, "inverter"))
        self.assertFalse(values.source_connected(None, "inverter"))

    def test_mask(self) -> None:
        self.assertTrue(values.mask_allows(SAMPLE, 1 << 3))
        self.assertFalse(values.mask_allows(SAMPLE, 1 << 4))
        self.assertTrue(values.mask_allows(SAMPLE, None))
        self.assertTrue(values.mask_allows({"no_mask": True}, 1 << 4))
        self.assertTrue(
            values.mask_allows({"valid_mask": 1 << 4}, 1 << 4)
        )
        self.assertFalse(values.mask_allows({"inverter": {"valid_mask": 0}}, 1))

    def test_read_kinds(self) -> None:
        self.assertEqual(values.read_value(SAMPLE, ("inverter", "work_mode"), "work_mode"), 1)
        self.assertIsNone(
            values.read_value(
                {"inverter": {"work_mode": 255}}, ("inverter", "work_mode"), "work_mode"
            )
        )
        self.assertTrue(values.read_value(SAMPLE, ("inverter", "grid_connected"), "bool"))
        with self.assertRaises(ValueError):
            values.read_value(SAMPLE, ("battery", "soc"), "unknown")


if __name__ == "__main__":
    unittest.main()
