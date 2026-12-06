#include "chatlog.h"

#include <Arduino.h>
#include <SD.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "storage.h"
#include "voice.h"

static bool chatPath(const char *contact, char *out, size_t cap) {
  if (!idOk(contact)) {
    return false;
  }
  int n = snprintf(out, cap, "/chats/%s.log", contact);
  return n > 0 && static_cast<size_t>(n) < cap;
}

static bool readLine(File &file, char *dst, size_t cap) {
  if (cap == 0 || !file.available()) {
    return false;
  }
  size_t i = 0;
  bool any = false;
  while (file.available()) {
    int c = file.read();
    if (c < 0) {
      break;
    }
    any = true;
    if (c == '\n') {
      break;
    }
    if (i + 1 < cap) {
      dst[i++] = static_cast<char>(c);
    }
  }
  dst[i] = '\0';
  if (i > 0 && dst[i - 1] == '\r') {
    dst[i - 1] = '\0';
  }
  return any;
}

static void unescape(const char *src, char *dst, size_t cap) {
  size_t o = 0;
  for (size_t i = 0; src[i] != '\0' && o + 1 < cap; i++) {
    if (src[i] != '\\') {
      dst[o++] = src[i];
      continue;
    }
    char n = src[++i];
    if (n == '\0') {
      break;
    }
    char out = n;
    if (n == 'n') {
      out = '\n';
    } else if (n == 't' || n == '0' || n == 'r') {
      out = ' ';
    }
    dst[o++] = out;
  }
  dst[o] = '\0';
}

static bool voiceFile(const char *contact, const char *msgId, char *out, size_t cap) {
  if (!idOk(contact) || !idOk(msgId)) {
    return false;
  }
  int n = snprintf(out, cap, "/voice/%s/%s.c2", contact, msgId);
  return n > 0 && static_cast<size_t>(n) < cap;
}

static bool saveVoice(const char *contact, const char *msgId, bool outgoing, const uint8_t *packet, uint16_t len,
                      uint32_t durationMs) {
  if (!storageEnsureDir("/voice")) {
    return false;
  }
  char dir[48];
  snprintf(dir, sizeof(dir), "/voice/%s", contact);
  if (!storageEnsureDir(dir)) {
    return false;
  }
  char path[96];
  if (!voiceFile(contact, msgId, path, sizeof(path))) {
    return false;
  }
  File audio = SD.open(path, FILE_WRITE);
  if (!audio) {
    return false;
  }
  size_t wrote = audio.write(packet, len);
  audio.close();
  if (wrote != len) {
    return false;
  }
  if (!storageEnsureDir("/chats")) {
    return false;
  }
  char logPath[64];
  if (!chatPath(contact, logPath, sizeof(logPath))) {
    return false;
  }
  File file = SD.open(logPath, FILE_APPEND);
  if (!file) {
    return false;
  }
  file.print(msgId);
  file.print(outgoing ? "\tv\to\t" : "\tv\ti\t");
  file.print(durationMs);
  file.print('\n');
  file.flush();
  file.close();
  return true;
}

bool chatLoadVoice(const char *contact, const char *msgId, uint8_t *dst, uint16_t cap, uint16_t *len) {
  char path[96];
  if (dst == nullptr || len == nullptr || !voiceFile(contact, msgId, path, sizeof(path)) || !SD.exists(path)) {
    return false;
  }
  File audio = SD.open(path, FILE_READ);
  if (!audio) {
    return false;
  }
  uint32_t sz = audio.size();
  if (sz == 0 || sz > cap) {
    audio.close();
    return false;
  }
  int got = audio.read(dst, sz);
  audio.close();
  if (got != static_cast<int>(sz)) {
    return false;
  }
  *len = static_cast<uint16_t>(sz);
  return true;
}

