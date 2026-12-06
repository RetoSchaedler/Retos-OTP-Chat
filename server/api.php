<?php
declare(strict_types=1);

const MAX_PLAIN = 36004;
const MAX_B64 = 48100;
const MAX_BODY = 65536;
const MAX_STORE = 50176;
const DATA_DIR = __DIR__ . '/data';

header('Content-Type: application/json; charset=utf-8');
header('Cache-Control: no-store');

function respond(int $code, array $body): void
{
    http_response_code($code);
    echo json_encode($body, JSON_UNESCAPED_UNICODE | JSON_UNESCAPED_SLASHES);
    exit;
}

function id_ok(string $id): bool
{
    return preg_match('/^[A-Za-z0-9_-]{1,32}$/', $id) === 1;
}

function parse_offset($value): ?int
{
    if (is_int($value)) {
        return ($value >= 0 && $value <= 2147483647) ? $value : null;
    }
    if (is_float($value)) {
        if ($value < 0 || $value > 2147483647 || (int) $value != $value) {
            return null;
        }
        return (int) $value;
    }
    if (is_string($value) && preg_match('/^(0|[1-9][0-9]*)$/', $value) === 1) {
        if (strlen($value) > 10) {
            return null;
        }
        $number = (int) $value;
        if ($number < 0 || $number > 2147483647 || (string) $number !== $value) {
            return null;
        }
        return $number;
    }
    return null;
}

function parse_cipher(string $b64): ?string
{
    if ($b64 === '' || strlen($b64) > MAX_B64) {
        return null;
    }
    $raw = base64_decode($b64, true);
    if ($raw === false) {
        return null;
    }
    $len = strlen($raw);
    if ($len < 1 || $len > MAX_PLAIN) {
        return null;
    }
    return $raw;
}

function read_capped(string $path, int $max): ?string
{
    $size = filesize($path);
    if ($size === false || $size < 1 || $size > $max) {
        return null;
    }
    $raw = file_get_contents($path, false, null, 0, $max);
    if (!is_string($raw) || strlen($raw) !== $size) {
        return null;
    }
    return $raw;
}

function load_devices(): array
{
    $path = DATA_DIR . '/devices.json';
    if (!is_file($path)) {
        respond(500, ['ok' => false, 'error' => 'devices.json fehlt']);
    }
    $text = read_capped($path, MAX_BODY);
    if ($text === null) {
        respond(500, ['ok' => false, 'error' => 'devices.json ungültig']);
    }
    $decoded = json_decode($text, true);
    if (!is_array($decoded)) {
        respond(500, ['ok' => false, 'error' => 'devices.json ungültig']);
    }
    return $decoded;
}

function auth_device(array $req, array $devices): string
{
    $id = $req['device_id'] ?? null;
    $token = $req['token'] ?? null;
    if (!is_string($id) || !is_string($token) || !id_ok($id) || $token === '' || !isset($devices[$id]) || !is_string($devices[$id])) {
        respond(401, ['ok' => false, 'error' => 'Anmeldung abgelehnt']);
    }
    if (!hash_equals($devices[$id], $token)) {
        respond(401, ['ok' => false, 'error' => 'Anmeldung abgelehnt']);
    }
    return $id;
}

function mailbox_dir(string $id): string
{
    $dir = DATA_DIR . '/mailbox/' . $id;
    if (!is_dir($dir) && !mkdir($dir, 0775, true) && !is_dir($dir)) {
        respond(500, ['ok' => false, 'error' => 'Postfach fehlt']);
    }
    return $dir;
}

