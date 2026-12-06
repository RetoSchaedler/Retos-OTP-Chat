#pragma once

#include <stddef.h>
#include <stdint.h>

static inline bool idOk(const char *id) {
  if (id == nullptr || id[0] == '\0') {
    return false;
  }
  size_t n = 0;
  for (const char *p = id; *p != '\0'; ++p) {
    char c = *p;
    bool alnum = (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9');
    if (!alnum && c != '_' && c != '-') {
      return false;
    }
    if (++n > 32) {
      return false;
    }
  }
  return true;
}

struct DeviceConfig {
  char ssid[64];
  char pass[128];
  char url[192];
  char deviceId[33];
  char token[128];
  char pin[8];
  bool voice;
};

struct Contact {
  char id[33];
  char name[49];
};

enum { WIFI_MAX = 8 };

struct WifiNet {
  char ssid[64];
  char pass[128];
};

bool storageMount();
bool storageLoadConfig(DeviceConfig *cfg, char *err, size_t errCap);
int storageLoadContacts(Contact *out, int max);
bool storageEnsureDir(const char *path);
void storageSeedWifi(const DeviceConfig *cfg);
int storageLoadWifi(WifiNet *out, int max);
bool storageSaveWifi(const WifiNet *nets, int count);
bool storageSavePin(const char *pin);
bool storageSaveVoice(bool on);
