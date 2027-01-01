"""Diagnostics tests for the SVE Bridge integration."""
from __future__ import annotations

from homeassistant.core import HomeAssistant
from pytest_homeassistant_custom_component.common import MockConfigEntry

from custom_components.sve_bridge.const import CONF_BRIDGE_ID, DOMAIN
from custom_components.sve_bridge.diagnostics import (
    async_get_config_entry_diagnostics,
)

SERIAL = "SERIAL123"
BASE = "http://sve-s3.local:80"
STATE = {
    "fw": "sve-s3 0.9",
    "build": "2027-01-01 18:47:10",
    "serial": SERIAL,
    "inverter_connected": True,
    "inverter": {"grid_connected": True},
    "battery": {},
}


async def test_diagnostics_redacts_identity(
    hass: HomeAssistant, aioclient_mock, enable_custom_integrations
) -> None:
    """Diagnostics include state but redact the bridge identity fields."""
    aioclient_mock.get(f"{BASE}/api/state", json=STATE)
    entry = MockConfigEntry(
        domain=DOMAIN,
        title="SVE Bridge (sve-s3.local)",
        unique_id=SERIAL,
        data={"host": "sve-s3.local", "port": 80, CONF_BRIDGE_ID: SERIAL},
    )
    entry.add_to_hass(hass)
    assert await hass.config_entries.async_setup(entry.entry_id)
    await hass.async_block_till_done()

    diagnostics = await async_get_config_entry_diagnostics(hass, entry)
    assert diagnostics["entry"]["title"] == "SVE Bridge (sve-s3.local)"
    assert diagnostics["entry"]["data"][CONF_BRIDGE_ID] == "**REDACTED**"
    assert diagnostics["entry"]["data"]["host"] == "sve-s3.local"
    assert diagnostics["coordinator"]["base_url"] == BASE
    assert diagnostics["coordinator"]["last_update_success"] is True
    assert diagnostics["coordinator"]["data"]["serial"] == "**REDACTED**"
    assert diagnostics["coordinator"]["data"]["fw"] == "sve-s3 0.9"
