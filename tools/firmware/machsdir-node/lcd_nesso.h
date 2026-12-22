// Copyright (c) 2026 Joachim Sicker – machsdir.io · MIT-Lizenz (siehe LICENSE) · Hinweis auf machsdir.io bei Weitergabe bitte erhalten
// Arduino Nesso N1: Farbdisplay ST7789 (1,14", 240×135 quer) ohne Fremdbibliothek – gleiche Schnittstelle wie oled.h
// (6 Zeilen à 20 Zeichen, Kopfzeile farbig, Großschrift für den Einrichtungscode). Neu gezeichnet werden nur Zeilen,
// die sich geändert haben – kein Flackern. Teilt sich den SPI-Bus mit dem LoRa-Chip (eigene CS-Leitungen).
#pragma once
#include <Arduino.h>
#include <SPI.h>
#include "font6x10.h"
#include "nesso.h"

class Oled {
 public:
  bool startDark = false;  // 1.18.27: Messrunde aus dem Tiefschlaf – Display beim Start gar nicht erst einschalten
  bool begin(int, int, int, uint8_t = 0) {
    Wire.beginTransmission(board::E1);
    ok_ = Wire.endTransmission() == 0;  // ohne Expander kein Display (z. B. anderes C6-Board)
    if (!ok_) return false;
    pinMode(board::LORA_NSS, OUTPUT);
    digitalWrite(board::LORA_NSS, HIGH);  // LoRa-Chip nicht ansprechen
    pinMode(board::LCD_CS, OUTPUT);
    digitalWrite(board::LCD_CS, HIGH);
    pinMode(board::LCD_DC, OUTPUT);
    SPI.begin(board::LORA_SCK, board::LORA_MISO, board::LORA_MOSI, -1);
    board::ioOut(board::E1, 1, false);  // Reset
    delay(10);
    board::ioOut(board::E1, 1, true);
    delay(120);
    cmd(0x01);  // Software-Reset
    delay(150);
    cmd(0x11);  // Schlaf aus
    delay(120);
    cmd(0x3A, 0x55);  // 16 Bit je Punkt
    cmd(0x36, 0x60);  // quer (240×135)
    cmd(0x21);        // invertiert (Panel braucht das für richtige Farben)
    cmd(0x13);
    fill(0, 0, W, H, BG);
    if (startDark) {  // dunkel bleiben (kein kurzes Aufblitzen); power(true) schaltet es bei Bedarf ein
      board::ioOut(board::E1, 6, false);
      cmd(0x10);  // 1.18.32: Schlafmodus – „Display aus“ (0x28) allein lässt den Treiber im Betrieb (mehrere mA)
      lit_ = false;
      asleep_ = true;
    } else {
      cmd(0x29);  // an
      board::ioOut(board::E1, 6, true);  // Hintergrundlicht
      lit_ = true;
    }
    for (auto& r : drawn_) r.kind = 255;
    return true;
  }
  bool ok() const { return ok_; }
  // 1.18.32: Aus heißt jetzt auch Schlafmodus (0x10, wenige µA). Bisher nur „Display aus“ (0x28) plus Hintergrundlicht
  // aus – der Treiber mit Spannungswandler und Taktgeber lief weiter, auch die ganze Zeit im Tiefschlaf. Der Bildspeicher
  // bleibt im Schlafmodus erhalten und darf weiter beschrieben werden.
  void power(bool on) {
    if (!ok_) return;
    if (on) {
      if (asleep_) {
        cmd(0x11);  // Schlaf aus
        delay(120);
        asleep_ = false;
      }
      if (lit_) return;
      cmd(0x29);
      board::ioOut(board::E1, 6, true);
      lit_ = true;
      return;
    }
    if (lit_) {
      cmd(0x28);
      board::ioOut(board::E1, 6, false);
      lit_ = false;
    }
    if (!asleep_) {
      cmd(0x10);
      delay(5);
      asleep_ = true;
    }
  }
  void clear() {
    for (auto& r : rows_) {
      r.kind = 0;
      r.s = "";
      r.pct = -1;
    }
  }
  void text(int line, const String& s, bool invert = false) {
    if (line < 0 || line > 5) return;
    rows_[line].kind = invert ? 1 : 0;
    rows_[line].s = plain(s);
  }
  void big(int line, const String& s) {
    if (line < 0 || line > 4) return;
    rows_[line].kind = 2;
    rows_[line].s = plain(s);
    rows_[line + 1].kind = 3;  // von der Großschrift belegt
    rows_[line + 1].s = "";
  }
  void bar(int line, int pct) {
    if (line >= 0 && line <= 5) rows_[line].pct = constrain(pct, 0, 100);
  }
  void show() {
    if (!ok_) return;
    for (int i = 0; i < 6; i++) {
      Row& r = rows_[i];
      Row& d = drawn_[i];
      if (r.kind == d.kind && r.s == d.s && r.pct == d.pct) continue;
      if (r.kind == 3) {
        d = r;
        continue;  // wird mit der Großschrift darüber gezeichnet
      }
      if (r.kind == 2) drawBig(i, r.s);
      else drawLine(i, r);
      d = r;
      if (r.kind == 2 && i < 5) drawn_[i + 1] = rows_[i + 1];
    }
  }

 private:
  static const int W = 240, H = 135, LH = 22;
  static const int XOFF = 40, YOFF = 53;  // Lage des 240×135-Ausschnitts im 240×320-Speicher des ST7789
  static const uint16_t BG = 0x0000, FG = 0xFFFF, HEAD = 0x0410, HEADFG = 0xFFFF, BIG = 0xFFE0, BARC = 0x07E0;
  struct Row {
    uint8_t kind = 0;  // 0 Text, 1 Kopfzeile, 2 Großschrift, 3 belegt, 255 unbekannt
    String s;
    int pct = -1;
  };
  Row rows_[6], drawn_[6];
  bool ok_ = false, lit_ = false, asleep_ = false;
  uint8_t buf_[W * LH * 2 * 2];  // bis zu zwei Zeilen (Großschrift)

