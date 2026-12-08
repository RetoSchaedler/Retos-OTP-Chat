# Retos OTP-Chat

[Deutsch](#deutsch) · [English](#english)

![Zwei LilyGO-T-Deck-Geräte mit Retos OTP-Chat](OTP-Chat.png)

## Deutsch

Retos OTP-Chat ist ein One-Time-Pad-Nachrichtenchat über WLAN. Zwei LilyGO-T-Deck-Geräte schicken sich Texte und Sprachnachrichten. Unterwegs liegt nur der verschlüsselte Inhalt. Der Server sieht den Klartext nicht und speichert ihn nicht.

### Verschlüsselung

Jede Nachricht wird mit einem One-Time-Pad verschlüsselt: Der Klartext wird Byte für Byte mit Zufallszahlen von der SD-Karte verknüpft. Dieselben Bytes benutzt nur diese eine Nachricht. Danach sind sie verbraucht.

Die über das Internet übertragenen Daten lassen sich daraus nicht zurückrechnen. Wer den Klartext aus dem Geheimtext lesen will, muss genau diese Zufallsfolge kennen. Das ist dieselbe Aufgabe, wie die Lottozahlen im Voraus zu nennen. Wer das kann, kann auch diese Verschlüsselung knacken. Sonst nicht.

Das gilt auch für einen Quantencomputer. Mehr Rechenleistung ändert daran nichts. Unbegrenzte Rechenpower bricht diese Verschlüsselung nicht, solange das Pad wirklich zufällig ist, geheim bleibt und jedes Byte nur einmal verwendet wird.

### Demonstrator

Dies ist ein Demonstrator und ein Proof of Concept. Es gibt keine Garantie auf Korrektheit.

Kommt das Gerät oder die SD-Karte in fremde Hände, können die dort gespeicherten Nachrichten gelesen werden. Der Schutz gilt für die Übertragung, nicht für ein verlorenes Gerät oder eine verlorene Karte.

### SD-Karten

Die Zufallszahlen auf den SD-Karten müssen mit einem True Random Number Generator erzeugt werden.

Das mitgelieferte Python-Script ist nur für die Vorführung gedacht. Damit dürfen keine Pads für den Einsatz erzeugt werden.

### Lizenz

Diese Einschränkung gilt für den eigenen Code des Projekts: die selbst geschriebene Firmware, das PHP-Skript, die eigenen Werkzeuge und diese Texte. Dieser Code darf nur für Versuchszwecke verwendet werden. Jede andere Verwendung braucht eine kostenpflichtige Lizenz des Rechteinhabers (email: sch@dler.ch). Ohne diese Lizenz ist diese Verwendung nicht erlaubt.

Fremde Bestandteile behalten ihre eigene Lizenz. Die Einschränkung oben gilt für sie nicht.

| Bestandteil | Lizenz |
|---|---|
| LVGL, ArduinoJson | MIT |
| LovyanGFX | FreeBSD |
| Codec2, Arduino-ESP32 | LGPL 2.1 |

Bei MIT und FreeBSD bleibt der jeweilige Lizenzhinweis in jeder Weitergabe erhalten. Empfänger dürfen diese Teile im Rahmen ihrer Lizenz nutzen, ändern und weitergeben.

Codec2 und Arduino-ESP32 sind statisch in der Firmware eingebunden und bleiben LGPL 2.1. Wer die Firmware weitergibt, liefert den LGPL-Text mit und ermöglicht es, diese Bibliotheken auszutauschen und die Firmware neu zu binden.

Der eigene Code ist ein Proof of Concept und wird ohne Garantie auf Korrektheit bereitgestellt. Es gibt keine Zusicherung, dass er für einen bestimmten Zweck geeignet oder fehlerfrei ist.

## English

Retos OTP-Chat is a one-time-pad messaging chat over Wi-Fi. Two LilyGO T-Deck devices send each other text and voice messages. Only the encrypted content is in transit. The server does not see the plaintext and does not store it.

### Encryption

Each message is encrypted with a one-time pad: the plaintext is combined byte by byte with random numbers from the SD card. Those same bytes are used only for this one message. After that they are spent.

The data sent over the internet cannot be worked back to the plaintext. Anyone who wants to read the plaintext from the ciphertext must know exactly this random sequence. That is the same task as naming the lottery numbers in advance. Whoever can do that can also break this encryption. Otherwise not.

This also applies to a quantum computer. More computing power does not change it. Unlimited computing power does not break this encryption, as long as the pad is truly random, stays secret, and each byte is used only once.

### Demonstrator

This is a demonstrator and a proof of concept. There is no guarantee of correctness.

If the device or the SD card falls into the wrong hands, the messages stored there can be read. The protection applies to the transmission, not to a lost device or a lost card.

### SD cards

The random numbers on the SD cards must be generated with a true random number generator.

The included Python script is intended only for demonstration. Pads for actual use must not be created with it.

### License

This restriction applies to the project's own code: the firmware written for this project, the PHP script, the project's own tools, and these texts. This code may be used only for experimental purposes. Any other use requires a paid license from the rights holder (email: sch@dler.ch). Without that license, that use is not permitted.

Third-party components keep their own license. The restriction above does not apply to them.

| Component | License |
|---|---|
| LVGL, ArduinoJson | MIT |
| LovyanGFX | FreeBSD |
| Codec2, Arduino-ESP32 | LGPL 2.1 |

For MIT and FreeBSD, the corresponding license notice stays with every distribution. Recipients may use, modify, and redistribute these parts under their license.

Codec2 and Arduino-ESP32 are statically linked into the firmware and remain LGPL 2.1. Anyone who distributes the firmware includes the LGPL text and makes it possible to replace these libraries and relink the firmware.

The project's own code is a proof of concept and is provided with no guarantee of correctness. There is no assurance that it is fit for a particular purpose or free of errors.
