#include "input.h"

#include <Arduino.h>
#include <Wire.h>
#include <lvgl.h>

#include "pins.h"

static bool touchOk = false;
static bool keyboardOk = false;
static uint8_t gtAddr = 0;

static uint8_t keyQ[32];
static uint8_t keyHead = 0;
static uint8_t keyCount = 0;

static bool gtRead(uint16_t reg, uint8_t *data, uint8_t len) {
  Wire.beginTransmission(gtAddr);
  Wire.write(static_cast<uint8_t>(reg >> 8));
  Wire.write(static_cast<uint8_t>(reg & 0xFF));
  if (Wire.endTransmission(false) != 0) {
    return false;
  }
  if (Wire.requestFrom(gtAddr, len) != len) {
    return false;
  }
  for (uint8_t i = 0; i < len; i++) {
    data[i] = static_cast<uint8_t>(Wire.read());
  }
  return true;
}

static bool gtWrite(uint16_t reg, const uint8_t *data, uint8_t len) {
  Wire.beginTransmission(gtAddr);
  Wire.write(static_cast<uint8_t>(reg >> 8));
  Wire.write(static_cast<uint8_t>(reg & 0xFF));
  for (uint8_t i = 0; i < len; i++) {
    Wire.write(data[i]);
  }
  return Wire.endTransmission() == 0;
}

static bool probeGt(uint8_t addr) {
  gtAddr = addr;
  uint8_t id[4] = {0};
  if (!gtRead(0x8140, id, 4)) {
    return false;
  }
  return id[0] == '9' && id[1] == '1' && id[2] == '1';
}

static bool kbWrite(const uint8_t *data, uint8_t len) {
  Wire.beginTransmission(KB_I2C_ADDR);
  for (uint8_t i = 0; i < len; i++) {
    Wire.write(data[i]);
  }
  return Wire.endTransmission() == 0;
}

static void pushKey(uint8_t key) {
  if (key == 0 || keyCount >= sizeof(keyQ)) {
    return;
  }
  uint8_t index = static_cast<uint8_t>((keyHead + keyCount) % sizeof(keyQ));
  keyQ[index] = key;
  keyCount++;
}

static bool fingerDown = false;
static lv_coord_t fingerX = 0;
static lv_coord_t fingerY = 0;
static uint32_t fingerMs = 0;

static void touchRead(lv_indev_drv_t *drv, lv_indev_data_t *data) {
  (void)drv;
  data->point.x = fingerX;
  data->point.y = fingerY;
  data->state = fingerDown ? LV_INDEV_STATE_PRESSED : LV_INDEV_STATE_RELEASED;
  if (!touchOk) {
    data->state = LV_INDEV_STATE_RELEASED;
    return;
  }
  uint8_t status = 0;
  if (!gtRead(0x814E, &status, 1)) {
    return;
  }
  if ((status & 0x80) == 0) {
    if (fingerDown && millis() - fingerMs > 150) {
      fingerDown = false;
      data->state = LV_INDEV_STATE_RELEASED;
    }
    return;
  }
  uint8_t points = status & 0x0F;
  if (points > 0 && points <= 5) {
    uint8_t buf[8] = {0};
    // 0x814F is the track id. X and Y follow, little-endian.
    if (gtRead(0x814F, buf, 8)) {
      int32_t rawX = buf[1] | (static_cast<uint16_t>(buf[2]) << 8);
      int32_t rawY = buf[3] | (static_cast<uint16_t>(buf[4]) << 8);
      if (rawX < 500 && rawY < 500) {
        int32_t x = rawY;
        int32_t y = (SCREEN_H - 1) - rawX;
        if (x < 0) {
          x = 0;
        }
        if (y < 0) {
          y = 0;
        }
        if (x >= SCREEN_W) {
          x = SCREEN_W - 1;
        }
        if (y >= SCREEN_H) {
          y = SCREEN_H - 1;
        }
        fingerX = static_cast<lv_coord_t>(x);
        fingerY = static_cast<lv_coord_t>(y);
        fingerDown = true;
        fingerMs = millis();
        data->point.x = fingerX;
        data->point.y = fingerY;
        data->state = LV_INDEV_STATE_PRESSED;
      }
    }
  } else {
    fingerDown = false;
    data->state = LV_INDEV_STATE_RELEASED;
  }
  uint8_t zero = 0;
  gtWrite(0x814E, &zero, 1);
}

static void trackRead(lv_indev_drv_t *drv, lv_indev_data_t *data) {
  (void)drv;
  static int16_t x = SCREEN_W / 2;
  static int16_t y = SCREEN_H / 2;
  static bool primed = false;
  const uint8_t pins[4] = {PIN_TB_G02, PIN_TB_G01, PIN_TB_G04, PIN_TB_G03};
  static bool last[4] = {false, false, false, false};
  if (!primed) {
    for (int i = 0; i < 4; i++) {
      last[i] = digitalRead(pins[i]);
    }
    primed = true;
  }
  const int16_t step = 16;
  for (int i = 0; i < 4; i++) {
    bool level = digitalRead(pins[i]);
    if (level == last[i]) {
      continue;
    }
    last[i] = level;
    if (i == 0) {
      x = static_cast<int16_t>(x + step);
    } else if (i == 1) {
      y = static_cast<int16_t>(y - step);
    } else if (i == 2) {
      x = static_cast<int16_t>(x - step);
    } else {
      y = static_cast<int16_t>(y + step);
    }
  }
  if (x < 0) {
    x = 0;
  }
  if (y < 0) {
    y = 0;
  }
  if (x >= SCREEN_W) {
    x = SCREEN_W - 1;
  }
  if (y >= SCREEN_H) {
    y = SCREEN_H - 1;
  }
  data->point.x = x;
  data->point.y = y;
  data->state = digitalRead(PIN_BOOT) == LOW ? LV_INDEV_STATE_PRESSED : LV_INDEV_STATE_RELEASED;
}

