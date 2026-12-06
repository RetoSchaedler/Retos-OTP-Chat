#include "otp.h"

#include <Arduino.h>
#include <SD.h>
#include <stdio.h>
#include <string.h>

#include "chatlog.h"
#include "psram_alloc.h"
#include "storage.h"

static OutboxItem *outboxBank(int id) {
  static OutboxItem *banks[4];
  if (id < 0 || id >= 4) {
    return nullptr;
  }
  if (banks[id] == nullptr) {
    banks[id] = static_cast<OutboxItem *>(psram_malloc(sizeof(OutboxItem) * 8));
  }
  return banks[id];
}

static uint8_t *padBuf() {
  static uint8_t *pad = nullptr;
  if (pad == nullptr) {
    pad = static_cast<uint8_t *>(psram_malloc(OTP_MAX_PLAIN));
  }
  return pad;
}

static bool peerFile(const char *contact, const char *leaf, char *out, size_t cap) {
  if (!idOk(contact)) {
    return false;
  }
  int n = snprintf(out, cap, "/otp/%s/%s", contact, leaf);
  return n > 0 && static_cast<size_t>(n) < cap;
}

static bool outboxPath(const char *contact, char *out, size_t cap) {
  if (!idOk(contact)) {
    return false;
  }
  int n = snprintf(out, cap, "/outbox/%s.bin", contact);
  return n > 0 && static_cast<size_t>(n) < cap;
}

static uint32_t fileSizeOf(const char *path) {
  File file = SD.open(path, "r");
  if (!file) {
    return 0;
  }
  uint32_t size = file.size();
  file.close();
  return size;
}

static uint64_t decodeOffset(const uint8_t *b, int n) {
  uint64_t v = 0;
  if (n > 8) {
    n = 8;
  }
  for (int i = 0; i < n; i++) {
    v |= static_cast<uint64_t>(b[i]) << (8 * i);
  }
  return v;
}

static uint64_t readRawOffset(const char *path) {
  if (!SD.exists(path)) {
    return 0;
  }
  File file = SD.open(path, "r");
  if (!file) {
    return 0;
  }
  uint8_t b[8] = {0};
  int n = file.read(b, 8);
  uint32_t sz = file.size();
  file.close();
  if (sz != 8 || n != 8) {
    if (n <= 0) {
      return 0;
    }
  }
  return decodeOffset(b, n > 0 ? n : 0);
}

static bool writeAll(const char *path, const uint8_t *data, size_t len) {
  File file = SD.open(path, "w");
  if (!file) {
    return false;
  }
  size_t w = file.write(data, len);
  file.flush();
  file.close();
  return w == len;
}

static bool writeOffsetFile(const char *path, uint64_t value) {
  if (value > 0xFFFFFFFFull) {
    return false;
  }
  uint8_t b[8];
  for (int i = 0; i < 8; i++) {
    b[i] = static_cast<uint8_t>((value >> (8 * i)) & 0xFF);
  }
  char neu[80];
  snprintf(neu, sizeof(neu), "%s.new", path);
  if (!writeAll(neu, b, 8)) {
    SD.remove(neu);
    return false;
  }
  SD.remove(path);
  char tmp[80];
  snprintf(tmp, sizeof(tmp), "%s.tmp", path);
  SD.remove(tmp);
  if (!SD.rename(neu, path)) {
    return SD.exists(neu);
  }
  return true;
}

static uint64_t readOffsetFile(const char *path) {
  char tmp[80];
  char neu[80];
  snprintf(tmp, sizeof(tmp), "%s.tmp", path);
  snprintf(neu, sizeof(neu), "%s.new", path);
  bool any = SD.exists(path) || SD.exists(tmp) || SD.exists(neu);
  if (!any) {
    writeOffsetFile(path, 0);
    return 0;
  }
  uint64_t v = 0;
  if (SD.exists(path)) {
    uint64_t n = readRawOffset(path);
    if (n > v) {
      v = n;
    }
  }
  if (SD.exists(tmp) && fileSizeOf(tmp) == 8) {
    uint64_t n = readRawOffset(tmp);
    if (n > v) {
      v = n;
    }
  }
  if (SD.exists(neu) && fileSizeOf(neu) == 8) {
    uint64_t n = readRawOffset(neu);
    if (n > v) {
      v = n;
    }
  }
  return v;
}

