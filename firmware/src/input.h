#pragma once

#include <stdint.h>

void inputBegin();
void inputAttachLvgl();
void inputPoll();
int inputPopKeys(uint8_t *dst, int max);
bool inputTouchOk();
bool inputKeyboardOk();
