#pragma once

#include <stdint.h>

struct ChatLine {
  char msgId[33];
  bool outgoing;
  bool voice;
  char text[401];
};

bool chatLoadVoice(const char *contact, const char *msgId, uint8_t *dst, uint16_t cap, uint16_t *len);

bool chatAppend(const char *contact, const char *msgId, bool outgoing, const uint8_t *text, uint16_t len);
bool chatContains(const char *contact, const char *msgId);
int chatLoadLast(const char *contact, ChatLine *out, int max);
