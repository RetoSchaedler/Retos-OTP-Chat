#include <Arduino.h>
#include <SD.h>
#include <WiFi.h>
#include <esp_system.h>
#include <lvgl.h>
#include <stdlib.h>
#include <string.h>

#include "audio.h"
#include "chatlog.h"
#include "display_lgfx.hpp"
#include "font_de.h"
#include "input.h"
#include "mail.h"
#include "otp.h"
#include "pins.h"
#include "psram_alloc.h"
#include "storage.h"
#include "ui.h"
#include "voice.h"

#include <stdio.h>

LGFX_TDeck display;

static DeviceConfig gCfg;
static bool gReady = false;
static WifiNet wifiNets[WIFI_MAX];
static int wifiCount = 0;
static bool wifiRetry = false;

static void rebuildWifi() {
  char current[33];
  current[0] = '\0';
  if (WiFi.status() == WL_CONNECTED) {
    strncpy(current, WiFi.SSID().c_str(), sizeof(current) - 1);
    current[sizeof(current) - 1] = '\0';
  }
  memset(wifiNets, 0, sizeof(wifiNets));
  wifiCount = storageLoadWifi(wifiNets, WIFI_MAX);
  bool keep = false;
  for (int i = 0; i < wifiCount; i++) {
    if (current[0] != '\0' && strcmp(current, wifiNets[i].ssid) == 0) {
      keep = true;
    }
  }
  if (current[0] != '\0' && !keep) {
    WiFi.disconnect();
  }
  wifiRetry = true;
}

static void tryWifi() {
  if (wifiCount <= 0) {
    return;
  }
  int found = WiFi.scanNetworks(false, true);
  int bestRssi = -999;
  int best = -1;
  for (int i = 0; i < found; i++) {
    String seen = WiFi.SSID(i);
    int rssi = WiFi.RSSI(i);
    for (int j = 0; j < wifiCount; j++) {
      if (strcmp(seen.c_str(), wifiNets[j].ssid) == 0 && rssi > bestRssi) {
        bestRssi = rssi;
        best = j;
      }
    }
  }
  WiFi.scanDelete();
  if (best >= 0) {
    WiFi.begin(wifiNets[best].ssid, wifiNets[best].pass);
  }
}

static void dispFlush(lv_disp_drv_t *disp, const lv_area_t *area, lv_color_t *color) {
  uint32_t w = static_cast<uint32_t>(area->x2 - area->x1 + 1);
  uint32_t h = static_cast<uint32_t>(area->y2 - area->y1 + 1);
  display.startWrite();
  display.setAddrWindow(area->x1, area->y1, w, h);
  display.writePixels(reinterpret_cast<uint16_t *>(&color->full), w * h, true);
  display.endWrite();
  lv_disp_flush_ready(disp);
}

static int cmpIncoming(const void *va, const void *vb) {
  const Incoming *a = static_cast<const Incoming *>(va);
  const Incoming *b = static_cast<const Incoming *>(vb);
  int byFrom = strcmp(a->from, b->from);
  if (byFrom != 0) {
    return byFrom;
  }
  if (a->offset < b->offset) {
    return -1;
  }
  if (a->offset > b->offset) {
    return 1;
  }
  return strcmp(a->msgId, b->msgId);
}

static const char *sealText(SealResult result) {
  switch (result) {
    case SEAL_NO_PAD:
      return "Pad fehlt";
    case SEAL_EXHAUSTED:
      return "Pad aufgebraucht";
    case SEAL_OUTBOX_FULL:
      return "Outbox voll";
    case SEAL_IO:
      return "Speicherfehler";
    case SEAL_TOO_LONG:
      return "Zu lang";
    default:
      return "Senden fehlgeschlagen";
  }
}

static OutboxItem *outboxItems() {
  static OutboxItem *items = nullptr;
  if (items == nullptr) {
    items = static_cast<OutboxItem *>(psram_malloc(sizeof(OutboxItem) * 8));
  }
  return items;
}

static Incoming *inboxBatch() {
  static Incoming *batch = nullptr;
  if (batch == nullptr) {
    batch = static_cast<Incoming *>(psram_malloc(sizeof(Incoming) * 10));
  }
  return batch;
}

