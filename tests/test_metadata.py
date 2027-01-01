"""Metadata and translation consistency tests for SVE Bridge."""
from __future__ import annotations

import json
import re
from pathlib import Path

import yaml

from custom_components.sve_bridge.binary_sensor import BINARY_SENSOR_DESCRIPTIONS
from custom_components.sve_bridge.sensor import SENSOR_DESCRIPTIONS

ROOT = Path(__file__).resolve().parents[1]
INTEGRATION = ROOT / "custom_components" / "sve_bridge"

EXPECTED_RULES = set(
    """
    action-setup appropriate-polling brands common-modules config-flow
    config-flow-test-coverage dependency-transparency docs-actions
    docs-conditions docs-high-level-description docs-installation-instructions
    docs-removal-instructions docs-triggers entity-event-setup entity-unique-id
    has-entity-name runtime-data test-before-configure test-before-setup
    unique-config-entry action-exceptions config-entry-unloading
    docs-configuration-parameters docs-installation-parameters entity-unavailable
    integration-owner log-when-unavailable parallel-updates
    reauthentication-flow test-coverage devices diagnostics discovery
    discovery-update-info docs-data-update docs-examples docs-known-limitations
    docs-supported-devices docs-supported-functions docs-troubleshooting
    docs-use-cases dynamic-devices entity-category entity-device-class
    entity-disabled-by-default entity-translations exception-translations
    icon-translations reconfiguration-flow repair-issues stale-devices
    async-dependency inject-websession strict-typing
    """.split()
)


def _load_json(path: Path) -> dict[str, object]:
    return json.loads(path.read_text(encoding="utf-8"))


def test_strings_and_english_translation_match() -> None:
    """The source strings and shipped English translation stay identical."""
    strings = _load_json(INTEGRATION / "strings.json")
    english = _load_json(INTEGRATION / "translations" / "en.json")
    assert strings == english
    assert isinstance(strings, dict)
    config = strings["config"]
    assert isinstance(config, dict)
    steps = config["step"]
    assert isinstance(steps, dict)
    assert "discovery_confirm" in steps
    abort = config["abort"]
    assert isinstance(abort, dict)
    for reason in (
        "already_configured",
        "cannot_connect",
        "invalid_host",
        "invalid_response",
        "missing_identity",
        "reconfigure_successful",
        "unique_id_mismatch",
        "unknown",
    ):
        assert reason in abort
    exceptions = strings["exceptions"]
    assert isinstance(exceptions, dict)
    assert set(exceptions) == {
        "cannot_connect",
        "http_error",
        "invalid_json",
        "invalid_service",
        "invalid_state",
        "missing_identity",
        "host_empty",
        "host_scheme",
        "host_credentials",
        "host_path",
        "host_missing",
        "host_port",
    }


def test_entity_translations_cover_every_description() -> None:
    """Every sensor and binary sensor key has a translated name."""
    strings = _load_json(INTEGRATION / "strings.json")
    entity = strings["entity"]
    assert isinstance(entity, dict)
    sensors = entity["sensor"]
    binary_sensors = entity["binary_sensor"]
    assert isinstance(sensors, dict)
    assert isinstance(binary_sensors, dict)
    assert set(sensors) == {description.key for description in SENSOR_DESCRIPTIONS}
    assert set(binary_sensors) == {
        description.key for description in BINARY_SENSOR_DESCRIPTIONS
    }
    for groups in (sensors, binary_sensors):
        for value in groups.values():
            assert isinstance(value, dict)
            assert value.get("name")


def test_icon_translations_cover_sensors_without_device_class() -> None:
    """Sensors without a device-class icon have a translated custom icon."""
    icons = _load_json(INTEGRATION / "icons.json")
    entity_icons = icons["entity"]
    assert isinstance(entity_icons, dict)
    sensor_icons = entity_icons["sensor"]
    assert isinstance(sensor_icons, dict)
    assert set(sensor_icons) == {
        description.key
        for description in SENSOR_DESCRIPTIONS
        if description.device_class is None
    }


def test_manifest_declares_discovery_without_claiming_official_tier() -> None:
    """The custom integration declares mDNS discovery and stays custom."""
    manifest = _load_json(INTEGRATION / "manifest.json")
    assert manifest["zeroconf"] == [
        {"name": "sve-s3*", "type": "_http._tcp.local."}
    ]
    assert manifest["requirements"] == []
    assert "quality_scale" not in manifest


def test_quality_scale_file_covers_all_rules() -> None:
    """Every quality-scale rule is recorded as done or explicitly exempt."""
    data = yaml.safe_load(
        (INTEGRATION / "quality_scale.yaml").read_text(encoding="utf-8")
    )
    assert isinstance(data, dict)
    rules = data["rules"]
    assert isinstance(rules, dict)
    assert set(rules) == EXPECTED_RULES
    assert len(rules) == 54
    for name, value in rules.items():
        if isinstance(value, str):
            assert value == "done", name
        else:
            assert value["status"] in {"done", "exempt"}, name
            if value["status"] == "exempt":
                assert value.get("comment"), name


def test_license_files_and_notices_are_present() -> None:
    """Project and browser runtime licenses stay checked into the repository."""
    assert (ROOT / "LICENSE").is_file()
    notices = (ROOT / "THIRD_PARTY_NOTICES.md").read_text(encoding="utf-8")
    license_readme = (ROOT / "licenses" / "README.md").read_text(encoding="utf-8")
    for name in (
        "Apache-2.0.txt",
        "LGPL-2.1.txt",
        "MIT-ArduinoJson.txt",
        "BSD-3-Clause.txt",
        "0BSD.txt",
        "MIT-pako.txt",
        "Zlib.txt",
        "MIT-atob-lite.txt",
    ):
        assert (ROOT / "licenses" / name).is_file()
        assert name in license_readme
    for component in ("ESP Web Tools", "lit", "tslib", "pako", "atob-lite"):
        assert component in notices


def test_entity_paths_match_firmware_state_keys() -> None:
    """Every Home Assistant entity reads a key the firmware actually publishes."""
    source = (ROOT / "firmware" / "src" / "web_api.cpp").read_text(encoding="utf-8")
    start = source.index("void handleState()")
    end = source.index("// ---- firmware update", start)
    body = source[start:end]
    top = set(re.findall(r'\bdoc\["([^"]+)"\]', body))
    inverter = set(re.findall(r'\bi\["([^"]+)"\]', body))
    battery = set(re.findall(r'\bb\["([^"]+)"\]', body))
    by_root = {"inverter": inverter, "battery": battery}
    for description in (*SENSOR_DESCRIPTIONS, *BINARY_SENSOR_DESCRIPTIONS):
        path = description.path
        if len(path) == 1:
            assert path[0] in top, description.key
        else:
            assert len(path) == 2, description.key
            assert path[1] in by_root[path[0]], description.key
