"""Home Assistant config flow, discovery and setup tests for SVE Bridge."""
from __future__ import annotations

from ipaddress import IPv4Address
from typing import Any
from unittest.mock import patch

import aiohttp
import pytest
from pytest_homeassistant_custom_component.common import MockConfigEntry

from homeassistant import config_entries
from homeassistant.const import CONF_HOST, CONF_PORT
from homeassistant.core import HomeAssistant
from homeassistant.data_entry_flow import FlowResultType
from homeassistant.helpers import device_registry as dr, entity_registry as er
from homeassistant.helpers.service_info.zeroconf import ZeroconfServiceInfo
from homeassistant.helpers.update_coordinator import UpdateFailed

from custom_components.sve_bridge import sensor as sensor_module
from custom_components.sve_bridge.const import (
    CONF_BRIDGE_ID,
    DOMAIN,
    TF_AC_OUTPUT,
    TF_AC_PHASES,
    TF_BATT_SOC,
    TF_BATT_SOH,
    TF_BATT_TOTAL_ENERGY,
    TF_BATTERY_COUNT,
    TF_BMS,
    TF_INVERTER_TEMP,
    TF_POWER_FACTOR,
    TF_PV_TOTAL_POWER,
    TF_SELF_USE,
    TF_WORK_MODE,
)
from custom_components.sve_bridge.exceptions import (
    CannotConnect,
    InvalidHost,
    InvalidResponse,
    MissingIdentity,
)

SERIAL = "SERIAL123"
MAC = "aa:bb:cc:dd:ee:ff"
BASE = "http://sve-s3.local:80"
INFO = {"service": "sve-s3-api", "headless": True, "ui": True}
STATE: dict[str, Any] = {
    "fw": "sve-s3 0.9",
    "build": "2027-01-01 18:47:10",
    "model": "SVE-TEST-MODEL",
    "serial": SERIAL,
    "inverter_connected": True,
    "inverter": {
        "valid_mask": (
            TF_PV_TOTAL_POWER | TF_BATT_SOC | TF_BATT_SOH | TF_INVERTER_TEMP
        ),
        "pv_total_power": 1234,
        "grid_connected": True,
        "temperature": 41.5,
    },
    "battery": {
        "soc": 67,
        "soh": 97,
        "temp": 25.3,
    },
    "inv_frames": 10,
    "inv_errors": 0,
}


def _entry(
    bridge_id: str = SERIAL,
    host: str = "sve-s3.local",
    port: int = 80,
) -> MockConfigEntry:
    return MockConfigEntry(
        domain=DOMAIN,
        title=f"SVE Bridge ({host})",
        unique_id=bridge_id,
        data={
            CONF_HOST: host,
            CONF_PORT: port,
            CONF_BRIDGE_ID: bridge_id,
        },
    )


