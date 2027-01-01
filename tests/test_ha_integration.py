"""Home Assistant config flow and setup tests for SVE Bridge."""
from __future__ import annotations

from unittest.mock import patch

from homeassistant import config_entries
from homeassistant.core import HomeAssistant
from homeassistant.data_entry_flow import FlowResultType
from homeassistant.helpers import entity_registry as er
from pytest_homeassistant_custom_component.common import MockConfigEntry

from custom_components.sve_bridge.const import (
    CONF_BRIDGE_ID,
    DOMAIN,
    TF_BATT_SOC,
    TF_INVERTER_TEMP,
    TF_PV_TOTAL_POWER,
)

SERIAL = "SERIAL123"
BASE = "http://sve-s3.local:80"
STATE = {
    "fw": "sve-s3 0.9",
    "build": "2027-01-01 18:47:10",
    "serial": SERIAL,
    "inverter_connected": True,
    "inverter": {
        "valid_mask": TF_PV_TOTAL_POWER | TF_BATT_SOC | TF_INVERTER_TEMP,
        "pv_total_power": 1234,
        "grid_connected": True,
        "temperature": 41.5,
    },
    "battery": {
        "soc": 67,
        "temp": 25.3,
    },
    "inv_frames": 10,
    "inv_errors": 0,
}
INFO = {"service": "sve-s3-api", "headless": True, "ui": True}


def _entry() -> MockConfigEntry:
    return MockConfigEntry(
        domain=DOMAIN,
        title="SVE Bridge (sve-s3.local)",
        unique_id=SERIAL,
        data={
            "host": "sve-s3.local",
            "port": 80,
            CONF_BRIDGE_ID: SERIAL,
        },
    )


async def test_config_flow_creates_entry(
    hass: HomeAssistant, aioclient_mock, enable_custom_integrations
) -> None:
    """The user flow validates the bridge and creates one entry."""
    aioclient_mock.get(f"{BASE}/api/info", json=INFO)
    aioclient_mock.get(f"{BASE}/api/state", json=STATE)

    result = await hass.config_entries.flow.async_init(
        DOMAIN, context={"source": config_entries.SOURCE_USER}
    )
    assert result["type"] is FlowResultType.FORM
    assert result["step_id"] == "user"

    with patch("custom_components.sve_bridge.async_setup_entry", return_value=True):
        result = await hass.config_entries.flow.async_configure(
            result["flow_id"], {"host": "sve-s3.local", "port": 80}
        )
    assert result["type"] is FlowResultType.CREATE_ENTRY
    assert result["title"] == "SVE Bridge (sve-s3.local)"
    assert result["data"] == {
        "host": "sve-s3.local",
        "port": 80,
        CONF_BRIDGE_ID: SERIAL,
    }


async def test_config_flow_rejects_unreachable_bridge(
    hass: HomeAssistant, aioclient_mock, enable_custom_integrations
) -> None:
    """A refused connection is shown as an error, not a traceback."""
    import aiohttp

    aioclient_mock.get(f"{BASE}/api/info", exc=aiohttp.ClientError("refused"))
    result = await hass.config_entries.flow.async_init(
        DOMAIN, context={"source": config_entries.SOURCE_USER}
    )
    result = await hass.config_entries.flow.async_configure(
        result["flow_id"], {"host": "sve-s3.local", "port": 80}
    )
    assert result["type"] is FlowResultType.FORM
    assert result["errors"] == {"base": "cannot_connect"}


async def test_config_flow_requires_identity(
    hass: HomeAssistant, aioclient_mock, enable_custom_integrations
) -> None:
    """A bridge without a MAC or inverter serial cannot be set up."""
    aioclient_mock.get(f"{BASE}/api/info", json=INFO)
    aioclient_mock.get(
        f"{BASE}/api/state",
        json={"inverter": {}, "battery": {}},
    )
    result = await hass.config_entries.flow.async_init(
        DOMAIN, context={"source": config_entries.SOURCE_USER}
    )
    result = await hass.config_entries.flow.async_configure(
        result["flow_id"], {"host": "sve-s3.local", "port": 80}
    )
    assert result["type"] is FlowResultType.FORM
    assert result["errors"] == {"base": "missing_identity"}


async def test_config_flow_aborts_duplicate(
    hass: HomeAssistant, aioclient_mock, enable_custom_integrations
) -> None:
    """The same bridge identity is not added twice."""
    entry = _entry()
    entry.add_to_hass(hass)
    aioclient_mock.get(f"{BASE}/api/info", json=INFO)
    aioclient_mock.get(f"{BASE}/api/state", json=STATE)

    result = await hass.config_entries.flow.async_init(
        DOMAIN, context={"source": config_entries.SOURCE_USER}
    )
    result = await hass.config_entries.flow.async_configure(
        result["flow_id"], {"host": "sve-s3.local", "port": 80}
    )
    assert result["type"] is FlowResultType.ABORT
    assert result["reason"] == "already_configured"


