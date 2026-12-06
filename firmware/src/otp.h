#pragma once

#include <stdint.h>

enum { OTP_MAX_TEXT = 400, OTP_MAX_PLAIN = 36004 };

enum SealResult {
  SEAL_OK = 0,
  SEAL_EMPTY,
  SEAL_TOO_LONG,
  SEAL_NO_PAD,
  SEAL_EXHAUSTED,
  SEAL_OUTBOX_FULL,
  SEAL_IO
};

enum PrepareStatus {
  PREP_OK = 0,
  PREP_REPLAY,
  PREP_MISSING,
  PREP_SHORT,
  PREP_IO
};

struct OutboxItem {
  char msgId[33];
  uint64_t offset;
  uint16_t len;
  uint8_t cipher[OTP_MAX_PLAIN];
};

bool otpPadReady(const char *contact);
uint64_t otpTxRemaining(const char *contact);
void otpRecoverTx(const char *contact);
SealResult otpSeal(const char *contact, const uint8_t *plain, uint16_t len, OutboxItem *item);
bool otpLoadOutbox(const char *contact, OutboxItem *dst, int max, int *count);
bool otpDropOutbox(const char *contact, const char *msgId);
int otpOutboxCount(const char *contact);
PrepareStatus otpPrepareRx(const char *contact, uint64_t offset, const uint8_t *cipher, uint16_t len,
                           uint8_t *plain);
void otpCommitRx(const char *contact, uint64_t offset, uint16_t len);