void inputBegin() {
  Wire.begin(PIN_I2C_SDA, PIN_I2C_SCL);
  Wire.setClock(100000);
  // GPIO 46 is input-only and has no internal pull-up. The board pulls the line up.
  pinMode(PIN_KB_INT, INPUT);
  pinMode(PIN_TOUCH_INT, INPUT);
  pinMode(PIN_TB_G01, INPUT_PULLUP);
  pinMode(PIN_TB_G02, INPUT_PULLUP);
  pinMode(PIN_TB_G03, INPUT_PULLUP);
  pinMode(PIN_TB_G04, INPUT_PULLUP);
  pinMode(PIN_BOOT, INPUT_PULLUP);
  delay(80);

  keyboardOk = false;
  for (int attempt = 0; attempt < 8 && !keyboardOk; attempt++) {
    Wire.beginTransmission(KB_I2C_ADDR);
    keyboardOk = Wire.endTransmission() == 0;
    if (!keyboardOk) {
      delay(40);
    }
  }
  if (keyboardOk) {
    uint8_t mode = 0x04;
    kbWrite(&mode, 1);
    uint8_t bright[2] = {0x01, 96};
    kbWrite(bright, 2);
  }
  Serial.println(keyboardOk ? "Tastatur ok" : "Keine Tastatur");

  touchOk = false;
  for (int attempt = 0; attempt < 4 && !touchOk; attempt++) {
    touchOk = probeGt(0x5D) || probeGt(0x14);
    if (!touchOk) {
      delay(40);
    }
  }
  if (touchOk) {
    uint8_t res[4] = {0};
    if (gtRead(0x8048, res, 4)) {
      uint16_t resX = res[0] | (static_cast<uint16_t>(res[1]) << 8);
      uint16_t resY = res[2] | (static_cast<uint16_t>(res[3]) << 8);
      Serial.printf("GT911 ok, 0x%02X, %u x %u\n", gtAddr, resX, resY);
    } else {
      Serial.printf("GT911 ok, 0x%02X\n", gtAddr);
    }
  } else {
    Serial.println("Kein Touch, Trackball aktiv");
  }
}

void inputAttachLvgl() {
  if (touchOk) {
    static lv_indev_drv_t touchDrv;
    lv_indev_drv_init(&touchDrv);
    touchDrv.type = LV_INDEV_TYPE_POINTER;
    touchDrv.read_cb = touchRead;
    lv_indev_drv_register(&touchDrv);
  }

  if (touchOk) {
    return;
  }

  static lv_indev_drv_t trackDrv;
  lv_indev_drv_init(&trackDrv);
  trackDrv.type = LV_INDEV_TYPE_POINTER;
  trackDrv.read_cb = trackRead;
  lv_indev_t *track = lv_indev_drv_register(&trackDrv);

  lv_obj_t *cursor = lv_obj_create(lv_layer_top());
  lv_obj_set_size(cursor, 8, 8);
  lv_obj_set_style_radius(cursor, LV_RADIUS_CIRCLE, 0);
  lv_obj_set_style_bg_color(cursor, lv_color_hex(0xFF5252), 0);
  lv_obj_set_style_bg_opa(cursor, LV_OPA_COVER, 0);
  lv_obj_set_style_border_width(cursor, 0, 0);
  lv_obj_clear_flag(cursor, LV_OBJ_FLAG_CLICKABLE);
  lv_indev_set_cursor(track, cursor);
}

void inputPoll() {
  if (!keyboardOk) {
    return;
  }
  // The key stays latched in the keyboard controller until it is read.
  // Polling does not depend on GPIO 46, which is input-only.
  Wire.beginTransmission(KB_I2C_ADDR);
  if (Wire.endTransmission() != 0) {
    return;
  }
  if (Wire.requestFrom(static_cast<uint8_t>(KB_I2C_ADDR), static_cast<uint8_t>(1)) != 1 || !Wire.available()) {
    return;
  }
  int key = Wire.read();
  if (key <= 0) {
    return;
  }
  pushKey(static_cast<uint8_t>(key));
}

int inputPopKeys(uint8_t *dst, int max) {
  int n = 0;
  while (n < max && keyCount > 0) {
    dst[n++] = keyQ[keyHead];
    keyHead = static_cast<uint8_t>((keyHead + 1) % sizeof(keyQ));
    keyCount--;
  }
  return n;
}

bool inputTouchOk() { return touchOk; }

bool inputKeyboardOk() { return keyboardOk; }
