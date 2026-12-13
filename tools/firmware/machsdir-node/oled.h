// Copyright (c) 2026 Joachim Sicker – machsdir.io · MIT-Lizenz (siehe LICENSE) · Hinweis auf machsdir.io bei Weitergabe bitte erhalten
// Kleiner SSD1306-Treiber (128x64, I2C) ohne Fremdbibliothek – 6 Zeilen à 21 Zeichen.
#pragma once
#include <Arduino.h>
#include <Wire.h>
#include "font6x10.h"

class Oled {
 public:
  bool begin(int sda, int scl, int rst, uint8_t addr = 0x3C) {
    addr_ = addr;
    if (rst >= 0) {
      pinMode(rst, OUTPUT);
      digitalWrite(rst, LOW);
      delay(20);
      digitalWrite(rst, HIGH);
      delay(20);
    }
    Wire.begin(sda, scl, 400000);
    Wire.beginTransmission(addr_);
    ok_ = Wire.endTransmission() == 0;
    if (!ok_) return false;
    static const uint8_t init[] = {
        0xAE,        // aus
        0xD5, 0x80,  // Takt
        0xA8, 0x3F,  // 64 Zeilen
        0xD3, 0x00,  // kein Versatz
        0x40,        // Startzeile 0
        0x8D, 0x14,  // Ladungspumpe an
        0x20, 0x00,  // horizontale Adressierung
        0xA1, 0xC8,  // gespiegelt (Heltec-Einbaulage)
        0xDA, 0x12,  // COM-Pins
        0x81, 0xCF,  // Kontrast
        0xD9, 0xF1,  // Vorladung
        0xDB, 0x40,  // VCOMH
        0xA4, 0xA6,  // RAM anzeigen, nicht invertiert
        0xAF};       // an
    for (uint8_t c : init) cmd(c);
    clear();
    show();
    return true;
  }
  bool ok() const { return ok_; }
  void power(bool on) {
    if (ok_) cmd(on ? 0xAF : 0xAE);
  }
  void clear() { memset(buf_, 0, sizeof(buf_)); }

  // Text in Zeile 0..5, Umlaute werden umschrieben (ä → ae).
  void text(int line, const String& s, bool invert = false) {
    if (line < 0 || line > 5) return;
    String t = plain(s);
    int y0 = line * 10 + 2;
    for (int i = 0; i < 21; i++) {
      char c = i < (int)t.length() ? t[i] : ' ';
      if (c < 32 || c > 126) c = '?';
      const uint8_t* g = FONT6x10[c - 32];
      for (int y = 0; y < 10; y++) {
        uint8_t row = g[y];
        for (int x = 0; x < 6; x++) pixel(i * 6 + x + 1, y0 + y, ((row >> x) & 1) != invert);
      }
    }
  }
  // Großschrift (doppelt so groß), waagrecht zentriert, belegt zwei Zeilen ab line – z. B. für den Einrichtungscode
  void big(int line, const String& s) {
    if (line < 0 || line > 4) return;
    String t = plain(s);
    int n = t.length() < 10 ? (int)t.length() : 10;
    int x0 = (128 - n * 12) / 2, y0 = line * 10 + 2;
    for (int i = 0; i < n; i++) {
      char c = t[i];
      if (c < 32 || c > 126) c = '?';
      const uint8_t* g = FONT6x10[c - 32];
      for (int y = 0; y < 10; y++)
        for (int x = 0; x < 6; x++) {
          bool on = (g[y] >> x) & 1;
          for (int d = 0; d < 4; d++) pixel(x0 + i * 12 + x * 2 + (d & 1), y0 + y * 2 + (d >> 1), on);
        }
    }
  }
  // Balken 0..100 % in Zeile (rechts, 30 px)
  void bar(int line, int pct) {
    int y0 = line * 10 + 4, w = 28, x0 = 128 - w - 2;
    for (int x = 0; x < w; x++)
      for (int y = 0; y < 6; y++) {
        bool edge = x == 0 || x == w - 1 || y == 0 || y == 5;
        pixel(x0 + x, y0 + y, edge || x * 100 < pct * (w - 1));
      }
  }
  void show() {
    if (!ok_) return;
    cmd(0x21); cmd(0); cmd(127);
    cmd(0x22); cmd(0); cmd(7);
    for (int i = 0; i < 1024; i += 16) {
      Wire.beginTransmission(addr_);
      Wire.write(0x40);
      Wire.write(buf_ + i, 16);
      Wire.endTransmission();
    }
  }

 private:
  uint8_t addr_ = 0x3C;
  bool ok_ = false;
  uint8_t buf_[1024];
  void cmd(uint8_t c) {
    Wire.beginTransmission(addr_);
    Wire.write(0x00);
    Wire.write(c);
    Wire.endTransmission();
  }
  void pixel(int x, int y, bool on) {
    if (x < 0 || x > 127 || y < 0 || y > 63) return;
    uint8_t& b = buf_[x + (y / 8) * 128];
    if (on) b |= 1 << (y & 7); else b &= ~(1 << (y & 7));
  }
  static String plain(String s) {
    s.replace("ä", "ae"); s.replace("ö", "oe"); s.replace("ü", "ue");
    s.replace("Ä", "Ae"); s.replace("Ö", "Oe"); s.replace("Ü", "Ue");
    s.replace("ß", "ss"); s.replace("°", "o"); s.replace("–", "-"); s.replace("…", "...");
    return s;
  }
};