static bool wipeRange(const char *path, uint64_t offset, uint64_t length) {
  if (length == 0) {
    return true;
  }
  if (offset > 0xFFFFFFFFull || length > 0xFFFFFFFFull) {
    return false;
  }
  if (offset + length < offset) {
    return false;
  }
  File file = SD.open(path, "r+");
  if (!file) {
    return false;
  }
  if (!file.seek(static_cast<uint32_t>(offset))) {
    file.close();
    return false;
  }
  uint8_t zeros[256];
  memset(zeros, 0, sizeof(zeros));
  uint32_t chunks = 0;
  while (length > 0) {
    size_t n = length > sizeof(zeros) ? sizeof(zeros) : static_cast<size_t>(length);
    size_t w = file.write(zeros, n);
    if (w != n) {
      file.close();
      return false;
    }
    length -= n;
    if ((++chunks & 15u) == 0) {
      yield();
    }
  }
  file.flush();
  file.close();
  return true;
}

static bool readRange(const char *path, uint64_t offset, uint8_t *dst, uint16_t len) {
  if (offset > 0xFFFFFFFFull) {
    return false;
  }
  File file = SD.open(path, "r");
  if (!file) {
    return false;
  }
  if (!file.seek(static_cast<uint32_t>(offset))) {
    file.close();
    return false;
  }
  int n = file.read(dst, len);
  file.close();
  return n == static_cast<int>(len);
}

static void healOutbox(const char *path) {
  char tmp[80];
  snprintf(tmp, sizeof(tmp), "%s.tmp", path);
  bool main = SD.exists(path);
  bool temp = SD.exists(tmp);
  if (temp && !main) {
    SD.rename(tmp, path);
  } else if (temp && main) {
    SD.remove(tmp);
  }
}

static void putLe16(uint8_t *p, uint16_t v) {
  p[0] = static_cast<uint8_t>(v & 0xFF);
  p[1] = static_cast<uint8_t>((v >> 8) & 0xFF);
}

static void putLe64(uint8_t *p, uint64_t v) {
  for (int i = 0; i < 8; i++) {
    p[i] = static_cast<uint8_t>((v >> (8 * i)) & 0xFF);
  }
}

static uint16_t getLe16(const uint8_t *p) {
  return static_cast<uint16_t>(p[0] | (p[1] << 8));
}

static int parseOutbox(const uint8_t *blob, size_t n, OutboxItem *dst, int max, bool *corrupt) {
  size_t i = 0;
  int count = 0;
  *corrupt = false;
  while (i < n && count < max) {
    if (i + 2 > n || blob[i] != 0xA5) {
      *corrupt = true;
      break;
    }
    uint8_t idLen = blob[i + 1];
    if (idLen == 0 || idLen > 32 || i + 2u + idLen + 10u > n) {
      *corrupt = true;
      break;
    }
    char id[33];
    memcpy(id, blob + i + 2, idLen);
    id[idLen] = '\0';
    if (!idOk(id)) {
      *corrupt = true;
      break;
    }
    const uint8_t *meta = blob + i + 2 + idLen;
    uint64_t offset = decodeOffset(meta, 8);
    uint16_t len = getLe16(meta + 8);
    size_t rec = 2u + idLen + 10u + len;
    if (len == 0 || len > OTP_MAX_PLAIN || i + rec > n) {
      *corrupt = true;
      break;
    }
    OutboxItem &item = dst[count];
    memset(&item, 0, sizeof(item));
    memcpy(item.msgId, id, idLen + 1);
    item.offset = offset;
    item.len = len;
    memcpy(item.cipher, meta + 10, len);
    i += rec;
    count++;
  }
  if (i < n) {
    *corrupt = true;
  }
  return count;
}

static bool writeOutbox(const char *path, const OutboxItem *items, int count) {
  char tmp[80];
  snprintf(tmp, sizeof(tmp), "%s.tmp", path);
  if (count <= 0) {
    SD.remove(path);
    SD.remove(tmp);
    return true;
  }
  File file = SD.open(tmp, "w");
  if (!file) {
    return false;
  }
  for (int i = 0; i < count; i++) {
    const OutboxItem &item = items[i];
    uint8_t idLen = static_cast<uint8_t>(strlen(item.msgId));
    uint8_t head[2] = {0xA5, idLen};
    uint8_t meta[10];
    putLe64(meta, item.offset);
    putLe16(meta + 8, item.len);
    bool ok = file.write(head, 2) == 2 && file.write(reinterpret_cast<const uint8_t *>(item.msgId), idLen) == idLen &&
              file.write(meta, 10) == 10 && file.write(item.cipher, item.len) == item.len;
    if (!ok) {
      file.close();
      SD.remove(tmp);
      return false;
    }
  }
  file.flush();
  file.close();
  SD.remove(path);
  if (!SD.rename(tmp, path)) {
    return false;
  }
  return true;
}

