"""Translated exceptions for the SVE Bridge integration."""
from __future__ import annotations

from homeassistant.exceptions import HomeAssistantError

from .const import DOMAIN


class SveBridgeError(HomeAssistantError):
    """Base error for the SVE Bridge integration."""

    def __init__(
        self,
        translation_key: str,
        translation_placeholders: dict[str, str] | None = None,
    ) -> None:
        """Create an error whose message is translated by Home Assistant."""
        super().__init__(
            translation_domain=DOMAIN,
            translation_key=translation_key,
            translation_placeholders=translation_placeholders,
        )


class CannotConnect(SveBridgeError):
    """Raised when the bridge cannot be reached."""


class InvalidResponse(SveBridgeError):
    """Raised when the bridge returns an unexpected payload."""


class InvalidHost(SveBridgeError):
    """Raised when the configured host/port cannot be parsed."""


class MissingIdentity(SveBridgeError):
    """Raised when the bridge reports no stable MAC or inverter serial."""
