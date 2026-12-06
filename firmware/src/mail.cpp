#include "mail.h"

#define ARDUINOJSON_USE_LONG_LONG 1
#include <Arduino.h>
#include <ArduinoJson.h>
#include <HTTPClient.h>
#include <WiFi.h>
#include <mbedtls/base64.h>
#include <string.h>

#include "psram_alloc.h"

enum { MAIL_B64 = 48128, MAIL_BODY = 53248, MAIL_RESP = 524288 };

// Nimmt höchstens cap Bytes der Server-Antwort auf. Weiterer Inhalt setzt den
// Schreibfehler, damit HTTPClient den Rest nicht mehr übernimmt.
class BoundBody : public Stream {
 public:
  BoundBody(char *dst, size_t cap) : dst_(dst), cap_(cap), got_(0), overflow_(false) {}

  int available() override { return 0; }
  int read() override { return -1; }
  int peek() override { return -1; }
  void flush() override {}

  size_t write(uint8_t b) override {
    if (got_ >= cap_) {
      overflow_ = true;
      setWriteError(1);
      return 0;
    }
    dst_[got_++] = static_cast<char>(b);
    return 1;
  }

  size_t write(const uint8_t *buffer, size_t size) override {
    if (buffer == nullptr || got_ > cap_ || size > cap_ - got_) {
      overflow_ = true;
      setWriteError(1);
      return 0;
    }
    memcpy(dst_ + got_, buffer, size);
    got_ += size;
    return size;
  }

  size_t size() const { return got_; }
  bool overflow() const { return overflow_; }

 private:
  char *dst_;
  size_t cap_;
  size_t got_;
  bool overflow_;
};

static char *mailBuf(size_t bytes, int slot) {
  static char *bufs[3];
  if (slot < 0 || slot > 2) {
    return nullptr;
  }
  if (bufs[slot] == nullptr) {
    bufs[slot] = static_cast<char *>(psram_malloc(bytes));
  }
  return bufs[slot];
}

static void copyErr(char *err, size_t cap, const char *text) {
  if (err == nullptr || cap == 0) {
    return;
  }
  size_t i = 0;
  while (text[i] != '\0' && i + 1 < cap) {
    err[i] = text[i];
    i++;
  }
  err[i] = '\0';
}

static bool b64Encode(const uint8_t *data, size_t len, char *dst, size_t cap) {
  size_t olen = 0;
  int rc = mbedtls_base64_encode(reinterpret_cast<unsigned char *>(dst), cap, &olen, data, len);
  if (rc != 0 || olen >= cap) {
    return false;
  }
  dst[olen] = '\0';
  return true;
}

static int b64Decode(const char *text, uint8_t *dst, size_t cap) {
  if (text == nullptr) {
    return -1;
  }
  size_t olen = 0;
  int rc = mbedtls_base64_decode(dst, cap, &olen, reinterpret_cast<const unsigned char *>(text), strlen(text));
  if (rc != 0 || olen == 0 || olen > cap) {
    return -1;
  }
  return static_cast<int>(olen);
}