static int loadOutbox(const char *contact, OutboxItem *dst, int max) {
  char path[64];
  if (!outboxPath(contact, path, sizeof(path))) {
    return -1;
  }
  healOutbox(path);
  if (!SD.exists(path)) {
    return 0;
  }
  uint32_t sz = fileSizeOf(path);
  if (sz > 320000) {
    Serial.printf("Outbox zu gross: %s\n", contact);
    return -1;
  }
  uint8_t *blob = static_cast<uint8_t *>(psram_malloc(sz));
  if (blob == nullptr) {
    return -1;
  }
  File file = SD.open(path, "r");
  if (!file) {
    psram_free(blob);
    return -1;
  }
  int n = file.read(blob, sz);
  file.close();
  if (n < 0 || static_cast<uint32_t>(n) != sz) {
    psram_free(blob);
    return -1;
  }
  bool corrupt = false;
  int count = parseOutbox(blob, static_cast<size_t>(n), dst, max, &corrupt);
  psram_free(blob);
  if (corrupt) {
    Serial.printf("Outbox gekuerzt: %s (%d)\n", contact, count);
    if (!writeOutbox(path, dst, count) && count == 0) {
      return -1;
    }
  }
  return count;
}

bool otpPadReady(const char *contact) {
  char tx[64];
  char rx[64];
  if (!peerFile(contact, "tx.bin", tx, sizeof(tx)) || !peerFile(contact, "rx.bin", rx, sizeof(rx))) {
    return false;
  }
  return SD.exists(tx) && SD.exists(rx) && fileSizeOf(tx) > 0 && fileSizeOf(rx) > 0;
}

uint64_t otpTxRemaining(const char *contact) {
  char tx[64];
  char off[64];
  if (!peerFile(contact, "tx.bin", tx, sizeof(tx)) || !peerFile(contact, "tx.off", off, sizeof(off))) {
    return 0;
  }
  if (!SD.exists(tx)) {
    return 0;
  }
  uint32_t sz = fileSizeOf(tx);
  uint64_t at = readOffsetFile(off);
  if (at >= sz) {
    return 0;
  }
  return sz - at;
}

void otpRecoverTx(const char *contact) {
  char tx[64];
  char offp[64];
  if (!peerFile(contact, "tx.bin", tx, sizeof(tx)) || !peerFile(contact, "tx.off", offp, sizeof(offp))) {
    return;
  }
  if (!SD.exists(tx)) {
    return;
  }
  OutboxItem *items = outboxBank(0);
  if (items == nullptr) {
    return;
  }
  int count = loadOutbox(contact, items, 8);
  if (count < 0) {
    return;
  }
  uint64_t off = readOffsetFile(offp);
  uint64_t need = off;
  for (int i = 0; i < count; i++) {
    uint64_t end = items[i].offset + items[i].len;
    if (end > need) {
      need = end;
    }
    wipeRange(tx, items[i].offset, items[i].len);
  }
  if (need > off) {
    Serial.printf("OTP recover %s %llu -> %llu\n", contact, static_cast<unsigned long long>(off),
                  static_cast<unsigned long long>(need));
    writeOffsetFile(offp, need);
  }
}

