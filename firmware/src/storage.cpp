#include "storage.h"

#include <Arduino.h>
#include <SD.h>
#include <SPI.h>
#include <stdio.h>
#include <string.h>

#include "pins.h"

static void copyFit(char *dst, size_t cap, const char *src) {
  if (cap == 0) {
    return;
  }
  size_t i = 0;
  while (src[i] != '\0' && i + 1 < cap) {
    dst[i] = src[i];
    i++;
  }
  dst[i] = '\0';
}

static void trimInPlace(char *s) {
  if (s == nullptr) {
    return;
  }
  char *start = s;
  while (*start == ' ' || *start == '\t' || *start == '\r') {
    start++;
  }
  if (start != s) {
    memmove(s, start, strlen(start) + 1);
  }
  size_t n = strlen(s);
  while (n > 0 && (s[n - 1] == ' ' || s[n - 1] == '\t' || s[n - 1] == '\r')) {
    s[--n] = '\0';
  }
}

static bool readFile(const char *path, char *dst, size_t cap) {
  if (cap == 0) {
    return false;
  }
  File file = SD.open(path, "r");
  if (!file) {
    return false;
  }
  size_t n = file.read(reinterpret_cast<uint8_t *>(dst), cap - 1);
  file.close();
  dst[n] = '\0';
  if (n >= 3 && static_cast<uint8_t>(dst[0]) == 0xEF && static_cast<uint8_t>(dst[1]) == 0xBB &&
      static_cast<uint8_t>(dst[2]) == 0xBF) {
    memmove(dst, dst + 3, n - 2);
  }
  return true;
}

bool storageMount() {
  pinMode(PIN_SD_CS, OUTPUT);
  pinMode(PIN_TFT_CS, OUTPUT);
  pinMode(PIN_LORA_CS, OUTPUT);
  digitalWrite(PIN_SD_CS, HIGH);
  digitalWrite(PIN_TFT_CS, HIGH);
  digitalWrite(PIN_LORA_CS, HIGH);
  pinMode(PIN_SPI_MISO, INPUT_PULLUP);
  SPI.begin(PIN_SPI_SCK, PIN_SPI_MISO, PIN_SPI_MOSI, PIN_SD_CS);
  if (SD.begin(PIN_SD_CS, SPI, 4000000)) {
    return true;
  }
  return SD.begin(PIN_SD_CS, SPI, 1000000);
}

bool storageEnsureDir(const char *path) {
  if (SD.exists(path)) {
    return true;
  }
  return SD.mkdir(path);
}

bool storageLoadConfig(DeviceConfig *cfg, char *err, size_t errCap) {
  memset(cfg, 0, sizeof(*cfg));
  static char raw[2048];
  if (!readFile("/config.txt", raw, sizeof(raw))) {
    copyFit(err, errCap, "config.txt fehlt");
    return false;
  }
  bool haveSsid = false;
  bool haveUrl = false;
  bool haveId = false;
  bool haveToken = false;
  copyFit(cfg->pin, sizeof(cfg->pin), "7777");
  char *p = raw;
  while (*p != '\0') {
    char *line = p;
    while (*p != '\0' && *p != '\n') {
      p++;
    }
    if (*p == '\n') {
      *p = '\0';
      p++;
    }
    trimInPlace(line);
    if (line[0] == '\0' || line[0] == '#') {
      continue;
    }
    char *eq = strchr(line, '=');
    if (eq == nullptr) {
      continue;
    }
    *eq = '\0';
    char *key = line;
    char *val = eq + 1;
    trimInPlace(key);
    trimInPlace(val);
    if (strcmp(key, "ssid") == 0) {
      if (strlen(val) >= sizeof(cfg->ssid)) {
        copyFit(err, errCap, "ssid zu lang");
        return false;
      }
      copyFit(cfg->ssid, sizeof(cfg->ssid), val);
      haveSsid = cfg->ssid[0] != '\0';
    } else if (strcmp(key, "pass") == 0) {
      if (strlen(val) >= sizeof(cfg->pass)) {
        copyFit(err, errCap, "pass zu lang");
        return false;
      }
      copyFit(cfg->pass, sizeof(cfg->pass), val);
    } else if (strcmp(key, "url") == 0) {
      if (strlen(val) >= sizeof(cfg->url)) {
        copyFit(err, errCap, "url zu lang");
        return false;
      }
      copyFit(cfg->url, sizeof(cfg->url), val);
      haveUrl = cfg->url[0] != '\0';
    } else if (strcmp(key, "device_id") == 0) {
      if (!idOk(val)) {
        copyFit(err, errCap, "device_id ungültig");
        return false;
      }
      copyFit(cfg->deviceId, sizeof(cfg->deviceId), val);
      haveId = true;
    } else if (strcmp(key, "token") == 0) {
      if (val[0] == '\0' || strlen(val) >= sizeof(cfg->token)) {
        copyFit(err, errCap, "token ungültig");
        return false;
      }
      copyFit(cfg->token, sizeof(cfg->token), val);
      haveToken = true;
    } else if (strcmp(key, "pin") == 0) {
      if (strlen(val) != 4 || val[0] < '0' || val[0] > '9' || val[1] < '0' || val[1] > '9' || val[2] < '0' ||
          val[2] > '9' || val[3] < '0' || val[3] > '9') {
        copyFit(err, errCap, "pin ungültig");
        return false;
      }
      copyFit(cfg->pin, sizeof(cfg->pin), val);
    } else if (strcmp(key, "voice") == 0) {
      if (strcmp(val, "1") == 0) {
        cfg->voice = true;
      } else if (strcmp(val, "0") == 0) {
        cfg->voice = false;
      } else {
        copyFit(err, errCap, "voice ungültig");
        return false;
      }
    }
  }
  if (!haveSsid || !haveUrl || !haveId || !haveToken) {
    copyFit(err, errCap, "config.txt unvollständig");
    return false;
  }
  return true;
}

