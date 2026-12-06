#pragma once

#include <stdint.h>

bool audioBegin();
bool audioMicReady();
int audioLastMicPeak();
void audioRecordBegin();
bool audioCapturePcm(int16_t *dst);
void audioEncodePcm(const int16_t *samples, uint8_t *frame);
bool audioSpeakerReady();
void audioDecodeFrame(const uint8_t *frame, int16_t *dst);
bool audioWritePcm(const int16_t *samples);
bool audioStartChime();
bool audioChimeBusy();
void audioChimeStep();
void audioStopChime();
