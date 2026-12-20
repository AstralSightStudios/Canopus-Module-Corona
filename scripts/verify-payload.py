#!/usr/bin/env python3
"""Verify pinned-target ELF identity and unsigned Canopus CMI2 receipt bindings."""
import argparse
import hashlib
from pathlib import Path
import struct
import tomllib

TARGET = "xiaomi-band-11-4.100.139"
TARGETS = {
    "xiaomi-band-9-pro-3.1.190": "3e264bc267431ec71843cc7c2e4acd928b9280ea39ee1cd888636adcebabf82f",
    "redmi-watch-6-3.100.043": "a19b601477569765103eaf468b937bd8026b4d68ffa5c896bde222a79e475858",
    "xiaomi-band-10-3.1.28": "fb726472416e99ba11d1c20ce8f0d4f0831a6e9a673d63bb5918e2c3921d8845",
    "xiaomi-band-10-3.1.33": "f8d5e314c6297e43d24078c5dc1f3b7205612d9a49f8d29d2ec45a2f959b9df7",
    "xiaomi-band-11-4.100.230": "44388c5afac1381767abd2c5e72605cb78b3697d9a812233d8f89369953c5f7c",
    "xiaomi-band-11-4.100.179": "307adabe0ff61c77be73d045a8260e279cddd131c7a535a2678eb34199278a2b",
    "xiaomi-band-11-4.100.177": "ff74c6f467529963b6afd40669437d8ec39a02e48c10d0893739847b3ba3dc2b",
    TARGET: "31ce82257f7c127950dc5070b86316730cf468a41f0d004559e41e7d923b2c74",
    "xiaomi-band-11-4.100.155": "ea0bdf1920cb30223d616432af00565ca67622e6468328f5eab155f8cdc2fb9f",
    "xiaomi-band-10-pro-3.101.043": "519307675665e4866d722a8119a98589c397b614ac3294cb87bfc86de45756ec",
}
FIRMWARE = TARGETS[TARGET]  # Backward-compatible .139 default.
MODULE_ID = "corona"
# Source builds follow the manifest; payload export replaces this binding with
# the release's literal version code so the copied verifier stays independent.
MODULE_VERSION = tomllib.loads((Path(__file__).resolve().parents[1] / 'Canopus.toml').read_text())['module']['version_code']
MAX_ARTIFACT = 4194304


def require(condition, message):
    if not condition:
        raise ValueError(message)


def verify_artifact_target(elf, target):
    # ELF32 section table, with bounded offsets and a unique PROGBITS identity.
    # This section is emitted from RH_TARGET_ID alongside the descriptor.
    section_offset = struct.unpack_from("<I", elf, 32)[0]
    section_size, count, names_index = struct.unpack_from("<HHH", elf, 46)
    if target.startswith("xiaomi-band-11-"):
        require(count <= 256, "ELF exceeds Band 11 loader section limit (256)")
    require(section_size == 40 and 0 < names_index < count and
            52 <= section_offset <= len(elf) - count * section_size,
            "invalid ELF section table")
    sections = [struct.unpack_from("<10I", elf, section_offset + i * section_size)
                for i in range(count)]

    def contents(section):
        offset, size = section[4:6]
        require(offset <= len(elf) and size <= len(elf) - offset,
                "ELF section outside artifact")
        return elf[offset:offset + size]

    require(sections[names_index][1] == 3, "invalid ELF section names")
    names = contents(sections[names_index])
    identities = []
    for section in sections:
        require(section[0] < len(names), "invalid ELF section name")
        end = names.find(b"\0", section[0])
        require(end >= 0, "unterminated ELF section name")
        if names[section[0]:end] == b".rh.target":
            require(section[1] == 1, "invalid artifact target section")
            identities.append(contents(section))
    require(identities == [target.encode().ljust(48, b"\0")],
            "artifact target ID mismatch or missing identity")


def verify(directory, target=TARGET):
    require(target in TARGETS, "unsupported target")
    elf = (directory / "resource-hook.elf").read_bytes()
    receipt = (directory / "receipt.bin").read_bytes()
    require(512 <= len(elf) <= MAX_ARTIFACT, "ELF size outside Supervisor limits")
    require(elf[:7] == b"\x7fELF\x01\x01\x01", "expected little-endian ELF32")
    require(struct.unpack_from("<HH", elf, 16) == (1, 40), "expected ARM relocatable ELF")
    require(len(receipt) == 176, "CMI2 receipt must be exactly 176 bytes")
    require(struct.unpack_from("<8I", receipt) ==
            (int.from_bytes(b"CMI2", "little"), 2, 176, 0, 1, MODULE_VERSION, len(elf), 0),
            "CMI2 header, lifecycle, version or size mismatch")
    require(receipt[32:64] == MODULE_ID.encode().ljust(32, b"\0"), "module ID mismatch")
    require(receipt[64:112] == target.encode().ljust(48, b"\0"), "target ID mismatch")
    require(receipt[112:144] == bytes.fromhex(TARGETS[target]), "firmware fingerprint mismatch")
    require(receipt[144:176] == hashlib.sha256(elf).digest(), "artifact digest mismatch")
    verify_artifact_target(elf, target)
    return hashlib.sha256(elf).hexdigest()


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("directory", type=Path)
    parser.add_argument("--target", choices=TARGETS, default=TARGET,
                        help="expected target (default: %(default)s); never inferred from the receipt")
    args = parser.parse_args()
    try:
        digest = verify(args.directory, args.target)
    except (OSError, ValueError) as error:
        parser.exit(1, f"payload rejected: {error}\n")
    print(f"payload verified: {MODULE_ID} / {args.target} / version {MODULE_VERSION} / SHA256 {digest}")


if __name__ == "__main__":
    main()
