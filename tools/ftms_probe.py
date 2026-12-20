#!/usr/bin/env python3
"""SoulStride — Phase 0 probe for the Yesoul T3S Plus (or any FTMS treadmill).

Runs on a laptop with Bluetooth (macOS / Linux / Windows) using `bleak`.

    pip install bleak
    python tools/ftms_probe.py scan                 # list nearby BLE devices
    python tools/ftms_probe.py dump  <ADDRESS>      # all services/characteristics -> JSON
    python tools/ftms_probe.py watch <ADDRESS> 30   # decode Treadmill Data for 30 s
    python tools/ftms_probe.py control <ADDRESS>    # INTERACTIVE control test (belt moves!)
    python tools/ftms_probe.py adv 30               # incline broadcast by SoulStride (read-only)

Close the Yesoul app first: the treadmill usually accepts only one BLE client.
Output of `dump` and `watch` goes to docs/recon/ so it can be committed.
"""
from __future__ import annotations

import argparse
import asyncio
import datetime as dt
import json
import struct
import sys
from pathlib import Path

try:
    from bleak import BleakClient, BleakScanner
except ImportError:  # pragma: no cover
    sys.exit("bleak is missing: pip install bleak")

RECON_DIR = Path(__file__).resolve().parent.parent / "docs" / "recon"


def uuid16(u: int) -> str:
    return f"0000{u:04x}-0000-1000-8000-00805f9b34fb"


FTMS_SERVICE = uuid16(0x1826)
FEATURE = uuid16(0x2ACC)
TREADMILL_DATA = uuid16(0x2ACD)
SPEED_RANGE = uuid16(0x2AD4)
INCLINE_RANGE = uuid16(0x2AD5)
CONTROL_POINT = uuid16(0x2AD9)
MACHINE_STATUS = uuid16(0x2ADA)
TRAINING_STATUS = uuid16(0x2AD3)

RESULT = {1: "success", 2: "not_supported", 3: "invalid_parameter",
          4: "operation_failed", 5: "control_not_permitted"}

# Treadmill Data fields in flag-bit order: (bit, name, struct fmt, scale)
# bit 0 is inverted (0 => instantaneous speed present).
FIELDS = [
    (1, "avg_speed_kmh", "<H", 0.01),
    (2, "distance_m", "u24", 1),
    (3, ("incline_pct", "ramp_deg"), "<hh", 0.1),
    (4, ("elev_pos_m", "elev_neg_m"), "<HH", 0.1),
    (5, "pace_km_min", "<B", 0.1),
    (6, "avg_pace_km_min", "<B", 0.1),
    (7, ("kcal_total", "kcal_hour", "kcal_min"), "<HHB", 1),
    (8, "hr_bpm", "<B", 1),
    (9, "met", "<B", 0.1),
    (10, "elapsed_s", "<H", 1),
    (11, "remaining_s", "<H", 1),
    (12, ("force_n", "power_w"), "<hh", 1),
]


# Fields whose all-ones value means "data not available" in FTMS.
NOT_AVAILABLE = {"kcal_total": 0xFFFF, "kcal_hour": 0xFFFF, "kcal_min": 0xFF,
                 "met": 0xFF, "remaining_s": 0xFFFF}


def decode_treadmill(data: bytes, pace_u16: bool = False) -> dict:
    out: dict = {"raw": data.hex(" ")}
    if len(data) < 2:
        out["error"] = "short"
        return out
    flags = struct.unpack_from("<H", data, 0)[0]
    out["flags"] = f"0x{flags:04x}"
    pos = 2
    try:
        if not flags & 1:
            out["speed_kmh"] = round(struct.unpack_from("<H", data, pos)[0] * 0.01, 2)
            pos += 2
        for bit, name, fmt, scale in FIELDS:
            if not flags & (1 << bit):
                continue
            if fmt == "u24":
                if pos + 3 > len(data):
                    raise struct.error("short")
                out[name] = int.from_bytes(data[pos:pos + 3], "little")
                pos += 3
                continue
            if pace_u16 and bit in (5, 6):
                fmt = "<H"
            vals = struct.unpack_from(fmt, data, pos)
            pos += struct.calcsize(fmt)
            names = name if isinstance(name, tuple) else (name,)
            for n, v in zip(names, vals):
                if n in NOT_AVAILABLE and v == NOT_AVAILABLE[n]:
                    out[n] = None  # FTMS "data not available" sentinel
                else:
                    out[n] = round(v * scale, 2) if scale != 1 else v
        if pos != len(data):
            out["warning"] = f"{len(data) - pos} trailing byte(s) — check pace size (--pace-u16)"
    except struct.error:
        out["error"] = "truncated vs flags"
    return out


