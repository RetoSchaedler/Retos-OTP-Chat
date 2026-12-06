# OTP-Postfach

PHP-Skript für Retos OTP-Chat. Es speichert Offset und XOR-Geheimtext und entschlüsselt nichts. Ablauf und SD-Karte stehen in `firmware/README.md`.

## Einrichtung

PHP 8 mit `json`. `api.php` und den Ordner `data/` auf den Webspace legen. Die URL der `api.php` kommt in die `config.txt` der Geräte.

`data/devices.json` enthält die Geräte-ID und das Token:

```json
{
  "alice": "change-me-alice",
  "bob": "change-me-bob"
}
```

Dieselben Tokens stehen in der `config.txt` auf der SD-Karte. `data/.htaccess` verweigert HTTP-Zugriff auf Tokens und Postfächer (`Require all denied`). Postfächer legt das Skript unter `data/mailbox/<empfaenger>/<msg_id>.json` an.

## Protokoll

JSON-POST, `Content-Type: application/json`, mit `Content-Length`, höchstens 64 KB. IDs: `[A-Za-z0-9_-]{1,32}`. `cipher_b64` ist Base64 von `klartext XOR pad[offset : offset+len]`, höchstens 36004 Byte. `offset` ist dezimal. `poll` prüft gespeicherte Geheimtexte erneut und lässt zu große oder ungültige Dateien aus.

`send`: `device_id`, `token`, `to`, `msg_id`, `offset`, `cipher_b64`. Schreibt das Postfach des Empfängers. Dieselbe `msg_id` noch einmal liefert `{"ok":true,"duplicate":true}`.

`poll`: `device_id`, `token`. Liefert bis zu 10 Nachrichten `{id, from, offset, cipher_b64}`, je Absender nach Offset sortiert.

`ack`: `device_id`, `token`, `msg_id`. Löscht die Datei, wenn sie diesem Gerät gehört. Fehlt sie schon, ist die Antwort trotzdem `{"ok":true}`.

Falsches Token: HTTP 401 und `{"ok":false,"error":"Anmeldung abgelehnt"}`. Kein GET-Parameter trägt das Token.
