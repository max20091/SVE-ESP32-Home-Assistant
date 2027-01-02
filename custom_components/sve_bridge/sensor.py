"""Sensor entities for the SVE Bridge integration."""
from __future__ import annotations

from collections.abc import Mapping
from dataclasses import dataclass
from typing import TYPE_CHECKING, Any

from homeassistant.components.sensor import (
    SensorDeviceClass,
    SensorEntity,
    SensorEntityDescription,
    SensorStateClass,
)
from homeassistant.const import EntityCategory
from homeassistant.core import HomeAssistant, callback
from homeassistant.helpers import entity_registry as er
from homeassistant.helpers.entity_platform import AddEntitiesCallback

from .capabilities import entity_phase, phase_count_from_model
from .const import (
    CONF_BRIDGE_ID,
    DOMAIN,
    TF_AC_OUTPUT,
    TF_AC_PHASES,
    TF_BACKUP_DETAIL,
    TF_BACKUP_POWER,
    TF_BATT_CURRENT,
    TF_BATT_ENERGY,
    TF_BATT_POWER,
    TF_BATT_SOC,
    TF_BATT_SOH,
    TF_BATT_TEMP,
    TF_BATT_TOTAL_ENERGY,
    TF_BATT_VOLTAGE,
    TF_BATTERY_COUNT,
    TF_BMS,
    TF_BMS_ERROR,
    TF_CURRENT_ALARM,
    TF_ENERGY_TODAY,
    TF_ENERGY_TOTAL,
    TF_GEN_POWER,
    TF_GENERATOR_DETAIL,
    TF_GRID_ENERGY,
    TF_GRID_FREQ,
    TF_GRID_POWER,
    TF_GRID_VOLTAGE,
    TF_INVERTER_TEMP,
    TF_LOAD_ENERGY,
    TF_LOAD_POWER,
    TF_PEAK_POWER,
    TF_POWER_FACTOR,
    TF_PV2_CURRENT,
    TF_PV2_POWER,
    TF_PV2_VOLTAGE,
    TF_PV_CURRENT,
    TF_PV_POWER,
    TF_PV_TOTAL_POWER,
    TF_PV_VOLTAGE,
    TF_REACTIVE_POWER,
    TF_SELF_USE,
    TF_SMART_POWER,
    TF_WORK_MODE,
)
from .coordinator import SveBridgeCoordinator
from .entity import SveBridgeEntity
from .values import ValueKind, read_value

if TYPE_CHECKING:
    from . import SveBridgeConfigEntry

PARALLEL_UPDATES = 0


@dataclass(frozen=True, kw_only=True)
class SveSensorDescription(SensorEntityDescription):
    """Description for one bridge sensor."""

    path: tuple[str, ...]
    value_kind: ValueKind = "number"
    require_source: str | None = None
    mask_bit: int | None = None


def _sensor(
    key: str,
    mask_bit: int,
    *,
    unit: str | None = None,
    device_class: SensorDeviceClass | None = None,
    state_class: SensorStateClass | None = None,
    diagnostic: bool = False,
    enabled: bool = True,
    field: str | None = None,
) -> SveSensorDescription:
    """Describe one numeric inverter field stored under /api/state.inverter."""
    return SveSensorDescription(
        key=key,
        path=("inverter", field or key),
        native_unit_of_measurement=unit,
        device_class=device_class,
        state_class=state_class,
        require_source="inverter",
        mask_bit=mask_bit,
        entity_category=EntityCategory.DIAGNOSTIC if diagnostic else None,
        entity_registry_enabled_default=enabled,
    )


