"""Constants for the SVE Bridge Home Assistant integration."""
from __future__ import annotations

DOMAIN = "sve_bridge"
NAME = "SVE Bridge"
MANUFACTURER = "SVE / Senergytec"

CONF_BRIDGE_ID = "bridge_id"

DEFAULT_HOST = "sve-s3.local"
DEFAULT_PORT = 80
POLL_INTERVAL_SECONDS = 2
REQUEST_TIMEOUT = 5

# Mirrors telemetry.h in the headless firmware. The board reports these bits
# in /api/state as valid_mask; an entity is unavailable while its bit is clear.
TF_PV_VOLTAGE = 1 << 0
TF_PV_CURRENT = 1 << 1
TF_PV_POWER = 1 << 2
TF_GRID_VOLTAGE = 1 << 3
TF_GRID_FREQ = 1 << 4
TF_GRID_POWER = 1 << 5
TF_LOAD_POWER = 1 << 6
TF_ENERGY_TODAY = 1 << 7
TF_ENERGY_TOTAL = 1 << 8
TF_BATT_VOLTAGE = 1 << 9
TF_BATT_CURRENT = 1 << 10
TF_BATT_POWER = 1 << 11
TF_BATT_SOC = 1 << 12
TF_BATT_TEMP = 1 << 14
TF_PV2_VOLTAGE = 1 << 21
TF_PV2_CURRENT = 1 << 22
TF_PV2_POWER = 1 << 23
TF_PV_TOTAL_POWER = 1 << 24
TF_BACKUP_POWER = 1 << 25
TF_SMART_POWER = 1 << 26
TF_GEN_POWER = 1 << 27
TF_WORK_MODE = 1 << 28
TF_GRID_ENERGY = 1 << 29
TF_LOAD_ENERGY = 1 << 30
TF_BATT_ENERGY = 1 << 31
TF_INVERTER_TEMP = 1 << 32
TF_BATT_SOH = 1 << 34
# SolarTouch 6.17.9 local telemetry additions.
TF_POWER_FACTOR = 1 << 35
TF_REACTIVE_POWER = 1 << 36
TF_PEAK_POWER = 1 << 37
TF_AC_PHASES = 1 << 38
TF_AC_OUTPUT = 1 << 39
TF_GENERATOR_DETAIL = 1 << 40
TF_BACKUP_DETAIL = 1 << 41
TF_BMS = 1 << 42
TF_BATTERY_COUNT = 1 << 43
TF_CURRENT_ALARM = 1 << 44
TF_BMS_ERROR = 1 << 45
TF_SELF_USE = 1 << 46
TF_BATT_TOTAL_ENERGY = 1 << 47