static uint8_t *plainBuf() {
  static uint8_t *plain = nullptr;
  if (plain == nullptr) {
    plain = static_cast<uint8_t *>(psram_malloc(OTP_MAX_PLAIN));
  }
  return plain;
}

static OutboxItem *sendSlot() {
  static OutboxItem *item = nullptr;
  if (item == nullptr) {
    item = static_cast<OutboxItem *>(psram_malloc(sizeof(OutboxItem)));
  }
  return item;
}

static bool flushOutbox() {
  static Contact contacts[32];
  OutboxItem *items = outboxItems();
  if (items == nullptr) {
    return true;
  }
  int contactsN = storageLoadContacts(contacts, 32);
  bool pending = false;
  char err[96];
  for (int i = 0; i < contactsN; i++) {
    otpRecoverTx(contacts[i].id);
    int count = 0;
    if (!otpLoadOutbox(contacts[i].id, items, 8, &count)) {
      pending = true;
      continue;
    }
    for (int j = 0; j < count; j++) {
      err[0] = '\0';
      if (mailSend(gCfg, contacts[i].id, items[j], err, sizeof(err))) {
        otpDropOutbox(contacts[i].id, items[j].msgId);
      } else {
        pending = true;
        if (err[0] != '\0') {
          uiSetStatus(err);
        }
      }
    }
  }
  return pending;
}

static bool chimeDue = false;

static bool voiceBusy();

static void serviceChime() {
  if (voiceBusy()) {
    if (audioChimeBusy()) {
      audioStopChime();
      chimeDue = true;
    }
    return;
  }
  if (chimeDue && !audioChimeBusy()) {
    chimeDue = false;
    audioStartChime();
  }
  if (audioChimeBusy()) {
    audioChimeStep();
  }
}

static bool handleIncoming(Incoming *batch, int count) {
  qsort(batch, static_cast<size_t>(count), sizeof(Incoming), cmpIncoming);
  bool refresh = false;
  bool problem = false;
  bool heard = false;
  char err[96];
  uint8_t *plain = plainBuf();
  if (plain == nullptr) {
    uiSetStatus("Speicherfehler");
    return true;
  }
  for (int i = 0; i < count; i++) {
    Incoming &msg = batch[i];
    if (chatContains(msg.from, msg.msgId)) {
      otpCommitRx(msg.from, msg.offset, msg.len);
      mailAck(gCfg, msg.msgId, err, sizeof(err));
      continue;
    }
    PrepareStatus st = otpPrepareRx(msg.from, msg.offset, msg.cipher, msg.len, plain);
    if (st == PREP_OK) {
      chatAppend(msg.from, msg.msgId, false, plain, msg.len);
      otpCommitRx(msg.from, msg.offset, msg.len);
      mailAck(gCfg, msg.msgId, err, sizeof(err));
      heard = true;
      if (uiChatOpen() && uiOpenContact() != nullptr && strcmp(uiOpenContact(), msg.from) == 0) {
        refresh = true;
      }
    } else if (st == PREP_REPLAY) {
      mailAck(gCfg, msg.msgId, err, sizeof(err));
    } else if (st == PREP_MISSING) {
      uiSetStatus("Pad fehlt");
      problem = true;
    } else if (st == PREP_SHORT) {
      uiSetStatus("Pad passt nicht");
      problem = true;
    } else {
      uiSetStatus("Lesen fehlgeschlagen");
      problem = true;
    }
  }
  if (refresh) {
    uiRefreshChat();
    uiRefreshPad();
  }
  if (heard) {
    chimeDue = true;
  }
  return problem;
}

static void serviceNet() {
  bool connected = WiFi.status() == WL_CONNECTED;
  uiSetOnline(connected);
  if (!connected) {
    static uint32_t lastTry = 0;
    if (wifiRetry || millis() - lastTry > 8000) {
      wifiRetry = false;
      lastTry = millis();
      tryWifi();
    }
    return;
  }
  static uint32_t lastPoll = 0;
  static bool wasOnline = false;
  bool due = !wasOnline || millis() - lastPoll > 5000 || uiPollRequested();
  wasOnline = true;
  if (!due) {
    return;
  }
  uiClearPoll();
  lastPoll = millis();

  Incoming *batch = inboxBatch();
  if (batch == nullptr) {
    uiSetStatus("Speicherfehler");
    return;
  }
  int count = 0;
  char err[96];
  err[0] = '\0';
  bool pollOk = mailPoll(gCfg, batch, 10, &count, err, sizeof(err));
  bool problem = false;
  if (!pollOk) {
    uiSetStatus(err[0] ? err : "Abfrage fehlgeschlagen");
    problem = true;
  } else if (count > 0) {
    problem = handleIncoming(batch, count);
  }
  bool pending = flushOutbox();
  if (pending) {
    uiSetStatus("Wartet auf Server");
  } else if (pollOk && !problem) {
    uiSetStatus("");
  }
}

