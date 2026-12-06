"""Disk inventory for the dashboard.

Why not just reuse /disk_space from diskmonitor.service:
  its raw `df` output includes udev, three tmpfs mounts, /run/lock and SIX
  duplicate Docker `overlay` entries. On a 540 px e-ink screen that is noise,
  and it hides the two disks that actually matter.

This module keeps only real block-device filesystems and returns display-ready
strings (G/M), so the firmware never has to format numbers.
"""
from __future__ import annotations

import shutil
from dataclasses import dataclass, asdict

# Filesystem types worth showing on the dashboard.
WANTED_FSTYPES = {"ext2", "ext3", "ext4", "xfs", "btrfs", "f2fs", "vfat"}

# Mounts that are never interesting (container/system noise).
SKIP_MOUNTS = {"/var/lib/docker", "/snap"}


@dataclass
class DiskInfo:
    device: str
    mount: str
    label: str
    size_bytes: int
    used_bytes: int
    avail_bytes: int
    use_pct: int
    size_h: str
    used_h: str
    avail_h: str


def _human(n: float) -> str:
    """Short human units: 687G / 455M / 11G.

    Note: n is divided progressively, so when we return we must use n itself
    (the previous draft divided by `step` again and printed 0.7G for 687G).
    """
    step = 1024.0
    for unit in ("B", "K", "M", "G", "T"):
        if n < step or unit == "T":
            if unit == "B":
                return f"{int(n)}B"
            return f"{n:.0f}{unit}" if n >= 10 else f"{n:.1f}{unit}"
        n /= step
    return f"{n:.0f}T"


def _short_device(dev: str) -> str:
    """/dev/mapper/debsrv--vg-root -> vg-root ; /dev/sdb1 -> sdb1"""
    if "/mapper/" in dev:
        name = dev.split("/mapper/")[-1]
        return name.replace("debsrv--vg-", "vg-")
    return dev.split("/")[-1]


def _short_mount(mount: str) -> str:
    if mount == "/":
        return "/"
    if mount.startswith("/mnt/"):
        return mount[5:]
    return mount


def collect(min_bytes: int = 0) -> list[DiskInfo]:
    """Return physical filesystems, largest first (root and /boot pinned last)."""
    out: list[DiskInfo] = []
    seen_devices: set[str] = set()

    with open("/proc/mounts", "r", encoding="utf-8", errors="replace") as fh:
        lines = fh.readlines()

    for line in lines:
        parts = line.split()
        if len(parts) < 3:
            continue
        dev, mount, fstype = parts[0], parts[1], parts[2]

        if not dev.startswith("/dev/"):
            continue
        if fstype not in WANTED_FSTYPES:
            continue
        if mount in SKIP_MOUNTS:
            continue
        if dev in seen_devices:          # same device mounted twice
            continue

        try:
            usage = shutil.disk_usage(mount)
        except OSError:
            continue

        if usage.total < min_bytes:
            continue

        seen_devices.add(dev)
        pct = int(round(usage.used / usage.total * 100)) if usage.total else 0

        label = f"{_short_device(dev)}  {_short_mount(mount)}"
        out.append(DiskInfo(
            device=dev,
            mount=mount,
            label=label,
            size_bytes=usage.total,
            used_bytes=usage.used,
            avail_bytes=usage.free,
            use_pct=pct,
            size_h=_human(usage.total),
            used_h=_human(usage.used),
            avail_h=_human(usage.free),
        ))

    # Biggest data disks first; root/boot at the bottom where they are expected.
    def sort_key(d: DiskInfo):
        is_system = d.mount in ("/", "/boot")
        return (is_system, -d.size_bytes)

    return sorted(out, key=sort_key)


def as_payload(disks: list[DiskInfo], threshold: int = 85) -> dict:
    return {
        "count": len(disks),
        "threshold": threshold,
        "any_alarm": any(d.use_pct >= threshold for d in disks),
        "disks": [asdict(d) for d in disks],
    }


if __name__ == "__main__":
    import json
    print(json.dumps(as_payload(collect()), ensure_ascii=False, indent=2))
