"""The SVE Bridge Home Assistant integration."""
from __future__ import annotations

from homeassistant.config_entries import ConfigEntry
from homeassistant.const import Platform
from homeassistant.core import HomeAssistant

from .coordinator import SveBridgeCoordinator

type SveBridgeConfigEntry = ConfigEntry[SveBridgeCoordinator]

PLATFORMS: list[Platform] = [Platform.SENSOR, Platform.BINARY_SENSOR]


async def async_setup_entry(hass: HomeAssistant, entry: SveBridgeConfigEntry) -> bool:
    """Set up SVE Bridge from a config entry."""
    coordinator = SveBridgeCoordinator(hass, entry)
    await coordinator.async_config_entry_first_refresh()
    entry.runtime_data = coordinator
    await hass.config_entries.async_forward_entry_setups(entry, PLATFORMS)
    return True


async def async_unload_entry(hass: HomeAssistant, entry: SveBridgeConfigEntry) -> bool:
    """Unload an SVE Bridge config entry."""
    return await hass.config_entries.async_unload_platforms(entry, PLATFORMS)
