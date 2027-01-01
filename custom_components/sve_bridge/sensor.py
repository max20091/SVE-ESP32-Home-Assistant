"""Sensor entities for the SVE Bridge integration."""
from __future__ import annotations

from dataclasses import dataclass
from typing import TYPE_CHECKING, Any

from homeassistant.components.sensor import (
    SensorDeviceClass,
    SensorEntity,
    SensorEntityDescription,
    SensorStateClass,
)
from homeassistant.core import HomeAssistant
from homeassistant.helpers.entity import EntityCategory
from homeassistant.helpers.entity_platform import AddEntitiesCallback

from .const import (
    CONF_BRIDGE_ID,
    TF_BACKUP_POWER,
    TF_BATT_CURRENT,
    TF_BATT_ENERGY,
    TF_BATT_POWER,
    TF_BATT_SOC,
    TF_BATT_TEMP,
    TF_BATT_VOLTAGE,
    TF_ENERGY_TODAY,
    TF_ENERGY_TOTAL,
    TF_GEN_POWER,
    TF_GRID_ENERGY,
    TF_GRID_FREQ,
    TF_GRID_POWER,
    TF_GRID_VOLTAGE,
    TF_INVERTER_TEMP,
    TF_LOAD_ENERGY,
    TF_LOAD_POWER,
    TF_PV2_CURRENT,
    TF_PV2_POWER,
    TF_PV2_VOLTAGE,
    TF_PV_CURRENT,
    TF_PV_POWER,
    TF_PV_TOTAL_POWER,
    TF_PV_VOLTAGE,
    TF_SMART_POWER,
    TF_WORK_MODE,
)
from .coordinator import SveBridgeCoordinator
from .entity import SveBridgeEntity
from .values import read_value

if TYPE_CHECKING:
    from . import SveBridgeConfigEntry

PARALLEL_UPDATES = 0


@dataclass(frozen=True, kw_only=True)
class SveSensorDescription(SensorEntityDescription):
    """Description for one bridge sensor."""

    path: tuple[str, ...]
    value_kind: str = "number"
    require_source: str | None = None
    mask_bit: int | None = None


