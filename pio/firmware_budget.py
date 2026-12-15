"""Check the standard ESP8266 build and the space it leaves for the next OTA."""
import argparse
import hashlib
import json
from pathlib import Path

from elftools.elf.elffile import ELFFile

from espupload import MAX_IMAGE_BYTES, SETTINGS_START, validate_firmware

SECTOR = 4096
FLASH_BASE = 0x40200000
MIN_NEXT_OTA = 516096
TARGET_BYTES = 503808
MAX_STATIC_RAM = 36956


def next_ota(size):
    # EspClass::getFreeSketchSpace rounds the installed BIN up, even when
    # the upload used gzip. The first settings sector is the upper boundary.
    return SETTINGS_START - (size + SECTOR - 1) // SECTOR * SECTOR


def check_initializers(symbols):
    """Reject guarded C++ objects in memory-mapped flash.

    The Itanium ABI names a guard _ZGV<object> and the corresponding local
    static _Z<object>. GCC accepts a dynamic initializer on ESP8266 PROGMEM
    but the emitted stores can trigger a watchdog on first use. Normal guards
    for objects in .data or .bss are legal.
    """
    for guard in symbols:
        if not guard.startswith("_ZGV"):
            continue
        encoded = guard[4:]
        # A global object can also have an unmangled external name.
        for name in ("_Z" + encoded, encoded.lstrip("0123456789")):
            if FLASH_BASE <= symbols.get(name, 0) < FLASH_BASE + MAX_IMAGE_BYTES:
                raise ValueError(f"Dynamic initializer in ESP8266 flash: {name}. Use constexpr.")


def check_flash_symbols(elf):
    table = elf.get_section_by_name(".symtab")
    if table is None:
        raise ValueError("Missing symbol table for flash initializer check")
    # GNU ld groups local symbols by input file. Two static functions with
    # identical names can have identical mangled locals in different files.
    # Keep guards with their own objects, even for repeated source filenames.
    local, shared = {}, {}
    for symbol in table.iter_symbols():
        info = symbol["st_info"]
        if info["type"] == "STT_FILE":
            check_initializers(local)
            local.clear()
        elif info["type"] == "STT_OBJECT":
            scope = local if info["bind"] == "STB_LOCAL" else shared
            scope[symbol.name] = symbol["st_value"]
    check_initializers(local)
    check_initializers(shared)
    return table


def check_linked_image(path):
    with path.open("rb") as stream:
        check_flash_symbols(ELFFile(stream))


def measure(image, symbols):
    data = image.read_bytes()
    if data.startswith(b"\x1f\x8b"):
        raise ValueError("Use the raw .bin to calculate installed size")
    validate_firmware(data)
    with symbols.open("rb") as stream:
        elf = ELFFile(stream)
        if elf.header.e_machine != "EM_XTENSA":
            raise ValueError("Expected the ESP8266 ELF")
        table = check_flash_symbols(elf)

        def address(name):
            matches = table.get_symbol_by_name(name) if table else None
            if not matches or len(matches) != 1:
                raise ValueError(f"Missing or ambiguous linker symbol {name}")
            return matches[0]["st_value"]

        if (address("_FS_start") != FLASH_BASE + SETTINGS_START
                or address("_settings_backup_start") != address("_FS_start")
                or address("_EEPROM_start") != address("_FS_start") + SECTOR):
            raise ValueError("Unexpected OTA / settings sector layout")

        def size(*sections):
            return sum(elf.get_section_by_name(section)["sh_size"] for section in sections)

        return {
            "sha256": hashlib.sha256(data).hexdigest(),
            "bin": len(data),
            "to_target": TARGET_BYTES - len(data),
            "next_ota": next_ota(len(data)),
            "static_ram": size(".data", ".rodata", ".bss"),
            "ram_including_padding_and_noinit": address("_heap_start") - address("_data_start"),
            "iram": size(".text", ".text1"),
        }


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    default = Path(__file__).resolve().parents[1] / ".pioenvs/wthermostat"
    parser.add_argument("--bin", type=Path, default=default / "firmware.bin")
    parser.add_argument("--elf", type=Path, default=default / "firmware.elf")
    args = parser.parse_args()
    stats = measure(args.bin, args.elf)
    print(json.dumps(stats, indent=2))
    if stats["next_ota"] < MIN_NEXT_OTA or stats["static_ram"] > MAX_STATIC_RAM:
        parser.error("Standard image exceeds the RAM or next OTA budget")


if __name__ == "__main__":
    main()
