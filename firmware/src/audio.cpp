#include "audio.h"

#include <Arduino.h>
#include <Wire.h>
#include <driver/i2s.h>
#include <math.h>
#include <string.h>

#include "pins.h"
#include "voice.h"

extern "C" {
#include "codec2.h"
}

static struct CODEC2 *codec = nullptr;
static bool micReady = false;
static bool speakerReady = false;
static uint8_t esAddr = 0;
static int micSlot = -1;
static int lastMicPeak = 0;

enum { MIC_MONO = VOICE_FRAME_SAMPLES * 2 };

static int16_t pcm[VOICE_FRAME_SAMPLES];
static int16_t rawMic[MIC_MONO * 2];

static bool esWrite(uint8_t reg, uint8_t value) {
  Wire.beginTransmission(esAddr);
  Wire.write(reg);
  Wire.write(value);
  return Wire.endTransmission() == 0;
}

static int esRead(uint8_t reg) {
  Wire.beginTransmission(esAddr);
  Wire.write(reg);
  if (Wire.endTransmission(false) != 0) {
    return -1;
  }
  if (Wire.requestFrom(esAddr, static_cast<uint8_t>(1)) != 1) {
    return -1;
  }
  return Wire.read();
}

static bool esUpdate(uint8_t reg, uint8_t mask, uint8_t value) {
  int current = esRead(reg);
  if (current < 0) {
    return false;
  }
  uint8_t next = static_cast<uint8_t>((current & ~mask) | (value & mask));
  return esWrite(reg, next);
}

static bool esProbe(uint8_t addr) {
  Wire.beginTransmission(addr);
  return Wire.endTransmission() == 0;
}

static bool esInit() {
  const uint8_t candidates[] = {0x40, 0x41, 0x42, 0x43};
  esAddr = 0;
  for (uint8_t addr : candidates) {
    if (esProbe(addr)) {
      esAddr = addr;
      break;
    }
  }
  if (esAddr == 0) {
    return false;
  }
  if (!esWrite(0x00, 0xFF) || !esWrite(0x00, 0x41) || !esWrite(0x01, 0x3F)) {
    return false;
  }
  esWrite(0x09, 0x30);
  esWrite(0x0A, 0x30);
  esWrite(0x23, 0x2A);
  esWrite(0x22, 0x0A);
  esWrite(0x20, 0x0A);
  esWrite(0x21, 0x2A);
  esUpdate(0x08, 0x01, 0x00);
  esWrite(0x40, 0x43);
  esWrite(0x41, 0x70);
  esWrite(0x42, 0x70);
  esWrite(0x07, 0x20);
  esWrite(0x02, 0xC1);
  // Alle vier Eingänge an. Vorher blieb 0x4C auf 0xFF, damit sind MIC3/MIC4 aus,
  // und nur MIC1 bekam Verstärkung. Am T-Deck Plus sitzen die Mikrofone auf MIC3/MIC4.
  esWrite(0x01, 0x00);
  esWrite(0x06, 0x00);
  esWrite(0x47, 0x08);
  esWrite(0x48, 0x08);
  esWrite(0x49, 0x08);
  esWrite(0x4A, 0x08);
  esWrite(0x4B, 0x00);
  esWrite(0x4C, 0x00);
  const uint8_t gain = 0x0E;
  for (uint8_t reg = 0x43; reg <= 0x46; reg++) {
    esUpdate(reg, 0x10, 0x10);
    esUpdate(reg, 0x0F, gain);
  }
  esUpdate(0x14, 0x03, 0x00);
  esUpdate(0x15, 0x03, 0x00);
  esWrite(0x12, 0x00);
  esWrite(0x11, 0x60);
  esWrite(0x00, 0x71);
  esWrite(0x00, 0x41);
  Serial.printf("ES7210 an 0x%02X\n", esAddr);
  return true;
}

static bool installSpeaker() {
  // Wie das LilyGO-Beispiel SimpleTone: MAX98357 hört auf den linken Kanal, 8 kHz, Mono.
  // i2s_set_clk danach stoppt den Ausgang auf dem ESP32-S3 und es kommt nichts mehr an.
  i2s_config_t config = {};
  config.mode = static_cast<i2s_mode_t>(I2S_MODE_MASTER | I2S_MODE_TX);
  config.sample_rate = 8000;
  config.bits_per_sample = I2S_BITS_PER_SAMPLE_16BIT;
  config.channel_format = I2S_CHANNEL_FMT_ONLY_LEFT;
  config.communication_format = I2S_COMM_FORMAT_STAND_I2S;
  config.intr_alloc_flags = ESP_INTR_FLAG_LEVEL1;
  // 16 × 128 Samples sind 256 ms Vorrat. Die Oberfläche läuft zwischen den Rahmen weiter.
  config.dma_buf_count = 16;
  config.dma_buf_len = 128;
  config.use_apll = false;
  config.tx_desc_auto_clear = true;
  if (i2s_driver_install(I2S_NUM_0, &config, 0, nullptr) != ESP_OK) {
    return false;
  }
  i2s_pin_config_t pins = {};
  pins.mck_io_num = I2S_PIN_NO_CHANGE;
  pins.bck_io_num = PIN_I2S_BCK;
  pins.ws_io_num = PIN_I2S_WS;
  pins.data_out_num = PIN_I2S_DOUT;
  pins.data_in_num = I2S_PIN_NO_CHANGE;
  if (i2s_set_pin(I2S_NUM_0, &pins) != ESP_OK) {
    return false;
  }
  i2s_zero_dma_buffer(I2S_NUM_0);
  return true;
}

