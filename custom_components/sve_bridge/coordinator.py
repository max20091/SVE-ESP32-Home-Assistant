"""Data update coordinator for the SVE Bridge integration."""
from __future__ import annotations

import asyncio
import logging
from datetime import timedelta
from typing import TYPE_CHECKING, Any

import aiohttp
from homeassistant.core import HomeAssistant
from homeassistant.helpers.aiohttp_client import async_get_clientsession
from homeassistant.helpers.update_coordinator import DataUpdateCoordinator, UpdateFailed

from .const import NAME, POLL_INTERVAL_SECONDS, REQUEST_TIMEOUT
from .target import base_url

if TYPE_CHECKING:
    from . import SveBridgeConfigEntry

_LOGGER = logging.getLogger(__name__)


class SveBridgeCoordinator(DataUpdateCoordinator[dict[str, Any]]):
    """Poll the ESP32 bridge's JSON state endpoint."""

    config_entry: SveBridgeConfigEntry

    def __init__(
        self,
        hass: HomeAssistant,
        config_entry: SveBridgeConfigEntry,
    ) -> None:
        self.host = str(config_entry.data["host"])
        self.port = int(config_entry.data["port"])
        self.base_url = base_url(self.host, self.port)
        self.state_url = f"{self.base_url}/api/state"
        super().__init__(
            hass,
            _LOGGER,
            config_entry=config_entry,
            name=NAME,
            update_interval=timedelta(seconds=POLL_INTERVAL_SECONDS),
        )

    async def _async_update_data(self) -> dict[str, Any]:
        session = async_get_clientsession(self.hass)
        try:
            async with asyncio.timeout(REQUEST_TIMEOUT):
                response = await session.get(self.state_url)
                if response.status != 200:
                    raise UpdateFailed(
                        f"bridge returned HTTP {response.status} for {self.state_url}"
                    )
                data = await response.json(content_type=None)
        except UpdateFailed:
            raise
        except (aiohttp.ClientError, TimeoutError, ValueError) as err:
            raise UpdateFailed(f"cannot read {self.state_url}: {err}") from err

        if (
            not isinstance(data, dict)
            or not isinstance(data.get("inverter"), dict)
            or not isinstance(data.get("battery"), dict)
        ):
            raise UpdateFailed("bridge returned an unexpected state payload")
        return data