SealResult otpSeal(const char *contact, const uint8_t *plain, uint16_t len, OutboxItem *item) {
  if (item == nullptr || plain == nullptr) {
    return SEAL_IO;
  }
  if (!idOk(contact) || !otpPadReady(contact)) {
    return SEAL_NO_PAD;
  }
  if (len == 0) {
    return SEAL_EMPTY;
  }
  if (len > OTP_MAX_PLAIN) {
    return SEAL_TOO_LONG;
  }
  otpRecoverTx(contact);
  OutboxItem *box = outboxBank(1);
  if (box == nullptr) {
    return SEAL_IO;
  }
  int count = loadOutbox(contact, box, 8);
  if (count < 0) {
    return SEAL_IO;
  }
  if (count >= 8) {
    return SEAL_OUTBOX_FULL;
  }
  char tx[64];
  char offp[64];
  peerFile(contact, "tx.bin", tx, sizeof(tx));
  peerFile(contact, "tx.off", offp, sizeof(offp));
  uint32_t sz = fileSizeOf(tx);
  uint64_t off = readOffsetFile(offp);
  if (off > sz || static_cast<uint64_t>(len) > static_cast<uint64_t>(sz) - off) {
    return SEAL_EXHAUSTED;
  }
  uint8_t *pad = padBuf();
  if (pad == nullptr || !readRange(tx, off, pad, len)) {
    return SEAL_IO;
  }
  memset(item, 0, sizeof(*item));
  uint32_t a = esp_random();
  uint32_t b = esp_random();
  snprintf(item->msgId, sizeof(item->msgId), "%08lx%08lx", static_cast<unsigned long>(a),
           static_cast<unsigned long>(b));
  item->offset = off;
  item->len = len;
  for (uint16_t i = 0; i < len; i++) {
    item->cipher[i] = plain[i] ^ pad[i];
  }
  box[count] = *item;
  if (!storageEnsureDir("/outbox")) {
    return SEAL_IO;
  }
  char path[64];
  outboxPath(contact, path, sizeof(path));
  if (!writeOutbox(path, box, count + 1)) {
    return SEAL_IO;
  }
  chatAppend(contact, item->msgId, true, plain, len);
  if (!writeOffsetFile(offp, off + len)) {
    Serial.println("Offset-Schreiben fehlgeschlagen, Recover holt es nach");
    return SEAL_OK;
  }
  wipeRange(tx, off, len);
  return SEAL_OK;
}

bool otpLoadOutbox(const char *contact, OutboxItem *dst, int max, int *count) {
  if (dst == nullptr || count == nullptr || max <= 0) {
    return false;
  }
  int n = loadOutbox(contact, dst, max);
  if (n < 0) {
    *count = 0;
    return false;
  }
  *count = n;
  return true;
}

bool otpDropOutbox(const char *contact, const char *msgId) {
  OutboxItem *box = outboxBank(2);
  if (box == nullptr) {
    return false;
  }
  int count = loadOutbox(contact, box, 8);
  if (count < 0) {
    return false;
  }
  int keep = 0;
  for (int i = 0; i < count; i++) {
    if (strcmp(box[i].msgId, msgId) != 0) {
      if (keep != i) {
        box[keep] = box[i];
      }
      keep++;
    }
  }
  char path[64];
  if (!outboxPath(contact, path, sizeof(path))) {
    return false;
  }
  return writeOutbox(path, box, keep);
}

int otpOutboxCount(const char *contact) {
  OutboxItem *box = outboxBank(3);
  if (box == nullptr) {
    return -1;
  }
  return loadOutbox(contact, box, 8);
}

PrepareStatus otpPrepareRx(const char *contact, uint64_t offset, const uint8_t *cipher, uint16_t len,
                           uint8_t *plain) {
  if (cipher == nullptr || plain == nullptr || len == 0 || len > OTP_MAX_PLAIN) {
    return PREP_SHORT;
  }
  char rx[64];
  char offp[64];
  if (!peerFile(contact, "rx.bin", rx, sizeof(rx)) || !peerFile(contact, "rx.off", offp, sizeof(offp))) {
    return PREP_MISSING;
  }
  if (!SD.exists(rx)) {
    return PREP_MISSING;
  }
  uint32_t sz = fileSizeOf(rx);
  uint64_t at = readOffsetFile(offp);
  if (offset < at) {
    return PREP_REPLAY;
  }
  if (offset > 0xFFFFFFFFull || offset > sz || static_cast<uint64_t>(len) > static_cast<uint64_t>(sz) - offset) {
    return PREP_SHORT;
  }
  if (offset > at) {
    if (!wipeRange(rx, at, offset - at)) {
      return PREP_IO;
    }
  }
  uint8_t *pad = padBuf();
  if (pad == nullptr || !readRange(rx, offset, pad, len)) {
    return PREP_IO;
  }
  for (uint16_t i = 0; i < len; i++) {
    plain[i] = cipher[i] ^ pad[i];
  }
  return PREP_OK;
}

void otpCommitRx(const char *contact, uint64_t offset, uint16_t len) {
  char rx[64];
  char offp[64];
  if (!peerFile(contact, "rx.bin", rx, sizeof(rx)) || !peerFile(contact, "rx.off", offp, sizeof(offp))) {
    return;
  }
  if (!SD.exists(rx) || len == 0) {
    return;
  }
  uint64_t at = readOffsetFile(offp);
  uint64_t end = offset + len;
  if (at >= end) {
    return;
  }
  wipeRange(rx, at, end - at);
  writeOffsetFile(offp, end);
}