static bool installMic() {
  i2s_config_t config = {};
  config.mode = static_cast<i2s_mode_t>(I2S_MODE_MASTER | I2S_MODE_RX);
  config.sample_rate = 16000;
  config.bits_per_sample = I2S_BITS_PER_SAMPLE_16BIT;
  config.channel_format = I2S_CHANNEL_FMT_RIGHT_LEFT;
  config.communication_format = I2S_COMM_FORMAT_STAND_I2S;
  config.intr_alloc_flags = ESP_INTR_FLAG_LEVEL1;
  config.dma_buf_count = 8;
  config.dma_buf_len = 64;
  config.use_apll = false;
  config.tx_desc_auto_clear = true;
  config.fixed_mclk = 0;
  config.mclk_multiple = I2S_MCLK_MULTIPLE_256;
  config.bits_per_chan = I2S_BITS_PER_CHAN_16BIT;
  config.chan_mask = static_cast<i2s_channel_t>(I2S_TDM_ACTIVE_CH0 | I2S_TDM_ACTIVE_CH1);
  config.total_chan = 2;
  if (i2s_driver_install(I2S_NUM_1, &config, 0, nullptr) != ESP_OK) {
    return false;
  }
  i2s_pin_config_t pins = {};
  pins.mck_io_num = PIN_MIC_MCLK;
  pins.bck_io_num = PIN_MIC_SCK;
  pins.ws_io_num = PIN_MIC_LRCK;
  pins.data_out_num = I2S_PIN_NO_CHANGE;
  pins.data_in_num = PIN_MIC_DIN;
  if (i2s_set_pin(I2S_NUM_1, &pins) != ESP_OK) {
    return false;
  }
  i2s_zero_dma_buffer(I2S_NUM_1);
  // MCLK muss schon laufen, bevor der ES7210 aus dem Reset kommt.
  return esInit();
}

static bool readMic() {
  size_t got = 0;
  esp_err_t err = i2s_read(I2S_NUM_1, rawMic, sizeof(rawMic), &got, pdMS_TO_TICKS(200));
  return err == ESP_OK && got == sizeof(rawMic);
}

static void encodeMic() {
  if (micSlot < 0) {
    int64_t energy[2] = {0, 0};
    for (int i = 0; i < MIC_MONO; i++) {
      int32_t left = rawMic[i * 2];
      int32_t right = rawMic[i * 2 + 1];
      energy[0] += left * left;
      energy[1] += right * right;
    }
    micSlot = energy[1] > energy[0] ? 1 : 0;
    Serial.printf("Mikrofon Kanal %d, Energie %lld / %lld\n", micSlot, static_cast<long long>(energy[0]),
                  static_cast<long long>(energy[1]));
  }
  int32_t sum = 0;
  int16_t mono16[MIC_MONO];
  for (int i = 0; i < MIC_MONO; i++) {
    mono16[i] = rawMic[i * 2 + micSlot];
    sum += mono16[i];
  }
  int32_t mean = sum / MIC_MONO;
  for (int i = 0; i < VOICE_FRAME_SAMPLES; i++) {
    int32_t sample = (static_cast<int32_t>(mono16[i * 2]) + mono16[i * 2 + 1]) / 2;
    sample = (sample - mean) * 8;
    if (sample > 32767) {
      sample = 32767;
    }
    if (sample < -32768) {
      sample = -32768;
    }
    pcm[i] = static_cast<int16_t>(sample);
  }
  int32_t peak = 0;
  for (int i = 0; i < VOICE_FRAME_SAMPLES; i++) {
    int32_t sample = pcm[i] < 0 ? -pcm[i] : pcm[i];
    if (sample > peak) {
      peak = sample;
    }
  }
  lastMicPeak = peak;
}