SENSOR_DESCRIPTIONS: tuple[SveSensorDescription, ...] = (
    SveSensorDescription(
        key="pv_total_power",
        path=("inverter", "pv_total_power"),
        native_unit_of_measurement="W",
        device_class=SensorDeviceClass.POWER,
        state_class=SensorStateClass.MEASUREMENT,
        require_source="inverter",
        mask_bit=TF_PV_TOTAL_POWER,
    ),
    SveSensorDescription(
        key="pv1_voltage",
        path=("inverter", "pv1_voltage"),
        native_unit_of_measurement="V",
        device_class=SensorDeviceClass.VOLTAGE,
        state_class=SensorStateClass.MEASUREMENT,
        require_source="inverter",
        mask_bit=TF_PV_VOLTAGE,
    ),
    SveSensorDescription(
        key="pv1_current",
        path=("inverter", "pv1_current"),
        native_unit_of_measurement="A",
        device_class=SensorDeviceClass.CURRENT,
        state_class=SensorStateClass.MEASUREMENT,
        require_source="inverter",
        mask_bit=TF_PV_CURRENT,
    ),
    SveSensorDescription(
        key="pv1_power",
        path=("inverter", "pv1_power"),
        native_unit_of_measurement="W",
        device_class=SensorDeviceClass.POWER,
        state_class=SensorStateClass.MEASUREMENT,
        require_source="inverter",
        mask_bit=TF_PV_POWER,
    ),
    SveSensorDescription(
        key="pv2_voltage",
        path=("inverter", "pv2_voltage"),
        native_unit_of_measurement="V",
        device_class=SensorDeviceClass.VOLTAGE,
        state_class=SensorStateClass.MEASUREMENT,
        require_source="inverter",
        mask_bit=TF_PV2_VOLTAGE,
    ),
    SveSensorDescription(
        key="pv2_current",
        path=("inverter", "pv2_current"),
        native_unit_of_measurement="A",
        device_class=SensorDeviceClass.CURRENT,
        state_class=SensorStateClass.MEASUREMENT,
        require_source="inverter",
        mask_bit=TF_PV2_CURRENT,
    ),
    SveSensorDescription(
        key="pv2_power",
        path=("inverter", "pv2_power"),
        native_unit_of_measurement="W",
        device_class=SensorDeviceClass.POWER,
        state_class=SensorStateClass.MEASUREMENT,
        require_source="inverter",
        mask_bit=TF_PV2_POWER,
    ),
    SveSensorDescription(
        key="grid_voltage",
        path=("inverter", "grid_voltage"),
        native_unit_of_measurement="V",
        device_class=SensorDeviceClass.VOLTAGE,
        state_class=SensorStateClass.MEASUREMENT,
        require_source="inverter",
        mask_bit=TF_GRID_VOLTAGE,
    ),
    SveSensorDescription(
        key="grid_frequency",
        path=("inverter", "grid_freq"),
        native_unit_of_measurement="Hz",
        device_class=SensorDeviceClass.FREQUENCY,
        state_class=SensorStateClass.MEASUREMENT,
        require_source="inverter",
        mask_bit=TF_GRID_FREQ,
    ),
    SveSensorDescription(
        key="grid_power",
        path=("inverter", "grid_power"),
        native_unit_of_measurement="W",
        device_class=SensorDeviceClass.POWER,
        state_class=SensorStateClass.MEASUREMENT,
        require_source="inverter",
        mask_bit=TF_GRID_POWER,
    ),
    SveSensorDescription(
        key="load_power",
        path=("inverter", "load_power"),
        native_unit_of_measurement="W",
        device_class=SensorDeviceClass.POWER,
        state_class=SensorStateClass.MEASUREMENT,
        require_source="inverter",
        mask_bit=TF_LOAD_POWER,
    ),
    SveSensorDescription(
        key="battery_soc",
        path=("battery", "soc"),
        native_unit_of_measurement="%",
        device_class=SensorDeviceClass.BATTERY,
        state_class=SensorStateClass.MEASUREMENT,
        require_source="inverter",
        mask_bit=TF_BATT_SOC,
    ),
    SveSensorDescription(
        key="battery_soh",
        path=("battery", "soh"),
        native_unit_of_measurement="%",
        state_class=SensorStateClass.MEASUREMENT,
        require_source="inverter",
        mask_bit=TF_BATT_SOH,
    ),
    SveSensorDescription(
        key="battery_voltage",
        path=("battery", "voltage"),
        native_unit_of_measurement="V",
        device_class=SensorDeviceClass.VOLTAGE,
        state_class=SensorStateClass.MEASUREMENT,
        require_source="inverter",
        mask_bit=TF_BATT_VOLTAGE,
    ),
    SveSensorDescription(
        key="battery_current",
        path=("battery", "current"),
        native_unit_of_measurement="A",
        device_class=SensorDeviceClass.CURRENT,
        state_class=SensorStateClass.MEASUREMENT,
        require_source="inverter",
        mask_bit=TF_BATT_CURRENT,
    ),
    SveSensorDescription(
        key="battery_power",
        path=("battery", "power"),
        native_unit_of_measurement="W",
        device_class=SensorDeviceClass.POWER,
        state_class=SensorStateClass.MEASUREMENT,
        require_source="inverter",
        mask_bit=TF_BATT_POWER,
    ),
    SveSensorDescription(
        key="battery_temperature",
        path=("battery", "temp"),
        native_unit_of_measurement="\u00b0C",
        device_class=SensorDeviceClass.TEMPERATURE,
        state_class=SensorStateClass.MEASUREMENT,
        require_source="inverter",
        mask_bit=TF_BATT_TEMP,
    ),
    SveSensorDescription(
        key="backup_power",
        path=("inverter", "backup_power"),
        native_unit_of_measurement="W",
        device_class=SensorDeviceClass.POWER,
        state_class=SensorStateClass.MEASUREMENT,
        require_source="inverter",
        mask_bit=TF_BACKUP_POWER,
    ),
    SveSensorDescription(
        key="smart_load_power",
        path=("inverter", "smart_power"),
        native_unit_of_measurement="W",
        device_class=SensorDeviceClass.POWER,
        state_class=SensorStateClass.MEASUREMENT,
        require_source="inverter",
        mask_bit=TF_SMART_POWER,
    ),
    SveSensorDescription(
        key="generator_power",
        path=("inverter", "gen_power"),
        native_unit_of_measurement="W",
        device_class=SensorDeviceClass.POWER,
        state_class=SensorStateClass.MEASUREMENT,
        require_source="inverter",
        mask_bit=TF_GEN_POWER,
    ),
    SveSensorDescription(
        key="work_mode",
        path=("inverter", "work_mode"),
        value_kind="work_mode",
        require_source="inverter",
        mask_bit=TF_WORK_MODE,
    ),
    SveSensorDescription(
        key="load_energy_today",
        path=("inverter", "load_energy_today"),
        native_unit_of_measurement="kWh",
        device_class=SensorDeviceClass.ENERGY,
        state_class=SensorStateClass.TOTAL_INCREASING,
        require_source="inverter",
        mask_bit=TF_LOAD_ENERGY,
    ),
    SveSensorDescription(
        key="load_energy_total",
        path=("inverter", "load_energy_total"),
        native_unit_of_measurement="kWh",
        device_class=SensorDeviceClass.ENERGY,
        state_class=SensorStateClass.TOTAL_INCREASING,
        require_source="inverter",
        mask_bit=TF_LOAD_ENERGY,
    ),
    SveSensorDescription(
        key="battery_charge_today",
        path=("inverter", "batt_charge_today"),
        native_unit_of_measurement="kWh",
        device_class=SensorDeviceClass.ENERGY,
        state_class=SensorStateClass.TOTAL_INCREASING,
        require_source="inverter",
        mask_bit=TF_BATT_ENERGY,
    ),
    SveSensorDescription(
        key="battery_discharge_today",
        path=("inverter", "batt_discharge_today"),
        native_unit_of_measurement="kWh",
        device_class=SensorDeviceClass.ENERGY,
        state_class=SensorStateClass.TOTAL_INCREASING,
        require_source="inverter",
        mask_bit=TF_BATT_ENERGY,
    ),
    SveSensorDescription(
        key="pv_energy_today",
        path=("inverter", "pv_energy_today"),
        native_unit_of_measurement="kWh",
        device_class=SensorDeviceClass.ENERGY,
        state_class=SensorStateClass.TOTAL_INCREASING,
        require_source="inverter",
        mask_bit=TF_ENERGY_TODAY,
    ),
    SveSensorDescription(
        key="pv_energy_total",
        path=("inverter", "pv_energy_total"),
        native_unit_of_measurement="kWh",
        device_class=SensorDeviceClass.ENERGY,
        state_class=SensorStateClass.TOTAL_INCREASING,
        require_source="inverter",
        mask_bit=TF_ENERGY_TOTAL,
    ),
    SveSensorDescription(
        key="grid_import_today",
        path=("inverter", "grid_import_today"),
        native_unit_of_measurement="kWh",
        device_class=SensorDeviceClass.ENERGY,
        state_class=SensorStateClass.TOTAL_INCREASING,
        require_source="inverter",
        mask_bit=TF_GRID_ENERGY,
    ),
    SveSensorDescription(
        key="grid_export_today",
        path=("inverter", "grid_export_today"),
        native_unit_of_measurement="kWh",
        device_class=SensorDeviceClass.ENERGY,
        state_class=SensorStateClass.TOTAL_INCREASING,
        require_source="inverter",
        mask_bit=TF_GRID_ENERGY,
    ),
    SveSensorDescription(
        key="grid_import_total",
        path=("inverter", "grid_import_total"),
        native_unit_of_measurement="kWh",
        device_class=SensorDeviceClass.ENERGY,
        state_class=SensorStateClass.TOTAL_INCREASING,
        require_source="inverter",
        mask_bit=TF_GRID_ENERGY,
    ),
    SveSensorDescription(
        key="grid_export_total",
        path=("inverter", "grid_export_total"),
        native_unit_of_measurement="kWh",
        device_class=SensorDeviceClass.ENERGY,
        state_class=SensorStateClass.TOTAL_INCREASING,
        require_source="inverter",
        mask_bit=TF_GRID_ENERGY,
    ),
    SveSensorDescription(
        key="inverter_temperature",
        path=("inverter", "temperature"),
        native_unit_of_measurement="\u00b0C",
        device_class=SensorDeviceClass.TEMPERATURE,
        state_class=SensorStateClass.MEASUREMENT,
        require_source="inverter",
        mask_bit=TF_INVERTER_TEMP,
    ),
    _sensor("power_factor", TF_POWER_FACTOR, state_class=SensorStateClass.MEASUREMENT),
    _sensor(
        "reactive_power",
        TF_REACTIVE_POWER,
        unit="var",
        device_class=SensorDeviceClass.REACTIVE_POWER,
        state_class=SensorStateClass.MEASUREMENT,
    ),
    _sensor(
        "peak_power_today",
        TF_PEAK_POWER,
        unit="W",
        device_class=SensorDeviceClass.POWER,
        state_class=SensorStateClass.MEASUREMENT,
    ),
    _sensor(
        "load_power_l1",
        TF_AC_PHASES,
        unit="W",
        device_class=SensorDeviceClass.POWER,
        state_class=SensorStateClass.MEASUREMENT,
    ),
    _sensor(
        "grid_power_l1",
        TF_AC_PHASES,
        unit="W",
        device_class=SensorDeviceClass.POWER,
        state_class=SensorStateClass.MEASUREMENT,
    ),
    _sensor(
        "inverter_power_l1",
        TF_AC_PHASES,
        unit="W",
        device_class=SensorDeviceClass.POWER,
        state_class=SensorStateClass.MEASUREMENT,
    ),
    _sensor(
        "load_power_l2",
        TF_AC_PHASES,
        unit="W",
        device_class=SensorDeviceClass.POWER,
        state_class=SensorStateClass.MEASUREMENT,
    ),
    _sensor(
        "grid_power_l2",
        TF_AC_PHASES,
        unit="W",
        device_class=SensorDeviceClass.POWER,
        state_class=SensorStateClass.MEASUREMENT,
    ),
    _sensor(
        "inverter_power_l2",
        TF_AC_PHASES,
        unit="W",
        device_class=SensorDeviceClass.POWER,
        state_class=SensorStateClass.MEASUREMENT,
    ),
    _sensor(
        "load_power_l3",
        TF_AC_PHASES,
        unit="W",
        device_class=SensorDeviceClass.POWER,
        state_class=SensorStateClass.MEASUREMENT,
    ),
    _sensor(
        "grid_power_l3",
        TF_AC_PHASES,
        unit="W",
        device_class=SensorDeviceClass.POWER,
        state_class=SensorStateClass.MEASUREMENT,
    ),
    _sensor(
        "inverter_power_l3",
        TF_AC_PHASES,
        unit="W",
        device_class=SensorDeviceClass.POWER,
        state_class=SensorStateClass.MEASUREMENT,
    ),
    _sensor(
        "grid_voltage_l2",
        TF_AC_PHASES,
        unit="V",
        device_class=SensorDeviceClass.VOLTAGE,
        state_class=SensorStateClass.MEASUREMENT,
    ),
    _sensor(
        "grid_voltage_l3",
        TF_AC_PHASES,
        unit="V",
        device_class=SensorDeviceClass.VOLTAGE,
        state_class=SensorStateClass.MEASUREMENT,
    ),
    _sensor(
        "grid_current_l1",
        TF_AC_PHASES,
        unit="A",
        device_class=SensorDeviceClass.CURRENT,
        state_class=SensorStateClass.MEASUREMENT,
    ),
    _sensor(
        "grid_current_l2",
        TF_AC_PHASES,
        unit="A",
        device_class=SensorDeviceClass.CURRENT,
        state_class=SensorStateClass.MEASUREMENT,
    ),
    _sensor(
        "grid_current_l3",
        TF_AC_PHASES,
        unit="A",
        device_class=SensorDeviceClass.CURRENT,
        state_class=SensorStateClass.MEASUREMENT,
    ),
    _sensor(
        "ac_voltage_l1",
        TF_AC_OUTPUT,
        unit="V",
        device_class=SensorDeviceClass.VOLTAGE,
        state_class=SensorStateClass.MEASUREMENT,
    ),
    _sensor(
        "ac_current_l1",
        TF_AC_OUTPUT,
        unit="A",
        device_class=SensorDeviceClass.CURRENT,
        state_class=SensorStateClass.MEASUREMENT,
    ),
    _sensor(
        "ac_power_l1",
        TF_AC_OUTPUT,
        unit="W",
        device_class=SensorDeviceClass.POWER,
        state_class=SensorStateClass.MEASUREMENT,
    ),
    _sensor(
        "ac_voltage_l2",
        TF_AC_OUTPUT,
        unit="V",
        device_class=SensorDeviceClass.VOLTAGE,
        state_class=SensorStateClass.MEASUREMENT,
    ),
    _sensor(
        "ac_current_l2",
        TF_AC_OUTPUT,
        unit="A",
        device_class=SensorDeviceClass.CURRENT,
        state_class=SensorStateClass.MEASUREMENT,
    ),
    _sensor(
        "ac_power_l2",
        TF_AC_OUTPUT,
        unit="W",
        device_class=SensorDeviceClass.POWER,
        state_class=SensorStateClass.MEASUREMENT,
    ),
    _sensor(
        "ac_voltage_l3",
        TF_AC_OUTPUT,
        unit="V",
        device_class=SensorDeviceClass.VOLTAGE,
        state_class=SensorStateClass.MEASUREMENT,
    ),
    _sensor(
        "ac_current_l3",
        TF_AC_OUTPUT,
        unit="A",
        device_class=SensorDeviceClass.CURRENT,
        state_class=SensorStateClass.MEASUREMENT,
    ),
    _sensor(
        "ac_power_l3",
        TF_AC_OUTPUT,
        unit="W",
        device_class=SensorDeviceClass.POWER,
        state_class=SensorStateClass.MEASUREMENT,
    ),
    _sensor(
        "ac_frequency",
        TF_AC_OUTPUT,
        unit="Hz",
        device_class=SensorDeviceClass.FREQUENCY,
        state_class=SensorStateClass.MEASUREMENT,
    ),
    _sensor(
        "gen_voltage_l1",
        TF_GENERATOR_DETAIL,
        unit="V",
        device_class=SensorDeviceClass.VOLTAGE,
        state_class=SensorStateClass.MEASUREMENT,
    ),
    _sensor(
        "gen_current_l1",
        TF_GENERATOR_DETAIL,
        unit="A",
        device_class=SensorDeviceClass.CURRENT,
        state_class=SensorStateClass.MEASUREMENT,
    ),
    _sensor(
        "gen_power_l1",
        TF_GENERATOR_DETAIL,
        unit="W",
        device_class=SensorDeviceClass.POWER,
        state_class=SensorStateClass.MEASUREMENT,
    ),
    _sensor(
        "gen_voltage_l2",
        TF_GENERATOR_DETAIL,
        unit="V",
        device_class=SensorDeviceClass.VOLTAGE,
        state_class=SensorStateClass.MEASUREMENT,
    ),
    _sensor(
        "gen_current_l2",
        TF_GENERATOR_DETAIL,
        unit="A",
        device_class=SensorDeviceClass.CURRENT,
        state_class=SensorStateClass.MEASUREMENT,
    ),
    _sensor(
        "gen_power_l2",
        TF_GENERATOR_DETAIL,
        unit="W",
        device_class=SensorDeviceClass.POWER,
        state_class=SensorStateClass.MEASUREMENT,
    ),
    _sensor(
        "gen_voltage_l3",
        TF_GENERATOR_DETAIL,
        unit="V",
        device_class=SensorDeviceClass.VOLTAGE,
        state_class=SensorStateClass.MEASUREMENT,
    ),
    _sensor(
        "gen_current_l3",
        TF_GENERATOR_DETAIL,
        unit="A",
        device_class=SensorDeviceClass.CURRENT,
        state_class=SensorStateClass.MEASUREMENT,
    ),
    _sensor(
        "gen_power_l3",
        TF_GENERATOR_DETAIL,
        unit="W",
        device_class=SensorDeviceClass.POWER,
        state_class=SensorStateClass.MEASUREMENT,
    ),
    _sensor(
        "gen_frequency",
        TF_GENERATOR_DETAIL,
        unit="Hz",
        device_class=SensorDeviceClass.FREQUENCY,
        state_class=SensorStateClass.MEASUREMENT,
    ),
    _sensor(
        "gen_energy_today",
        TF_GENERATOR_DETAIL,
        unit="kWh",
        device_class=SensorDeviceClass.ENERGY,
        state_class=SensorStateClass.TOTAL_INCREASING,
    ),
    _sensor(
        "gen_energy_total",
        TF_GENERATOR_DETAIL,
        unit="kWh",
        device_class=SensorDeviceClass.ENERGY,
        state_class=SensorStateClass.TOTAL_INCREASING,
    ),
    _sensor(
        "backup_voltage_l1",
        TF_BACKUP_DETAIL,
        unit="V",
        device_class=SensorDeviceClass.VOLTAGE,
        state_class=SensorStateClass.MEASUREMENT,
    ),
    _sensor(
        "backup_current_l1",
        TF_BACKUP_DETAIL,
        unit="A",
        device_class=SensorDeviceClass.CURRENT,
        state_class=SensorStateClass.MEASUREMENT,
    ),
    _sensor(
        "backup_power_l1",
        TF_BACKUP_DETAIL,
        unit="W",
        device_class=SensorDeviceClass.POWER,
        state_class=SensorStateClass.MEASUREMENT,
    ),
    _sensor(
        "backup_voltage_l2",
        TF_BACKUP_DETAIL,
        unit="V",
        device_class=SensorDeviceClass.VOLTAGE,
        state_class=SensorStateClass.MEASUREMENT,
    ),
    _sensor(
        "backup_current_l2",
        TF_BACKUP_DETAIL,
        unit="A",
        device_class=SensorDeviceClass.CURRENT,
        state_class=SensorStateClass.MEASUREMENT,
    ),
    _sensor(
        "backup_power_l2",
        TF_BACKUP_DETAIL,
        unit="W",
        device_class=SensorDeviceClass.POWER,
        state_class=SensorStateClass.MEASUREMENT,
    ),
    _sensor(
        "backup_voltage_l3",
        TF_BACKUP_DETAIL,
        unit="V",
        device_class=SensorDeviceClass.VOLTAGE,
        state_class=SensorStateClass.MEASUREMENT,
    ),
    _sensor(
        "backup_current_l3",
        TF_BACKUP_DETAIL,
        unit="A",
        device_class=SensorDeviceClass.CURRENT,
        state_class=SensorStateClass.MEASUREMENT,
    ),
    _sensor(
        "backup_power_l3",
        TF_BACKUP_DETAIL,
        unit="W",
        device_class=SensorDeviceClass.POWER,
        state_class=SensorStateClass.MEASUREMENT,
    ),
    _sensor(
        "backup_apparent_power",
        TF_BACKUP_DETAIL,
        unit="VA",
        device_class=SensorDeviceClass.APPARENT_POWER,
        state_class=SensorStateClass.MEASUREMENT,
    ),
    _sensor(
        "backup_frequency",
        TF_BACKUP_DETAIL,
        unit="Hz",
        device_class=SensorDeviceClass.FREQUENCY,
        state_class=SensorStateClass.MEASUREMENT,
    ),
    _sensor(
        "backup_energy_today",
        TF_BACKUP_DETAIL,
        unit="kWh",
        device_class=SensorDeviceClass.ENERGY,
        state_class=SensorStateClass.TOTAL_INCREASING,
    ),
    _sensor(
        "backup_energy_total",
        TF_BACKUP_DETAIL,
        unit="kWh",
        device_class=SensorDeviceClass.ENERGY,
        state_class=SensorStateClass.TOTAL_INCREASING,
    ),
    _sensor("battery_count", TF_BATTERY_COUNT, state_class=SensorStateClass.MEASUREMENT),
    _sensor(
        "battery_charge_total",
        TF_BATT_TOTAL_ENERGY,
        field="batt_charge_total",
        unit="kWh",
        device_class=SensorDeviceClass.ENERGY,
        state_class=SensorStateClass.TOTAL_INCREASING,
    ),
    _sensor(
        "battery_discharge_total",
        TF_BATT_TOTAL_ENERGY,
        field="batt_discharge_total",
        unit="kWh",
        device_class=SensorDeviceClass.ENERGY,
        state_class=SensorStateClass.TOTAL_INCREASING,
    ),
    _sensor(
        "bms_charge_limit_voltage",
        TF_BMS,
        unit="V",
        device_class=SensorDeviceClass.VOLTAGE,
        state_class=SensorStateClass.MEASUREMENT,
    ),
    _sensor(
        "bms_charge_limit_current",
        TF_BMS,
        unit="A",
        device_class=SensorDeviceClass.CURRENT,
        state_class=SensorStateClass.MEASUREMENT,
    ),
    _sensor(
        "bms_discharge_limit_voltage",
        TF_BMS,
        unit="V",
        device_class=SensorDeviceClass.VOLTAGE,
        state_class=SensorStateClass.MEASUREMENT,
    ),
    _sensor(
        "bms_discharge_limit_current",
        TF_BMS,
        unit="A",
        device_class=SensorDeviceClass.CURRENT,
        state_class=SensorStateClass.MEASUREMENT,
    ),
    _sensor("bms_status", TF_BMS, diagnostic=True, enabled=False),
    _sensor("bms_warning", TF_BMS, diagnostic=True, enabled=False),
    _sensor("bms_protect", TF_BMS, diagnostic=True, enabled=False),
    _sensor(
        "self_consumption",
        TF_SELF_USE,
        unit="%",
        state_class=SensorStateClass.MEASUREMENT,
    ),
    _sensor(
        "self_sufficiency",
        TF_SELF_USE,
        unit="%",
        state_class=SensorStateClass.MEASUREMENT,
    ),
    _sensor("current_alarm", TF_CURRENT_ALARM, diagnostic=True, enabled=False),
    _sensor("new_current_alarm", TF_CURRENT_ALARM, diagnostic=True, enabled=False),
    _sensor("battery_error_code", TF_BMS_ERROR, diagnostic=True, enabled=False),
    _sensor("bms_error_bits", TF_BMS_ERROR, diagnostic=True, enabled=False),
    SveSensorDescription(
        key="firmware",
        path=("fw",),
        value_kind="text",
        entity_category=EntityCategory.DIAGNOSTIC,
        entity_registry_enabled_default=False,
    ),
    SveSensorDescription(
        key="build",
        path=("build",),
        value_kind="text",
        entity_category=EntityCategory.DIAGNOSTIC,
        entity_registry_enabled_default=False,
    ),
    SveSensorDescription(
        key="inverter_frames",
        path=("inv_frames",),
        native_unit_of_measurement="frames",
        state_class=SensorStateClass.MEASUREMENT,
        entity_category=EntityCategory.DIAGNOSTIC,
        entity_registry_enabled_default=False,
    ),
    SveSensorDescription(
        key="inverter_errors",
        path=("inv_errors",),
        native_unit_of_measurement="errors",
        state_class=SensorStateClass.MEASUREMENT,
        entity_category=EntityCategory.DIAGNOSTIC,
        entity_registry_enabled_default=False,
    ),
)