static void sendPlain(const char *contact, const uint8_t *plain, uint16_t len, bool clearCompose) {
  OutboxItem *item = sendSlot();
  if (item == nullptr) {
    uiSetStatus("Speicherfehler");
    return;
  }
  SealResult result = otpSeal(contact, plain, len, item);
  if (result != SEAL_OK) {
    uiSetStatus(sealText(result));
    return;
  }
  if (clearCompose) {
    uiClearCompose();
  }
  uiRefreshChat();
  uiRefreshPad();
  char err[96];
  err[0] = '\0';
  if (WiFi.status() == WL_CONNECTED && mailSend(gCfg, contact, *item, err, sizeof(err))) {
    otpDropOutbox(contact, item->msgId);
    uiSetStatus("");
  } else {
    uiSetStatus(err[0] ? err : "Wartet auf Server");
  }
}

enum { VOICE_IDLE = 0, VOICE_REC = 1, VOICE_ENC = 2, VOICE_DEC = 3, VOICE_PLAY = 4 };

static int voicePhase = VOICE_IDLE;
static File rawFile;
static uint16_t recFrames = 0;
static uint16_t encFrames = 0;
static uint16_t playFrames = 0;
static uint16_t playIndex = 0;
static bool playPrimed = false;
static uint8_t *voicePlain = nullptr;
static uint8_t playBuf[VOICE_MAX_BYTES];
static const char *kRawPath = "/tmp/voice.raw";
static const char *kPlayPath = "/tmp/voice.pcm";

static bool voiceBusy() { return voicePhase != VOICE_IDLE; }

static void formatVoiceClock(char *dst, size_t cap, uint32_t ms) {
  uint32_t sec = ms / 1000;
  uint32_t frac = (ms / 100) % 10;
  if (sec >= 60) {
    snprintf(dst, cap, "%u:%02u", static_cast<unsigned>(sec / 60), static_cast<unsigned>(sec % 60));
  } else {
    snprintf(dst, cap, "%u.%u", static_cast<unsigned>(sec), static_cast<unsigned>(frac));
  }
}

static void wipeFile(const char *path) {
  if (rawFile) {
    rawFile.close();
  }
  if (path == nullptr || !SD.exists(path)) {
    return;
  }
  File file = SD.open(path, "r+");
  if (file) {
    uint8_t zeros[256];
    memset(zeros, 0, sizeof(zeros));
    uint32_t left = file.size();
    uint32_t spun = 0;
    file.seek(0);
    while (left > 0) {
      size_t n = left > sizeof(zeros) ? sizeof(zeros) : static_cast<size_t>(left);
      if (file.write(zeros, n) != n) {
        break;
      }
      left -= static_cast<uint32_t>(n);
      spun += static_cast<uint32_t>(n);
      if (spun >= 4096) {
        spun = 0;
        yield();
      }
    }
    file.flush();
    file.close();
  }
  SD.remove(path);
}

static void wipeRawFile() { wipeFile(kRawPath); }

static void endPlayback(const char *status) {
  wipeFile(kPlayPath);
  voicePhase = VOICE_IDLE;
  playFrames = 0;
  playIndex = 0;
  playPrimed = false;
  uiSetStatus(status);
}

static bool ensureVoicePlain() {
  if (voicePlain == nullptr) {
    voicePlain = static_cast<uint8_t *>(psram_malloc(VOICE_MAX_BYTES));
  }
  return voicePlain != nullptr;
}

