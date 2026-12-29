"""Prepare a microSD card for a badge: sdcard.py DEVICE

Makes one FAT32 partition on DEVICE (for example /dev/sdc: EVERYTHING ON IT
IS LOST), puts the files of sd/ (the videos) and test.bin on it (4 MB of fixed
pseudo-random bytes) and prints the CRC-32 the probe must report for test.bin. It goes through udisks, so a
card in a USB reader needs no root; mkfs.vfat (dosfstools) must be
installed. Refuses anything but an unmounted medium of at most 512 GB that is
removable and on USB, or an SD card in a built-in slot.

    python3 sdcard.py check        # the refusal rules, without a card
"""
import json, random, re, shutil, subprocess, sys, zlib
from pathlib import Path

TEST_BYTES, SEED = 4 << 20, 1


def refusal(dev):
    """Why the block device (lsblk's JSON for it) must not be formatted, or None."""
    usb, slot = dev["rm"] and dev["tran"] == "usb", dev["tran"] == "mmc" and dev["card"] == "SD"  # a soldered eMMC says MMC
    if dev["type"] != "disk" or not (usb or slot):
        return "not a removable USB disk or an SD card"
    if not 0 < dev["size"] <= 512e9:
        return "no medium in it, or more than 512 GB"
    if any(m for d in [dev, *dev.get("children", [])] for m in d["mountpoints"]):
        return "mounted"


def run(*command):
    return subprocess.run(command, check=True, capture_output=True, text=True).stdout


def udisks(name, method, *arguments):
    return run("gdbus", "call", "--system", "--dest", "org.freedesktop.UDisks2", "--object-path",
               "/org/freedesktop/UDisks2/block_devices/" + name, "--method", "org.freedesktop.UDisks2." + method, *arguments)


def main(path):
    dev = json.loads(run("lsblk", "-J", "-b", "-o", "NAME,SIZE,TYPE,RM,TRAN,MODEL,MOUNTPOINTS", path))["blockdevices"][0]
    kind = Path("/sys/block", dev["name"], "device/type")
    dev["card"] = kind.read_text().strip() if kind.exists() else None
    if why := refusal(dev):
        sys.exit(f"{path}: {why}")
    print(f"formatting {path} ({dev['model']}, {dev['size'] / 1e9:.1f} GB) as FAT32")
    udisks(dev["name"], "Block.Format", "dos", "{}")
    made = udisks(dev["name"], "PartitionTable.CreatePartitionAndFormat", "0", "0", "0x0c", "''", "{}", "vfat", "{'label': <'BADGE'>}")
    partition = "/dev/" + re.search(r"block_devices/(\w+)", made)[1]
    where = run("udisksctl", "mount", "-b", partition).strip().rstrip(".").rsplit(" at ", 1)[1]
    data = random.Random(SEED).randbytes(TEST_BYTES)
    with open(where + "/test.bin", "wb") as f:
        f.write(data)
    for file in sorted((Path(__file__).resolve().parent.parent / "sd").glob("*.*")):
        shutil.copyfile(file, f"{where}/{file.name}")
    run("udisksctl", "unmount", "-b", partition)  # flushes
    print(f"{partition}: test.bin, {TEST_BYTES} bytes, CRC-32 {zlib.crc32(data):08X}. The card can come out.")


if sys.argv[1:] == ["check"]:
    card = {"type": "disk", "rm": True, "tran": "usb", "card": None, "size": 127865454592, "mountpoints": [None]}
    slot = {**card, "rm": False, "tran": "mmc", "card": "SD"}
    assert refusal(card) is None and refusal(slot) is None
    assert refusal({**card, "tran": "nvme", "rm": False}) and refusal({**card, "size": 0}) and refusal({**card, "size": 1e12})
    assert refusal({**slot, "card": "MMC"}) and refusal({**slot, "card": None}) and refusal({**slot, "type": "part"})
    for dev in card, slot:
        assert refusal({**dev, "children": [{"mountpoints": ["/run/media/x"]}]}) == "mounted"
    print("ok")
else:
    main(sys.argv[1])