bool chatAppend(const char *contact, const char *msgId, bool outgoing, const uint8_t *text, uint16_t len) {
  if (!idOk(contact) || !idOk(msgId) || text == nullptr) {
    return false;
  }
  uint32_t durationMs = 0;
  if (voiceLooksLike(text, len, nullptr, &durationMs)) {
    return saveVoice(contact, msgId, outgoing, text, len, durationMs);
  }
  if (len > OTP_MAX_TEXT) {
    return false;
  }
  if (!storageEnsureDir("/chats")) {
    return false;
  }
  char path[64];
  if (!chatPath(contact, path, sizeof(path))) {
    return false;
  }
  File file = SD.open(path, FILE_APPEND);
  if (!file) {
    return false;
  }
  file.print(msgId);
  file.print(outgoing ? "\to\t" : "\ti\t");
  for (uint16_t i = 0; i < len; i++) {
    uint8_t c = text[i];
    if (c == '\\') {
      file.print("\\\\");
    } else if (c == '\n') {
      file.print("\\n");
    } else if (c == '\r') {
      file.print("\\r");
    } else if (c == '\t') {
      file.print("\\t");
    } else if (c == 0) {
      file.print("\\0");
    } else {
      file.write(c);
    }
  }
  file.print('\n');
  file.flush();
  file.close();
  return true;
}

bool chatContains(const char *contact, const char *msgId) {
  char path[64];
  if (!chatPath(contact, path, sizeof(path)) || !idOk(msgId) || !SD.exists(path)) {
    return false;
  }
  File file = SD.open(path, "r");
  if (!file) {
    return false;
  }
  size_t idn = strlen(msgId);
  char line[1024];
  bool found = false;
  while (readLine(file, line, sizeof(line))) {
    if (strncmp(line, msgId, idn) == 0 && line[idn] == '\t') {
      found = true;
      break;
    }
  }
  file.close();
  return found;
}

int chatLoadLast(const char *contact, ChatLine *out, int max) {
  if (out == nullptr || max <= 0) {
    return 0;
  }
  if (max > 30) {
    max = 30;
  }
  char path[64];
  if (!chatPath(contact, path, sizeof(path)) || !SD.exists(path)) {
    return 0;
  }
  File file = SD.open(path, "r");
  if (!file) {
    return 0;
  }
  int filled = 0;
  int next = 0;
  char line[1024];
  while (readLine(file, line, sizeof(line))) {
    char *tab1 = strchr(line, '\t');
    if (tab1 == nullptr) {
      continue;
    }
    char *tab2 = strchr(tab1 + 1, '\t');
    if (tab2 == nullptr) {
      continue;
    }
    ChatLine slot;
    memset(&slot, 0, sizeof(slot));
    if (tab1[1] == 'v' && tab1[2] == '\t') {
      char *tab3 = strchr(tab2 + 1, '\t');
      if (tab3 == nullptr) {
        continue;
      }
      *tab1 = '\0';
      *tab2 = '\0';
      *tab3 = '\0';
      if (!idOk(line)) {
        continue;
      }
      strncpy(slot.msgId, line, sizeof(slot.msgId) - 1);
      slot.voice = true;
      slot.outgoing = tab2[1] == 'o';
      unsigned durationMs = static_cast<unsigned>(strtoul(tab3 + 1, nullptr, 10));
      unsigned tenths = (durationMs + 50) / 100;
      unsigned sec = tenths / 10;
      if (sec >= 60) {
        snprintf(slot.text, sizeof(slot.text), "Sprache %u:%02u", sec / 60, sec % 60);
      } else {
        snprintf(slot.text, sizeof(slot.text), "Sprache %u.%us", sec, tenths % 10);
      }
    } else {
      *tab1 = '\0';
      *tab2 = '\0';
      if (!idOk(line)) {
        continue;
      }
      strncpy(slot.msgId, line, sizeof(slot.msgId) - 1);
      slot.outgoing = tab1[1] == 'o';
      unescape(tab2 + 1, slot.text, sizeof(slot.text));
    }
    out[next] = slot;
    next = (next + 1) % max;
    if (filled < max) {
      filled++;
    }
  }
  file.close();
  if (filled < max) {
    return filled;
  }
  static ChatLine ordered[30];
  int cap = max < 30 ? max : 30;
  for (int i = 0; i < cap; i++) {
    ordered[i] = out[(next + i) % max];
  }
  memcpy(out, ordered, sizeof(ChatLine) * cap);
  return cap;
}