static void beginEncode(bool send) {
  if (rawFile) {
    rawFile.flush();
    rawFile.close();
  }
  uiSetMicRecording(false);
  const char *contact = uiOpenContact();
  uint16_t frames = recFrames;
  if (!send || frames < 4 || contact == nullptr) {
    wipeRawFile();
    voicePhase = VOICE_IDLE;
    recFrames = 0;
    uiSetStatus(send && frames < 4 ? "Zu kurz" : "");
    return;
  }
  if (!ensureVoicePlain()) {
    wipeRawFile();
    voicePhase = VOICE_IDLE;
    recFrames = 0;
    uiSetStatus("Speicherfehler");
    return;
  }
  rawFile = SD.open(kRawPath, "r");
  if (!rawFile) {
    wipeRawFile();
    voicePhase = VOICE_IDLE;
    recFrames = 0;
    uiSetStatus("Aufnahme abgebrochen");
    return;
  }
  encFrames = 0;
  voicePhase = VOICE_ENC;
  uiSetStatus("Kodieren 0%");
}

static void handleSend() {
  if (!uiConsumeSend()) {
    return;
  }
  const char *contact = uiOpenContact();
  if (contact == nullptr) {
    return;
  }
  sendPlain(contact, reinterpret_cast<const uint8_t *>(uiCompose()), uiComposeLen(), true);
}