def _zeroconf(
    host: str = "192.0.2.10", port: int | None = 80
) -> ZeroconfServiceInfo:
    return ZeroconfServiceInfo(
        ip_address=IPv4Address(host),
        ip_addresses=[IPv4Address(host)],
        port=port,
        hostname="sve-s3.local.",
        type="_http._tcp.local.",
        name="sve-s3._http._tcp.local.",
        properties={},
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
    assert result["result"].unique_id == SERIAL


async def test_config_flow_rejects_unreachable_bridge(
    hass: HomeAssistant, aioclient_mock, enable_custom_integrations
) -> None:
    """A refused connection is shown as an error, not a traceback."""
    aioclient_mock.get(f"{BASE}/api/info", exc=aiohttp.ClientError("refused"))
    result = await hass.config_entries.flow.async_init(
        DOMAIN, context={"source": config_entries.SOURCE_USER}
    )
    result = await hass.config_entries.flow.async_configure(
        result["flow_id"], {"host": "sve-s3.local", "port": 80}
    )
    assert result["type"] is FlowResultType.FORM
    assert result["errors"] == {"base": "cannot_connect"}


async def test_config_flow_rejects_timeout(
    hass: HomeAssistant, aioclient_mock, enable_custom_integrations
) -> None:
    """A timed-out probe is shown as a connection error."""
    aioclient_mock.get(f"{BASE}/api/info", exc=TimeoutError())
    result = await hass.config_entries.flow.async_init(
        DOMAIN, context={"source": config_entries.SOURCE_USER}
    )
    result = await hass.config_entries.flow.async_configure(
        result["flow_id"], {"host": "sve-s3.local", "port": 80}
    )
    assert result["type"] is FlowResultType.FORM
    assert result["errors"] == {"base": "cannot_connect"}


@pytest.mark.parametrize(
    ("name", "mocks"),
    [
        ("http_error", {"status": 500}),
        ("invalid_json", {"text": "not json"}),
    ],
)
async def test_config_flow_rejects_bad_http_response(
    hass: HomeAssistant,
    aioclient_mock,
    enable_custom_integrations,
    name: str,
    mocks: dict[str, Any],
) -> None:
    """HTTP failures and invalid JSON are reported as invalid responses."""
    aioclient_mock.get(f"{BASE}/api/info", **mocks)
    result = await hass.config_entries.flow.async_init(
        DOMAIN, context={"source": config_entries.SOURCE_USER}
    )
    result = await hass.config_entries.flow.async_configure(
        result["flow_id"], {"host": "sve-s3.local", "port": 80}
    )
    assert result["type"] is FlowResultType.FORM
    assert result["errors"] == {"base": "invalid_response"}


async def test_config_flow_rejects_wrong_service(
    hass: HomeAssistant, aioclient_mock, enable_custom_integrations
) -> None:
    """A device that is not the SVE bridge is rejected."""
    aioclient_mock.get(f"{BASE}/api/info", json={"service": "other"})
    result = await hass.config_entries.flow.async_init(
        DOMAIN, context={"source": config_entries.SOURCE_USER}
    )
    result = await hass.config_entries.flow.async_configure(
        result["flow_id"], {"host": "sve-s3.local", "port": 80}
    )
    assert result["type"] is FlowResultType.FORM
    assert result["errors"] == {"base": "invalid_response"}


async def test_config_flow_rejects_invalid_state(
    hass: HomeAssistant, aioclient_mock, enable_custom_integrations
) -> None:
    """A state payload without inverter and battery objects is rejected."""
    aioclient_mock.get(f"{BASE}/api/info", json=INFO)
    aioclient_mock.get(f"{BASE}/api/state", json={"unexpected": True})
    result = await hass.config_entries.flow.async_init(
        DOMAIN, context={"source": config_entries.SOURCE_USER}
    )
    result = await hass.config_entries.flow.async_configure(
        result["flow_id"], {"host": "sve-s3.local", "port": 80}
    )
    assert result["type"] is FlowResultType.FORM
    assert result["errors"] == {"base": "invalid_response"}


async def test_config_flow_rejects_invalid_host(
    hass: HomeAssistant, enable_custom_integrations
) -> None:
    """An address with whitespace is shown as an invalid host."""
    result = await hass.config_entries.flow.async_init(
        DOMAIN, context={"source": config_entries.SOURCE_USER}
    )
    result = await hass.config_entries.flow.async_configure(
        result["flow_id"], {"host": "bad host", "port": 80}
    )
    assert result["type"] is FlowResultType.FORM
    assert result["errors"] == {"base": "invalid_host"}


async def test_config_flow_reports_unexpected_error(
    hass: HomeAssistant, enable_custom_integrations
) -> None:
    """An unexpected exception is converted to a translated form error."""
    result = await hass.config_entries.flow.async_init(
        DOMAIN, context={"source": config_entries.SOURCE_USER}
    )
    with patch(
        "custom_components.sve_bridge.config_flow._validate_connection",
        side_effect=RuntimeError("boom"),
    ):
        result = await hass.config_entries.flow.async_configure(
            result["flow_id"], {"host": "sve-s3.local", "port": 80}
        )
    assert result["type"] is FlowResultType.FORM
    assert result["errors"] == {"base": "unknown"}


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


async def test_discovery_creates_entry(
    hass: HomeAssistant, aioclient_mock, enable_custom_integrations
) -> None:
    """A discovered bridge is confirmed and then created."""
    discovered_base = "http://192.0.2.10:8080"
    aioclient_mock.get(f"{discovered_base}/api/info", json=INFO)
    aioclient_mock.get(f"{discovered_base}/api/state", json=STATE)

    result = await hass.config_entries.flow.async_init(
        DOMAIN,
        context={"source": config_entries.SOURCE_ZEROCONF},
        data=_zeroconf("192.0.2.10", 8080),
    )
    assert result["type"] is FlowResultType.FORM
    assert result["step_id"] == "discovery_confirm"
    assert result["description_placeholders"] == {
        CONF_HOST: "192.0.2.10",
        CONF_PORT: "8080",
        CONF_BRIDGE_ID: SERIAL,
    }

    with patch("custom_components.sve_bridge.async_setup_entry", return_value=True):
        result = await hass.config_entries.flow.async_configure(
            result["flow_id"], {}
        )
    assert result["type"] is FlowResultType.CREATE_ENTRY
    assert result["title"] == "SVE Bridge (192.0.2.10)"
    assert result["data"] == {
        CONF_HOST: "192.0.2.10",
        CONF_PORT: 8080,
        CONF_BRIDGE_ID: SERIAL,
    }


async def test_discovery_defaults_to_port_80(
    hass: HomeAssistant, aioclient_mock, enable_custom_integrations
) -> None:
    """A zeroconf record without a port uses the firmware default."""
    discovered_base = "http://192.0.2.11:80"
    aioclient_mock.get(f"{discovered_base}/api/info", json=INFO)
    aioclient_mock.get(f"{discovered_base}/api/state", json=STATE)

    result = await hass.config_entries.flow.async_init(
        DOMAIN,
        context={"source": config_entries.SOURCE_ZEROCONF},
        data=_zeroconf("192.0.2.11", None),
    )
    assert result["type"] is FlowResultType.FORM
    assert result["step_id"] == "discovery_confirm"
    with patch("custom_components.sve_bridge.async_setup_entry", return_value=True):
        result = await hass.config_entries.flow.async_configure(
            result["flow_id"], {}
        )
    assert result["type"] is FlowResultType.CREATE_ENTRY
    assert result["data"][CONF_PORT] == 80


async def test_discovery_updates_existing_entry(
    hass: HomeAssistant, aioclient_mock, enable_custom_integrations
) -> None:
    """A known bridge at a new address updates the existing entry."""
    entry = _entry()
    entry.add_to_hass(hass)
    discovered_base = "http://192.0.2.20:8080"
    aioclient_mock.get(f"{discovered_base}/api/info", json=INFO)
    aioclient_mock.get(f"{discovered_base}/api/state", json=STATE)

    result = await hass.config_entries.flow.async_init(
        DOMAIN,
        context={"source": config_entries.SOURCE_ZEROCONF},
        data=_zeroconf("192.0.2.20", 8080),
    )
    assert result["type"] is FlowResultType.ABORT
    assert result["reason"] == "already_configured"
    assert entry.data[CONF_HOST] == "192.0.2.20"
    assert entry.data[CONF_PORT] == 8080
    assert len(hass.config_entries.async_entries(DOMAIN)) == 1


@pytest.mark.parametrize(
    ("target", "exception", "reason"),
    [
        (
            "custom_components.sve_bridge.config_flow.normalize_target",
            InvalidHost("host_empty"),
            "invalid_host",
        ),
        (
            "custom_components.sve_bridge.config_flow._validate_connection",
            CannotConnect("cannot_connect"),
            "cannot_connect",
        ),
        (
            "custom_components.sve_bridge.config_flow._validate_connection",
            InvalidResponse("invalid_state"),
            "invalid_response",
        ),
        (
            "custom_components.sve_bridge.config_flow._validate_connection",
            MissingIdentity("missing_identity"),
            "missing_identity",
        ),
        (
            "custom_components.sve_bridge.config_flow._validate_connection",
            RuntimeError("boom"),
            "unknown",
        ),
    ],
)
async def test_discovery_aborts_on_validation_error(
    hass: HomeAssistant,
    enable_custom_integrations,
    target: str,
    exception: Exception,
    reason: str,
) -> None:
    """Discovery failures abort with a translated reason."""
    with patch(target, side_effect=exception):
        result = await hass.config_entries.flow.async_init(
            DOMAIN,
            context={"source": config_entries.SOURCE_ZEROCONF},
            data=_zeroconf(),
        )
    assert result["type"] is FlowResultType.ABORT
    assert result["reason"] == reason


async def test_setup_entry_creates_entities(
    hass: HomeAssistant, aioclient_mock, enable_custom_integrations
) -> None:
    """Setup polls state and creates translated entities with stable IDs."""
    aioclient_mock.get(f"{BASE}/api/state", json=STATE)
    entry = _entry()
    entry.add_to_hass(hass)

    assert await hass.config_entries.async_setup(entry.entry_id)
    await hass.async_block_till_done()
    assert entry.state is config_entries.ConfigEntryState.LOADED

    pv = hass.states.get("sensor.sve_pv_total_power")
    assert pv is not None and pv.state == "1234"
    assert pv.attributes.get("unit_of_measurement") == "W"
    assert pv.name == "SVE PV total power"
    soc = hass.states.get("sensor.sve_battery_soc")
    assert soc is not None and soc.state == "67"
    soh = hass.states.get("sensor.sve_battery_soh")
    assert soh is not None and soh.state == "97"
    assert soh.attributes.get("unit_of_measurement") == "%"
    temp = hass.states.get("sensor.sve_inverter_temperature")
    assert temp is not None and temp.state == "41.5"

    # The present telemetry value whose validity bit is clear is unavailable.
    unavailable = hass.states.get("sensor.sve_pv1_voltage")
    assert unavailable is not None and unavailable.state == "unavailable"

    assert hass.states.get("binary_sensor.sve_inverter_connected").state == "on"
    assert hass.states.get("binary_sensor.sve_grid_connected").state == "on"

    registry = er.async_get(hass)
    entity_id = registry.async_get_entity_id(
        "sensor", DOMAIN, f"{SERIAL}_pv_total_power"
    )
    assert entity_id == "sensor.sve_pv_total_power"
    for key in ("firmware", "build", "inverter_frames", "inverter_errors"):
        diag_entry = registry.async_get(f"sensor.sve_{key}")
        assert diag_entry is not None
        assert diag_entry.disabled_by is er.RegistryEntryDisabler.INTEGRATION
        assert hass.states.get(f"sensor.sve_{key}") is None

    device = dr.async_get(hass).async_get_device_by_identifier(
        (DOMAIN, SERIAL), entry.entry_id
    )
    assert device is not None
    assert device.manufacturer == "SVE / Senergytec"
    assert device.model == "SVE-TEST-MODEL"
    assert device.sw_version == "sve-s3 0.9"
    assert device.serial_number == SERIAL

    assert await hass.config_entries.async_unload(entry.entry_id)
    await hass.async_block_till_done()


async def test_mac_identity_creates_mac_connection(
    hass: HomeAssistant, aioclient_mock, enable_custom_integrations
) -> None:
    """A MAC-based identity is stored as the device's MAC connection."""
    aioclient_mock.get(f"{BASE}/api/state", json=STATE)
    entry = _entry(MAC)
    entry.add_to_hass(hass)

    assert await hass.config_entries.async_setup(entry.entry_id)
    await hass.async_block_till_done()
    device = dr.async_get(hass).async_get_device_by_identifier(
        (DOMAIN, MAC), entry.entry_id
    )
    assert device is not None
    assert (dr.CONNECTION_NETWORK_MAC, MAC) in device.connections
    assert device.serial_number is None


async def test_device_info_without_firmware_omits_sw_version(
    hass: HomeAssistant, aioclient_mock, enable_custom_integrations
) -> None:
    """A state payload without firmware leaves sw_version unset."""
    state = {key: value for key, value in STATE.items() if key != "fw"}
    aioclient_mock.get(f"{BASE}/api/state", json=state)
    entry = _entry()
    entry.add_to_hass(hass)

    assert await hass.config_entries.async_setup(entry.entry_id)
    await hass.async_block_till_done()
    device = dr.async_get(hass).async_get_device_by_identifier(
        (DOMAIN, SERIAL), entry.entry_id
    )
    assert device is not None
    assert device.model == "SVE-TEST-MODEL"
    assert device.sw_version is None


async def test_disconnected_inverter_marks_entities_unavailable(
    hass: HomeAssistant, aioclient_mock, enable_custom_integrations
) -> None:
    """Inverter-dependent entities are unavailable while the link is down."""
    state = {**STATE, "inverter_connected": False}
    aioclient_mock.get(f"{BASE}/api/state", json=state)
    entry = _entry()
    entry.add_to_hass(hass)

    assert await hass.config_entries.async_setup(entry.entry_id)
    await hass.async_block_till_done()
    assert hass.states.get("sensor.sve_pv_total_power").state == "unavailable"
    assert hass.states.get("binary_sensor.sve_grid_connected").state == "unavailable"
    assert hass.states.get("binary_sensor.sve_inverter_connected").state == "off"


async def test_new_solar_touch_sensors_decode_api_fields(
    hass: HomeAssistant, aioclient_mock, enable_custom_integrations
) -> None:
    """New SolarTouch fields are exposed with the right keys, units and masks."""
    state = {
        **STATE,
        "inverter": {
            **STATE["inverter"],
            "valid_mask": (
                TF_PV_TOTAL_POWER
                | TF_WORK_MODE
                | TF_POWER_FACTOR
                | TF_AC_PHASES
                | TF_AC_OUTPUT
                | TF_BATTERY_COUNT
                | TF_BMS
                | TF_SELF_USE
            ),
            "work_mode": 0,
            "power_factor": 0.999,
            "load_power_l1": 786,
            "ac_voltage_l1": 235.4,
            "ac_frequency": 50.08,
            "battery_count": 1,
            "self_consumption": 0,
            "self_sufficiency": 99,
        },
    }
    aioclient_mock.get(f"{BASE}/api/state", json=state)
    entry = _entry()
    entry.add_to_hass(hass)
    assert await hass.config_entries.async_setup(entry.entry_id)
    await hass.async_block_till_done()

    assert hass.states.get("sensor.sve_work_mode").state == "0"
    assert hass.states.get("sensor.sve_power_factor").state == "0.999"
    assert hass.states.get("sensor.sve_load_power_l1").state == "786"
    assert hass.states.get("sensor.sve_ac_output_voltage_l1").state == "235.4"
    assert hass.states.get("sensor.sve_ac_output_frequency").state == "50.08"
    assert hass.states.get("sensor.sve_battery_count").state == "1"
    assert hass.states.get("sensor.sve_self_sufficiency").state == "99"
    registry = er.async_get(hass)
    bms_status = registry.async_get("sensor.sve_bms_status")
    assert bms_status is not None
    assert bms_status.disabled_by is er.RegistryEntryDisabler.INTEGRATION


async def test_battery_energy_totals_use_firmware_keys(
    hass: HomeAssistant, aioclient_mock, enable_custom_integrations
) -> None:
    """Battery energy totals read the bridge's batt_* state keys."""
    state = {
        **STATE,
        "inverter": {
            **STATE["inverter"],
            "valid_mask": STATE["inverter"]["valid_mask"] | TF_BATT_TOTAL_ENERGY,
            "batt_charge_total": 47.6,
            "batt_discharge_total": 43.5,
        },
    }
    aioclient_mock.get(f"{BASE}/api/state", json=state)
    entry = _entry()
    entry.add_to_hass(hass)
    assert await hass.config_entries.async_setup(entry.entry_id)
    await hass.async_block_till_done()

    charge = hass.states.get("sensor.sve_battery_charge_total")
    discharge = hass.states.get("sensor.sve_battery_discharge_total")
    assert charge is not None and discharge is not None
    assert float(charge.state) == pytest.approx(47.6)
    assert float(discharge.state) == pytest.approx(43.5)

async def test_single_phase_auto_hides_l2_l3_sensors(
    hass: HomeAssistant, aioclient_mock, enable_custom_integrations
) -> None:
    """A 1P model does not expose L2/L3 phase entities."""
    state = {
        **STATE,
        "model": "HB-SVE 1P/6K Plus",
        "inverter": {
            **STATE["inverter"],
            "valid_mask": STATE["inverter"]["valid_mask"] | TF_AC_PHASES,
            "load_power_l1": 100,
            "load_power_l2": 0,
            "load_power_l3": 0,
        },
    }
    aioclient_mock.get(f"{BASE}/api/state", json=state)
    entry = _entry()
    entry.add_to_hass(hass)
    assert await hass.config_entries.async_setup(entry.entry_id)
    await hass.async_block_till_done()

    assert hass.states.get("sensor.sve_load_power_l1").state == "100"
    assert hass.states.get("sensor.sve_load_power_l2") is None
    assert hass.states.get("sensor.sve_load_power_l3") is None
    registry = er.async_get(hass)
    assert (
        registry.async_get_entity_id(
            "sensor", DOMAIN, f"{SERIAL}_load_power_l2"
        )
        is None
    )
    assert (
        registry.async_get_entity_id(
            "sensor", DOMAIN, f"{SERIAL}_load_power_l3"
        )
        is None
    )
    device = dr.async_get(hass).async_get_device_by_identifier(
        (DOMAIN, SERIAL), entry.entry_id
    )
    assert device is not None
    assert device.model == "HB-SVE 1P/6K Plus"


async def test_single_phase_disables_existing_phase_entities(
    hass: HomeAssistant, aioclient_mock, enable_custom_integrations
) -> None:
    """Upgrading a 1P install hides old enabled L2/L3 entities."""
    state = {
        **STATE,
        "model": "HB-SVE 1P/6K Plus",
        "inverter": {
            **STATE["inverter"],
            "valid_mask": STATE["inverter"]["valid_mask"] | TF_AC_PHASES,
            "load_power_l1": 100,
            "load_power_l2": 0,
            "load_power_l3": 0,
        },
    }
    entry = _entry()
    entry.add_to_hass(hass)
    registry = er.async_get(hass)
    for key in ("load_power_l2", "load_power_l3"):
        registry.async_get_or_create(
            "sensor",
            DOMAIN,
            f"{SERIAL}_{key}",
            config_entry=entry,
            suggested_object_id=f"sve_{key}",
        )
    aioclient_mock.get(f"{BASE}/api/state", json=state)
    assert await hass.config_entries.async_setup(entry.entry_id)
    await hass.async_block_till_done()

    for key in ("load_power_l2", "load_power_l3"):
        registry_entry = registry.async_get(f"sensor.sve_{key}")
        assert registry_entry is not None
        assert registry_entry.disabled_by is er.RegistryEntryDisabler.INTEGRATION
        assert hass.states.get(f"sensor.sve_{key}") is None


async def test_three_phase_keeps_and_reenables_phase_entities(
    hass: HomeAssistant, aioclient_mock, enable_custom_integrations
) -> None:
    """A 3P model keeps L2/L3 and re-enables previously auto-disabled ones."""
    state = {
        **STATE,
        "model": "HB-SVE 3P/12K Plus",
        "inverter": {
            **STATE["inverter"],
            "valid_mask": STATE["inverter"]["valid_mask"] | TF_AC_PHASES,
            "load_power_l1": 100,
            "load_power_l2": 200,
            "load_power_l3": 300,
        },
    }
    entry = _entry()
    entry.add_to_hass(hass)
    registry = er.async_get(hass)
    l3 = registry.async_get_or_create(
        "sensor",
        DOMAIN,
        f"{SERIAL}_load_power_l3",
        config_entry=entry,
        suggested_object_id="sve_load_power_l3",
    )
    registry.async_update_entity(
        l3.entity_id, disabled_by=er.RegistryEntryDisabler.INTEGRATION
    )
    aioclient_mock.get(f"{BASE}/api/state", json=state)
    assert await hass.config_entries.async_setup(entry.entry_id)
    await hass.async_block_till_done()

    assert hass.states.get("sensor.sve_load_power_l2").state == "200"
    assert hass.states.get("sensor.sve_load_power_l3").state == "300"
    registry_entry = registry.async_get("sensor.sve_load_power_l3")
    assert registry_entry is not None
    assert registry_entry.disabled_by is None


async def test_phase_entities_hide_when_model_becomes_known(
    hass: HomeAssistant, aioclient_mock, enable_custom_integrations
) -> None:
    """Entities added before the model is known are disabled once it is."""
    state = {**STATE}
    aioclient_mock.get(f"{BASE}/api/state", json=state)
    entry = _entry()
    entry.add_to_hass(hass)
    assert await hass.config_entries.async_setup(entry.entry_id)
    await hass.async_block_till_done()
    assert hass.states.get("sensor.sve_load_power_l2") is not None

    entry.runtime_data.async_set_updated_data(
        {
            **state,
            "model": "HB-SVE 1P/6K Plus",
            "inverter": {
                **state["inverter"],
                "valid_mask": state["inverter"]["valid_mask"] | TF_AC_PHASES,
                "load_power_l2": 0,
                "load_power_l3": 0,
            },
        }
    )
    await hass.async_block_till_done()

    assert hass.states.get("sensor.sve_load_power_l2") is None
    assert hass.states.get("sensor.sve_load_power_l3") is None
    registry = er.async_get(hass)
    registry_entry = registry.async_get("sensor.sve_load_power_l2")
    assert registry_entry is not None
    assert registry_entry.disabled_by is er.RegistryEntryDisabler.INTEGRATION


async def test_single_phase_keeps_already_disabled_phase_entities(
    hass: HomeAssistant, aioclient_mock, enable_custom_integrations
) -> None:
    """Repeated 1P setup leaves an already-disabled L2 entity disabled."""
    state = {**STATE, "model": "HB-SVE 1P/6K Plus"}
    aioclient_mock.get(f"{BASE}/api/state", json=state)
    entry = _entry()
    entry.add_to_hass(hass)
    registry = er.async_get(hass)
    l2 = registry.async_get_or_create(
        "sensor",
        DOMAIN,
        f"{SERIAL}_load_power_l2",
        config_entry=entry,
        suggested_object_id="sve_load_power_l2",
    )
    registry.async_update_entity(
        l2.entity_id, disabled_by=er.RegistryEntryDisabler.INTEGRATION
    )

    assert await hass.config_entries.async_setup(entry.entry_id)
    await hass.async_block_till_done()
    registry_entry = registry.async_get(l2.entity_id)
    assert registry_entry is not None
    assert registry_entry.disabled_by is er.RegistryEntryDisabler.INTEGRATION
    assert hass.states.get(l2.entity_id) is None


async def test_phase_update_skips_missing_registry_entry(
    hass: HomeAssistant, monkeypatch: pytest.MonkeyPatch
) -> None:
    """A stale entity ID without a registry entry is ignored."""
    entry = _entry()
    entry.add_to_hass(hass)
    registry = er.async_get(hass)
    created = registry.async_get_or_create(
        "sensor",
        DOMAIN,
        f"{SERIAL}_load_power_l2",
        config_entry=entry,
        suggested_object_id="sve_load_power_l2",
    )
    real_async_get = registry.async_get

    def missing_entry(entity_id: str) -> er.RegistryEntry | None:
        if entity_id == created.entity_id:
            return None
        return real_async_get(entity_id)

    monkeypatch.setattr(registry, "async_get", missing_entry)
    sensor_module._update_phase_entities(hass, entry, 1)
    registry_entry = real_async_get(created.entity_id)
    assert registry_entry is not None
    assert registry_entry.disabled_by is None


async def test_missing_binary_value_becomes_unknown(
    hass: HomeAssistant, aioclient_mock, enable_custom_integrations
) -> None:
    """A non-boolean bridge field yields an unknown binary state."""
    state = {
        **STATE,
        "inverter": {**STATE["inverter"], "grid_connected": None},
    }
    aioclient_mock.get(f"{BASE}/api/state", json=state)
    entry = _entry()
    entry.add_to_hass(hass)

    assert await hass.config_entries.async_setup(entry.entry_id)
    await hass.async_block_till_done()
    assert hass.states.get("binary_sensor.sve_grid_connected").state == "unknown"


async def test_entities_unavailable_after_update_failure(
    hass: HomeAssistant, aioclient_mock, enable_custom_integrations
) -> None:
    """Entities become unavailable and recover with coordinator health."""
    aioclient_mock.get(f"{BASE}/api/state", json=STATE)
    entry = _entry()
    entry.add_to_hass(hass)
    assert await hass.config_entries.async_setup(entry.entry_id)
    await hass.async_block_till_done()

    coordinator = entry.runtime_data
    with patch.object(
        coordinator, "_async_update_data", side_effect=UpdateFailed("boom")
    ):
        await coordinator.async_refresh()
        await hass.async_block_till_done()
    assert hass.states.get("sensor.sve_pv_total_power").state == "unavailable"
    assert hass.states.get("binary_sensor.sve_inverter_connected").state == "unavailable"

    await coordinator.async_refresh()
    await hass.async_block_till_done()
    assert hass.states.get("sensor.sve_pv_total_power").state == "1234"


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


async def test_reconfigure_rejects_invalid_host(
    hass: HomeAssistant, enable_custom_integrations
) -> None:
    """An invalid address is shown on the reconfigure form."""
    entry = _entry()
    entry.add_to_hass(hass)
    result = await hass.config_entries.flow.async_init(
        DOMAIN,
        context={
            "source": config_entries.SOURCE_RECONFIGURE,
            "entry_id": entry.entry_id,
        },
    )
    result = await hass.config_entries.flow.async_configure(
        result["flow_id"], {"host": "bad host", "port": 80}
    )
    assert result["type"] is FlowResultType.FORM
    assert result["errors"] == {"base": "invalid_host"}


@pytest.mark.parametrize(
    ("exception", "error"),
    [
        (CannotConnect("cannot_connect"), "cannot_connect"),
        (InvalidResponse("invalid_state"), "invalid_response"),
        (MissingIdentity("missing_identity"), "missing_identity"),
        (RuntimeError("boom"), "unknown"),
    ],
)
async def test_reconfigure_reports_validation_errors(
    hass: HomeAssistant,
    enable_custom_integrations,
    exception: Exception,
    error: str,
) -> None:
    """Reconfigure surfaces validation errors without changing the entry."""
    entry = _entry()
    entry.add_to_hass(hass)
    result = await hass.config_entries.flow.async_init(
        DOMAIN,
        context={
            "source": config_entries.SOURCE_RECONFIGURE,
            "entry_id": entry.entry_id,
        },
    )
    with patch(
        "custom_components.sve_bridge.config_flow._validate_connection",
        side_effect=exception,
    ):
        result = await hass.config_entries.flow.async_configure(
            result["flow_id"], {"host": "192.0.2.10", "port": 8080}
        )
    assert result["type"] is FlowResultType.FORM
    assert result["errors"] == {"base": error}
    assert entry.data[CONF_HOST] == "sve-s3.local"


async def test_reconfigure_aborts_on_identity_mismatch(
    hass: HomeAssistant, aioclient_mock, enable_custom_integrations
) -> None:
    """A different device at the new address is not accepted."""
    entry = _entry()
    entry.add_to_hass(hass)
    new_base = "http://192.0.2.30:8080"
    aioclient_mock.get(f"{new_base}/api/info", json=INFO)
    aioclient_mock.get(
        f"{new_base}/api/state", json={**STATE, "serial": "OTHER"}
    )
    result = await hass.config_entries.flow.async_init(
        DOMAIN,
        context={
            "source": config_entries.SOURCE_RECONFIGURE,
            "entry_id": entry.entry_id,
        },
    )
    result = await hass.config_entries.flow.async_configure(
        result["flow_id"], {"host": "192.0.2.30", "port": 8080}
    )
    assert result["type"] is FlowResultType.ABORT
    assert result["reason"] == "unique_id_mismatch"
    assert entry.data[CONF_HOST] == "sve-s3.local"


@pytest.mark.parametrize(
    "response",
    [
        {"status": 500},
        {"text": "not json"},
        {"exc": aiohttp.ClientError("refused")},
    ],
)
async def test_setup_retries_on_transport_or_payload_error(
    hass: HomeAssistant,
    aioclient_mock,
    enable_custom_integrations,
    response: dict[str, Any],
) -> None:
    """Coordinator transport and JSON errors lead to setup retry."""
    aioclient_mock.get(f"{BASE}/api/state", **response)
    entry = _entry()
    entry.add_to_hass(hass)

    assert not await hass.config_entries.async_setup(entry.entry_id)
    await hass.async_block_till_done()
    assert entry.state is config_entries.ConfigEntryState.SETUP_RETRY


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