async def cmd_scan(_: argparse.Namespace) -> None:
    print("Scanning 8 s…")
    found = await BleakScanner.discover(timeout=8.0, return_adv=True)
    for addr, (dev, adv) in sorted(found.items(), key=lambda x: -(x[1][1].rssi or -999)):
        ftms = FTMS_SERVICE in [u.lower() for u in adv.service_uuids]
        mark = "  <== FTMS" if ftms else ""
        print(f"{addr}  rssi={adv.rssi:>4}  name={dev.name or adv.local_name!r}  "
              f"uuids={adv.service_uuids}{mark}")


async def cmd_adv(a: argparse.Namespace) -> None:
    """Prints the incline SoulStride broadcasts in its adverts (phase 4)."""
    print(f"Listening to SoulStride adverts {a.seconds} s…")
    last = None

    def on_adv(dev, adv) -> None:
        nonlocal last
        payload = adv.manufacturer_data.get(0xFFFF)
        if payload is None or len(payload) < 2:
            return
        raw = struct.unpack_from("<h", payload, 0)[0]
        text = "unknown" if raw == 0x7FFF else f"{raw / 10:.1f} %"
        key = (dev.address, text)
        if key != last:
            print(f"{dt.datetime.now():%H:%M:%S}  {dev.address}  incline {text}")
            last = key

    async with BleakScanner(on_adv):
        await asyncio.sleep(a.seconds)


async def cmd_dump(a: argparse.Namespace) -> None:
    RECON_DIR.mkdir(parents=True, exist_ok=True)
    async with BleakClient(a.address, timeout=20.0) as c:
        report: dict = {"address": a.address, "date": dt.datetime.now().isoformat(),
                        "services": []}
        for s in c.services:
            sd = {"uuid": s.uuid, "description": s.description, "characteristics": []}
            for ch in s.characteristics:
                cd = {"uuid": ch.uuid, "description": ch.description,
                      "properties": ch.properties}
                if "read" in ch.properties:
                    try:
                        v = await c.read_gatt_char(ch)
                        cd["value_hex"] = v.hex(" ")
                        if ch.uuid == FEATURE and len(v) >= 8:
                            m, t = struct.unpack_from("<II", v)
                            cd["decoded"] = {"machine": f"0x{m:08x}", "target": f"0x{t:08x}",
                                             "target_speed": bool(t & 1),
                                             "target_incline": bool(t & 2)}
                        elif ch.uuid == SPEED_RANGE and len(v) >= 6:
                            lo, hi, st = struct.unpack_from("<HHH", v)
                            cd["decoded"] = {"min_kmh": lo / 100, "max_kmh": hi / 100,
                                             "step_kmh": st / 100}
                        elif ch.uuid == INCLINE_RANGE and len(v) >= 6:
                            lo, hi, st = struct.unpack_from("<hhH", v)
                            cd["decoded"] = {"min_pct": lo / 10, "max_pct": hi / 10,
                                             "step_pct": st / 10}
                        else:
                            try:
                                cd["value_text"] = v.decode("utf-8")
                            except UnicodeDecodeError:
                                pass
                    except Exception as e:  # noqa: BLE001
                        cd["read_error"] = str(e)
                sd["characteristics"].append(cd)
            report["services"].append(sd)
    has_ftms = any(s["uuid"] == FTMS_SERVICE for s in report["services"])
    has_cp = any(ch["uuid"] == CONTROL_POINT for s in report["services"]
                 for ch in s["characteristics"])
    report["verdict"] = {"ftms": has_ftms, "control_point": has_cp}
    path = RECON_DIR / "gatt-dump.json"
    path.write_text(json.dumps(report, indent=2, ensure_ascii=False), encoding="utf-8")
    print(json.dumps(report["verdict"], indent=2))
    print(f"Saved {path}")