static void handleVoice() {
  if (!uiVoiceEnabled()) {
    uiConsumeMic();
    if (voicePhase == VOICE_REC || voicePhase == VOICE_ENC) {
      beginEncode(false);
    }
  } else if (uiConsumeMic()) {
    if (voicePhase == VOICE_ENC || voicePhase == VOICE_DEC) {
      // Kodieren oder Dekodieren läuft. Der Klick wird verworfen.
    } else if (voicePhase == VOICE_PLAY) {
      endPlayback("");
    }
    if (voicePhase == VOICE_REC) {
      beginEncode(true);
    } else if (voicePhase == VOICE_IDLE && !audioMicReady()) {
      uiSetStatus("Mikrofon fehlt");
    } else if (voicePhase == VOICE_IDLE && uiOpenContact() == nullptr) {
      uiSetStatus("Kein Chat");
    } else if (voicePhase == VOICE_IDLE) {
      audioRecordBegin();
      int16_t discard[VOICE_FRAME_SAMPLES];
      for (int i = 0; i < 3; i++) {
        if (!audioCapturePcm(discard)) {
          break;
        }
      }
      SD.remove(kRawPath);
      if (!storageEnsureDir("/tmp")) {
        uiSetStatus("SD-Karte fehlt");
        return;
      }
      rawFile = SD.open(kRawPath, "w");
      if (!rawFile) {
        uiSetStatus("Aufnahme abgebrochen");
        return;
      }
      voicePhase = VOICE_REC;
      recFrames = 0;
      uiSetMicRecording(true);
      uiSetStatus("Aufnahme 0:00");
    }
  }
  if (voicePhase == VOICE_REC) {
    int16_t samples[VOICE_FRAME_SAMPLES];
    size_t bytes = sizeof(samples);
    if (!audioCapturePcm(samples) || rawFile.write(reinterpret_cast<uint8_t *>(samples), bytes) != bytes) {
      beginEncode(true);
    } else {
      recFrames++;
      if (recFrames % 12 == 0) {
        char clock[12];
        char buf[40];
        formatVoiceClock(clock, sizeof(clock), recFrames * VOICE_FRAME_MS);
        snprintf(buf, sizeof(buf), "Pegel %d %s", audioLastMicPeak(), clock);
        uiSetStatus(buf);
      }
      if (recFrames >= VOICE_MAX_FRAMES) {
        beginEncode(true);
      }
    }
  }
  if (voicePhase == VOICE_ENC) {
    int16_t samples[VOICE_FRAME_SAMPLES];
    size_t bytes = sizeof(samples);
    int got = rawFile.read(reinterpret_cast<uint8_t *>(samples), bytes);
    if (got != static_cast<int>(bytes) || encFrames >= recFrames) {
      wipeRawFile();
      voicePhase = VOICE_IDLE;
      recFrames = 0;
      uiSetStatus("Aufnahme abgebrochen");
    } else {
      audioEncodePcm(samples, voicePlain + VOICE_HEADER + encFrames * VOICE_FRAME_BYTES);
      encFrames++;
      if (encFrames % 25 == 0 || encFrames == recFrames) {
        char buf[24];
        snprintf(buf, sizeof(buf), "Kodieren %u%%", static_cast<unsigned>(encFrames * 100 / recFrames));
        uiSetStatus(buf);
      }
      if (encFrames == recFrames) {
        uint16_t frames = recFrames;
        const char *contact = uiOpenContact();
        rawFile.close();
        voiceWriteHeader(voicePlain, frames);
        voicePhase = VOICE_IDLE;
        recFrames = 0;
        if (contact != nullptr) {
          sendPlain(contact, voicePlain, static_cast<uint16_t>(VOICE_HEADER + frames * VOICE_FRAME_BYTES), false);
        }
        wipeRawFile();
      }
    }
  }
  char playId[33];
  if (voiceBusy()) {
    uiConsumePlay(playId, sizeof(playId));
  } else if (uiConsumePlay(playId, sizeof(playId)) && uiOpenContact() != nullptr) {
    uint16_t len = 0;
    if (!audioSpeakerReady() || !chatLoadVoice(uiOpenContact(), playId, playBuf, sizeof(playBuf), &len) ||
        !voiceLooksLike(playBuf, len, &playFrames, nullptr) || !storageEnsureDir("/tmp")) {
      uiSetStatus("Wiedergabe fehlgeschlagen");
    } else {
      SD.remove(kPlayPath);
      rawFile = SD.open(kPlayPath, "w");
      if (!rawFile) {
        uiSetStatus("Wiedergabe fehlgeschlagen");
      } else {
        playIndex = 0;
        playPrimed = false;
        voicePhase = VOICE_DEC;
        uiSetStatus("Dekodieren 0%");
      }
    }
  }
  if (voicePhase == VOICE_DEC) {
    int16_t samples[VOICE_FRAME_SAMPLES];
    const uint8_t *frame = playBuf + VOICE_HEADER + playIndex * VOICE_FRAME_BYTES;
    uint32_t started = millis();
    audioDecodeFrame(frame, samples);
    if (playIndex == 0) {
      int32_t peak = 0;
      for (int i = 0; i < VOICE_FRAME_SAMPLES; i++) {
        int32_t sample = samples[i] < 0 ? -samples[i] : samples[i];
        if (sample > peak) {
          peak = sample;
        }
      }
      Serial.printf("Codec2 Dekodieren %lu ms, Spitze %ld, %u Rahmen\n",
                    static_cast<unsigned long>(millis() - started), static_cast<long>(peak), playFrames);
    }
    if (rawFile.write(reinterpret_cast<uint8_t *>(samples), sizeof(samples)) != sizeof(samples)) {
      endPlayback("Wiedergabe fehlgeschlagen");
    } else {
      playIndex++;
      if (playIndex % 25 == 0 || playIndex == playFrames) {
        char buf[24];
        snprintf(buf, sizeof(buf), "Dekodieren %u%%", static_cast<unsigned>(playIndex * 100 / playFrames));
        uiSetStatus(buf);
      }
      if (playIndex == playFrames) {
        rawFile.close();
        rawFile = SD.open(kPlayPath, "r");
        if (!rawFile) {
          endPlayback("Wiedergabe fehlgeschlagen");
        } else {
          playPrimed = false;
          voicePhase = VOICE_PLAY;
          uiSetStatus("Wiedergabe");
        }
      }
    }
  }
  if (voicePhase == VOICE_PLAY) {
    int16_t samples[VOICE_FRAME_SAMPLES];
    int burst = playPrimed ? 1 : 10;
    bool failed = false;
    for (int n = 0; n < burst; n++) {
      int got = rawFile.read(reinterpret_cast<uint8_t *>(samples), sizeof(samples));
      if (got == 0) {
        endPlayback("");
        break;
      }
      if (got != static_cast<int>(sizeof(samples)) || !audioWritePcm(samples)) {
        failed = true;
        break;
      }
    }
    if (failed) {
      endPlayback("Wiedergabe fehlgeschlagen");
    } else if (voicePhase == VOICE_PLAY) {
      playPrimed = true;
    }
  }
}

