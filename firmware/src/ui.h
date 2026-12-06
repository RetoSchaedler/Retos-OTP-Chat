#pragma once

#include <stddef.h>
#include <stdint.h>

void uiSetExpectedPin(const char *pin);
void uiSetVoice(bool on);
bool uiVoiceEnabled();
void uiInit(bool ready, const char *error);
bool uiLocked();
void uiSetStatus(const char *text);
void uiSetOnline(bool online);
void uiReloadContacts();
void uiRefreshChat();
void uiRefreshPad();
bool uiChatOpen();
const char *uiOpenContact();
bool uiPollRequested();
void uiClearPoll();
bool uiConsumeSend();
const char *uiCompose();
uint16_t uiComposeLen();
void uiClearCompose();
void uiOnKeys(const uint8_t *keys, int count);
bool uiConsumeMic();
void uiSetMicRecording(bool recording);
bool uiConsumePlay(char *msgId, size_t cap);
bool uiConsumeWifiChanged();
