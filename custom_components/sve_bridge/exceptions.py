"""Exceptions for the SVE Bridge integration."""
from __future__ import annotations


class SveBridgeError(Exception):
    """Base error for the SVE Bridge integration."""


class CannotConnect(SveBridgeError):
    """Raised when the bridge cannot be reached."""


class InvalidResponse(SveBridgeError):
    """Raised when the bridge returns an unexpected payload."""


class InvalidHost(SveBridgeError):
    """Raised when the configured host/port cannot be parsed."""


class MissingIdentity(SveBridgeError):
    """Raised when the bridge reports no stable MAC or inverter serial."""
