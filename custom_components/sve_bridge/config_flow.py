"""Config and reconfigure flows for the SVE Bridge integration."""
from __future__ import annotations

import asyncio
import logging
from typing import Any

import aiohttp
import probatio
from homeassistant.config_entries import ConfigFlow, ConfigFlowResult
from homeassistant.const import CONF_HOST, CONF_PORT
from homeassistant.core import HomeAssistant
from homeassistant.helpers.aiohttp_client import async_get_clientsession

from .const import (
    CONF_BRIDGE_ID,
    DEFAULT_HOST,
    DEFAULT_PORT,
    DOMAIN,
    REQUEST_TIMEOUT,
)
from .exceptions import CannotConnect, InvalidHost, InvalidResponse, MissingIdentity
from .target import base_url, normalize_bridge_id, normalize_target

_LOGGER = logging.getLogger(__name__)

STEP_USER_SCHEMA = probatio.Schema(
    {
        probatio.Required(CONF_HOST, default=DEFAULT_HOST): str,
        probatio.Required(CONF_PORT, default=DEFAULT_PORT): probatio.All(
            probatio.Coerce(int), probatio.Range(min=1, max=65535)
        ),
    }
)

STEP_RECONFIGURE_SCHEMA = probatio.Schema(
    {
        probatio.Required(CONF_HOST): str,
        probatio.Required(CONF_PORT): probatio.All(
            probatio.Coerce(int), probatio.Range(min=1, max=65535)
        ),
    }
)


async def _fetch_json(hass: HomeAssistant, url: str) -> Any:
    session = async_get_clientsession(hass)
    try:
        async with asyncio.timeout(REQUEST_TIMEOUT):
            response = await session.get(url)
            if response.status != 200:
                raise InvalidResponse(f"HTTP {response.status} from {url}")
            return await response.json(content_type=None)
    except InvalidResponse:
        raise
    except (aiohttp.ClientError, TimeoutError) as err:
        raise CannotConnect(str(err)) from err
    except ValueError as err:
        raise InvalidResponse(f"invalid JSON from {url}") from err


async def _validate_connection(hass: HomeAssistant, host: str, port: int) -> str:
    """Verify the bridge and return its stable identity."""
    base = base_url(host, port)
    info = await _fetch_json(hass, f"{base}/api/info")
    if not isinstance(info, dict) or info.get("service") != "sve-s3-api":
        raise InvalidResponse("the endpoint is not an SVE headless bridge")

    state = await _fetch_json(hass, f"{base}/api/state")
    if (
        not isinstance(state, dict)
        or not isinstance(state.get("inverter"), dict)
        or not isinstance(state.get("battery"), dict)
    ):
        raise InvalidResponse("the bridge state payload is missing telemetry")

    # Prefer the inverter serial: current firmware exposes it in every normal
    # state payload, and keeping the same identity across firmware versions
    # avoids duplicate entries if a future build starts reporting a MAC.
    bridge_id = normalize_bridge_id(state.get("serial"))
    if bridge_id is None:
        bridge_id = normalize_bridge_id(info.get("mac"))
    if bridge_id is None:
        raise MissingIdentity("bridge reported neither an inverter serial nor a MAC")
    return bridge_id


class SveBridgeConfigFlow(ConfigFlow, domain=DOMAIN):
    """Handle a config flow for an SVE Bridge."""

    VERSION = 1

    async def async_step_user(
        self, user_input: dict[str, Any] | None = None
    ) -> ConfigFlowResult:
        errors: dict[str, str] = {}

        if user_input is not None:
            host_input = str(user_input.get(CONF_HOST, DEFAULT_HOST))
            try:
                port_input = int(user_input.get(CONF_PORT, DEFAULT_PORT))
            except (TypeError, ValueError):
                port_input = DEFAULT_PORT

            try:
                host, port = normalize_target(host_input, port_input)
                bridge_id = await _validate_connection(self.hass, host, port)
            except InvalidHost:
                errors["base"] = "invalid_host"
            except CannotConnect:
                errors["base"] = "cannot_connect"
            except InvalidResponse:
                errors["base"] = "invalid_response"
            except MissingIdentity:
                errors["base"] = "missing_identity"
            except Exception:
                _LOGGER.exception("Unexpected error validating the SVE bridge")
                errors["base"] = "unknown"
            else:
                await self.async_set_unique_id(bridge_id)
                self._abort_if_unique_id_configured()
                return self.async_create_entry(
                    title=f"SVE Bridge ({host})",
                    data={
                        CONF_HOST: host,
                        CONF_PORT: port,
                        CONF_BRIDGE_ID: bridge_id,
                    },
                )

            schema = probatio.Schema(
                {
                    probatio.Required(CONF_HOST, default=host_input): str,
                    probatio.Required(CONF_PORT, default=port_input): probatio.All(
                        probatio.Coerce(int), probatio.Range(min=1, max=65535)
                    ),
                }
            )
        else:
            schema = STEP_USER_SCHEMA

        return self.async_show_form(
            step_id="user",
            data_schema=schema,
            errors=errors,
        )

    async def async_step_reconfigure(
        self, user_input: dict[str, Any] | None = None
    ) -> ConfigFlowResult:
        """Allow the bridge's LAN address to change without re-adding it."""
        errors: dict[str, str] = {}
        entry = self._get_reconfigure_entry()

        if user_input is not None:
            host_input = str(user_input.get(CONF_HOST, entry.data[CONF_HOST]))
            try:
                port_input = int(user_input.get(CONF_PORT, entry.data[CONF_PORT]))
            except (TypeError, ValueError):
                port_input = int(entry.data[CONF_PORT])

            try:
                host, port = normalize_target(host_input, port_input)
                bridge_id = await _validate_connection(self.hass, host, port)
            except InvalidHost:
                errors["base"] = "invalid_host"
            except CannotConnect:
                errors["base"] = "cannot_connect"
            except InvalidResponse:
                errors["base"] = "invalid_response"
            except MissingIdentity:
                errors["base"] = "missing_identity"
            except Exception:
                _LOGGER.exception("Unexpected error reconfiguring the SVE bridge")
                errors["base"] = "unknown"
            else:
                await self.async_set_unique_id(bridge_id)
                self._abort_if_unique_id_mismatch()
                return self.async_update_reload_and_abort(
                    entry,
                    data_updates={CONF_HOST: host, CONF_PORT: port},
                )
            suggested = {CONF_HOST: host_input, CONF_PORT: port_input}
        else:
            suggested = {
                CONF_HOST: entry.data[CONF_HOST],
                CONF_PORT: entry.data[CONF_PORT],
            }

        return self.async_show_form(
            step_id="reconfigure",
            data_schema=self.add_suggested_values_to_schema(
                STEP_RECONFIGURE_SCHEMA, suggested
            ),
            errors=errors,
        )