async def test_config_flow_uses_mac_when_serial_missing(
    hass: HomeAssistant, aioclient_mock, enable_custom_integrations
) -> None:
    """A bridge MAC is accepted as identity when the inverter has no serial."""
    info = {**INFO, "mac": "AA-BB-CC-DD-EE-FF"}
    aioclient_mock.get(f"{BASE}/api/info", json=info)
    aioclient_mock.get(f"{BASE}/api/state", json={"inverter": {}, "battery": {}})

    result = await hass.config_entries.flow.async_init(
        DOMAIN, context={"source": config_entries.SOURCE_USER}
    )
    with patch("custom_components.sve_bridge.async_setup_entry", return_value=True):
        result = await hass.config_entries.flow.async_configure(
            result["flow_id"], {"host": "sve-s3.local", "port": 80}
        )
    assert result["type"] is FlowResultType.CREATE_ENTRY
    assert result["data"][CONF_BRIDGE_ID] == "aa:bb:cc:dd:ee:ff"


async def test_setup_entry_creates_entities(
    hass: HomeAssistant, aioclient_mock, enable_custom_integrations
) -> None:
    """Setup polls state and creates sensors/binary sensors with stable IDs."""
    aioclient_mock.get(f"{BASE}/api/state", json=STATE)
    entry = _entry()
    entry.add_to_hass(hass)

    assert await hass.config_entries.async_setup(entry.entry_id)
    await hass.async_block_till_done()
    assert entry.state is config_entries.ConfigEntryState.LOADED

    pv = hass.states.get("sensor.sve_pv_total_power")
    assert pv is not None and pv.state == "1234"
    assert pv.attributes.get("unit_of_measurement") == "W"
    soc = hass.states.get("sensor.sve_battery_soc")
    assert soc is not None and soc.state == "67"
    temp = hass.states.get("sensor.sve_inverter_temperature")
    assert temp is not None and temp.state == "41.5"
    assert hass.states.get("sensor.sve_firmware").state == "sve-s3 0.9"

    # A present telemetry value whose validity bit is clear is unavailable.
    unavailable = hass.states.get("sensor.sve_pv1_voltage")
    assert unavailable is not None and unavailable.state == "unavailable"

    assert hass.states.get("binary_sensor.sve_inverter_connected").state == "on"
    assert hass.states.get("binary_sensor.sve_grid_connected").state == "on"

    registry = er.async_get(hass)
    entity_id = registry.async_get_entity_id(
        "sensor", DOMAIN, f"{SERIAL}_pv_total_power"
    )
    assert entity_id == "sensor.sve_pv_total_power"

    assert await hass.config_entries.async_unload(entry.entry_id)
    await hass.async_block_till_done()


async def test_reconfigure_updates_address(
    hass: HomeAssistant, aioclient_mock, enable_custom_integrations
) -> None:
    """Reconfigure updates host/port only after the identity check passes."""
    aioclient_mock.get(f"{BASE}/api/state", json=STATE)
    entry = _entry()
    entry.add_to_hass(hass)
    assert await hass.config_entries.async_setup(entry.entry_id)
    await hass.async_block_till_done()

    new_base = "http://192.0.2.10:8080"
    aioclient_mock.get(f"{new_base}/api/info", json=INFO)
    aioclient_mock.get(f"{new_base}/api/state", json=STATE)

    result = await hass.config_entries.flow.async_init(
        DOMAIN,
        context={
            "source": config_entries.SOURCE_RECONFIGURE,
            "entry_id": entry.entry_id,
        },
    )
    assert result["type"] is FlowResultType.FORM
    assert result["step_id"] == "reconfigure"
    result = await hass.config_entries.flow.async_configure(
        result["flow_id"], {"host": "192.0.2.10", "port": 8080}
    )
    assert result["type"] is FlowResultType.ABORT
    assert result["reason"] == "reconfigure_successful"
    await hass.async_block_till_done()
    assert entry.data["host"] == "192.0.2.10"
    assert entry.data["port"] == 8080
    assert entry.data[CONF_BRIDGE_ID] == SERIAL


async def test_invalid_state_marks_entry_retry(
    hass: HomeAssistant, aioclient_mock, enable_custom_integrations
) -> None:
    """A malformed state payload makes setup retry instead of crashing."""
    aioclient_mock.get(f"{BASE}/api/state", json={"unexpected": True})
    entry = _entry()
    entry.add_to_hass(hass)

    assert not await hass.config_entries.async_setup(entry.entry_id)
    await hass.async_block_till_done()
    assert entry.state is config_entries.ConfigEntryState.SETUP_RETRY
