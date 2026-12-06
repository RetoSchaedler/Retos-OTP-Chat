#include "ui.h"

#include <stdio.h>
#include <string.h>

#include <lvgl.h>

#include "chatlog.h"
#include "font_de.h"
#include "otp.h"
#include "storage.h"

static lv_obj_t *scrContacts = nullptr;
static lv_obj_t *scrChat = nullptr;
static lv_obj_t *contactList = nullptr;
static lv_obj_t *statusContacts = nullptr;
static lv_obj_t *statusChat = nullptr;
static lv_obj_t *nameLabel = nullptr;
static lv_obj_t *padLabel = nullptr;
static lv_obj_t *composeLabel = nullptr;
static lv_obj_t *msgCol = nullptr;
static lv_obj_t *dotContacts = nullptr;
static lv_obj_t *dotChat = nullptr;
static lv_obj_t *scrLock = nullptr;
static lv_obj_t *pinDots = nullptr;
static lv_obj_t *pinHint = nullptr;
static lv_obj_t *dotLock = nullptr;
static char pinExpect[8] = "7777";
static char pinEntry[5];
static char pinStage[5];
static uint8_t pinLen = 0;
static int pinStep = 0;
static bool locked = false;
static bool pinChanging = false;
static bool wifiEditing = false;
static bool wifiChanged = false;
static bool voiceOn = false;
static lv_obj_t *voiceBtnLabel = nullptr;
static lv_obj_t *micBtn = nullptr;
static lv_obj_t *scrSettings = nullptr;
static lv_obj_t *scrWifi = nullptr;
static lv_obj_t *scrWifiEdit = nullptr;
static lv_obj_t *scrPinChange = nullptr;
static lv_obj_t *settingsHint = nullptr;
static lv_obj_t *wifiList = nullptr;
static lv_obj_t *wifiHint = nullptr;
static lv_obj_t *editHint = nullptr;
static lv_obj_t *pinChangeTitle = nullptr;
static lv_obj_t *pinChangeDots = nullptr;
static lv_obj_t *pinChangeHint = nullptr;
static lv_obj_t *ssidField = nullptr;
static lv_obj_t *passField = nullptr;
static lv_obj_t *ssidValue = nullptr;
static lv_obj_t *passValue = nullptr;
static WifiNet savedWifi[WIFI_MAX];
static int savedWifiCount = 0;
static char editSsid[64];
static char editPass[128];
static int editFocus = 0;
static int editIndex = -1;

static bool chatOpen = false;
static bool pollNow = false;
static bool sendReq = false;
static bool online = false;
static char openId[33];
static char openName[49];
static char compose[OTP_MAX_TEXT + 1];
static lv_obj_t *micLabel = nullptr;
static bool micClick = false;
static bool playClick = false;
static char playId[33];
static char bubbleIds[30][33];
static int bubbleCount = 0;
static uint16_t composeLen = 0;
static Contact contacts[32];
static int contactCount = 0;
static char statusText[96];

static void passTouch(lv_obj_t *obj) {
  if (obj != nullptr) {
    lv_obj_clear_flag(obj, LV_OBJ_FLAG_CLICKABLE);
  }
}

static void styleScreen(lv_obj_t *scr) {
  lv_obj_set_style_bg_color(scr, lv_color_hex(0x0E141B), 0);
  lv_obj_set_style_bg_opa(scr, LV_OPA_COVER, 0);
  lv_obj_set_style_text_color(scr, lv_color_hex(0xF4F7FB), 0);
  lv_obj_set_style_text_font(scr, &font_de, 0);
  lv_obj_set_style_pad_all(scr, 0, 0);
  lv_obj_set_style_pad_row(scr, 0, 0);
  lv_obj_set_style_border_width(scr, 0, 0);
  lv_obj_clear_flag(scr, LV_OBJ_FLAG_SCROLLABLE);
  lv_obj_set_flex_flow(scr, LV_FLEX_FLOW_COLUMN);
}