SENSOR_DESCRIPTIONS: tuple[SveSensorDescription, ...] = (
    SveSensorDescription(
        key="pv_total_power",
        name="PV Total Power",
        path=("inverter", "pv_total_power"),
        native_unit_of_measurement="W",
        device_class=SensorDeviceClass.POWER,
        state_class=SensorStateClass.MEASUREMENT,
        require_source="inverter",
        mask_bit=TF_PV_TOTAL_POWER,
    ),
    SveSensorDescription(
        key="pv1_voltage",
        name="PV1 Voltage",
        path=("inverter", "pv1_voltage"),
        native_unit_of_measurement="V",
        device_class=SensorDeviceClass.VOLTAGE,
        state_class=SensorStateClass.MEASUREMENT,
        require_source="inverter",
        mask_bit=TF_PV_VOLTAGE,
    ),
    SveSensorDescription(
        key="pv1_current",
        name="PV1 Current",
        path=("inverter", "pv1_current"),
        native_unit_of_measurement="A",
        device_class=SensorDeviceClass.CURRENT,
        state_class=SensorStateClass.MEASUREMENT,
        require_source="inverter",
        mask_bit=TF_PV_CURRENT,
    ),
    SveSensorDescription(
        key="pv1_power",
        name="PV1 Power",
        path=("inverter", "pv1_power"),
        native_unit_of_measurement="W",
        device_class=SensorDeviceClass.POWER,
        state_class=SensorStateClass.MEASUREMENT,
        require_source="inverter",
        mask_bit=TF_PV_POWER,
    ),
    SveSensorDescription(
        key="pv2_voltage",
        name="PV2 Voltage",
        path=("inverter", "pv2_voltage"),
        native_unit_of_measurement="V",
        device_class=SensorDeviceClass.VOLTAGE,
        state_class=SensorStateClass.MEASUREMENT,
        require_source="inverter",
        mask_bit=TF_PV2_VOLTAGE,
    ),
    SveSensorDescription(
        key="pv2_current",
        name="PV2 Current",
        path=("inverter", "pv2_current"),
        native_unit_of_measurement="A",
        device_class=SensorDeviceClass.CURRENT,
        state_class=SensorStateClass.MEASUREMENT,
        require_source="inverter",
        mask_bit=TF_PV2_CURRENT,
    ),
    SveSensorDescription(
        key="pv2_power",
        name="PV2 Power",
        path=("inverter", "pv2_power"),
        native_unit_of_measurement="W",
        device_class=SensorDeviceClass.POWER,
        state_class=SensorStateClass.MEASUREMENT,
        require_source="inverter",
        mask_bit=TF_PV2_POWER,
    ),
    SveSensorDescription(
        key="grid_voltage",
        name="Grid Voltage",
        path=("inverter", "grid_voltage"),
        native_unit_of_measurement="V",
        device_class=SensorDeviceClass.VOLTAGE,
        state_class=SensorStateClass.MEASUREMENT,
        require_source="inverter",
        mask_bit=TF_GRID_VOLTAGE,
    ),
    SveSensorDescription(
        key="grid_frequency",
        name="Grid Frequency",
        path=("inverter", "grid_freq"),
        native_unit_of_measurement="Hz",
        device_class=SensorDeviceClass.FREQUENCY,
        state_class=SensorStateClass.MEASUREMENT,
        require_source="inverter",
        mask_bit=TF_GRID_FREQ,
    ),
    SveSensorDescription(
        key="grid_power",
        name="Grid Power",
        path=("inverter", "grid_power"),
        native_unit_of_measurement="W",
        device_class=SensorDeviceClass.POWER,
        state_class=SensorStateClass.MEASUREMENT,
        require_source="inverter",
        mask_bit=TF_GRID_POWER,
    ),
    SveSensorDescription(
        key="load_power",
        name="Load Power",
        path=("inverter", "load_power"),
        native_unit_of_measurement="W",
        device_class=SensorDeviceClass.POWER,
        state_class=SensorStateClass.MEASUREMENT,
        require_source="inverter",
        mask_bit=TF_LOAD_POWER,
    ),
    SveSensorDescription(
        key="battery_soc",
        name="Battery SOC",
        path=("battery", "soc"),
        native_unit_of_measurement="%",
        device_class=SensorDeviceClass.BATTERY,
        state_class=SensorStateClass.MEASUREMENT,
        require_source="inverter",
        mask_bit=TF_BATT_SOC,
    ),
    SveSensorDescription(
        key="battery_voltage",
        name="Battery Voltage",
        path=("battery", "voltage"),
        native_unit_of_measurement="V",
        device_class=SensorDeviceClass.VOLTAGE,
        state_class=SensorStateClass.MEASUREMENT,
        require_source="inverter",
        mask_bit=TF_BATT_VOLTAGE,
    ),
    SveSensorDescription(
        key="battery_current",
        name="Battery Current",
        path=("battery", "current"),
        native_unit_of_measurement="A",
        device_class=SensorDeviceClass.CURRENT,
        state_class=SensorStateClass.MEASUREMENT,
        require_source="inverter",
        mask_bit=TF_BATT_CURRENT,
    ),
    SveSensorDescription(
        key="battery_power",
        name="Battery Power",
        path=("battery", "power"),
        native_unit_of_measurement="W",
        device_class=SensorDeviceClass.POWER,
        state_class=SensorStateClass.MEASUREMENT,
        require_source="inverter",
        mask_bit=TF_BATT_POWER,
    ),
    SveSensorDescription(
        key="battery_temperature",
        name="Battery Temperature",
        path=("battery", "temp"),
        native_unit_of_measurement="\u00b0C",
        device_class=SensorDeviceClass.TEMPERATURE,
        state_class=SensorStateClass.MEASUREMENT,
        require_source="inverter",
        mask_bit=TF_BATT_TEMP,
    ),
    SveSensorDescription(
        key="backup_power",
        name="Backup Power",
        path=("inverter", "backup_power"),
        native_unit_of_measurement="W",
        device_class=SensorDeviceClass.POWER,
        state_class=SensorStateClass.MEASUREMENT,
        require_source="inverter",
        mask_bit=TF_BACKUP_POWER,
    ),
    SveSensorDescription(
        key="smart_load_power",
        name="Smart Load Power",
        path=("inverter", "smart_power"),
        native_unit_of_measurement="W",
        device_class=SensorDeviceClass.POWER,
        state_class=SensorStateClass.MEASUREMENT,
        require_source="inverter",
        mask_bit=TF_SMART_POWER,
    ),
    SveSensorDescription(
        key="generator_power",
        name="Generator Power",
        path=("inverter", "gen_power"),
        native_unit_of_measurement="W",
        device_class=SensorDeviceClass.POWER,
        state_class=SensorStateClass.MEASUREMENT,
        require_source="inverter",
        mask_bit=TF_GEN_POWER,
    ),
    SveSensorDescription(
        key="work_mode",
        name="Work Mode",
        path=("inverter", "work_mode"),
        value_kind="work_mode",
        require_source="inverter",
        mask_bit=TF_WORK_MODE,
    ),
    SveSensorDescription(
        key="load_energy_today",
        name="Load Energy Today",
        path=("inverter", "load_energy_today"),
        native_unit_of_measurement="kWh",
        device_class=SensorDeviceClass.ENERGY,
        state_class=SensorStateClass.TOTAL_INCREASING,
        require_source="inverter",
        mask_bit=TF_LOAD_ENERGY,
    ),
    SveSensorDescription(
        key="load_energy_total",
        name="Load Energy Total",
        path=("inverter", "load_energy_total"),
        native_unit_of_measurement="kWh",
        device_class=SensorDeviceClass.ENERGY,
        state_class=SensorStateClass.TOTAL_INCREASING,
        require_source="inverter",
        mask_bit=TF_LOAD_ENERGY,
    ),
    SveSensorDescription(
        key="battery_charge_today",
        name="Battery Charge Today",
        path=("inverter", "batt_charge_today"),
        native_unit_of_measurement="kWh",
        device_class=SensorDeviceClass.ENERGY,
        state_class=SensorStateClass.TOTAL_INCREASING,
        require_source="inverter",
        mask_bit=TF_BATT_ENERGY,
    ),
    SveSensorDescription(
        key="battery_discharge_today",
        name="Battery Discharge Today",
        path=("inverter", "batt_discharge_today"),
        native_unit_of_measurement="kWh",
        device_class=SensorDeviceClass.ENERGY,
        state_class=SensorStateClass.TOTAL_INCREASING,
        require_source="inverter",
        mask_bit=TF_BATT_ENERGY,
    ),
    SveSensorDescription(
        key="pv_energy_today",
        name="PV Energy Today",
        path=("inverter", "pv_energy_today"),
        native_unit_of_measurement="kWh",
        device_class=SensorDeviceClass.ENERGY,
        state_class=SensorStateClass.TOTAL_INCREASING,
        require_source="inverter",
        mask_bit=TF_ENERGY_TODAY,
    ),
    SveSensorDescription(
        key="pv_energy_total",
        name="PV Energy Total",
        path=("inverter", "pv_energy_total"),
        native_unit_of_measurement="kWh",
        device_class=SensorDeviceClass.ENERGY,
        state_class=SensorStateClass.TOTAL_INCREASING,
        require_source="inverter",
        mask_bit=TF_ENERGY_TOTAL,
    ),
    SveSensorDescription(
        key="grid_import_today",
        name="Grid Import Today",
        path=("inverter", "grid_import_today"),
        native_unit_of_measurement="kWh",
        device_class=SensorDeviceClass.ENERGY,
        state_class=SensorStateClass.TOTAL_INCREASING,
        require_source="inverter",
        mask_bit=TF_GRID_ENERGY,
    ),
    SveSensorDescription(
        key="grid_export_today",
        name="Grid Export Today",
        path=("inverter", "grid_export_today"),
        native_unit_of_measurement="kWh",
        device_class=SensorDeviceClass.ENERGY,
        state_class=SensorStateClass.TOTAL_INCREASING,
        require_source="inverter",
        mask_bit=TF_GRID_ENERGY,
    ),
    SveSensorDescription(
        key="grid_import_total",
        name="Grid Import Total",
        path=("inverter", "grid_import_total"),
        native_unit_of_measurement="kWh",
        device_class=SensorDeviceClass.ENERGY,
        state_class=SensorStateClass.TOTAL_INCREASING,
        require_source="inverter",
        mask_bit=TF_GRID_ENERGY,
    ),
    SveSensorDescription(
        key="grid_export_total",
        name="Grid Export Total",
        path=("inverter", "grid_export_total"),
        native_unit_of_measurement="kWh",
        device_class=SensorDeviceClass.ENERGY,
        state_class=SensorStateClass.TOTAL_INCREASING,
        require_source="inverter",
        mask_bit=TF_GRID_ENERGY,
    ),
    SveSensorDescription(
        key="inverter_temperature",
        name="Inverter Temperature",
        path=("inverter", "temperature"),
        native_unit_of_measurement="\u00b0C",
        device_class=SensorDeviceClass.TEMPERATURE,
        state_class=SensorStateClass.MEASUREMENT,
        require_source="inverter",
        mask_bit=TF_INVERTER_TEMP,
    ),
    SveSensorDescription(
        key="firmware",
        name="Firmware",
        path=("fw",),
        value_kind="text",
        entity_category=EntityCategory.DIAGNOSTIC,
    ),
    SveSensorDescription(
        key="build",
        name="Build",
        path=("build",),
        value_kind="text",
        entity_category=EntityCategory.DIAGNOSTIC,
    ),
    SveSensorDescription(
        key="inverter_frames",
        name="Inverter Frames",
        path=("inv_frames",),
        native_unit_of_measurement="frames",
        state_class=SensorStateClass.MEASUREMENT,
        entity_category=EntityCategory.DIAGNOSTIC,
    ),
    SveSensorDescription(
        key="inverter_errors",
        name="Inverter Errors",
        path=("inv_errors",),
        native_unit_of_measurement="errors",
        state_class=SensorStateClass.MEASUREMENT,
        entity_category=EntityCategory.DIAGNOSTIC,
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
        self._attr_name = description.name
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


async def async_setup_entry(
    hass: HomeAssistant,
    entry: SveBridgeConfigEntry,
    async_add_entities: AddEntitiesCallback,
) -> None:
    """Create the bridge sensors."""
    coordinator: SveBridgeCoordinator = entry.runtime_data
    async_add_entities(
        SveBridgeSensor(coordinator, entry, description)
        for description in SENSOR_DESCRIPTIONS
    )