async def cmd_watch(a: argparse.Namespace) -> None:
    RECON_DIR.mkdir(parents=True, exist_ok=True)
    log = RECON_DIR / "treadmill-data-log.jsonl"
    with log.open("w", encoding="utf-8") as f:
        def on_data(_, data: bytearray) -> None:
            d = decode_treadmill(bytes(data), a.pace_u16)
            d["t"] = dt.datetime.now().isoformat(timespec="milliseconds")
            f.write(json.dumps(d) + "\n")
            print(d)

        def on_status(_, data: bytearray) -> None:
            print("MACHINE STATUS", bytes(data).hex(" "))

        async with BleakClient(a.address, timeout=20.0) as c:
            await c.start_notify(TREADMILL_DATA, on_data)
            try:
                await c.start_notify(MACHINE_STATUS, on_status)
            except Exception:  # noqa: BLE001
                pass
            print(f"Listening {a.seconds} s — change speed/incline on the console…")
            await asyncio.sleep(a.seconds)
    print(f"Saved {log}")


async def cmd_control(a: argparse.Namespace) -> None:
    print("!! The belt WILL move. Stand on the side rails, safety key clipped on.")
    if input("Type YES to continue: ").strip() != "YES":
        return
    responses: asyncio.Queue = asyncio.Queue()

    def on_cp(_, data: bytearray) -> None:
        b = bytes(data)
        if len(b) >= 3 and b[0] == 0x80:
            print(f"  <- response op=0x{b[1]:02x} result={RESULT.get(b[2], b[2])}")
        else:
            print("  <- ", b.hex(" "))
        responses.put_nowait(b)

    async with BleakClient(a.address, timeout=20.0) as c:
        await c.start_notify(CONTROL_POINT, on_cp)  # indication must be ON first

        async def send(payload: bytes, label: str) -> None:
            print(f"-> {label}: {payload.hex(' ')}")
            await c.write_gatt_char(CONTROL_POINT, payload, response=True)
            try:
                await asyncio.wait_for(responses.get(), 3.0)
            except asyncio.TimeoutError:
                print("  (no indication within 3 s)")

        await send(b"\x00", "Request Control")
        steps = [
            (b"\x07", "Start/Resume"),
            (b"\x02" + struct.pack("<H", 200), "Set speed 2.0 km/h"),
            (b"\x03" + struct.pack("<h", 10), "Set incline 1.0 %"),
            (b"\x03" + struct.pack("<h", 0), "Set incline 0 %"),
            (b"\x08\x02", "Pause"),
            (b"\x08\x01", "Stop"),
        ]
        for payload, label in steps:
            answer = input(f"Send '{label}'? [y/N/q] ").strip().lower()
            if answer == "q":
                break
            if answer != "y":  # default is No: skip this step
                print("   skipped")
                continue
            await send(payload, label)
        await send(b"\x08\x01", "Stop (final)")


def main() -> None:
    p = argparse.ArgumentParser(description=__doc__,
                                formatter_class=argparse.RawDescriptionHelpFormatter)
    sub = p.add_subparsers(dest="cmd", required=True)
    sub.add_parser("scan")
    d = sub.add_parser("dump"); d.add_argument("address")
    w = sub.add_parser("watch"); w.add_argument("address")
    w.add_argument("seconds", type=int, nargs="?", default=30)
    w.add_argument("--pace-u16", action="store_true")
    c = sub.add_parser("control"); c.add_argument("address")
    v = sub.add_parser("adv"); v.add_argument("seconds", type=int, nargs="?", default=30)
    a = p.parse_args()
    asyncio.run({"scan": cmd_scan, "dump": cmd_dump, "watch": cmd_watch,
                 "control": cmd_control, "adv": cmd_adv}[a.cmd](a))


if __name__ == "__main__":
    main()