bool audioBegin() {
  codec = codec2_create(CODEC2_MODE_2400);
  if (codec == nullptr) {
    Serial.println("Codec2 fehlt");
    return false;
  }
  if (codec2_samples_per_frame(codec) != VOICE_FRAME_SAMPLES || codec2_bytes_per_frame(codec) != VOICE_FRAME_BYTES) {
    Serial.println("Codec2-Rahmen unerwartet");
    codec2_destroy(codec);
    codec = nullptr;
    return false;
  }
  // Der Decoder legt mehrere FFT-Puffer auf den Stack. Das einmalig prüfen,
  // solange setup() noch wenig eigenen Rahmen belegt.
  int16_t probe[VOICE_FRAME_SAMPLES];
  uint8_t probeFrame[VOICE_FRAME_BYTES];
  memset(probe, 0, sizeof(probe));
  uint32_t probeStart = millis();
  codec2_encode(codec, probeFrame, probe);
  codec2_decode(codec, probe, probeFrame);
  Serial.printf("Codec2 Probe %lu ms\n", static_cast<unsigned long>(millis() - probeStart));
  speakerReady = installSpeaker();
  micReady = installMic();
  Serial.println(speakerReady ? "Lautsprecher ok" : "Kein Lautsprecher");
  Serial.println(micReady ? "Mikrofon ok" : "Kein Mikrofon");
  return true;
}

bool audioMicReady() { return micReady && codec != nullptr; }

int audioLastMicPeak() { return lastMicPeak; }

void audioRecordBegin() { micSlot = -1; }

bool audioCapturePcm(int16_t *dst) {
  if (!audioMicReady() || dst == nullptr || !readMic()) {
    return false;
  }
  encodeMic();
  memcpy(dst, pcm, VOICE_FRAME_SAMPLES * sizeof(int16_t));
  return true;
}

void audioEncodePcm(const int16_t *samples, uint8_t *frame) {
  if (codec == nullptr || samples == nullptr || frame == nullptr) {
    return;
  }
  codec2_encode(codec, frame, const_cast<int16_t *>(samples));
}

bool audioSpeakerReady() { return speakerReady && codec != nullptr; }

void audioDecodeFrame(const uint8_t *frame, int16_t *dst) {
  if (codec == nullptr || frame == nullptr || dst == nullptr) {
    return;
  }
  codec2_decode(codec, dst, frame);
}

static int chimeFrame = -1;
static uint32_t chimePhase = 0;

static int chimeFreq(int frame) {
  if (frame < 4) {
    return 880;
  }
  if (frame < 6) {
    return 0;
  }
  if (frame < 12) {
    return 1320;
  }
  return 0;
}

static void renderChime(int16_t *dst, int frame) {
  int freq = chimeFreq(frame);
  const int ramp = 24;
  bool fadeIn = frame == 0 || frame == 6;
  bool fadeOut = frame == 3 || frame == 11;
  if (freq <= 0) {
    memset(dst, 0, VOICE_FRAME_SAMPLES * sizeof(int16_t));
    chimePhase = 0;
    return;
  }
  uint32_t step = static_cast<uint32_t>(static_cast<uint64_t>(freq) * 65536ull / 8000ull);
  for (int i = 0; i < VOICE_FRAME_SAMPLES; i++) {
    float angle = static_cast<float>(chimePhase & 65535u) * (6.2831853f / 65536.f);
    float gain = 9000.f;
    if (fadeIn && i < ramp) {
      gain *= static_cast<float>(i) / static_cast<float>(ramp);
    }
    if (fadeOut && i >= VOICE_FRAME_SAMPLES - ramp) {
      gain *= static_cast<float>(VOICE_FRAME_SAMPLES - 1 - i) / static_cast<float>(ramp);
    }
    dst[i] = static_cast<int16_t>(sinf(angle) * gain);
    chimePhase += step;
  }
}

bool audioStartChime() {
  if (!speakerReady) {
    return false;
  }
  chimeFrame = 0;
  chimePhase = 0;
  return true;
}

bool audioChimeBusy() { return chimeFrame >= 0; }

void audioStopChime() { chimeFrame = -1; }

void audioChimeStep() {
  if (chimeFrame < 0 || chimeFrame >= 16) {
    chimeFrame = -1;
    return;
  }
  int16_t buf[VOICE_FRAME_SAMPLES];
  renderChime(buf, chimeFrame);
  if (!audioWritePcm(buf)) {
    chimeFrame = -1;
    return;
  }
  chimeFrame++;
  if (chimeFrame >= 16) {
    chimeFrame = -1;
  }
}

bool audioWritePcm(const int16_t *samples) {
  if (!speakerReady || samples == nullptr) {
    return false;
  }
  size_t wrote = 0;
  size_t bytes = VOICE_FRAME_SAMPLES * sizeof(int16_t);
  esp_err_t err = i2s_write(I2S_NUM_0, samples, bytes, &wrote, pdMS_TO_TICKS(1000));
  if (err != ESP_OK || wrote != bytes) {
    Serial.printf("I2S Schreibfehler %d, %u Byte\n", err, static_cast<unsigned>(wrote));
    return false;
  }
  return true;
}
