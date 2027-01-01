"""Shared entity base and device metadata for the SVE Bridge."""
from __future__ import annotations

from collections.abc import Mapping
from typing import TYPE_CHECKING, Any

from homeassistant.helpers.device_registry import (
    CONNECTION_NETWORK_MAC,
    DeviceInfo,
)
from homeassistant.helpers.update_coordinator import CoordinatorEntity

from .const import CONF_BRIDGE_ID, DOMAIN, MANUFACTURER
from .coordinator import SveBridgeCoordinator
from .target import is_mac_address
from .values import mask_allows, source_connected

if TYPE_CHECKING:
    from . import SveBridgeConfigEntry


def build_device_info(
    entry: SveBridgeConfigEntry, coordinator: SveBridgeCoordinator
) -> DeviceInfo:
    data = coordinator.data if isinstance(coordinator.data, Mapping) else {}
    bridge_id = str(entry.data[CONF_BRIDGE_ID])
    info: dict[str, Any] = {
        "identifiers": {(DOMAIN, bridge_id)},
        "name": "SVE",
        "manufacturer": MANUFACTURER,
        "model": "SVE Bridge",
        "configuration_url": f"{coordinator.base_url}/",
    }
    if is_mac_address(bridge_id):
        info["connections"] = {(CONNECTION_NETWORK_MAC, bridge_id)}
    else:
        info["serial_number"] = bridge_id
    model = data.get("model")
    if isinstance(model, str) and model:
        info["model"] = model
    firmware = data.get("fw")
    if isinstance(firmware, str) and firmware:
        info["sw_version"] = firmware
    return DeviceInfo(**info)


class SveBridgeEntity(CoordinatorEntity[SveBridgeCoordinator]):
    """Base entity that follows coordinator and telemetry validity state."""

    _attr_has_entity_name = True
    _require_source: str | None = None
    _mask_bit: int | None = None

    def __init__(
        self,
        coordinator: SveBridgeCoordinator,
        entry: SveBridgeConfigEntry,
    ) -> None:
        super().__init__(coordinator)
        self._entry = entry
        self._attr_device_info = build_device_info(entry, coordinator)

    @property
    def available(self) -> bool:
        if not super().available:
            return False
        data = self.coordinator.data
        if self._require_source is not None and not source_connected(
            data, self._require_source
        ):
            return False
        if self._mask_bit is None:
            return True
        return mask_allows(data, self._mask_bit)
