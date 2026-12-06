#include "voice.h"

static_assert(VOICE_MAX_BYTES <= OTP_MAX_PLAIN, "Sprachnachricht passt in das OTP-Paket");

bool voiceLooksLike(const uint8_t *data, uint16_t len, uint16_t *frames, uint32_t *durationMs) {
  if (data == nullptr || len < VOICE_HEADER) {
    return false;
  }
  if (data[0] != VOICE_MAGIC || data[1] != VOICE_MODE_2400) {
    return false;
  }
  uint16_t count = static_cast<uint16_t>(data[2] | (static_cast<uint16_t>(data[3]) << 8));
  if (count == 0 || count > VOICE_MAX_FRAMES) {
    return false;
  }
  if (len != VOICE_HEADER + count * VOICE_FRAME_BYTES) {
    return false;
  }
  if (frames != nullptr) {
    *frames = count;
  }
  if (durationMs != nullptr) {
    *durationMs = static_cast<uint32_t>(count) * VOICE_FRAME_MS;
  }
  return true;
}

void voiceWriteHeader(uint8_t *dst, uint16_t frames) {
  dst[0] = VOICE_MAGIC;
  dst[1] = VOICE_MODE_2400;
  dst[2] = static_cast<uint8_t>(frames & 0xFF);
  dst[3] = static_cast<uint8_t>((frames >> 8) & 0xFF);
}