function handle(array $req): void
{
    $devices = load_devices();
    $me = auth_device($req, $devices);
    $action = $req['action'] ?? '';
    if (!is_string($action)) {
        respond(400, ['ok' => false, 'error' => 'Aktion fehlt']);
    }

    if ($action === 'send') {
        $to = $req['to'] ?? null;
        $msgId = $req['msg_id'] ?? null;
        if (!is_string($to) || !is_string($msgId) || !id_ok($to) || !id_ok($msgId)) {
            respond(400, ['ok' => false, 'error' => 'Empfänger oder id ungültig']);
        }
        if (!isset($devices[$to]) || !is_string($devices[$to])) {
            respond(400, ['ok' => false, 'error' => 'Empfänger unbekannt']);
        }
        $offset = parse_offset($req['offset'] ?? null);
        $cipher = is_string($req['cipher_b64'] ?? null) ? parse_cipher($req['cipher_b64']) : null;
        if ($offset === null || $cipher === null) {
            respond(400, ['ok' => false, 'error' => 'Offset oder Geheimtext ungültig']);
        }
        $dir = mailbox_dir($to);
        $path = $dir . '/' . $msgId . '.json';
        if (is_file($path)) {
            respond(200, ['ok' => true, 'id' => $msgId, 'duplicate' => true]);
        }
        $doc = [
            'id' => $msgId,
            'from' => $me,
            'to' => $to,
            'offset' => $offset,
            'cipher_b64' => base64_encode($cipher),
            'ts' => time(),
        ];
        $written = file_put_contents($path, json_encode($doc, JSON_UNESCAPED_SLASHES), LOCK_EX);
        if ($written === false) {
            respond(500, ['ok' => false, 'error' => 'Speichern fehlgeschlagen']);
        }
        respond(200, ['ok' => true, 'id' => $msgId]);
    }

    if ($action === 'poll') {
        $dir = DATA_DIR . '/mailbox/' . $me;
        $items = [];
        if (is_dir($dir)) {
            $names = scandir($dir);
            if ($names === false) {
                respond(500, ['ok' => false, 'error' => 'Postfach nicht lesbar']);
            }
            foreach ($names as $name) {
                if (strlen($name) < 6 || substr($name, -5) !== '.json') {
                    continue;
                }
                $stored = read_capped($dir . '/' . $name, MAX_STORE);
                if ($stored === null) {
                    continue;
                }
                $doc = json_decode($stored, true);
                if (!is_array($doc)) {
                    continue;
                }
                $id = $doc['id'] ?? '';
                $from = $doc['from'] ?? '';
                $cipherText = $doc['cipher_b64'] ?? '';
                if (($doc['to'] ?? '') !== $me || !is_string($id) || !is_string($from) || !is_string($cipherText)) {
                    continue;
                }
                if (!id_ok($id) || !id_ok($from)) {
                    continue;
                }
                $offset = parse_offset($doc['offset'] ?? null);
                $cipher = parse_cipher($cipherText);
                if ($offset === null || $cipher === null) {
                    continue;
                }
                $items[] = [
                    'id' => $id,
                    'from' => $from,
                    'offset' => $offset,
                    'cipher_b64' => base64_encode($cipher),
                ];
            }
        }
        usort($items, function (array $a, array $b): int {
            $byFrom = strcmp($a['from'], $b['from']);
            if ($byFrom !== 0) {
                return $byFrom;
            }
            if ($a['offset'] === $b['offset']) {
                return strcmp($a['id'], $b['id']);
            }
            return $a['offset'] < $b['offset'] ? -1 : 1;
        });
        respond(200, ['ok' => true, 'messages' => array_slice($items, 0, 10)]);
    }

    if ($action === 'ack') {
        $msgId = $req['msg_id'] ?? null;
        if (!is_string($msgId) || !id_ok($msgId)) {
            respond(400, ['ok' => false, 'error' => 'id ungültig']);
        }
        $path = DATA_DIR . '/mailbox/' . $me . '/' . $msgId . '.json';
        if (!is_file($path)) {
            respond(200, ['ok' => true]);
        }
        $stored = read_capped($path, MAX_STORE);
        if ($stored === null) {
            respond(400, ['ok' => false, 'error' => 'Nachricht ungültig']);
        }
        $doc = json_decode($stored, true);
        if (!is_array($doc) || ($doc['to'] ?? '') !== $me) {
            respond(403, ['ok' => false, 'error' => 'Nicht erlaubt']);
        }
        if (!unlink($path)) {
            respond(500, ['ok' => false, 'error' => 'Löschen fehlgeschlagen']);
        }
        respond(200, ['ok' => true]);
    }

    respond(400, ['ok' => false, 'error' => 'Unbekannte Aktion']);
}

if (($_SERVER['REQUEST_METHOD'] ?? '') !== 'POST') {
    respond(405, ['ok' => false, 'error' => 'POST JSON erwartet']);
}

$length = $_SERVER['CONTENT_LENGTH'] ?? '';
if (!is_string($length) || preg_match('/^[1-9][0-9]{0,6}$/', $length) !== 1) {
    respond(411, ['ok' => false, 'error' => 'Länge fehlt']);
}
$bodyLen = (int) $length;
if ((string) $bodyLen !== $length || $bodyLen > MAX_BODY) {
    respond(413, ['ok' => false, 'error' => 'Anfrage zu groß']);
}
$raw = file_get_contents('php://input', false, null, 0, $bodyLen);
if (!is_string($raw) || strlen($raw) !== $bodyLen) {
    respond(400, ['ok' => false, 'error' => 'JSON ungültig']);
}
$req = json_decode($raw, true);
if (!is_array($req)) {
    respond(400, ['ok' => false, 'error' => 'JSON ungültig']);
}

if (!is_dir(DATA_DIR) && !mkdir(DATA_DIR, 0775, true)) {
    respond(500, ['ok' => false, 'error' => 'Datenordner fehlt']);
}
$lock = fopen(DATA_DIR . '/mailbox.lock', 'c');
if ($lock === false) {
    respond(500, ['ok' => false, 'error' => 'Sperre fehlgeschlagen']);
}
try {
    if (!flock($lock, LOCK_EX)) {
        respond(500, ['ok' => false, 'error' => 'Sperre fehlgeschlagen']);
    }
    handle($req);
} finally {
    flock($lock, LOCK_UN);
    fclose($lock);
}
