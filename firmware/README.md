# Retos OTP-Chat

Firmware für den LilyGO T-Deck. Kontakte liegen auf der SD-Karte. Texte werden mit einem One-Time-Pad verschlüsselt und über ein PHP-Postfach zugestellt. Der Server sieht den Klartext nicht.

WLAN ist der Weg zum Server. LoRa wird nicht verwendet. Die Hardware-Tastatur schreibt den Text. Touch (GT911) öffnet Kontakte und tippt auf Senden, wenn der Chip antwortet. Sonst bewegt der Trackball den Zeiger, die Seitentaste (BOOT) klickt.

## Bauen und flashen

PlatformIO im Ordner `firmware`:

```
pio run -t upload
pio device monitor
```

Board: ESP32-S3, 16 MB Flash, OPI-PSRAM, USB-CDC. Anstecken über den USB-C-Port des ESP32-S3.

## SD-Karte

```
/config.txt
/contacts.txt
/otp/<kontakt>/tx.bin
/otp/<kontakt>/rx.bin
/otp/<kontakt>/tx.off
/otp/<kontakt>/rx.off
/chats/<kontakt>.log
/outbox/<kontakt>.bin
```

`config.txt`:

```
ssid=MeinWLAN
pass=geheim
url=http://192.168.1.10/otp/api.php
device_id=alice
token=change-me-alice
pin=7777
```

Beim Einschalten bleibt das Gerät gesperrt, bis die PIN stimmt. Fehlt `pin`, gilt `7777`. Die Zeile ist vier Ziffern. Unter „Einst.“ lassen sich die PIN, der Voice-Modus und bis zu acht WLAN-Zugänge ändern. Voice ist aus, solange `voice` fehlt oder `voice=0` ist. Dann gibt es keine Taste „Sprache“ und es gehen nur Textnachrichten über die Tastatur. `voice=1` schaltet die Aufnahme ein. Eine neue Nachricht spielt einen Ton. Die Zugänge stehen in `/wifi.txt`. Fehlt die Datei, übernimmt das Gerät einmal `ssid` und `pass` aus `config.txt`.

`contacts.txt`, eine Zeile pro Gegenstelle:

```
bob|Bob
```

Die ID darf nur Buchstaben, Ziffern, `_` und `-` enthalten, höchstens 32 Zeichen. Dieselbe ID steht in `devices.json` auf dem Server.

`tx.bin` ist das Pad zum Senden. Die Gegenstelle hat dieselben Bytes als `rx.bin`. `rx.bin` ist das Pad zum Empfangen. Die Gegenstelle hat dieselben Bytes als `tx.bin`. Offsets starten bei 0 (8 Byte, uint64 little-endian). Die Firmware legt eine fehlende `.off`-Datei mit 0 an.

Eine gelöschte Offset-Datei lässt das Gerät das Pad von vorn lesen. Das verbraucht Bytes ein zweites Mal und bricht die Verschlüsselung. Offset-Dateien nicht löschen und nicht auf ein anderes Gerät kopieren, das schon Nachrichten geschickt hat.

Pads mit `tools/gen_pads.py` erzeugen, zum Beispiel 1 GiB:

```
python tools/gen_pads.py --a alice --b bob --bytes 1G --out pads
```

Den Inhalt von `pads/alice` auf die SD von Alice kopieren, `pads/bob` auf die SD von Bob. Danach `ssid`, `pass` und `token` in `config.txt` eintragen.

Das Gerät liest nur die Bytes der jeweiligen Nachricht. Die Datei wird nicht in den Speicher geladen. Verbrauchte Pad-Bytes werden mit `0x00` überschrieben. Der Klartext steht danach nur noch in `/chats/<kontakt>.log` auf der eigenen Karte.

Text ist höchstens 400 Byte. Enter oder „Senden“ schickt ihn. „Sprache“ nimmt bis zu 2 Minuten auf. Das Rohsignal liegt dabei auf der SD-Karte, danach codiert Codec2 mit 2400 bit/s, und dieselben OTP-Bytes verschlüsseln das Paket. Die Rohdatei wird mit Nullen überschrieben. Ein Tipp auf „Sprache …“ dekodiert sie zuerst auf die SD-Karte und spielt danach das PCM ab. Die dekodierte Datei wird anschliessend mit Nullen überschrieben. Der Geheimtext ist höchstens 36004 Byte. Eigene Blasen stehen rechts, eingehende links.

## Server

PHP 8, Apache oder nginx. Den Ordner `server/` so auf den Host legen, dass `api.php` erreichbar ist. `data/` bleibt per `.htaccess` gesperrt (`Require all denied`). Tokens in `server/data/devices.json` ändern und dieselben Werte in die `config.txt` der Geräte schreiben. Kein MySQL. Das Postfach sind JSON-Dateien unter `data/mailbox/<empfaenger>/`.

Beispiel-URL: `http://192.168.1.10/otp/api.php`

## Protokoll

Jede Nachricht ist ein JSON-POST an `api.php`, `Content-Type: application/json`. Token nur im Body. IDs passen auf `[A-Za-z0-9_-]{1,32}`. `cipher_b64` ist Base64 vom XOR des Klartexts mit den Pad-Bytes ab `offset`. Höchstens 18004 Klartext-Bytes. Eine Sprachnachricht beginnt mit `0xF1`, dann Codec2-Modus 5, die Rahmenzahl und die Codec2-Rahmen. `offset` ist eine Dezimalzahl, der Byte-Index im Pad.

Der Server prüft das Token mit `hash_equals`, speichert und löscht Dateien. Er entschlüsselt nicht.

Senden:

```json
{"action":"send","device_id":"alice","token":"...","to":"bob","msg_id":"abc123","offset":0,"cipher_b64":"..."}
```

Antwort `200`: `{"ok":true,"id":"abc123"}`. Dieselbe `msg_id` noch einmal ist Erfolg mit `"duplicate":true` und legt keine zweite Datei an.

Abholen, bis zu 10 Nachrichten, je Absender nach Offset sortiert:

```json
{"action":"poll","device_id":"bob","token":"..."}
```

```json
{"ok":true,"messages":[{"id":"abc123","from":"alice","offset":0,"cipher_b64":"..."}]}
```

Quittung, löscht die Datei nur im eigenen Postfach:

```json
{"action":"ack","device_id":"bob","token":"...","msg_id":"abc123"}
```

Fehler: `{"ok":false,"error":"..."}` mit HTTP 400, 401, 403, 405 oder 413. Ein falsches Token ist immer 401, ohne Hinweis, welches Feld falsch war.

Ablauf auf dem Gerät beim Senden: Pad lesen, XOR, Geheimtext in die Outbox, Chat-Zeile schreiben, Offset erhöhen, Pad-Bytes nullen, HTTP. Schlägt HTTP fehl, geht derselbe Geheimtext erneut hinaus, ohne neues XOR. Ist `offset + länge` größer als die Pad-Datei, erscheint „Pad aufgebraucht“.

Beim Empfang: `offset < rx.off` ist eine Wiederholung und wird quittiert. Liegt `offset` darüber, wird die Lücke im Pad genullt und danach normal entschlüsselt. Die Chat-Zeile enthält die Nachrichten-ID, damit ein Neustart keine zweite Zeile schreibt.
