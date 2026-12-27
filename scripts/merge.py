# Joins bootloader + partition table + application + internal files into
# dist/Paperito-PaperS3.bin. The same file works in M5Launcher and with esptool at 0x0.
#
# The internal partition must not be empty: M5Launcher gives an empty one only 448 KB,
# whatever the partition table says. The guide in data/ makes it create the full 2 MB.
Import("env")
import os, subprocess

DATA_AT, DATA_SIZE = 0x690000, 0x200000   # same as partitions.csv

def boot_app0(env):
    return os.path.join(env.PioPlatform().get_package_dir("framework-arduinoespressif32"), "tools", "partitions", "boot_app0.bin")

def data_image(src, out):
    from littlefs import LittleFS
    fs = LittleFS(block_size=4096, block_count=DATA_SIZE // 4096, read_size=1, prog_size=1, cache_size=4096,
                  lookahead_size=32, block_cycles=500, name_max=64, disk_version=0x00020001)
    for folder, _, names in sorted(os.walk(src)):
        at = os.path.relpath(folder, src)
        if at != ".": fs.mkdir(at)
        for name in sorted(names):
            with open(os.path.join(folder, name), "rb") as i, fs.open(os.path.normpath(os.path.join(at, name)), "wb") as o:
                o.write(i.read())
    raw = bytes(fs.context.buffer).rstrip(b"\xff")     # the unused end does not need flashing
    raw += b"\xff" * (-len(raw) % 4096)
    with open(out, "wb") as f:
        f.write(raw)

def merge(source, target, env):
    b, root = env.subst("$BUILD_DIR"), env.subst("$PROJECT_DIR")
    out, data = f"{root}/dist/Paperito-PaperS3.bin", f"{b}/data.bin"
    os.makedirs(os.path.dirname(out), exist_ok=True)
    data_image(f"{root}/data", data)
    subprocess.check_call([env.subst("$PYTHONEXE"), "-m", "esptool", "--chip", "esp32s3", "merge-bin", "-o", out,
                           "--flash-mode", "dio", "--flash-freq", "80m", "--flash-size", "16MB",
                           "0x0", f"{b}/bootloader.bin", "0x8000", f"{b}/partitions.bin", "0xe000", boot_app0(env),
                           "0x10000", f"{b}/firmware.bin", hex(DATA_AT), data])

env.AddPostAction("$BUILD_DIR/firmware.bin", merge)