  void begin_() {
    SPI.beginTransaction(SPISettings(40000000, MSBFIRST, SPI_MODE0));
    digitalWrite(board::LCD_CS, LOW);
  }
  void end_() {
    digitalWrite(board::LCD_CS, HIGH);
    SPI.endTransaction();
  }
  void cmd(uint8_t c) {
    begin_();
    digitalWrite(board::LCD_DC, LOW);
    SPI.transfer(c);
    end_();
  }
  void cmd(uint8_t c, uint8_t d) {
    begin_();
    digitalWrite(board::LCD_DC, LOW);
    SPI.transfer(c);
    digitalWrite(board::LCD_DC, HIGH);
    SPI.transfer(d);
    end_();
  }
  // Fenster setzen und Punkte senden (len Bytes, 2 je Punkt)
  void window(int x, int y, int w, int h) {
    uint16_t x0 = x + XOFF, x1 = x + w - 1 + XOFF, y0 = y + YOFF, y1 = y + h - 1 + YOFF;
    digitalWrite(board::LCD_DC, LOW);
    SPI.transfer(0x2A);
    digitalWrite(board::LCD_DC, HIGH);
    SPI.transfer(x0 >> 8); SPI.transfer(x0 & 0xFF); SPI.transfer(x1 >> 8); SPI.transfer(x1 & 0xFF);
    digitalWrite(board::LCD_DC, LOW);
    SPI.transfer(0x2B);
    digitalWrite(board::LCD_DC, HIGH);
    SPI.transfer(y0 >> 8); SPI.transfer(y0 & 0xFF); SPI.transfer(y1 >> 8); SPI.transfer(y1 & 0xFF);
    digitalWrite(board::LCD_DC, LOW);
    SPI.transfer(0x2C);
    digitalWrite(board::LCD_DC, HIGH);
  }
  void push(int x, int y, int w, int h) {
    begin_();
    window(x, y, w, h);
    SPI.writeBytes(buf_, (size_t)w * h * 2);
    end_();
  }
  void fill(int x, int y, int w, int h, uint16_t c) {
    begin_();
    window(x, y, w, h);
    uint8_t px[64];
    for (int i = 0; i < 64; i += 2) { px[i] = c >> 8; px[i + 1] = c & 0xFF; }
    uint32_t n = (uint32_t)w * h * 2;
    while (n) {
      uint32_t k = n > sizeof(px) ? sizeof(px) : n;
      SPI.writeBytes(px, k);
      n -= k;
    }
    end_();
  }
  inline void put(int w, int x, int y, uint16_t c) {
    size_t i = ((size_t)y * w + x) * 2;
    buf_[i] = c >> 8;
    buf_[i + 1] = c & 0xFF;
  }
  void glyph(int w, int x0, int y0, char ch, int sc, uint16_t fg, uint16_t bg) {
    if (ch < 32 || ch > 126) ch = '?';
    const uint8_t* g = FONT6x10[ch - 32];
    for (int y = 0; y < 10; y++)
      for (int x = 0; x < 6; x++) {
        uint16_t c = ((g[y] >> x) & 1) ? fg : bg;
        for (int dy = 0; dy < sc; dy++)
          for (int dx = 0; dx < sc; dx++) put(w, x0 + x * sc + dx, y0 + y * sc + dy, c);
      }
  }
  void drawLine(int line, const Row& r) {
    uint16_t bg = r.kind == 1 ? HEAD : BG, fg = r.kind == 1 ? HEADFG : FG;
    for (int i = 0; i < W * LH; i++) { buf_[i * 2] = bg >> 8; buf_[i * 2 + 1] = bg & 0xFF; }
    int maxc = r.pct >= 0 ? 16 : 20;  // Platz für den Balken rechts
    for (int i = 0; i < maxc && i < (int)r.s.length(); i++) glyph(W, i * 12, 1, r.s[i], 2, fg, bg);
    if (r.pct >= 0) {  // Balken rechts (42 × 12)
      int bx = W - 44, by = 5, bw = 42, bh = 12;
      for (int x = 0; x < bw; x++)
        for (int y = 0; y < bh; y++) {
          bool edge = x == 0 || x == bw - 1 || y == 0 || y == bh - 1;
          put(W, bx + x, by + y, edge ? fg : (x * 100 < r.pct * (bw - 1) ? BARC : bg));
        }
    }
    push(0, line * LH, W, LH);
  }
  void drawBig(int line, const String& s) {
    int h = LH * 2;
    for (int i = 0; i < W * h; i++) { buf_[i * 2] = BG >> 8; buf_[i * 2 + 1] = BG & 0xFF; }
    int n = s.length() < 10 ? (int)s.length() : 10;
    int x0 = (W - n * 24) / 2;
    for (int i = 0; i < n; i++) glyph(W, x0 + i * 24, 2, s[i], 4, BIG, BG);
    push(0, line * LH, W, h);
  }
  static String plain(String s) {
    s.replace("ä", "ae"); s.replace("ö", "oe"); s.replace("ü", "ue");
    s.replace("Ä", "Ae"); s.replace("Ö", "Oe"); s.replace("Ü", "Ue");
    s.replace("ß", "ss"); s.replace("°", "o"); s.replace("–", "-"); s.replace("…", "...");
    return s;
  }
};
