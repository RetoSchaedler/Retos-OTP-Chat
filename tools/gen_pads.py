#!/usr/bin/env python3
"""Erzeugt ein OTP-Pad-Paar und die getauschte Kopie für die Gegenstelle.

Alice sendet mit otp/<bob>/tx.bin. Dieselbe Datei liegt bei Bob als otp/<alice>/rx.bin.
Alice empfängt mit otp/<bob>/rx.bin. Dieselbe Datei liegt bei Bob als otp/<alice>/tx.bin.
"""

from __future__ import annotations

import argparse
import hashlib
import secrets
import shutil
import sys
from pathlib import Path


def parse_bytes(text: str) -> int:
    raw = text.strip().lower().replace(" ", "")
    factors = (
        ("gib", 1024**3),
        ("mib", 1024**2),
        ("kib", 1024),
        ("gb", 1024**3),
        ("mb", 1024**2),
        ("kb", 1024),
        ("g", 1024**3),
        ("m", 1024**2),
        ("k", 1024),
    )
    mult = 1
    for suffix, factor in factors:
        if raw.endswith(suffix):
            raw = raw[: -len(suffix)]
            mult = factor
            break
    if not raw.isdigit():
        raise argparse.ArgumentTypeError("Größe als Zahl mit optionalem K, M oder G angeben")
    return int(raw) * mult


def id_ok(value: str) -> bool:
    if not value or len(value) > 32:
        return False
    return all(ch.isalnum() or ch in "_-" for ch in value)


def write_random(path: Path, nbytes: int) -> str:
    path.parent.mkdir(parents=True, exist_ok=True)
    digest = hashlib.sha256()
    left = nbytes
    with path.open("wb") as handle:
        while left:
            chunk = secrets.token_bytes(min(1024 * 1024, left))
            handle.write(chunk)
            digest.update(chunk)
            left -= len(chunk)
            done = nbytes - left
            if done % (64 * 1024 * 1024) == 0 or left == 0:
                print(f"{path.name}: {done}/{nbytes}", file=sys.stderr)
    return digest.hexdigest()


def write_offset(path: Path) -> None:
    path.write_bytes(b"\x00" * 8)


def write_side(root: Path, device_id: str, peer_id: str, url: str) -> None:
    root.mkdir(parents=True, exist_ok=True)
    (root / "contacts.txt").write_text(f"{peer_id}|{peer_id}\n", encoding="utf-8")
    (root / "config.txt").write_text(
        "\n".join(
            [
                "# WLAN und Server. Der Token muss zu server/data/devices.json passen.",
                "ssid=",
                "pass=",
                f"url={url}",
                f"device_id={device_id}",
                "token=",
                "pin=7777",
                "",
            ]
        ),
        encoding="utf-8",
    )


def main() -> int:
    if hasattr(sys.stdout, "reconfigure"):
        sys.stdout.reconfigure(encoding="utf-8", errors="replace")
    parser = argparse.ArgumentParser(description="OTP-TX/RX-Paar mit vertauschter Kopie erzeugen")
    parser.add_argument("--a", required=True, help="Geräte-ID A")
    parser.add_argument("--b", required=True, help="Geräte-ID B")
    parser.add_argument("--bytes", default="1M", type=parse_bytes, help="Pad-Größe, z.B. 1G (Standard 1M)")
    parser.add_argument("--out", default="pads", help="Ausgabeordner")
    parser.add_argument("--url", default="http://192.168.1.10/otp/api.php", help="Server-URL für config.txt")
    parser.add_argument("--force", action="store_true", help="Vorhandene Pads überschreiben")
    args = parser.parse_args()

    if not id_ok(args.a) or not id_ok(args.b) or args.a == args.b:
        print("Geräte-IDs: 1..32 Zeichen aus A-Z, a-z, 0-9, _ und -, und verschieden.", file=sys.stderr)
        return 1
    if args.bytes < 16 or args.bytes > 2147483647:
        print("Größe zwischen 16 Byte und 2 GiB minus 1 Byte.", file=sys.stderr)
        return 1

    out = Path(args.out)
    a_tx = out / args.a / "otp" / args.b / "tx.bin"
    a_rx = out / args.a / "otp" / args.b / "rx.bin"
    if a_tx.exists() and not args.force:
        print(f"Ziel existiert schon: {a_tx} (--force zum Überschreiben)", file=sys.stderr)
        return 1

    tx_hash = write_random(a_tx, args.bytes)
    rx_hash = write_random(a_rx, args.bytes)
    b_rx = out / args.b / "otp" / args.a / "rx.bin"
    b_tx = out / args.b / "otp" / args.a / "tx.bin"
    b_rx.parent.mkdir(parents=True, exist_ok=True)
    shutil.copyfile(a_tx, b_rx)
    shutil.copyfile(a_rx, b_tx)

    for folder, peer in ((out / args.a / "otp" / args.b, args.b), (out / args.b / "otp" / args.a, args.a)):
        write_offset(folder / "tx.off")
        write_offset(folder / "rx.off")
    write_side(out / args.a, args.a, args.b, args.url)
    write_side(out / args.b, args.b, args.a, args.url)

    print(f"{args.a} SD  otp/{args.b}/tx.bin  ==  {args.b} SD  otp/{args.a}/rx.bin")
    print(f"  sha256 {tx_hash}")
    print(f"{args.a} SD  otp/{args.b}/rx.bin  ==  {args.b} SD  otp/{args.a}/tx.bin")
    print(f"  sha256 {rx_hash}")
    print(f"Inhalt von {out / args.a} auf die SD von {args.a} kopieren (ins Wurzelverzeichnis).")
    print(f"Inhalt von {out / args.b} auf die SD von {args.b} kopieren.")
    print("config.txt: ssid, pass und token eintragen. Offset-Dateien nicht löschen.")
    if args.bytes < 1024 * 1024:
        print("Hinweis: für den Betrieb z.B. --bytes 1G")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
