#!/usr/bin/env python3
"""Erzeugt die Ordner A und B zum Kopieren auf die SD-Karten.

Der Inhalt von A kommt ins Wurzelverzeichnis der Karte A, der Inhalt von B
auf die Karte B. A sendet mit otp/b/tx.bin, dieselben Bytes liegen bei B als
otp/a/rx.bin. Umgekehrt für die Gegenrichtung.
"""

from __future__ import annotations

import argparse
import shutil
import sys
from pathlib import Path

from gen_pads import id_ok, parse_bytes, write_offset, write_random

ROOT = Path(__file__).resolve().parent.parent

SSID = "MeinWLAN"
PASSWORD = "WLAN-Passwort"
URL = "https://example.com/ochat/api.php"
ID_A = "a"
ID_B = "b"
TOKEN_A = "change-me-a"
TOKEN_B = "change-me-b"


def write_config(path: Path, device_id: str, token: str) -> None:
    path.write_text(
        "\n".join(
            [
                f"ssid={SSID}",
                f"pass={PASSWORD}",
                f"url={URL}",
                f"device_id={device_id}",
                f"token={token}",
                "pin=7777",
                "",
            ]
        ),
        encoding="utf-8",
    )


def write_contacts(path: Path, peer_id: str) -> None:
    path.write_text(f"{peer_id}|{peer_id}\n", encoding="utf-8")


def same_file(left: Path, right: Path) -> bool:
    if left.stat().st_size != right.stat().st_size:
        return False
    size = left.stat().st_size
    points = [0, size // 2, max(0, size - 4096)]
    with left.open("rb") as a, right.open("rb") as b:
        for at in points:
            a.seek(at)
            b.seek(at)
            if a.read(4096) != b.read(4096):
                return False
    return True


def main() -> int:
    if hasattr(sys.stdout, "reconfigure"):
        sys.stdout.reconfigure(encoding="utf-8", errors="replace")
    parser = argparse.ArgumentParser(description="SD-Ordner A und B mit Pads und config.txt erzeugen")
    parser.add_argument("--bytes", default="1G", type=parse_bytes, help="Pad-Größe, z.B. 1G")
    parser.add_argument("--out", default=str(ROOT / "sd"), help="Zielordner, darin entstehen A und B")
    parser.add_argument("--force", action="store_true", help="Vorhandene Pads überschreiben")
    args = parser.parse_args()

    if not id_ok(ID_A) or not id_ok(ID_B):
        print("Geräte-IDs ungültig.", file=sys.stderr)
        return 1
    if args.bytes < 16 or args.bytes > 2147483647:
        print("Größe zwischen 16 Byte und 2 GiB minus 1 Byte.", file=sys.stderr)
        return 1

    out = Path(args.out)
    folder_a = out / "A"
    folder_b = out / "B"
    a_tx = folder_a / "otp" / ID_B / "tx.bin"
    a_rx = folder_a / "otp" / ID_B / "rx.bin"
    b_tx = folder_b / "otp" / ID_A / "tx.bin"
    b_rx = folder_b / "otp" / ID_A / "rx.bin"
    if a_tx.exists() and not args.force:
        print(f"Ziel existiert schon: {a_tx} (--force zum Überschreiben)", file=sys.stderr)
        return 1

    tx_hash = write_random(a_tx, args.bytes)
    rx_hash = write_random(a_rx, args.bytes)
    b_rx.parent.mkdir(parents=True, exist_ok=True)
    shutil.copyfile(a_tx, b_rx)
    shutil.copyfile(a_rx, b_tx)
    if not same_file(a_tx, b_rx) or not same_file(a_rx, b_tx):
        print("Kopien stimmen nicht überein.", file=sys.stderr)
        return 1

    for folder in (a_tx.parent, b_tx.parent):
        write_offset(folder / "tx.off")
        write_offset(folder / "rx.off")
    write_config(folder_a / "config.txt", ID_A, TOKEN_A)
    write_config(folder_b / "config.txt", ID_B, TOKEN_B)
    write_contacts(folder_a / "contacts.txt", ID_B)
    write_contacts(folder_b / "contacts.txt", ID_A)

    print(f"A  otp/{ID_B}/tx.bin  ==  B  otp/{ID_A}/rx.bin")
    print(f"   sha256 {tx_hash}")
    print(f"A  otp/{ID_B}/rx.bin  ==  B  otp/{ID_A}/tx.bin")
    print(f"   sha256 {rx_hash}")
    print(f"Inhalt von {folder_a} ins Wurzelverzeichnis der Karte A kopieren.")
    print(f"Inhalt von {folder_b} ins Wurzelverzeichnis der Karte B kopieren.")
    print("Auf dem Server müssen dieselben Tokens in data/devices.json stehen.")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
