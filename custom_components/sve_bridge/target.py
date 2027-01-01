"""Helpers for turning user input into a bridge URL."""
from __future__ import annotations

import re
from ipaddress import IPv6Address
from urllib.parse import urlsplit

from .const import DEFAULT_PORT
from .exceptions import InvalidHost


def normalize_target(host_input: str, port: int = DEFAULT_PORT) -> tuple[str, int]:
    """Return (host, port) from 'host', 'host:port' or an http:// URL."""
    raw = str(host_input or "").strip()
    if not raw or any(ch.isspace() for ch in raw):
        raise InvalidHost("host_empty")

    has_scheme = "://" in raw
    candidate = raw if has_scheme else "//" + raw
    if not has_scheme and raw.count(":") >= 2 and not raw.startswith("["):
        # Zeroconf reports an IPv6 host as a bare address, while urlsplit
        # expects IPv6 literals to be bracketed.
        try:
            IPv6Address(raw)
        except ValueError as err:
            raise InvalidHost("host_port") from err
        candidate = f"//[{raw}]"
    try:
        parsed = urlsplit(candidate)
        parsed_port = parsed.port
    except ValueError as err:
        raise InvalidHost("host_port") from err

    if has_scheme and parsed.scheme.lower() != "http":
        raise InvalidHost("host_scheme")
    if parsed.username or parsed.password:
        raise InvalidHost("host_credentials")
    if parsed.path not in ("", "/") or parsed.query or parsed.fragment:
        raise InvalidHost("host_path")
    host = parsed.hostname
    if not host:
        raise InvalidHost("host_missing")

    resolved_port = parsed_port if parsed_port is not None else int(port)
    if not 1 <= resolved_port <= 65535:
        raise InvalidHost("host_port")
    return host.lower(), resolved_port


def base_url(host: str, port: int) -> str:
    """Build the HTTP base URL, including brackets for IPv6 literals."""
    host_part = f"[{host}]" if ":" in host and not host.startswith("[") else host
    return f"http://{host_part}:{int(port)}"


_MAC_RE = re.compile(r"^[0-9A-Fa-f]{2}(?:[:-][0-9A-Fa-f]{2}){5}$")


def normalize_bridge_id(value: object) -> str | None:
    """Return a stable identity from the bridge MAC or the inverter serial."""
    if not isinstance(value, str):
        return None
    raw = value.strip()
    if not raw:
        return None
    if _MAC_RE.fullmatch(raw):
        return raw.replace("-", ":").lower()
    return raw


def is_mac_address(value: str) -> bool:
    return bool(_MAC_RE.fullmatch(value))
