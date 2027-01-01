"""Tests for address and identity helpers (no Home Assistant runtime needed)."""
from __future__ import annotations

import importlib
import sys
import types
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
PKG_DIR = ROOT / "custom_components" / "sve_bridge"
PKG_NAME = "sve_bridge_test"
pkg = types.ModuleType(PKG_NAME)
pkg.__path__ = [str(PKG_DIR)]
sys.modules[PKG_NAME] = pkg

target = importlib.import_module(PKG_NAME + ".target")
exceptions = importlib.import_module(PKG_NAME + ".exceptions")


class TargetTests(unittest.TestCase):
    def test_plain_ip(self) -> None:
        self.assertEqual(target.normalize_target("192.0.2.10", 80), ("192.0.2.10", 80))

    def test_default_port(self) -> None:
        self.assertEqual(target.normalize_target("sve-s3.local"), ("sve-s3.local", 80))

    def test_host_and_port(self) -> None:
        self.assertEqual(target.normalize_target("sve-s3.local:8080"), ("sve-s3.local", 8080))

    def test_http_url(self) -> None:
        self.assertEqual(
            target.normalize_target("http://192.0.2.10:8080/"),
            ("192.0.2.10", 8080),
        )

    def test_https_rejected(self) -> None:
        with self.assertRaises(exceptions.InvalidHost):
            target.normalize_target("https://192.0.2.10")

    def test_path_rejected(self) -> None:
        with self.assertRaises(exceptions.InvalidHost):
            target.normalize_target("http://192.0.2.10/api/state")

    def test_credentials_rejected(self) -> None:
        with self.assertRaises(exceptions.InvalidHost):
            target.normalize_target("http://user:pass@192.0.2.10")

    def test_empty_rejected(self) -> None:
        with self.assertRaises(exceptions.InvalidHost):
            target.normalize_target("  ")

    def test_bad_port_rejected(self) -> None:
        with self.assertRaises(exceptions.InvalidHost):
            target.normalize_target("http://192.0.2.10:99999")

    def test_ipv6_base_url(self) -> None:
        self.assertEqual(target.base_url("fe80::1", 80), "http://[fe80::1]:80")

    def test_bridge_id_mac(self) -> None:
        self.assertEqual(
            target.normalize_bridge_id("AA-BB-CC-DD-EE-FF"),
            "aa:bb:cc:dd:ee:ff",
        )
        self.assertTrue(target.is_mac_address("aa:bb:cc:dd:ee:ff"))

    def test_bridge_id_serial(self) -> None:
        self.assertEqual(target.normalize_bridge_id(" 1234-ABCD "), "1234-ABCD")
        self.assertFalse(target.is_mac_address("1234-ABCD"))
        self.assertIsNone(target.normalize_bridge_id(""))


if __name__ == "__main__":
    unittest.main()