int storageLoadContacts(Contact *out, int max) {
  static char raw[4096];
  if (!readFile("/contacts.txt", raw, sizeof(raw))) {
    return 0;
  }
  int count = 0;
  char *p = raw;
  while (*p != '\0' && count < max) {
    char *line = p;
    while (*p != '\0' && *p != '\n') {
      p++;
    }
    if (*p == '\n') {
      *p = '\0';
      p++;
    }
    trimInPlace(line);
    if (line[0] == '\0' || line[0] == '#') {
      continue;
    }
    char *bar = strchr(line, '|');
    char *name = line;
    if (bar != nullptr) {
      *bar = '\0';
      name = bar + 1;
      trimInPlace(name);
    }
    trimInPlace(line);
    if (!idOk(line)) {
      Serial.printf("Kontakt ignoriert: %s\n", line);
      continue;
    }
    copyFit(out[count].id, sizeof(out[count].id), line);
    if (name[0] == '\0') {
      name = out[count].id;
    }
    copyFit(out[count].name, sizeof(out[count].name), name);
    count++;
  }
  return count;
}

static bool replaceFile(const char *path, const char *body) {
  char tmp[40];
  snprintf(tmp, sizeof(tmp), "%s.new", path);
  SD.remove(tmp);
  File out = SD.open(tmp, "w");
  if (!out) {
    return false;
  }
  size_t len = strlen(body);
  size_t wrote = out.write(reinterpret_cast<const uint8_t *>(body), len);
  out.flush();
  out.close();
  if (wrote != len) {
    SD.remove(tmp);
    return false;
  }
  SD.remove(path);
  return SD.rename(tmp, path);
}

void storageSeedWifi(const DeviceConfig *cfg) {
  if (cfg == nullptr || cfg->ssid[0] == '\0' || SD.exists("/wifi.txt")) {
    return;
  }
  WifiNet one;
  memset(&one, 0, sizeof(one));
  copyFit(one.ssid, sizeof(one.ssid), cfg->ssid);
  copyFit(one.pass, sizeof(one.pass), cfg->pass);
  storageSaveWifi(&one, 1);
}