class SveBridgeSensor(SveBridgeEntity, SensorEntity):
    """Representation of one SVE Bridge sensor."""

    entity_description: SveSensorDescription

    def __init__(
        self,
        coordinator: SveBridgeCoordinator,
        entry: SveBridgeConfigEntry,
        description: SveSensorDescription,
    ) -> None:
        super().__init__(coordinator, entry)
        self.entity_description = description
        self._require_source = description.require_source
        self._mask_bit = description.mask_bit
        self._attr_unique_id = f"{entry.data[CONF_BRIDGE_ID]}_{description.key}"
        self._attr_translation_key = description.key
        self._attr_native_unit_of_measurement = (
            description.native_unit_of_measurement
        )
        self._attr_device_class = description.device_class
        self._attr_state_class = description.state_class
        self._attr_entity_category = description.entity_category

    @property
    def native_value(self) -> Any:
        return read_value(
            self.coordinator.data,
            self.entity_description.path,
            self.entity_description.value_kind,
        )


def _model_from_data(data: object) -> object:
    return data.get("model") if isinstance(data, Mapping) else None


def _update_phase_entities(
    hass: HomeAssistant, entry: SveBridgeConfigEntry, phase_count: int
) -> None:
    """Disable phase entities beyond the inverter's capability."""
    registry = er.async_get(hass)
    bridge_id = str(entry.data[CONF_BRIDGE_ID])
    for description in SENSOR_DESCRIPTIONS:
        required = entity_phase(description.key)
        if required is None:
            continue
        entity_id = registry.async_get_entity_id(
            "sensor", DOMAIN, f"{bridge_id}_{description.key}"
        )
        if entity_id is None:
            continue
        registry_entry = registry.async_get(entity_id)
        if registry_entry is None:
            continue
        if required > phase_count:
            if registry_entry.disabled_by is None:
                registry.async_update_entity(
                    entity_id,
                    disabled_by=er.RegistryEntryDisabler.INTEGRATION,
                )
        elif registry_entry.disabled_by is er.RegistryEntryDisabler.INTEGRATION:
            registry.async_update_entity(entity_id, disabled_by=None)


