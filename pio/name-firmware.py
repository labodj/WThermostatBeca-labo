"""Stage matching images and symbols for each local PlatformIO environment."""
from pathlib import Path
import shutil
import tempfile

from firmware_budget import check_linked_image
from firmware_gzip import compress

Import("env")

appversion = env.GetProjectConfig().get("common", "appversion")


def bin_map_copy(source, target, env):
    variant = env.subst("$PIOENV")
    name = f"{variant}-{appversion}"
    image = Path(str(target[0]))
    check_linked_image(image.with_suffix(".elf"))
    output = Path("build_output")
    firmware, symbols = output / "firmware", output / "map"
    for folder in (firmware, symbols):
        folder.mkdir(parents=True, exist_ok=True)

    # Finish compression and all copies before replacing previous artifacts.
    # Each rename stays on the same filesystem. The set is not atomic.
    with tempfile.TemporaryDirectory(dir=output) as directory:
        stage = Path(directory)
        files = []
        for suffix, folder in ((".elf", symbols), (".map", symbols), (".bin", firmware)):
            path = stage / (name + suffix)
            shutil.copyfile(image.with_suffix(suffix), path)
            files.append((path, folder))
        if variant in ("wthermostat", "wthermostat-minimal"):
            packed = stage / (name + ".bin.gz")
            packed.write_bytes(compress((stage / (name + ".bin")).read_bytes()))
            files.append((packed, firmware))
        for path, folder in files:
            path.replace(folder / path.name)
    print(f"Firmware built in {firmware / (name + '.bin')}")


# A cache hit skips both the linker's map file and the BIN post-action on clean runners.
env.NoCache(["$BUILD_DIR/${PROGNAME}.elf", "$BUILD_DIR/${PROGNAME}.bin"])
env.AddPostAction("$BUILD_DIR/${PROGNAME}.bin", [bin_map_copy])
