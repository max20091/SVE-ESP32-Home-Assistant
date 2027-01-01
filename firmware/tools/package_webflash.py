#!/usr/bin/env python3
"""Assemble browser-flasher assets for a selected ESP32-S3 flash layout.

This verifies the partition table, checks that no local secrets.h value leaked
into the public application image, copies the four flash parts, and writes the
selected target's manifest and build-info under webflash/.

The 16 MB target keeps manifest.json/build-info.json/fw. The 8 MB and 4 MB
targets get target-specific manifests, build-info files and firmware folders.
"""
from __future__ import annotations

import argparse
import hashlib
import json
import os
import re
import shutil
import sys
from pathlib import Path

SOURCE_ROOT = Path(__file__).resolve().parents[2]
FIRMWARE_DIR = SOURCE_ROOT / "firmware"
DEFAULT_WEBFLASH = SOURCE_ROOT / "webflash"

PART_SIZE = 32
PART_MAGIC = b"\xaa\x50"
APP0_OFFSET = 0x10000
NVS_OFFSET = 0x9000
NVS_SIZE = 0x5000
OTADATA_OFFSET = 0xE000
OTADATA_SIZE = 0x2000
BOOTLOADER_LIMIT = 0x8000

TARGETS = {
    "16mb": {
        "flash_size": 16 * 1024 * 1024,
        "partitions": "partitions.csv",
        "fw_dir": "fw",
        "manifest": "manifest.json",
        "build_info": "build-info.json",
        "app0_size": 0x7E0000,
        "app1_offset": 0x7F0000,
        "app1_size": 0x7E0000,
        "wifi_offset": 0xFD0000,
        "wifi_size": 0x4000,
    },
    "8mb": {
        "flash_size": 8 * 1024 * 1024,
        "partitions": "partitions_8mb.csv",
        "fw_dir": "fw-8mb",
        "manifest": "manifest-8mb.json",
        "build_info": "build-info-8mb.json",
        "app0_size": 0x3C0000,
        "app1_offset": 0x3D0000,
        "app1_size": 0x3C0000,
        "wifi_offset": 0x790000,
        "wifi_size": 0x4000,
    },
    "4mb": {
        "flash_size": 4 * 1024 * 1024,
        "partitions": "partitions_4mb.csv",
        "fw_dir": "fw-4mb",
        "manifest": "manifest-4mb.json",
        "build_info": "build-info-4mb.json",
        "app0_size": 0x1C0000,
        "app1_offset": 0x1D0000,
        "app1_size": 0x1C0000,
        "wifi_offset": 0x390000,
        "wifi_size": 0x4000,
    },
}


class PackageError(RuntimeError):
    pass


def sha256(data: bytes) -> str:
    return hashlib.sha256(data).hexdigest()


def require(condition: bool, message: str) -> None:
    if not condition:
        raise PackageError(message)


def read_version() -> str:
    text = (FIRMWARE_DIR / "include" / "config.h").read_text(encoding="utf-8")
    match = re.search(r'^\s*#define\s+FW_VERSION\s+"([^"]+)"', text, re.M)
    require(match is not None, "FW_VERSION not found in firmware/include/config.h")
    return match.group(1)


def read_build_stamp(override: str | None) -> str:
    if override:
        return override
    path = FIRMWARE_DIR / "include" / "build_stamp.h"
    require(
        path.exists(),
        "build_stamp.h is missing; package immediately after the PlatformIO build",
    )
    text = path.read_text(encoding="utf-8")
    match = re.search(r'FW_BUILD_STAMP\s+"([^"]+)"', text)
    require(match is not None, "FW_BUILD_STAMP not found in build_stamp.h")
    return match.group(1)


