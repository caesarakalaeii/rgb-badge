"""Prepare a microSD card for the probe's 'c' command: sdcard.py DEVICE

Makes one FAT32 partition on DEVICE (for example /dev/sdc: EVERYTHING ON IT
IS LOST), puts test.bin on it (4 MB of fixed pseudo-random bytes) and prints
the CRC-32 the probe must report for that file. It goes through udisks, so a
card in a USB reader needs no root; mkfs.vfat (dosfstools) must be
installed. Refuses anything but unmounted, removable USB media of at most
512 GB.

    python3 sdcard.py check        # the refusal rules, without a card
"""
import json, random, re, subprocess, sys, zlib

TEST_BYTES, SEED = 4 << 20, 1


def refusal(dev):
    """Why the block device (lsblk's JSON for it) must not be formatted, or None."""
    if dev["type"] != "disk" or not dev["rm"] or dev["tran"] != "usb":
        return "not a removable USB disk"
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
    run("udisksctl", "unmount", "-b", partition)  # flushes
    print(f"{partition}: test.bin, {TEST_BYTES} bytes, CRC-32 {zlib.crc32(data):08X}. The card can come out.")


if sys.argv[1:] == ["check"]:
    card = {"type": "disk", "rm": True, "tran": "usb", "size": 127865454592, "mountpoints": [None]}
    assert refusal(card) is None
    assert refusal({**card, "tran": "nvme", "rm": False}) and refusal({**card, "size": 0}) and refusal({**card, "size": 1e12})
    assert refusal({**card, "children": [{"mountpoints": ["/run/media/x"]}]}) == "mounted"
    print("ok")
else:
    main(sys.argv[1])