static bool postJson(const DeviceConfig &cfg, JsonDocument &req, DynamicJsonDocument &resp, char *err, size_t errCap) {
  char *body = mailBuf(MAIL_BODY, 0);
  size_t need = measureJson(req);
  if (body == nullptr || need + 1 > MAIL_BODY) {
    copyErr(err, errCap, "Anfrage zu groß");
    return false;
  }
  serializeJson(req, body, MAIL_BODY);
  HTTPClient http;
  http.setTimeout(8000);
  http.setReuse(false);
  if (!http.begin(cfg.url)) {
    copyErr(err, errCap, "URL ungültig");
    return false;
  }
  http.addHeader("Content-Type", "application/json");
  http.addHeader("User-Agent", "otp-tdeck/1");
  int code = http.POST(reinterpret_cast<uint8_t *>(body), strlen(body));
  if (code <= 0) {
    http.end();
    copyErr(err, errCap, "Keine Verbindung");
    return false;
  }
  int declared = http.getSize();
  char *payload = mailBuf(MAIL_RESP + 1, 2);
  if (payload == nullptr) {
    http.end();
    copyErr(err, errCap, "Speicherfehler");
    return false;
  }
  if (declared > MAIL_RESP) {
    http.end();
    copyErr(err, errCap, "Antwort zu groß");
    return false;
  }
  BoundBody sink(payload, MAIL_RESP);
  int n = http.writeToStream(&sink);
  http.end();
  if (sink.overflow()) {
    copyErr(err, errCap, "Antwort zu groß");
    return false;
  }
  if (n < 0 || static_cast<size_t>(n) != sink.size()) {
    copyErr(err, errCap, "Antwort ungültig");
    return false;
  }
  payload[n] = '\0';
  DeserializationError de = deserializeJson(resp, payload, static_cast<size_t>(n));
  if (de) {
    copyErr(err, errCap, "Antwort ungültig");
    return false;
  }
  if (code == 401 || !resp["ok"].as<bool>()) {
    const char *msg = resp["error"] | (code == 401 ? "Anmeldung abgelehnt" : "Fehler");
    if (code == 401) {
      msg = "Anmeldung abgelehnt";
    }
    copyErr(err, errCap, msg);
    return false;
  }
  if (code != 200) {
    copyErr(err, errCap, "Serverfehler");
    return false;
  }
  return true;
}

static void fillAuth(JsonDocument &doc, const DeviceConfig &cfg) {
  doc["device_id"] = cfg.deviceId;
  doc["token"] = cfg.token;
}

bool mailSend(const DeviceConfig &cfg, const char *to, const OutboxItem &item, char *err, size_t errCap) {
  if (!idOk(to) || !idOk(item.msgId) || item.len == 0 || item.len > OTP_MAX_PLAIN) {
    copyErr(err, errCap, "Senden ungültig");
    return false;
  }
  char *b64 = mailBuf(MAIL_B64, 1);
  if (b64 == nullptr || !b64Encode(item.cipher, item.len, b64, MAIL_B64)) {
    copyErr(err, errCap, "Base64 fehlgeschlagen");
    return false;
  }
  DynamicJsonDocument req(65536);
  fillAuth(req, cfg);
  req["action"] = "send";
  req["to"] = to;
  req["msg_id"] = item.msgId;
  req["offset"] = item.offset;
  req["cipher_b64"] = b64;
  DynamicJsonDocument resp(512);
  return postJson(cfg, req, resp, err, errCap);
}

bool mailPoll(const DeviceConfig &cfg, Incoming *out, int max, int *count, char *err, size_t errCap) {
  if (out == nullptr || count == nullptr || max <= 0) {
    return false;
  }
  *count = 0;
  DynamicJsonDocument req(384);
  fillAuth(req, cfg);
  req["action"] = "poll";
  DynamicJsonDocument resp(800000);
  if (!postJson(cfg, req, resp, err, errCap)) {
    return false;
  }
  JsonArray arr = resp["messages"].as<JsonArray>();
  int n = 0;
  for (JsonObject m : arr) {
    if (n >= max) {
      break;
    }
    const char *id = m["id"] | "";
    const char *from = m["from"] | "";
    const char *b64 = m["cipher_b64"] | "";
    if (!idOk(id) || !idOk(from) || !m.containsKey("offset")) {
      continue;
    }
    memset(&out[n], 0, sizeof(out[n]));
    int len = b64Decode(b64, out[n].cipher, OTP_MAX_PLAIN);
    if (len < 0) {
      continue;
    }
    strncpy(out[n].msgId, id, sizeof(out[n].msgId) - 1);
    strncpy(out[n].from, from, sizeof(out[n].from) - 1);
    out[n].offset = m["offset"].as<uint64_t>();
    out[n].len = static_cast<uint16_t>(len);
    n++;
  }
  *count = n;
  return true;
}

bool mailAck(const DeviceConfig &cfg, const char *msgId, char *err, size_t errCap) {
  if (!idOk(msgId)) {
    copyErr(err, errCap, "id ungültig");
    return false;
  }
  DynamicJsonDocument req(384);
  fillAuth(req, cfg);
  req["action"] = "ack";
  req["msg_id"] = msgId;
  DynamicJsonDocument resp(256);
  return postJson(cfg, req, resp, err, errCap);
}