def parse_partition_csv(path: Path) -> list[dict]:
    type_names = {"app": 0, "data": 1}
    subtype_names = {
        "ota": 0x00,
        "ota_0": 0x10,
        "ota_1": 0x11,
        "phy": 0x01,
        "nvs": 0x02,
        "coredump": 0x03,
        "nvs_keys": 0x04,
        "efuse_em": 0x05,
        "undefined": 0x06,
        "esphttpd": 0x80,
        "fat": 0x81,
        "spiffs": 0x82,
    }

    def parse_int(token: str, names: dict[str, int]) -> int:
        try:
            return int(token, 0)
        except ValueError:
            return names.get(token.lower(), -1)

    entries = []
    for line_no, raw in enumerate(path.read_text(encoding="utf-8").splitlines(), 1):
        line = raw.split("#", 1)[0].strip()
        if not line:
            continue
        fields = [field.strip() for field in line.split(",")]
        require(len(fields) >= 5, f"malformed partitions.csv line {line_no}")
        name, ptype, subtype, offset, size = fields[:5]
        entries.append(
            {
                "name": name,
                "type": parse_int(ptype, type_names),
                "subtype": parse_int(subtype, subtype_names),
                "offset": int(offset, 0),
                "size": int(size, 0),
            }
        )
    return entries


