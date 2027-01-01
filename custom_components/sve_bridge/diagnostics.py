"""Diagnostics support for the SVE Bridge integration."""
from __future__ import annotations

from typing import TYPE_CHECKING, Any

from homeassistant.components.diagnostics import async_redact_data
from homeassistant.core import HomeAssistant

from .const import CONF_BRIDGE_ID

if TYPE_CHECKING:
    from . import SveBridgeConfigEntry

TO_REDACT = {CONF_BRIDGE_ID, "mac", "serial"}


async def async_get_config_entry_diagnostics(
    hass: HomeAssistant,
    entry: SveBridgeConfigEntry,
) -> dict[str, Any]:
    """Return redacted config entry and coordinator diagnostics."""
    coordinator = entry.runtime_data
    return {
        "entry": {
            "title": entry.title,
            "data": async_redact_data(dict(entry.data), TO_REDACT),
        },
        "coordinator": {
            "base_url": coordinator.base_url,
            "last_update_success": coordinator.last_update_success,
            "data": async_redact_data(coordinator.data, TO_REDACT),
        },
    }
