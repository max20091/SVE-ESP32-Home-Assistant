"""Binary sensors for the SVE Bridge integration."""
from __future__ import annotations

from dataclasses import dataclass
from typing import TYPE_CHECKING

from homeassistant.components.binary_sensor import (
    BinarySensorEntity,
    BinarySensorEntityDescription,
)
from homeassistant.components.binary_sensor.const import BinarySensorDeviceClass
from homeassistant.core import HomeAssistant
from homeassistant.helpers.entity_platform import AddEntitiesCallback

from .const import CONF_BRIDGE_ID
from .coordinator import SveBridgeCoordinator
from .entity import SveBridgeEntity
from .values import read_value

if TYPE_CHECKING:
    from . import SveBridgeConfigEntry

PARALLEL_UPDATES = 0


@dataclass(frozen=True, kw_only=True)
class SveBinarySensorDescription(BinarySensorEntityDescription):
    """Description for one bridge binary sensor."""

    path: tuple[str, ...]
    require_source: str | None = None


BINARY_SENSOR_DESCRIPTIONS: tuple[SveBinarySensorDescription, ...] = (
    SveBinarySensorDescription(
        key="inverter_connected",
        path=("inverter_connected",),
        device_class=BinarySensorDeviceClass.CONNECTIVITY,
    ),
    SveBinarySensorDescription(
        key="grid_connected",
        path=("inverter", "grid_connected"),
        device_class=BinarySensorDeviceClass.CONNECTIVITY,
        require_source="inverter",
    ),
)


class SveBridgeBinarySensor(SveBridgeEntity, BinarySensorEntity):
    """Representation of one bridge binary sensor."""

    entity_description: SveBinarySensorDescription

    def __init__(
        self,
        coordinator: SveBridgeCoordinator,
        entry: SveBridgeConfigEntry,
        description: SveBinarySensorDescription,
    ) -> None:
        super().__init__(coordinator, entry)
        self.entity_description = description
        self._require_source = description.require_source
        self._attr_unique_id = f"{entry.data[CONF_BRIDGE_ID]}_{description.key}"
        self._attr_translation_key = description.key
        self._attr_device_class = description.device_class

    @property
    def is_on(self) -> bool | None:
        value = read_value(
            self.coordinator.data,
            self.entity_description.path,
            "bool",
        )
        return value if isinstance(value, bool) else None


async def async_setup_entry(
    hass: HomeAssistant,
    entry: SveBridgeConfigEntry,
    async_add_entities: AddEntitiesCallback,
) -> None:
    """Create the bridge binary sensors."""
    coordinator: SveBridgeCoordinator = entry.runtime_data
    async_add_entities(
        SveBridgeBinarySensor(coordinator, entry, description)
        for description in BINARY_SENSOR_DESCRIPTIONS
    )
