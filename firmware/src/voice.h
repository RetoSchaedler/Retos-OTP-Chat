#pragma once

#include <stdint.h>

#include "otp.h"

enum {
  VOICE_MAGIC = 0xF1,
  VOICE_MODE_2400 = 1,
  VOICE_FRAME_BYTES = 6,
  VOICE_FRAME_SAMPLES = 160,
  VOICE_FRAME_MS = 20,
  VOICE_MAX_MS = 120000,
  VOICE_MAX_FRAMES = VOICE_MAX_MS / VOICE_FRAME_MS,
  VOICE_HEADER = 4,
  VOICE_MAX_BYTES = VOICE_HEADER + VOICE_MAX_FRAMES * VOICE_FRAME_BYTES
};

bool voiceLooksLike(const uint8_t *data, uint16_t len, uint16_t *frames, uint32_t *durationMs);
void voiceWriteHeader(uint8_t *dst, uint16_t frames);
