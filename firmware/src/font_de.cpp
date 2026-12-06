#include "font_de.h"

#include <string.h>

// 8x11, one byte per row, high bit is the left pixel.
// Umlauts sit on top of a small letter so German text from the peer is visible.
// ASCII comes from the Montserrat fallback.

static const uint8_t kAe[11] = {
    0b01010000, 0b01010000, 0b00000000, 0b00100000, 0b01010000, 0b10001000,
    0b11111000, 0b10001000, 0b10001000, 0b00000000, 0b00000000,
};
static const uint8_t kOe[11] = {
    0b01010000, 0b01010000, 0b00000000, 0b01110000, 0b10001000, 0b10001000,
    0b10001000, 0b10001000, 0b01110000, 0b00000000, 0b00000000,
};
static const uint8_t kUe[11] = {
    0b01010000, 0b01010000, 0b00000000, 0b10001000, 0b10001000, 0b10001000,
    0b10001000, 0b10001000, 0b01111000, 0b00000000, 0b00000000,
};
static const uint8_t kae[11] = {
    0b01010000, 0b01010000, 0b00000000, 0b01110000, 0b00001000, 0b01111000,
    0b10001000, 0b10001000, 0b01111000, 0b00000000, 0b00000000,
};
static const uint8_t koe[11] = {
    0b01010000, 0b01010000, 0b00000000, 0b01110000, 0b10001000, 0b10001000,
    0b10001000, 0b10001000, 0b01110000, 0b00000000, 0b00000000,
};
static const uint8_t kue[11] = {
    0b01010000, 0b01010000, 0b00000000, 0b10001000, 0b10001000, 0b10001000,
    0b10001000, 0b10001000, 0b01110000, 0b00000000, 0b00000000,
};
static const uint8_t kss[11] = {
    0b01100000, 0b10010000, 0b10010000, 0b01100000, 0b01010000, 0b10001000,
    0b10001000, 0b10001000, 0b01110000, 0b00000000, 0b00000000,
};

extern "C" {
lv_font_t font_de;
}

static const uint8_t *glyphBitmap(uint32_t letter) {
  switch (letter) {
    case 0xC4:
      return kAe;
    case 0xD6:
      return kOe;
    case 0xDC:
      return kUe;
    case 0xE4:
      return kae;
    case 0xF6:
      return koe;
    case 0xFC:
      return kue;
    case 0xDF:
      return kss;
    default:
      return nullptr;
  }
}

extern "C" bool fontGetDsc(const lv_font_t *font, lv_font_glyph_dsc_t *dsc, uint32_t letter,
                           uint32_t letter_next) {
  (void)letter_next;
  if (glyphBitmap(letter) == nullptr) {
    return false;
  }
  dsc->resolved_font = font;
  dsc->adv_w = 9;
  dsc->box_w = 8;
  dsc->box_h = 11;
  dsc->ofs_x = 0;
  dsc->ofs_y = 0;
  dsc->bpp = 1;
  dsc->is_placeholder = 0;
  return true;
}

extern "C" const uint8_t *fontGetBitmap(const lv_font_t *font, uint32_t letter) {
  (void)font;
  return glyphBitmap(letter);
}

void fontDeInit() {
  memset(&font_de, 0, sizeof(font_de));
  font_de.get_glyph_dsc = fontGetDsc;
  font_de.get_glyph_bitmap = fontGetBitmap;
  font_de.line_height = lv_font_montserrat_14.line_height;
  font_de.base_line = lv_font_montserrat_14.base_line;
  font_de.subpx = LV_FONT_SUBPX_NONE;
  font_de.underline_position = lv_font_montserrat_14.underline_position;
  font_de.underline_thickness = lv_font_montserrat_14.underline_thickness;
  font_de.fallback = &lv_font_montserrat_14;
  font_de.user_data = nullptr;
}