static void startUi() {
  fontDeInit();
  lv_init();

  static lv_disp_draw_buf_t drawBuf;
  lv_color_t *buf = static_cast<lv_color_t *>(ps_malloc(SCREEN_W * 40 * sizeof(lv_color_t)));
  if (buf == nullptr) {
    buf = static_cast<lv_color_t *>(malloc(SCREEN_W * 40 * sizeof(lv_color_t)));
  }
  if (buf == nullptr) {
    display.setCursor(8, 80);
    display.setTextColor(0xFFFF);
    display.print("PSRAM fehlt");
    while (true) {
      delay(1000);
    }
  }
  lv_disp_draw_buf_init(&drawBuf, buf, nullptr, SCREEN_W * 40);

  static lv_disp_drv_t dispDrv;
  lv_disp_drv_init(&dispDrv);
  dispDrv.hor_res = SCREEN_W;
  dispDrv.ver_res = SCREEN_H;
  dispDrv.flush_cb = dispFlush;
  dispDrv.draw_buf = &drawBuf;
  lv_disp_t *disp = lv_disp_drv_register(&dispDrv);
  lv_theme_default_init(disp, lv_palette_main(LV_PALETTE_BLUE), lv_palette_main(LV_PALETTE_GREY), true, &font_de);
  inputAttachLvgl();
}

void setup() {
  Serial.begin(115200);
  delay(200);
  Serial.println("Retos OTP-Chat");
  const char *reset = "sonstiger Reset";
  switch (esp_reset_reason()) {
    case ESP_RST_POWERON:
      reset = "Einschalten";
      break;
    case ESP_RST_SW:
      reset = "Neustart";
      break;
    case ESP_RST_PANIC:
      reset = "Absturz";
      break;
    case ESP_RST_INT_WDT:
      reset = "Interrupt-Watchdog";
      break;
    case ESP_RST_TASK_WDT:
      reset = "Task-Watchdog";
      break;
    case ESP_RST_WDT:
      reset = "Watchdog";
      break;
    case ESP_RST_BROWNOUT:
      reset = "Spannungseinbruch";
      break;
    default:
      break;
  }
  Serial.printf("Letzter Reset: %s\n", reset);

  pinMode(PIN_POWERON, OUTPUT);
  digitalWrite(PIN_POWERON, HIGH);
  delay(30);
  pinMode(PIN_SD_CS, OUTPUT);
  pinMode(PIN_LORA_CS, OUTPUT);
  pinMode(PIN_TFT_CS, OUTPUT);
  digitalWrite(PIN_SD_CS, HIGH);
  digitalWrite(PIN_LORA_CS, HIGH);
  digitalWrite(PIN_TFT_CS, HIGH);
  pinMode(PIN_SPI_MISO, INPUT_PULLUP);

  if (!display.init()) {
    Serial.println("Display-Init fehlgeschlagen");
    while (true) {
      delay(1000);
    }
  }
  display.setRotation(1);
  display.setBrightness(200);
  display.fillScreen(0x0000);
  Serial.printf("Display %d x %d\n", display.width(), display.height());

  inputBegin();
  audioBegin();
  startUi();

  if (!storageMount()) {
    uiInit(false, "SD-Karte fehlt");
    return;
  }
  char err[96];
  if (!storageLoadConfig(&gCfg, err, sizeof(err))) {
    uiInit(false, err);
    return;
  }
  static Contact contacts[32];
  int n = storageLoadContacts(contacts, 32);
  for (int i = 0; i < n; i++) {
    otpRecoverTx(contacts[i].id);
  }
  uiSetExpectedPin(gCfg.pin);
  uiSetVoice(gCfg.voice);
  uiInit(true, nullptr);
  gReady = true;
  WiFi.mode(WIFI_STA);
  WiFi.setAutoReconnect(true);
  WiFi.setSleep(WIFI_PS_NONE);
  storageSeedWifi(&gCfg);
  rebuildWifi();
  Serial.printf("WLAN %d Netze, Gerät %s\n", wifiCount, gCfg.deviceId);
}

void loop() {
  inputPoll();
  uint8_t keys[16];
  int keyCount = inputPopKeys(keys, 16);
  if (voicePhase != VOICE_REC) {
    uiOnKeys(keys, keyCount);
  }
  lv_timer_handler();
  if (gReady && !uiLocked()) {
    handleVoice();
  }
  if (gReady && uiConsumeWifiChanged()) {
    rebuildWifi();
  }
  if (gReady) {
    bool idle = uiLocked() || !voiceBusy();
    if (idle) {
      serviceNet();
      if (!uiLocked()) {
        handleSend();
      }
    }
    serviceChime();
    if (idle && !audioChimeBusy()) {
      delay(5);
    }
  }
}
