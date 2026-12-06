#pragma once

#include "otp.h"
#include "storage.h"

struct Incoming {
  char msgId[33];
  char from[33];
  uint64_t offset;
  uint16_t len;
  uint8_t cipher[OTP_MAX_PLAIN];
};

bool mailSend(const DeviceConfig &cfg, const char *to, const OutboxItem &item, char *err, size_t errCap);
bool mailPoll(const DeviceConfig &cfg, Incoming *out, int max, int *count, char *err, size_t errCap);
bool mailAck(const DeviceConfig &cfg, const char *msgId, char *err, size_t errCap);