int storageLoadWifi(WifiNet *out, int max) {
  if (out == nullptr || max <= 0 || !SD.exists("/wifi.txt")) {
    return 0;
  }
  static char raw[3072];
  if (!readFile("/wifi.txt", raw, sizeof(raw))) {
    return 0;
  }
  int count = 0;
  WifiNet current;
  memset(&current, 0, sizeof(current));
  bool open = false;
  char *p = raw;
  while (*p != '\0' && count < max) {
    char *line = p;
    while (*p != '\0' && *p != '\n') {
      p++;
    }
    if (*p == '\n') {
      *p = '\0';
      p++;
    }
    trimInPlace(line);
    if (line[0] == '\0' || line[0] == '#') {
      continue;
    }
    char *eq = strchr(line, '=');
    if (eq == nullptr) {
      continue;
    }
    *eq = '\0';
    char *key = line;
    char *val = eq + 1;
    trimInPlace(key);
    trimInPlace(val);
    if (strcmp(key, "ssid") == 0) {
      if (open && current.ssid[0] != '\0') {
        out[count++] = current;
      }
      memset(&current, 0, sizeof(current));
      open = false;
      if (count >= max || val[0] == '\0' || strlen(val) >= sizeof(current.ssid)) {
        continue;
      }
      copyFit(current.ssid, sizeof(current.ssid), val);
      open = true;
    } else if (strcmp(key, "pass") == 0 && open) {
      if (strlen(val) >= sizeof(current.pass)) {
        memset(&current, 0, sizeof(current));
        open = false;
        continue;
      }
      copyFit(current.pass, sizeof(current.pass), val);
    }
  }
  if (open && current.ssid[0] != '\0' && count < max) {
    out[count++] = current;
  }
  return count;
}

bool storageSaveWifi(const WifiNet *nets, int count) {
  if (count < 0 || count > WIFI_MAX || (count > 0 && nets == nullptr)) {
    return false;
  }
  static char body[3072];
  size_t used = 0;
  body[0] = '\0';
  for (int i = 0; i < count; i++) {
    if (nets[i].ssid[0] == '\0') {
      return false;
    }
    int wrote = snprintf(body + used, sizeof(body) - used, "ssid=%s\npass=%s\n", nets[i].ssid, nets[i].pass);
    if (wrote < 0 || static_cast<size_t>(wrote) >= sizeof(body) - used) {
      return false;
    }
    used += static_cast<size_t>(wrote);
  }
  return replaceFile("/wifi.txt", body);
}

static bool rewriteConfigKey(const char *key, const char *value) {
  if (key == nullptr || value == nullptr || key[0] == '\0') {
    return false;
  }
  File file = SD.open("/config.txt", "r");
  if (!file) {
    return false;
  }
  uint32_t size = file.size();
  file.close();
  if (size == 0 || size >= 1800) {
    return false;
  }
  static char raw[2048];
  static char body[2048];
  if (!readFile("/config.txt", raw, sizeof(raw))) {
    return false;
  }
  size_t used = 0;
  body[0] = '\0';
  bool wroteKey = false;
  char *p = raw;
  while (*p != '\0') {
    char *line = p;
    while (*p != '\0' && *p != '\n') {
      p++;
    }
    if (*p == '\n') {
      *p = '\0';
      p++;
    }
    char probe[96];
    copyFit(probe, sizeof(probe), line);
    trimInPlace(probe);
    bool same = false;
    char *eq = strchr(probe, '=');
    if (eq != nullptr) {
      *eq = '\0';
      trimInPlace(probe);
      same = strcmp(probe, key) == 0;
    }
    int wrote = 0;
    if (same) {
      if (wroteKey) {
        continue;
      }
      wrote = snprintf(body + used, sizeof(body) - used, "%s=%s\n", key, value);
      wroteKey = true;
    } else {
      wrote = snprintf(body + used, sizeof(body) - used, "%s\n", line);
    }
    if (wrote < 0 || static_cast<size_t>(wrote) >= sizeof(body) - used) {
      return false;
    }
    used += static_cast<size_t>(wrote);
  }
  if (!wroteKey) {
    int wrote = snprintf(body + used, sizeof(body) - used, "%s=%s\n", key, value);
    if (wrote < 0 || static_cast<size_t>(wrote) >= sizeof(body) - used) {
      return false;
    }
  }
  return replaceFile("/config.txt", body);
}

bool storageSavePin(const char *pin) {
  if (pin == nullptr || strlen(pin) != 4) {
    return false;
  }
  for (int i = 0; i < 4; i++) {
    if (pin[i] < '0' || pin[i] > '9') {
      return false;
    }
  }
  return rewriteConfigKey("pin", pin);
}

bool storageSaveVoice(bool on) { return rewriteConfigKey("voice", on ? "1" : "0"); }
