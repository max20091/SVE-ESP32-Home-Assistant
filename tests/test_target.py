"""Tests for address and identity helpers."""
from __future__ import annotations

import pytest

from custom_components.sve_bridge import target
from custom_components.sve_bridge.exceptions import InvalidHost


@pytest.mark.parametrize(
    ("host_input", "port", "expected"),
    [
        ("192.0.2.10", 80, ("192.0.2.10", 80)),
        ("sve-s3.local", 80, ("sve-s3.local", 80)),
        ("sve-s3.local:8080", 80, ("sve-s3.local", 8080)),
        ("http://192.0.2.10:8080/", 80, ("192.0.2.10", 8080)),
        ("HTTP://SVE-S3.LOCAL/", 80, ("sve-s3.local", 80)),
        ("  sve-s3.local  ", 8080, ("sve-s3.local", 8080)),
        ("fe80::1", 80, ("fe80::1", 80)),
        ("::1", 8080, ("::1", 8080)),
        ("[fe80::1]:8080", 80, ("fe80::1", 8080)),
    ],
)
def test_normalize_target(host_input: str, port: int, expected: tuple[str, int]) -> None:
    """Host, host:port, and http URLs normalize to a host and port."""
    assert target.normalize_target(host_input, port) == expected


@pytest.mark.parametrize(
    "host_input",
    [
        "",
        "   ",
        "bad host",
        "https://192.0.2.10",
        "ftp://192.0.2.10",
        "http://user:pass@192.0.2.10",
        "http://192.0.2.10/api/state",
        "http://192.0.2.10?query=1",
        "http://192.0.2.10#fragment",
        "http://",
        "http://192.0.2.10:notaport",
        "http://192.0.2.10:0",
        "http://192.0.2.10:99999",
        "not:an:ipv6",
    ],
)
def test_invalid_hosts_are_rejected(host_input: str) -> None:
    """Bad addresses raise the translatable InvalidHost error."""
    with pytest.raises(InvalidHost):
        target.normalize_target(host_input)


def test_base_url() -> None:
    """IPv6 literals are bracketed in the generated base URL."""
    assert target.base_url("fe80::1", 80) == "http://[fe80::1]:80"
    assert target.base_url("sve-s3.local", 8080) == "http://sve-s3.local:8080"


def test_bridge_identity_normalization() -> None:
    """A MAC is canonicalized; a serial is trimmed and preserved."""
    assert target.normalize_bridge_id("AA-BB-CC-DD-EE-FF") == "aa:bb:cc:dd:ee:ff"
    assert target.normalize_bridge_id("  1234-ABCD  ") == "1234-ABCD"
    assert target.normalize_bridge_id(None) is None
    assert target.normalize_bridge_id(1234) is None
    assert target.normalize_bridge_id("") is None
    assert target.normalize_bridge_id("   ") is None
    assert target.is_mac_address("aa:bb:cc:dd:ee:ff") is True
    assert target.is_mac_address("1234-ABCD") is False