static void styleBar(lv_obj_t *bar) {
  lv_obj_set_width(bar, lv_pct(100));
  lv_obj_set_height(bar, 42);
  lv_obj_set_style_bg_color(bar, lv_color_hex(0x17202A), 0);
  lv_obj_set_style_bg_opa(bar, LV_OPA_COVER, 0);
  lv_obj_set_style_border_width(bar, 0, 0);
  lv_obj_set_style_radius(bar, 0, 0);
  lv_obj_set_style_pad_left(bar, 4, 0);
  lv_obj_set_style_pad_right(bar, 4, 0);
  lv_obj_set_style_pad_ver(bar, 2, 0);
  lv_obj_set_style_shadow_width(bar, 0, 0);
  lv_obj_clear_flag(bar, LV_OBJ_FLAG_SCROLLABLE);
  lv_obj_set_flex_flow(bar, LV_FLEX_FLOW_ROW);
  lv_obj_set_flex_align(bar, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
}

static lv_obj_t *makeDot(lv_obj_t *parent) {
  lv_obj_t *dot = lv_obj_create(parent);
  lv_obj_set_size(dot, 8, 8);
  lv_obj_set_style_radius(dot, LV_RADIUS_CIRCLE, 0);
  lv_obj_set_style_bg_color(dot, lv_color_hex(0x5C6770), 0);
  lv_obj_set_style_border_width(dot, 0, 0);
  lv_obj_set_style_pad_all(dot, 0, 0);
  lv_obj_clear_flag(dot, LV_OBJ_FLAG_SCROLLABLE);
  passTouch(dot);
  return dot;
}

static lv_obj_t *makeStatus(lv_obj_t *parent) {
  lv_obj_t *label = lv_label_create(parent);
  lv_obj_set_width(label, lv_pct(100));
  lv_label_set_long_mode(label, LV_LABEL_LONG_WRAP);
  lv_obj_set_style_text_color(label, lv_color_hex(0xE6B450), 0);
  lv_obj_set_style_pad_left(label, 6, 0);
  lv_obj_set_style_pad_right(label, 6, 0);
  lv_label_set_text(label, "");
  lv_obj_add_flag(label, LV_OBJ_FLAG_HIDDEN);
  passTouch(label);
  return label;
}

static void applyStatus(lv_obj_t *label) {
  if (label == nullptr) {
    return;
  }
  if (statusText[0] == '\0') {
    lv_label_set_text(label, "");
    lv_obj_add_flag(label, LV_OBJ_FLAG_HIDDEN);
  } else {
    lv_label_set_text(label, statusText);
    lv_obj_clear_flag(label, LV_OBJ_FLAG_HIDDEN);
  }
}

static void paintDot(lv_obj_t *dot) {
  if (dot == nullptr) {
    return;
  }
  lv_obj_set_style_bg_color(dot, lv_color_hex(online ? 0x3DDC97 : 0x5C6770), 0);
}

static void writePinDots(lv_obj_t *label) {
  if (label == nullptr) {
    return;
  }
  char shown[12];
  int pos = 0;
  for (int i = 0; i < 4; i++) {
    if (i > 0) {
      shown[pos++] = ' ';
    }
    shown[pos++] = i < pinLen ? '*' : '_';
  }
  shown[pos] = '\0';
  lv_label_set_text(label, shown);
}

static void updatePinDots() { writePinDots(pinDots); }

static void pinSubmit() {
  uint8_t diff = pinLen == 4 ? 0 : 1;
  for (int i = 0; i < 4; i++) {
    diff |= static_cast<uint8_t>(pinEntry[i] ^ pinExpect[i]);
  }
  pinLen = 0;
  memset(pinEntry, 0, sizeof(pinEntry));
  if (diff == 0) {
    locked = false;
    if (pinHint != nullptr) {
      lv_label_set_text(pinHint, "");
    }
    updatePinDots();
    lv_scr_load(scrContacts);
    return;
  }
  updatePinDots();
  if (pinHint != nullptr) {
    lv_label_set_text(pinHint, "Falsch");
  }
}

static void pinApply(int code) {
  if (!locked) {
    return;
  }
  if (code >= 0 && code <= 9) {
    if (pinLen < 4) {
      pinEntry[pinLen++] = static_cast<char>('0' + code);
      pinEntry[pinLen] = '\0';
      if (pinHint != nullptr) {
        lv_label_set_text(pinHint, "");
      }
      updatePinDots();
    }
    if (pinLen == 4) {
      pinSubmit();
    }
    return;
  }
  if (code == -1) {
    if (pinLen > 0) {
      pinLen--;
      pinEntry[pinLen] = '\0';
      updatePinDots();
    }
    return;
  }
  if (code == -3) {
    pinLen = 0;
    pinEntry[0] = '\0';
    if (pinHint != nullptr) {
      lv_label_set_text(pinHint, "");
    }
    updatePinDots();
    return;
  }
  if (code == -2 && pinLen == 4) {
    pinSubmit();
  }
}

static void pinChangeApply(int code);

static void onPinKey(lv_event_t *event) {
  if (lv_event_get_code(event) != LV_EVENT_CLICKED) {
    return;
  }
  int code = static_cast<int>(reinterpret_cast<intptr_t>(lv_event_get_user_data(event)));
  if (code == 10) {
    code = -3;
  } else if (code == 11) {
    code = -2;
  }
  if (pinChanging) {
    pinChangeApply(code);
  } else if (locked) {
    pinApply(code);
  }
}

static void addPinButton(lv_obj_t *parent, const char *text, int code) {
  lv_obj_t *btn = lv_btn_create(parent);
  lv_obj_set_height(btn, 32);
  lv_obj_set_flex_grow(btn, 1);
  lv_obj_add_event_cb(btn, onPinKey, LV_EVENT_CLICKED, reinterpret_cast<void *>(static_cast<intptr_t>(code)));
  lv_obj_t *label = lv_label_create(btn);
  lv_label_set_text(label, text);
  lv_obj_set_style_text_font(label, &font_de, 0);
  lv_obj_center(label);
  passTouch(label);
}

static void buildLockScreen() {
  scrLock = lv_obj_create(nullptr);
  styleScreen(scrLock);
  lv_obj_t *bar = lv_obj_create(scrLock);
  styleBar(bar);
  lv_obj_set_height(bar, 36);
  lv_obj_t *title = lv_label_create(bar);
  lv_label_set_text(title, "PIN");
  lv_obj_set_flex_grow(title, 1);
  lv_obj_set_style_text_font(title, &font_de, 0);
  passTouch(title);
  dotLock = makeDot(bar);
  pinDots = lv_label_create(scrLock);
  lv_obj_set_width(pinDots, lv_pct(100));
  lv_obj_set_style_text_align(pinDots, LV_TEXT_ALIGN_CENTER, 0);
  lv_obj_set_style_text_font(pinDots, &font_de, 0);
  lv_obj_set_style_pad_top(pinDots, 4, 0);
  passTouch(pinDots);
  pinHint = lv_label_create(scrLock);
  lv_obj_set_width(pinHint, lv_pct(100));
  lv_obj_set_height(pinHint, 18);
  lv_obj_set_style_text_align(pinHint, LV_TEXT_ALIGN_CENTER, 0);
  lv_obj_set_style_text_font(pinHint, &font_de, 0);
  lv_obj_set_style_text_color(pinHint, lv_color_hex(0xE6B450), 0);
  lv_label_set_text(pinHint, "");
  passTouch(pinHint);
  const char *labels[4][3] = {{"1", "2", "3"}, {"4", "5", "6"}, {"7", "8", "9"}, {"C", "0", "OK"}};
  const int codes[4][3] = {{1, 2, 3}, {4, 5, 6}, {7, 8, 9}, {10, 0, 11}};
  for (int row = 0; row < 4; row++) {
    lv_obj_t *line = lv_obj_create(scrLock);
    lv_obj_set_width(line, lv_pct(100));
    lv_obj_set_height(line, 36);
    lv_obj_set_style_bg_opa(line, LV_OPA_TRANSP, 0);
    lv_obj_set_style_border_width(line, 0, 0);
    lv_obj_set_style_pad_all(line, 2, 0);
    lv_obj_set_style_pad_column(line, 4, 0);
    lv_obj_set_style_radius(line, 0, 0);
    lv_obj_set_style_shadow_width(line, 0, 0);
    lv_obj_clear_flag(line, LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_set_flex_flow(line, LV_FLEX_FLOW_ROW);
    lv_obj_set_flex_align(line, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
    for (int col = 0; col < 3; col++) {
      addPinButton(line, labels[row][col], codes[row][col]);
    }
  }
  updatePinDots();
}

static void formatRemaining(char *dst, size_t cap, uint64_t bytes) {
  if (bytes >= 1048576ull) {
    uint32_t whole = static_cast<uint32_t>(bytes / 1048576ull);
    uint32_t frac = static_cast<uint32_t>((bytes % 1048576ull) * 10ull / 1048576ull);
    snprintf(dst, cap, "%u.%u MB", whole, frac);
  } else if (bytes >= 1024ull) {
    snprintf(dst, cap, "%u KB", static_cast<unsigned>(bytes / 1024ull));
  } else {
    snprintf(dst, cap, "%u B", static_cast<unsigned>(bytes));
  }
}

static void updateComposeLabel() {
  if (composeLabel == nullptr) {
    return;
  }
  if (composeLen == 0) {
    lv_label_set_text(composeLabel, "Nachricht");
    lv_obj_set_style_text_color(composeLabel, lv_color_hex(0x8B98A5), 0);
    return;
  }
  const char *shown = compose;
  if (composeLen > 26) {
    shown = compose + (composeLen - 26);
  }
  lv_label_set_text(composeLabel, shown);
  lv_obj_set_style_text_color(composeLabel, lv_color_hex(0xF4F7FB), 0);
}

static void onPlay(lv_event_t *event);

static void addBubble(const ChatLine &line) {
  lv_obj_t *row = lv_obj_create(msgCol);
  lv_obj_set_width(row, lv_pct(100));
  lv_obj_set_height(row, LV_SIZE_CONTENT);
  lv_obj_set_style_bg_opa(row, LV_OPA_TRANSP, 0);
  lv_obj_set_style_border_width(row, 0, 0);
  lv_obj_set_style_pad_all(row, 2, 0);
  lv_obj_set_style_shadow_width(row, 0, 0);
  lv_obj_set_style_radius(row, 0, 0);
  lv_obj_clear_flag(row, LV_OBJ_FLAG_SCROLLABLE);
  passTouch(row);
  lv_obj_set_flex_flow(row, LV_FLEX_FLOW_ROW);
  lv_obj_set_flex_align(row, line.outgoing ? LV_FLEX_ALIGN_END : LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_CENTER,
                        LV_FLEX_ALIGN_CENTER);

  if (line.voice) {
    int slot = bubbleCount;
    if (slot < 30) {
      strncpy(bubbleIds[slot], line.msgId, sizeof(bubbleIds[slot]) - 1);
      bubbleIds[slot][sizeof(bubbleIds[slot]) - 1] = '\0';
      bubbleCount++;
    }
    lv_obj_t *btn = lv_btn_create(row);
    lv_obj_set_width(btn, 168);
    lv_obj_set_height(btn, 36);
    lv_obj_set_style_bg_color(btn, lv_color_hex(line.outgoing ? 0x1A4F8B : 0x243140), 0);
    lv_obj_t *caption = lv_label_create(btn);
    lv_label_set_text(caption, line.text[0] ? line.text : "Sprache");
    lv_obj_set_style_text_font(caption, &font_de, 0);
    lv_obj_set_style_text_color(caption, lv_color_hex(0xF4F7FB), 0);
    lv_obj_center(caption);
    passTouch(caption);
    if (slot < 30) {
      lv_obj_add_event_cb(btn, onPlay, LV_EVENT_CLICKED, reinterpret_cast<void *>(static_cast<intptr_t>(slot)));
    }
    return;
  }

  lv_obj_t *bubble = lv_label_create(row);
  lv_label_set_text(bubble, line.text[0] ? line.text : " ");
  lv_obj_set_width(bubble, 210);
  lv_label_set_long_mode(bubble, LV_LABEL_LONG_WRAP);
  lv_obj_set_style_text_font(bubble, &font_de, 0);
  lv_obj_set_style_text_color(bubble, lv_color_hex(0xF4F7FB), 0);
  lv_obj_set_style_bg_opa(bubble, LV_OPA_COVER, 0);
  lv_obj_set_style_bg_color(bubble, lv_color_hex(line.outgoing ? 0x1A4F8B : 0x243140), 0);
  lv_obj_set_style_radius(bubble, 8, 0);
  lv_obj_set_style_pad_all(bubble, 4, 0);
  passTouch(bubble);
}

static void openChat(int index);

static void onContact(lv_event_t *event) {
  if (lv_event_get_code(event) != LV_EVENT_CLICKED) {
    return;
  }
  int index = static_cast<int>(reinterpret_cast<intptr_t>(lv_event_get_user_data(event)));
  openChat(index);
}

static void onBack(lv_event_t *event) {
  if (lv_event_get_code(event) != LV_EVENT_CLICKED) {
    return;
  }
  chatOpen = false;
  uiReloadContacts();
  lv_scr_load(scrContacts);
}

static void onSend(lv_event_t *event) {
  if (lv_event_get_code(event) == LV_EVENT_CLICKED) {
    sendReq = true;
  }
}

static void onMic(lv_event_t *event) {
  if (lv_event_get_code(event) == LV_EVENT_CLICKED) {
    micClick = true;
  }
}

static void onPlay(lv_event_t *event) {
  if (lv_event_get_code(event) != LV_EVENT_CLICKED) {
    return;
  }
  int index = static_cast<int>(reinterpret_cast<intptr_t>(lv_event_get_user_data(event)));
  if (index < 0 || index >= bubbleCount) {
    return;
  }
  strncpy(playId, bubbleIds[index], sizeof(playId) - 1);
  playId[sizeof(playId) - 1] = '\0';
  playClick = true;
}

static void rebuildContacts() {
  if (contactList == nullptr) {
    return;
  }
  contactCount = storageLoadContacts(contacts, 32);
  lv_obj_clean(contactList);
  if (contactCount == 0) {
    lv_list_add_btn(contactList, nullptr, "Keine Kontakte");
    return;
  }
  for (int i = 0; i < contactCount; i++) {
    char caption[96];
    snprintf(caption, sizeof(caption), "%s\n%s", contacts[i].name, otpPadReady(contacts[i].id) ? "bereit" : "Pad fehlt");
    lv_obj_t *btn = lv_list_add_btn(contactList, nullptr, caption);
    lv_obj_set_height(btn, 56);
    lv_obj_set_style_text_font(btn, &font_de, LV_PART_MAIN);
    uint32_t children = lv_obj_get_child_cnt(btn);
    for (uint32_t c = 0; c < children; c++) {
      lv_obj_t *child = lv_obj_get_child(btn, c);
      lv_obj_set_style_text_font(child, &font_de, 0);
      passTouch(child);
    }
    lv_obj_add_event_cb(btn, onContact, LV_EVENT_CLICKED, reinterpret_cast<void *>(static_cast<intptr_t>(i)));
  }
}

static void openChat(int index) {
  if (index < 0 || index >= contactCount) {
    return;
  }
  strncpy(openId, contacts[index].id, sizeof(openId) - 1);
  openId[sizeof(openId) - 1] = '\0';
  strncpy(openName, contacts[index].name, sizeof(openName) - 1);
  openName[sizeof(openName) - 1] = '\0';
  chatOpen = true;
  pollNow = true;
  if (nameLabel != nullptr) {
    lv_label_set_text(nameLabel, openName);
  }
  uiRefreshPad();
  uiRefreshChat();
  lv_scr_load(scrChat);
}

void uiRefreshChat() {
  if (msgCol == nullptr || !chatOpen) {
    return;
  }
  bubbleCount = 0;
  lv_obj_clean(msgCol);
  static ChatLine lines[30];
  int n = chatLoadLast(openId, lines, 30);
  if (n == 0) {
    lv_obj_t *empty = lv_label_create(msgCol);
    lv_label_set_text(empty, "Keine Nachrichten");
    lv_obj_set_style_text_color(empty, lv_color_hex(0x8B98A5), 0);
    passTouch(empty);
  } else {
    for (int i = 0; i < n; i++) {
      addBubble(lines[i]);
    }
  }
  lv_obj_update_layout(msgCol);
  lv_obj_scroll_to_y(msgCol, LV_COORD_MAX, LV_ANIM_OFF);
}

void uiRefreshPad() {
  if (padLabel == nullptr || !chatOpen) {
    return;
  }
  if (!otpPadReady(openId)) {
    lv_label_set_text(padLabel, "kein Pad");
    return;
  }
  char buf[24];
  formatRemaining(buf, sizeof(buf), otpTxRemaining(openId));
  lv_label_set_text(padLabel, buf);
}

void uiReloadContacts() { rebuildContacts(); }

static void setHint(lv_obj_t *label, const char *text) {
  if (label != nullptr) {
    lv_label_set_text(label, text != nullptr ? text : "");
  }
}

static void addBack(lv_obj_t *bar, lv_event_cb_t cb, const char *titleText, lv_obj_t **titleOut) {
  lv_obj_t *back = lv_btn_create(bar);
  lv_obj_set_size(back, 84, 34);
  lv_obj_add_event_cb(back, cb, LV_EVENT_CLICKED, nullptr);
  lv_obj_t *backLabel = lv_label_create(back);
  lv_label_set_text(backLabel, "Zurück");
  lv_obj_set_style_text_font(backLabel, &font_de, 0);
  lv_obj_center(backLabel);
  passTouch(backLabel);
  if (titleText == nullptr) {
    return;
  }
  lv_obj_t *title = lv_label_create(bar);
  lv_label_set_text(title, titleText);
  lv_obj_set_flex_grow(title, 1);
  lv_obj_set_style_text_font(title, &font_de, 0);
  lv_label_set_long_mode(title, LV_LABEL_LONG_DOT);
  passTouch(title);
  if (titleOut != nullptr) {
    *titleOut = title;
  }
}

static void addPinPad(lv_obj_t *parent) {
  const char *labels[4][3] = {{"1", "2", "3"}, {"4", "5", "6"}, {"7", "8", "9"}, {"C", "0", "OK"}};
  const int codes[4][3] = {{1, 2, 3}, {4, 5, 6}, {7, 8, 9}, {10, 0, 11}};
  for (int row = 0; row < 4; row++) {
    lv_obj_t *line = lv_obj_create(parent);
    lv_obj_set_width(line, lv_pct(100));
    lv_obj_set_height(line, 36);
    lv_obj_set_style_bg_opa(line, LV_OPA_TRANSP, 0);
    lv_obj_set_style_border_width(line, 0, 0);
    lv_obj_set_style_pad_all(line, 2, 0);
    lv_obj_set_style_pad_column(line, 4, 0);
    lv_obj_set_style_radius(line, 0, 0);
    lv_obj_set_style_shadow_width(line, 0, 0);
    lv_obj_clear_flag(line, LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_set_flex_flow(line, LV_FLEX_FLOW_ROW);
    lv_obj_set_flex_align(line, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
    for (int col = 0; col < 3; col++) {
      addPinButton(line, labels[row][col], codes[row][col]);
    }
  }
}

static void showFieldText(lv_obj_t *label, const char *value, const char *placeholder) {
  if (label == nullptr) {
    return;
  }
  if (value == nullptr || value[0] == '\0') {
    lv_label_set_text(label, placeholder);
    lv_obj_set_style_text_color(label, lv_color_hex(0x8B98A5), 0);
    return;
  }
  const char *shown = value;
  size_t n = strlen(value);
  if (n > 22) {
    shown = value + (n - 22);
  }
  lv_label_set_text(label, shown);
  lv_obj_set_style_text_color(label, lv_color_hex(0xF4F7FB), 0);
}

static void paintWifiFocus() {
  if (ssidField != nullptr) {
    lv_obj_set_style_border_width(ssidField, 2, 0);
    lv_obj_set_style_border_color(ssidField, lv_color_hex(editFocus == 0 ? 0x3D7EFF : 0x243140), 0);
  }
  if (passField != nullptr) {
    lv_obj_set_style_border_width(passField, 2, 0);
    lv_obj_set_style_border_color(passField, lv_color_hex(editFocus == 1 ? 0x3D7EFF : 0x243140), 0);
  }
  showFieldText(ssidValue, editSsid, "Name des Netzes");
  showFieldText(passValue, editPass, "Passwort");
}

static void pinChangeTitleText() {
  const char *text = "Aktuelle PIN";
  if (pinStep == 1) {
    text = "Neue PIN";
  } else if (pinStep == 2) {
    text = "Wiederholen";
  }
  if (pinChangeTitle != nullptr) {
    lv_label_set_text(pinChangeTitle, text);
  }
  writePinDots(pinChangeDots);
}

static void beginPinChange() {
  pinChanging = true;
  wifiEditing = false;
  pinStep = 0;
  pinLen = 0;
  pinEntry[0] = '\0';
  pinStage[0] = '\0';
  setHint(pinChangeHint, "");
  pinChangeTitleText();
  lv_scr_load(scrPinChange);
}

static void pinChangeFinish() {
  if (pinStep == 0) {
    uint8_t diff = 0;
    for (int i = 0; i < 4; i++) {
      diff |= static_cast<uint8_t>(pinEntry[i] ^ pinExpect[i]);
    }
    pinLen = 0;
    pinEntry[0] = '\0';
    if (diff != 0) {
      setHint(pinChangeHint, "Falsch");
      pinChangeTitleText();
      return;
    }
    pinStep = 1;
    setHint(pinChangeHint, "");
    pinChangeTitleText();
    return;
  }
  if (pinStep == 1) {
    memcpy(pinStage, pinEntry, sizeof(pinStage));
    pinStep = 2;
    pinLen = 0;
    pinEntry[0] = '\0';
    setHint(pinChangeHint, "");
    pinChangeTitleText();
    return;
  }
  uint8_t diff = 0;
  for (int i = 0; i < 4; i++) {
    diff |= static_cast<uint8_t>(pinEntry[i] ^ pinStage[i]);
  }
  pinLen = 0;
  pinEntry[0] = '\0';
  if (diff != 0) {
    pinStep = 1;
    memset(pinStage, 0, sizeof(pinStage));
    setHint(pinChangeHint, "Stimmt nicht");
    pinChangeTitleText();
    return;
  }
  if (!storageSavePin(pinStage)) {
    pinStep = 1;
    memset(pinStage, 0, sizeof(pinStage));
    setHint(pinChangeHint, "Speichern fehlgeschlagen");
    pinChangeTitleText();
    return;
  }
  uiSetExpectedPin(pinStage);
  memset(pinStage, 0, sizeof(pinStage));
  pinChanging = false;
  setHint(settingsHint, "PIN gespeichert");
  lv_scr_load(scrSettings);
}

static void pinChangeApply(int code) {
  if (!pinChanging) {
    return;
  }
  if (code >= 0 && code <= 9) {
    if (pinLen < 4) {
      pinEntry[pinLen++] = static_cast<char>('0' + code);
      pinEntry[pinLen] = '\0';
      setHint(pinChangeHint, "");
      writePinDots(pinChangeDots);
    }
    if (pinLen == 4) {
      pinChangeFinish();
    }
    return;
  }
  if (code == -1) {
    if (pinLen > 0) {
      pinLen--;
      pinEntry[pinLen] = '\0';
      writePinDots(pinChangeDots);
    }
    return;
  }
  if (code == -3) {
    pinLen = 0;
    pinEntry[0] = '\0';
    setHint(pinChangeHint, "");
    writePinDots(pinChangeDots);
    return;
  }
  if (code == -2 && pinLen == 4) {
    pinChangeFinish();
  }
}

static void onWifiOpen(lv_event_t *event);
static void onWifiDelete(lv_event_t *event);

static void rebuildWifiRows() {
  if (wifiList == nullptr) {
    return;
  }
  lv_obj_clean(wifiList);
  savedWifiCount = storageLoadWifi(savedWifi, WIFI_MAX);
  if (savedWifiCount == 0) {
    lv_obj_t *empty = lv_label_create(wifiList);
    lv_label_set_text(empty, "Keine Netze");
    lv_obj_set_style_text_font(empty, &font_de, 0);
    lv_obj_set_style_text_color(empty, lv_color_hex(0x8B98A5), 0);
    passTouch(empty);
    return;
  }
  for (int i = 0; i < savedWifiCount; i++) {
    lv_obj_t *row = lv_obj_create(wifiList);
    lv_obj_set_width(row, lv_pct(100));
    lv_obj_set_height(row, 44);
    lv_obj_set_style_bg_opa(row, LV_OPA_TRANSP, 0);
    lv_obj_set_style_border_width(row, 0, 0);
    lv_obj_set_style_pad_all(row, 2, 0);
    lv_obj_set_style_radius(row, 0, 0);
    lv_obj_set_style_shadow_width(row, 0, 0);
    lv_obj_clear_flag(row, LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_set_flex_flow(row, LV_FLEX_FLOW_ROW);
    lv_obj_set_flex_align(row, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);

    lv_obj_t *name = lv_btn_create(row);
    lv_obj_set_height(name, 40);
    lv_obj_set_flex_grow(name, 1);
    lv_obj_add_event_cb(name, onWifiOpen, LV_EVENT_CLICKED, reinterpret_cast<void *>(static_cast<intptr_t>(i)));
    lv_obj_t *lab = lv_label_create(name);
    lv_label_set_text(lab, savedWifi[i].ssid);
    lv_obj_set_width(lab, 170);
    lv_label_set_long_mode(lab, LV_LABEL_LONG_DOT);
    lv_obj_set_style_text_font(lab, &font_de, 0);
    lv_obj_center(lab);
    passTouch(lab);

    lv_obj_t *del = lv_btn_create(row);
    lv_obj_set_size(del, 48, 40);
    lv_obj_add_event_cb(del, onWifiDelete, LV_EVENT_CLICKED, reinterpret_cast<void *>(static_cast<intptr_t>(i)));
    lv_obj_t *mark = lv_label_create(del);
    lv_label_set_text(mark, "X");
    lv_obj_set_style_text_font(mark, &font_de, 0);
    lv_obj_center(mark);
    passTouch(mark);
  }
}

static void asyncReloadWifi(void *unused) {
  (void)unused;
  rebuildWifiRows();
}

static void openWifiEdit(int index) {
  wifiEditing = true;
  pinChanging = false;
  editIndex = index;
  editFocus = 0;
  editSsid[0] = '\0';
  editPass[0] = '\0';
  if (index >= 0 && index < savedWifiCount) {
    strncpy(editSsid, savedWifi[index].ssid, sizeof(editSsid) - 1);
    editSsid[sizeof(editSsid) - 1] = '\0';
    strncpy(editPass, savedWifi[index].pass, sizeof(editPass) - 1);
    editPass[sizeof(editPass) - 1] = '\0';
  }
  setHint(wifiHint, "");
  setHint(editHint, "");
  paintWifiFocus();
  lv_scr_load(scrWifiEdit);
}

static void saveWifiEdit() {
  char ssid[64];
  strncpy(ssid, editSsid, sizeof(ssid) - 1);
  ssid[sizeof(ssid) - 1] = '\0';
  char *start = ssid;
  while (*start == ' ') {
    start++;
  }
  if (start != ssid) {
    memmove(ssid, start, strlen(start) + 1);
  }
  size_t n = strlen(ssid);
  while (n > 0 && ssid[n - 1] == ' ') {
    ssid[--n] = '\0';
  }
  if (ssid[0] == '\0') {
    setHint(editHint, "SSID fehlt");
    return;
  }
  if (strlen(ssid) > 32 || strlen(editPass) > 63) {
    setHint(editHint, "Zu lang");
    return;
  }
  WifiNet next[WIFI_MAX];
  int count = 0;
  bool replaced = false;
  for (int i = 0; i < savedWifiCount; i++) {
    if (i == editIndex || strcmp(savedWifi[i].ssid, ssid) == 0) {
      if (!replaced) {
        memset(&next[count], 0, sizeof(next[count]));
        strncpy(next[count].ssid, ssid, sizeof(next[count].ssid) - 1);
        strncpy(next[count].pass, editPass, sizeof(next[count].pass) - 1);
        count++;
        replaced = true;
      }
      continue;
    }
    next[count++] = savedWifi[i];
  }
  if (!replaced) {
    if (count >= WIFI_MAX) {
      setHint(editHint, "Liste voll");
      return;
    }
    memset(&next[count], 0, sizeof(next[count]));
    strncpy(next[count].ssid, ssid, sizeof(next[count].ssid) - 1);
    strncpy(next[count].pass, editPass, sizeof(next[count].pass) - 1);
    count++;
  }
  if (!storageSaveWifi(next, count)) {
    setHint(editHint, "Speichern fehlgeschlagen");
    return;
  }
  wifiChanged = true;
  wifiEditing = false;
  setHint(wifiHint, "Gespeichert");
  rebuildWifiRows();
  lv_scr_load(scrWifi);
}

static void typeWifi(uint8_t key) {
  char *dst = editFocus == 0 ? editSsid : editPass;
  size_t cap = editFocus == 0 ? sizeof(editSsid) : sizeof(editPass);
  size_t limit = editFocus == 0 ? 32 : 63;
  size_t len = strlen(dst);
  if (key == 8 || key == 127) {
    if (len > 0) {
      dst[len - 1] = '\0';
    }
  } else if (key == '\n' || key == '\r') {
    if (editFocus == 0) {
      editFocus = 1;
    } else {
      saveWifiEdit();
      return;
    }
  } else if (key >= 32 && key <= 126 && len < limit && len + 1 < cap) {
    dst[len] = static_cast<char>(key);
    dst[len + 1] = '\0';
  }
  paintWifiFocus();
}

static void onWifiDelete(lv_event_t *event) {
  if (lv_event_get_code(event) != LV_EVENT_CLICKED) {
    return;
  }
  int index = static_cast<int>(reinterpret_cast<intptr_t>(lv_event_get_user_data(event)));
  if (index < 0 || index >= savedWifiCount) {
    return;
  }
  WifiNet next[WIFI_MAX];
  int count = 0;
  for (int i = 0; i < savedWifiCount; i++) {
    if (i != index) {
      next[count++] = savedWifi[i];
    }
  }
  if (!storageSaveWifi(next, count)) {
    setHint(wifiHint, "Speichern fehlgeschlagen");
    return;
  }
  wifiChanged = true;
  setHint(wifiHint, "Gelöscht");
  lv_async_call(asyncReloadWifi, nullptr);
}

static void onWifiOpen(lv_event_t *event) {
  if (lv_event_get_code(event) != LV_EVENT_CLICKED) {
    return;
  }
  int index = static_cast<int>(reinterpret_cast<intptr_t>(lv_event_get_user_data(event)));
  openWifiEdit(index);
}

static void onWifiFocus(lv_event_t *event) {
  if (lv_event_get_code(event) != LV_EVENT_CLICKED) {
    return;
  }
  editFocus = static_cast<int>(reinterpret_cast<intptr_t>(lv_event_get_user_data(event)));
  paintWifiFocus();
}

static void onSettingsBack(lv_event_t *event) {
  if (lv_event_get_code(event) != LV_EVENT_CLICKED) {
    return;
  }
  pinChanging = false;
  wifiEditing = false;
  lv_scr_load(scrContacts);
}

static void onWifiBack(lv_event_t *event) {
  if (lv_event_get_code(event) != LV_EVENT_CLICKED) {
    return;
  }
  wifiEditing = false;
  lv_scr_load(scrSettings);
}

static void onEditBack(lv_event_t *event) {
  if (lv_event_get_code(event) != LV_EVENT_CLICKED) {
    return;
  }
  wifiEditing = false;
  rebuildWifiRows();
  lv_scr_load(scrWifi);
}

static void onPinBack(lv_event_t *event) {
  if (lv_event_get_code(event) != LV_EVENT_CLICKED) {
    return;
  }
  pinChanging = false;
  pinLen = 0;
  pinEntry[0] = '\0';
  memset(pinStage, 0, sizeof(pinStage));
  lv_scr_load(scrSettings);
}

static void onOpenWifi(lv_event_t *event) {
  if (lv_event_get_code(event) != LV_EVENT_CLICKED) {
    return;
  }
  wifiEditing = false;
  setHint(wifiHint, "");
  rebuildWifiRows();
  lv_scr_load(scrWifi);
}

static void applyVoiceMode() {
  if (voiceBtnLabel != nullptr) {
    lv_label_set_text(voiceBtnLabel, voiceOn ? "Voice: Ein" : "Voice: Aus");
  }
  if (micBtn != nullptr) {
    if (voiceOn) {
      lv_obj_clear_flag(micBtn, LV_OBJ_FLAG_HIDDEN);
    } else {
      lv_obj_add_flag(micBtn, LV_OBJ_FLAG_HIDDEN);
    }
  }
}

static void onToggleVoice(lv_event_t *event) {
  if (lv_event_get_code(event) != LV_EVENT_CLICKED) {
    return;
  }
  bool next = !voiceOn;
  if (!storageSaveVoice(next)) {
    setHint(settingsHint, "Speichern fehlgeschlagen");
    return;
  }
  voiceOn = next;
  applyVoiceMode();
  setHint(settingsHint, next ? "Voice ein" : "Voice aus");
}

static void onOpenPin(lv_event_t *event) {
  if (lv_event_get_code(event) != LV_EVENT_CLICKED) {
    return;
  }
  beginPinChange();
}

static void onOpenSettings(lv_event_t *event) {
  if (lv_event_get_code(event) != LV_EVENT_CLICKED) {
    return;
  }
  setHint(settingsHint, "");
  lv_scr_load(scrSettings);
}

static void onWifiNew(lv_event_t *event) {
  if (lv_event_get_code(event) != LV_EVENT_CLICKED) {
    return;
  }
  if (savedWifiCount >= WIFI_MAX) {
    setHint(wifiHint, "Liste voll");
    return;
  }
  openWifiEdit(-1);
}

static void onWifiSave(lv_event_t *event) {
  if (lv_event_get_code(event) != LV_EVENT_CLICKED) {
    return;
  }
  saveWifiEdit();
}

static lv_obj_t *wideButton(lv_obj_t *parent, const char *text, lv_event_cb_t cb) {
  lv_obj_t *btn = lv_btn_create(parent);
  lv_obj_set_width(btn, lv_pct(100));
  lv_obj_set_height(btn, 42);
  lv_obj_add_event_cb(btn, cb, LV_EVENT_CLICKED, nullptr);
  lv_obj_t *label = lv_label_create(btn);
  lv_label_set_text(label, text);
  lv_obj_set_style_text_font(label, &font_de, 0);
  lv_obj_center(label);
  passTouch(label);
  return btn;
}

static lv_obj_t *fieldButton(lv_obj_t *parent, int focus, lv_obj_t **valueOut) {
  lv_obj_t *btn = lv_btn_create(parent);
  lv_obj_set_width(btn, lv_pct(100));
  lv_obj_set_height(btn, 36);
  lv_obj_set_style_bg_color(btn, lv_color_hex(0x17202A), 0);
  lv_obj_add_event_cb(btn, onWifiFocus, LV_EVENT_CLICKED, reinterpret_cast<void *>(static_cast<intptr_t>(focus)));
  lv_obj_t *label = lv_label_create(btn);
  lv_obj_set_width(label, 280);
  lv_label_set_long_mode(label, LV_LABEL_LONG_CLIP);
  lv_obj_set_style_text_font(label, &font_de, 0);
  lv_obj_align(label, LV_ALIGN_LEFT_MID, 8, 0);
  passTouch(label);
  if (valueOut != nullptr) {
    *valueOut = label;
  }
  return btn;
}

static void caption(lv_obj_t *parent, const char *text) {
  lv_obj_t *label = lv_label_create(parent);
  lv_label_set_text(label, text);
  lv_obj_set_width(label, lv_pct(100));
  lv_obj_set_style_text_font(label, &font_de, 0);
  lv_obj_set_style_pad_left(label, 8, 0);
  lv_obj_set_style_pad_top(label, 4, 0);
  passTouch(label);
}

static void buildSettings() {
  scrSettings = lv_obj_create(nullptr);
  styleScreen(scrSettings);
  lv_obj_t *bar = lv_obj_create(scrSettings);
  styleBar(bar);
  addBack(bar, onSettingsBack, "Einstellungen", nullptr);
  settingsHint = lv_label_create(scrSettings);
  lv_obj_set_width(settingsHint, lv_pct(100));
  lv_obj_set_style_text_align(settingsHint, LV_TEXT_ALIGN_CENTER, 0);
  lv_obj_set_style_text_font(settingsHint, &font_de, 0);
  lv_obj_set_style_text_color(settingsHint, lv_color_hex(0xE6B450), 0);
  lv_obj_set_style_pad_top(settingsHint, 8, 0);
  lv_label_set_text(settingsHint, "");
  passTouch(settingsHint);
  lv_obj_t *pad = lv_obj_create(scrSettings);
  lv_obj_set_width(pad, lv_pct(100));
  lv_obj_set_height(pad, LV_SIZE_CONTENT);
  lv_obj_set_style_bg_opa(pad, LV_OPA_TRANSP, 0);
  lv_obj_set_style_border_width(pad, 0, 0);
  lv_obj_set_style_pad_all(pad, 8, 0);
  lv_obj_set_style_pad_row(pad, 8, 0);
  lv_obj_set_style_radius(pad, 0, 0);
  lv_obj_set_style_shadow_width(pad, 0, 0);
  lv_obj_clear_flag(pad, LV_OBJ_FLAG_SCROLLABLE);
  lv_obj_set_flex_flow(pad, LV_FLEX_FLOW_COLUMN);
  wideButton(pad, "WLAN", onOpenWifi);
  lv_obj_t *voiceBtn = wideButton(pad, "Voice: Aus", onToggleVoice);
  voiceBtnLabel = lv_obj_get_child(voiceBtn, 0);
  applyVoiceMode();
  wideButton(pad, "PIN ändern", onOpenPin);

  scrWifi = lv_obj_create(nullptr);
  styleScreen(scrWifi);
  lv_obj_t *wifiBar = lv_obj_create(scrWifi);
  styleBar(wifiBar);
  addBack(wifiBar, onWifiBack, "WLAN", nullptr);
  wifiList = lv_obj_create(scrWifi);
  lv_obj_set_width(wifiList, lv_pct(100));
  lv_obj_set_flex_grow(wifiList, 1);
  lv_obj_set_flex_flow(wifiList, LV_FLEX_FLOW_COLUMN);
  lv_obj_set_style_bg_opa(wifiList, LV_OPA_TRANSP, 0);
  lv_obj_set_style_border_width(wifiList, 0, 0);
  lv_obj_set_style_pad_all(wifiList, 2, 0);
  lv_obj_set_style_radius(wifiList, 0, 0);
  lv_obj_set_style_shadow_width(wifiList, 0, 0);
  lv_obj_set_scrollbar_mode(wifiList, LV_SCROLLBAR_MODE_AUTO);
  lv_obj_set_scroll_dir(wifiList, LV_DIR_VER);
  wifiHint = lv_label_create(scrWifi);
  lv_obj_set_width(wifiHint, lv_pct(100));
  lv_obj_set_style_text_align(wifiHint, LV_TEXT_ALIGN_CENTER, 0);
  lv_obj_set_style_text_font(wifiHint, &font_de, 0);
  lv_obj_set_style_text_color(wifiHint, lv_color_hex(0xE6B450), 0);
  lv_label_set_text(wifiHint, "");
  passTouch(wifiHint);
  wideButton(scrWifi, "Neu", onWifiNew);

  scrWifiEdit = lv_obj_create(nullptr);
  styleScreen(scrWifiEdit);
  lv_obj_t *editBar = lv_obj_create(scrWifiEdit);
  styleBar(editBar);
  addBack(editBar, onEditBack, "Netz", nullptr);
  caption(scrWifiEdit, "SSID");
  ssidField = fieldButton(scrWifiEdit, 0, &ssidValue);
  caption(scrWifiEdit, "Passwort");
  passField = fieldButton(scrWifiEdit, 1, &passValue);
  editHint = lv_label_create(scrWifiEdit);
  lv_obj_set_width(editHint, lv_pct(100));
  lv_obj_set_style_text_align(editHint, LV_TEXT_ALIGN_CENTER, 0);
  lv_obj_set_style_text_font(editHint, &font_de, 0);
  lv_obj_set_style_text_color(editHint, lv_color_hex(0xE6B450), 0);
  lv_label_set_text(editHint, "");
  passTouch(editHint);
  wideButton(scrWifiEdit, "Speichern", onWifiSave);

  scrPinChange = lv_obj_create(nullptr);
  styleScreen(scrPinChange);
  lv_obj_t *pinBar = lv_obj_create(scrPinChange);
  styleBar(pinBar);
  lv_obj_set_height(pinBar, 36);
  addBack(pinBar, onPinBack, "Aktuelle PIN", &pinChangeTitle);
  pinChangeDots = lv_label_create(scrPinChange);
  lv_obj_set_width(pinChangeDots, lv_pct(100));
  lv_obj_set_style_text_align(pinChangeDots, LV_TEXT_ALIGN_CENTER, 0);
  lv_obj_set_style_text_font(pinChangeDots, &font_de, 0);
  passTouch(pinChangeDots);
  pinChangeHint = lv_label_create(scrPinChange);
  lv_obj_set_width(pinChangeHint, lv_pct(100));
  lv_obj_set_height(pinChangeHint, 18);
  lv_obj_set_style_text_align(pinChangeHint, LV_TEXT_ALIGN_CENTER, 0);
  lv_obj_set_style_text_font(pinChangeHint, &font_de, 0);
  lv_obj_set_style_text_color(pinChangeHint, lv_color_hex(0xE6B450), 0);
  lv_label_set_text(pinChangeHint, "");
  passTouch(pinChangeHint);
  addPinPad(scrPinChange);
}

void uiSetExpectedPin(const char *pin) {
  if (pin != nullptr && strlen(pin) == 4) {
    strncpy(pinExpect, pin, sizeof(pinExpect) - 1);
    pinExpect[sizeof(pinExpect) - 1] = '\0';
    return;
  }
  strncpy(pinExpect, "7777", sizeof(pinExpect));
}

bool uiLocked() { return locked; }

void uiSetVoice(bool on) {
  voiceOn = on;
  applyVoiceMode();
}

bool uiVoiceEnabled() { return voiceOn; }

void uiInit(bool ready, const char *error) {
  chatOpen = false;
  composeLen = 0;
  compose[0] = '\0';
  statusText[0] = '\0';
  if (!ready) {
    lv_obj_t *scr = lv_obj_create(nullptr);
    styleScreen(scr);
    lv_obj_t *label = lv_label_create(scr);
    lv_label_set_long_mode(label, LV_LABEL_LONG_WRAP);
    lv_obj_set_width(label, 300);
    lv_label_set_text(label, error != nullptr ? error : "Start fehlgeschlagen");
    lv_obj_set_style_text_font(label, &font_de, 0);
    lv_obj_center(label);
    lv_scr_load(scr);
    return;
  }

  scrContacts = lv_obj_create(nullptr);
  styleScreen(scrContacts);
  lv_obj_t *bar = lv_obj_create(scrContacts);
  styleBar(bar);
  lv_obj_t *title = lv_label_create(bar);
  lv_label_set_text(title, "Kontakte");
  lv_obj_set_flex_grow(title, 1);
  lv_obj_set_style_text_font(title, &font_de, 0);
  passTouch(title);
  lv_obj_t *settingsBtn = lv_btn_create(bar);
  lv_obj_set_size(settingsBtn, 76, 34);
  lv_obj_add_event_cb(settingsBtn, onOpenSettings, LV_EVENT_CLICKED, nullptr);
  lv_obj_t *settingsLabel = lv_label_create(settingsBtn);
  lv_label_set_text(settingsLabel, "Einst.");
  lv_obj_set_style_text_font(settingsLabel, &font_de, 0);
  lv_obj_center(settingsLabel);
  passTouch(settingsLabel);
  dotContacts = makeDot(bar);
  statusContacts = makeStatus(scrContacts);
  contactList = lv_list_create(scrContacts);
  lv_obj_set_width(contactList, lv_pct(100));
  lv_obj_set_flex_grow(contactList, 1);
  lv_obj_set_scroll_dir(contactList, LV_DIR_VER);
  lv_obj_set_style_text_font(contactList, &font_de, LV_PART_MAIN);
  lv_obj_set_style_text_font(contactList, &font_de, LV_PART_ITEMS);
  rebuildContacts();

  scrChat = lv_obj_create(nullptr);
  styleScreen(scrChat);
  lv_obj_t *chatBar = lv_obj_create(scrChat);
  styleBar(chatBar);
  lv_obj_t *back = lv_btn_create(chatBar);
  lv_obj_set_size(back, 84, 34);
  lv_obj_add_event_cb(back, onBack, LV_EVENT_CLICKED, nullptr);
  lv_obj_t *backLabel = lv_label_create(back);
  lv_label_set_text(backLabel, "Zurück");
  lv_obj_set_style_text_font(backLabel, &font_de, 0);
  lv_obj_center(backLabel);
  passTouch(backLabel);
  nameLabel = lv_label_create(chatBar);
  lv_label_set_text(nameLabel, "");
  lv_obj_set_flex_grow(nameLabel, 1);
  lv_obj_set_style_text_font(nameLabel, &font_de, 0);
  lv_label_set_long_mode(nameLabel, LV_LABEL_LONG_DOT);
  passTouch(nameLabel);
  dotChat = makeDot(chatBar);
  padLabel = lv_label_create(chatBar);
  lv_label_set_text(padLabel, "");
  lv_obj_set_style_text_font(padLabel, &font_de, 0);
  passTouch(padLabel);
  statusChat = makeStatus(scrChat);
  msgCol = lv_obj_create(scrChat);
  lv_obj_set_width(msgCol, lv_pct(100));
  lv_obj_set_flex_grow(msgCol, 1);
  lv_obj_set_flex_flow(msgCol, LV_FLEX_FLOW_COLUMN);
  lv_obj_set_style_bg_opa(msgCol, LV_OPA_TRANSP, 0);
  lv_obj_set_style_border_width(msgCol, 0, 0);
  lv_obj_set_style_pad_all(msgCol, 2, 0);
  lv_obj_set_style_radius(msgCol, 0, 0);
  lv_obj_set_style_shadow_width(msgCol, 0, 0);
  lv_obj_set_scrollbar_mode(msgCol, LV_SCROLLBAR_MODE_AUTO);
  lv_obj_set_scroll_dir(msgCol, LV_DIR_VER);

  lv_obj_t *composeBar = lv_obj_create(scrChat);
  lv_obj_set_width(composeBar, lv_pct(100));
  lv_obj_set_height(composeBar, 46);
  lv_obj_set_style_bg_color(composeBar, lv_color_hex(0x17202A), 0);
  lv_obj_set_style_bg_opa(composeBar, LV_OPA_COVER, 0);
  lv_obj_set_style_border_width(composeBar, 0, 0);
  lv_obj_set_style_radius(composeBar, 0, 0);
  lv_obj_set_style_pad_all(composeBar, 4, 0);
  lv_obj_set_style_shadow_width(composeBar, 0, 0);
  lv_obj_clear_flag(composeBar, LV_OBJ_FLAG_SCROLLABLE);
  lv_obj_set_flex_flow(composeBar, LV_FLEX_FLOW_ROW);
  lv_obj_set_flex_align(composeBar, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
  composeLabel = lv_label_create(composeBar);
  lv_obj_set_flex_grow(composeLabel, 1);
  lv_label_set_long_mode(composeLabel, LV_LABEL_LONG_CLIP);
  lv_obj_set_style_text_font(composeLabel, &font_de, 0);
  passTouch(composeLabel);
  updateComposeLabel();
  micBtn = lv_btn_create(composeBar);
  lv_obj_set_size(micBtn, 86, 36);
  lv_obj_add_event_cb(micBtn, onMic, LV_EVENT_CLICKED, nullptr);
  micLabel = lv_label_create(micBtn);
  lv_label_set_text(micLabel, "Sprache");
  lv_obj_set_style_text_font(micLabel, &font_de, 0);
  lv_obj_center(micLabel);
  passTouch(micLabel);
  applyVoiceMode();
  lv_obj_t *send = lv_btn_create(composeBar);
  lv_obj_set_size(send, 84, 36);
  lv_obj_add_event_cb(send, onSend, LV_EVENT_CLICKED, nullptr);
  lv_obj_t *sendLabel = lv_label_create(send);
  lv_label_set_text(sendLabel, "Senden");
  lv_obj_set_style_text_font(sendLabel, &font_de, 0);
  lv_obj_center(sendLabel);
  passTouch(sendLabel);

  applyStatus(statusContacts);
  applyStatus(statusChat);
  paintDot(dotContacts);
  paintDot(dotChat);
  buildSettings();
  buildLockScreen();
  paintDot(dotLock);
  locked = true;
  pinLen = 0;
  pinEntry[0] = '\0';
  updatePinDots();
  lv_scr_load(scrLock);
}

void uiSetStatus(const char *text) {
  if (text == nullptr) {
    text = "";
  }
  strncpy(statusText, text, sizeof(statusText) - 1);
  statusText[sizeof(statusText) - 1] = '\0';
  applyStatus(statusContacts);
  applyStatus(statusChat);
}

void uiSetOnline(bool isOnline) {
  online = isOnline;
  paintDot(dotContacts);
  paintDot(dotChat);
  paintDot(dotLock);
}

bool uiChatOpen() { return chatOpen; }

const char *uiOpenContact() { return chatOpen ? openId : nullptr; }

bool uiPollRequested() { return pollNow; }

void uiClearPoll() { pollNow = false; }

bool uiConsumeSend() {
  if (!sendReq) {
    return false;
  }
  sendReq = false;
  return chatOpen && composeLen > 0;
}

const char *uiCompose() { return compose; }

uint16_t uiComposeLen() { return composeLen; }

void uiClearCompose() {
  composeLen = 0;
  compose[0] = '\0';
  updateComposeLabel();
}

bool uiConsumeMic() {
  if (!micClick) {
    return false;
  }
  micClick = false;
  return chatOpen && voiceOn;
}

void uiSetMicRecording(bool recording) {
  if (micLabel != nullptr) {
    lv_label_set_text(micLabel, recording ? "Stop" : "Sprache");
  }
}

bool uiConsumePlay(char *msgId, size_t cap) {
  if (!playClick || msgId == nullptr || cap == 0) {
    return false;
  }
  playClick = false;
  strncpy(msgId, playId, cap - 1);
  msgId[cap - 1] = '\0';
  playId[0] = '\0';
  return msgId[0] != '\0';
}

void uiOnKeys(const uint8_t *keys, int count) {
  if (keys == nullptr || count <= 0) {
    return;
  }
  if (locked || pinChanging) {
    for (int i = 0; i < count; i++) {
      uint8_t key = keys[i];
      int code = -100;
      if (key >= '0' && key <= '9') {
        code = key - '0';
      } else if (key == 8 || key == 127) {
        code = -1;
      } else if (key == '\n' || key == '\r') {
        code = -2;
      }
      if (code == -100) {
        continue;
      }
      if (locked) {
        pinApply(code);
      } else {
        pinChangeApply(code);
      }
    }
    return;
  }
  if (wifiEditing) {
    for (int i = 0; i < count; i++) {
      typeWifi(keys[i]);
    }
    return;
  }
  if (!chatOpen) {
    return;
  }
  bool changed = false;
  for (int i = 0; i < count; i++) {
    uint8_t key = keys[i];
    if (key == '\n' || key == '\r') {
      sendReq = true;
    } else if (key == 8 || key == 127) {
      if (composeLen > 0) {
        composeLen--;
        compose[composeLen] = '\0';
        changed = true;
      }
    } else if (key >= 32 && key <= 126 && composeLen < OTP_MAX_TEXT) {
      compose[composeLen++] = static_cast<char>(key);
      compose[composeLen] = '\0';
      changed = true;
    }
  }
  if (changed) {
    updateComposeLabel();
  }
}

bool uiConsumeWifiChanged() {
  if (!wifiChanged) {
    return false;
  }
  wifiChanged = false;
  return true;
}