def parse_partition_binary(path: Path) -> list[dict]:
    data = path.read_bytes()
    require(len(data) % PART_SIZE == 0, "partitions.bin is not a whole number of entries")
    entries = []
    for index in range(len(data) // PART_SIZE):
        block = data[index * PART_SIZE : (index + 1) * PART_SIZE]
        if block[:2] != PART_MAGIC:
            break
        entries.append(
            {
                "name": block[12:28].split(b"\x00", 1)[0].decode("ascii", "replace"),
                "type": block[2],
                "subtype": block[3],
                "offset": int.from_bytes(block[4:8], "little"),
                "size": int.from_bytes(block[8:12], "little"),
            }
        )
    return entries


def find_part(entries: list[dict], name: str) -> dict:
    matches = [entry for entry in entries if entry["name"] == name]
    require(len(matches) == 1, f"partition {name!r} must appear exactly once")
    return matches[0]


def verify_partitions(csv_path: Path, bin_path: Path, target: dict) -> None:
    expected = {
        "nvs": (NVS_OFFSET, NVS_SIZE),
        "otadata": (OTADATA_OFFSET, OTADATA_SIZE),
        "app0": (APP0_OFFSET, target["app0_size"]),
        "app1": (target["app1_offset"], target["app1_size"]),
        "wifi": (target["wifi_offset"], target["wifi_size"]),
    }
    for label, entries in (
        (csv_path.name, parse_partition_csv(csv_path)),
        (bin_path.name, parse_partition_binary(bin_path)),
    ):
        for name, (offset, size) in expected.items():
            part = find_part(entries, name)
            require(
                part["offset"] == offset and part["size"] == size,
                f"{label}: {name} must be at 0x{offset:x} with size 0x{size:x}",
            )
        wifi = find_part(entries, "wifi")
        require(wifi["type"] == 1, f"{label}: wifi partition must be data type")
        require(wifi["subtype"] == 0x40, f"{label}: wifi partition subtype must be 0x40")
        ordered = sorted(entries, key=lambda entry: entry["offset"])
        end = 0
        for part in ordered:
            require(
                part["offset"] >= end,
                f"{label}: partition {part['name']!r} overlaps the previous partition",
            )
            require(
                part["offset"] + part["size"] <= target["flash_size"],
                (
                    f"{label}: partition {part['name']!r} exceeds "
                    f"{target['flash_size'] // (1024 * 1024)} MB flash"
                ),
            )
            end = part["offset"] + part["size"]


def decode_c_string(raw: str) -> bytes:
    out = bytearray()
    index = 0
    escapes = {
        "a": 7,
        "b": 8,
        "f": 12,
        "n": 10,
        "r": 13,
        "t": 9,
        "v": 11,
        "\\": 92,
        '"': 34,
        "'": 39,
        "?": 63,
    }
    while index < len(raw):
        char = raw[index]
        if char != "\\":
            out.extend(char.encode("utf-8"))
            index += 1
            continue
        index += 1
        if index >= len(raw):
            break
        escaped = raw[index]
        index += 1
        if escaped in escapes:
            out.append(escapes[escaped])
        elif escaped == "x":
            digits = ""
            while index < len(raw) and len(digits) < 2 and raw[index] in "0123456789abcdefABCDEF":
                digits += raw[index]
                index += 1
            if digits:
                out.append(int(digits, 16))
        elif escaped in "01234567":
            digits = escaped
            while index < len(raw) and len(digits) < 3 and raw[index] in "01234567":
                digits += raw[index]
                index += 1
            out.append(int(digits, 8) & 0xFF)
        else:
            out.extend(escaped.encode("utf-8"))
    return bytes(out)


def check_public_firmware(firmware: bytes, secrets_path: Path) -> None:
    if not secrets_path.exists():
        print("warning: secrets.h not found; skipped local-secret scan")
        return
    pattern = re.compile(
        r'^\s*#define\s+(SECRET_[A-Za-z0-9_]+)\s+"((?:[^"\\\n]|\\.)*)"',
        re.M,
    )

    def defined_values(path: Path) -> list[bytes]:
        text = path.read_text(encoding="utf-8", errors="replace")
        return [
            value
            for value in (
                decode_c_string(match.group(2)) for match in pattern.finditer(text)
            )
            if value
        ]

    # Values that are already part of the public example are public defaults,
    # not private credentials. Only local-only values need to be absent.
    public_defaults = set()
    example_path = secrets_path.with_name("secrets.example.h")
    if example_path.exists():
        public_defaults = set(defined_values(example_path))
    values = defined_values(secrets_path)
    short = [value for value in values if len(value) < 4 and value not in public_defaults]
    ignored = [value for value in values if value in public_defaults]
    scanned = [value for value in values if len(value) >= 4 and value not in public_defaults]
    for value in scanned:
        # These macros compile to C string literals, so require the terminator.
        # This also avoids matching a short secret inside embedded source paths.
        if value + b"\x00" in firmware:
            raise PackageError(
                "public firmware contains a local secrets.h value; refusing to package",
            )
    if short:
        print(
            f"warning: {len(short)} local secret value(s) shorter than 4 bytes were not scanned",
        )
    print(
        f"Secret scan: {len(scanned)} local value(s) checked, none found "
        f"({len(ignored)} public default(s) ignored)"
    )


def write_json(path: Path, value: object) -> None:
    path.write_text(json.dumps(value, indent=2) + "\n", encoding="utf-8")


def copy_part(source: Path, destination: Path) -> bytes:
    data = source.read_bytes()
    destination.parent.mkdir(parents=True, exist_ok=True)
    temp = destination.with_name(destination.name + ".tmp")
    temp.write_bytes(data)
    os.replace(temp, destination)
    return data


def main() -> int:
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--build-dir", required=True, type=Path)
    parser.add_argument("--target", choices=sorted(TARGETS), default="16mb")
    parser.add_argument("--framework-dir", type=Path)
    parser.add_argument("--secrets", type=Path, default=FIRMWARE_DIR / "include" / "secrets.h")
    parser.add_argument("--webflash-dir", type=Path, default=DEFAULT_WEBFLASH)
    parser.add_argument("--build-stamp")
    args = parser.parse_args()

    build_dir = args.build_dir.resolve()
    target = TARGETS[args.target]
    if not (build_dir / "firmware.bin").exists():
        candidate = build_dir / "esp32s3_headless_public"
        if (candidate / "firmware.bin").exists():
            build_dir = candidate
    require((build_dir / "firmware.bin").exists(), "firmware.bin not found in --build-dir")

    if args.framework_dir:
        framework_dir = args.framework_dir.resolve()
    else:
        core = Path(os.environ.get("PLATFORMIO_CORE_DIR", Path.home() / ".platformio"))
        framework_dir = core / "packages" / "framework-arduinoespressif32"
    boot_app0 = framework_dir / "tools" / "partitions" / "boot_app0.bin"
    require(boot_app0.exists(), f"boot_app0.bin not found at {boot_app0}")

    version = read_version()
    stamp = read_build_stamp(args.build_stamp)
    firmware = (build_dir / "firmware.bin").read_bytes()
    bootloader = (build_dir / "bootloader.bin").read_bytes()
    partitions = (build_dir / "partitions.bin").read_bytes()
    boot_app0_data = boot_app0.read_bytes()

    require(version.encode("utf-8") in firmware, "firmware.bin does not contain FW_VERSION")
    require(
        stamp.encode("utf-8") in firmware,
        "firmware.bin does not contain FW_BUILD_STAMP",
    )
    require(len(bootloader) <= BOOTLOADER_LIMIT, "bootloader.bin exceeds the 0x8000 limit")
    require(
        len(firmware) <= target["app0_size"],
        f"firmware.bin exceeds the {args.target} app0 slot size",
    )
    require(len(boot_app0_data) == 0x2000, "boot_app0.bin must be 8 KB")
    verify_partitions(
        FIRMWARE_DIR / target["partitions"],
        build_dir / "partitions.bin",
        target,
    )
    check_public_firmware(firmware, args.secrets)

    webflash = args.webflash_dir.resolve()
    require(webflash.is_dir(), f"webflash directory not found: {webflash}")
    fw_dir = target["fw_dir"]
    parts = [
        (
            "bootloader",
            f"{fw_dir}/bootloader.bin",
            0x0,
            build_dir / "bootloader.bin",
            bootloader,
        ),
        (
            "partitions",
            f"{fw_dir}/partitions.bin",
            0x8000,
            build_dir / "partitions.bin",
            partitions,
        ),
        ("boot_app0", f"{fw_dir}/boot_app0.bin", 0xE000, boot_app0, boot_app0_data),
        (
            "firmware",
            f"{fw_dir}/firmware.bin",
            0x10000,
            build_dir / "firmware.bin",
            firmware,
        ),
    ]
    manifest_parts = []
    info_parts = []
    for name, relative, offset, source, data in parts:
        copy_part(source, webflash / relative)
        manifest_parts.append({"path": relative, "offset": offset})
        info_parts.append(
            {
                "name": name,
                "path": relative,
                "offset": offset,
                "size": len(data),
                "sha256": sha256(data),
            }
        )

    manifest = {
        "name": "SVE Headless Bridge",
        "version": version,
        "new_install_prompt_erase": True,
        "new_install_improv_wait_time": 0,
        "builds": [{"chipFamily": "ESP32-S3", "parts": manifest_parts}],
    }
    build_info = {
        "name": "SVE Headless Bridge",
        "target": args.target,
        "flash_size_bytes": target["flash_size"],
        "firmware_version": version,
        "build_stamp": stamp,
        "chip_family": "ESP32-S3",
        "firmware_size": len(firmware),
        "firmware_sha256": sha256(firmware),
        "wifi_partition_offset": target["wifi_offset"],
        "wifi_partition_size": target["wifi_size"],
        "wifi_blob_version": 1,
        "parts": info_parts,
    }
    manifest_path = webflash / target["manifest"]
    build_info_path = webflash / target["build_info"]
    write_json(manifest_path, manifest)
    write_json(build_info_path, build_info)

    print(f"Packaged {version} build {stamp} for {args.target}")
    print(f"Firmware: {len(firmware)} bytes, sha256 {sha256(firmware)}")
    print(
        f"Target: {args.target} "
        f"({target['flash_size'] // (1024 * 1024)} MB, "
        f"wifi 0x{target['wifi_offset']:x})"
    )
    print(f"Manifest: {manifest_path}")
    print(f"Build info: {build_info_path}")
    print(f"Firmware parts: {webflash / fw_dir}")
    return 0


if __name__ == "__main__":
    try:
        sys.exit(main())
    except PackageError as error:
        print(f"error: {error}", file=sys.stderr)
        sys.exit(1)