def _supports_phase(key: str, phase_count: int) -> bool:
    required = entity_phase(key)
    return required is None or required <= phase_count


async def async_setup_entry(
    hass: HomeAssistant,
    entry: SveBridgeConfigEntry,
    async_add_entities: AddEntitiesCallback,
) -> None:
    """Create the bridge sensors."""
    coordinator: SveBridgeCoordinator = entry.runtime_data
    phase_count = phase_count_from_model(_model_from_data(coordinator.data))
    if phase_count is None:
        # The inverter model may not be known until telemetry arrives. Add all
        # entities for now; once the model identifies the phase count, disable
        # the entities for phases this inverter does not have.
        async_add_entities(
            SveBridgeSensor(coordinator, entry, description)
            for description in SENSOR_DESCRIPTIONS
        )
        applied_phase: int | None = None

        @callback
        def _apply_phase_capability() -> None:
            nonlocal applied_phase
            current = phase_count_from_model(_model_from_data(coordinator.data))
            if current is None or current == applied_phase:
                return
            applied_phase = current
            _update_phase_entities(hass, entry, current)

        entry.async_on_unload(
            coordinator.async_add_listener(_apply_phase_capability)
        )
        _apply_phase_capability()
        return

    _update_phase_entities(hass, entry, phase_count)
    async_add_entities(
        SveBridgeSensor(coordinator, entry, description)
        for description in SENSOR_DESCRIPTIONS
        if _supports_phase(description.key, phase_count)
    )
