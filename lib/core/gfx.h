// 8-bit grayscale canvas and text drawing.
#pragma once
#include <cstdint>
#include <string>
#include <vector>

constexpr int SCREEN_W = 540, SCREEN_H = 960;
constexpr float PX_PER_MM = 9.2f;  // 540 px over a 58.5 mm wide panel
constexpr uint8_t INK = 0, PAPER = 255, DARK = 85, MID = 170, LIGHT = 221;

struct Rect {
  int x = 0, y = 0, w = 0, h = 0;
  bool has(int px, int py) const { return px >= x && py >= y && px < x + w && py < y + h; }
};

struct Canvas {
  int w = 0, h = 0;
  uint8_t *px = nullptr;
  Rect clip;
  void fill(Rect r, uint8_t c);
  void frame(Rect r, uint8_t c, int t = 2);
  void roundRect(Rect r, int rad, uint8_t c);                       // filled
  void roundFrame(Rect r, int rad, uint8_t c, uint8_t bg, int t = 2);
  void line(float x0, float y0, float x1, float y1, float t, uint8_t c);
  void circle(float cx, float cy, float r, uint8_t c);
  void dim(Rect r);                                                 // light veil behind popups
  void set(int x, int y, uint8_t c) {
    if (clip.has(x, y)) px[y * w + x] = c;
  }
  void mix(int x, int y, uint8_t c, uint8_t a) {
    if (clip.has(x, y)) { uint8_t &p = px[y * w + x]; p = p + ((int)c - p) * a / 255; }
  }
};

// Grayscale bitmap, row-major.
struct Bitmap {
  int w = 0, h = 0;
  std::vector<uint8_t> px;
};
void blit(Canvas &c, const Bitmap &b, int x, int y);

// ---- text ----
enum : uint8_t { ST_REG = 0, ST_BOLD = 1, ST_ITALIC = 2 };
constexpr int FONT_UI = 2;  // family index used by the interface

bool textInit();
int fontCount();
const char *fontName(int family);
void fontAddFolder(const std::string &dir);  // user .ttf/.otf files
struct FontMetrics { int ascent, descent; };
FontMetrics fontMetrics(int family, int size);

uint32_t utf8Next(const char *&p, const char *end);
void utf8Put(std::string &s, uint32_t cp);
bool utf8Valid(const char *p, size_t n);

int glyphAdvance64(int family, uint8_t style, int size, uint32_t cp);  // 26.6
int textWidth(int family, uint8_t style, int size, const char *s, size_t n);
int drawText(Canvas &c, int family, uint8_t style, int size, int x, int baseline, const char *s, size_t n, uint8_t color = INK);

// interface shortcuts
enum Align { LEFT, CENTER, RIGHT };
void uiText(Canvas &c, Rect r, const std::string &s, int size, uint8_t style = ST_REG, Align a = LEFT, uint8_t color = INK);
std::string ellipsize(const std::string &s, int family, uint8_t style, int size, int maxW);
inline bool isCjk(uint32_t c) { return (c >= 0x2e80 && c < 0xd7b0) || (c >= 0xf900 && c < 0xfb00) || (c >= 0xff00 && c < 0xffe0) || c >= 0x20000; }
bool noLineStart(uint32_t c);   // East Asian punctuation that stays with the character before it
inline bool noLineEnd(uint32_t c) { return c == 0x300c || c == 0x300e || c == 0x3008 || c == 0x300a || c == 0x3010 || c == 0xff08 || c == 0x201c || c == 0x2018; }
int uiParagraph(Canvas &c, Rect r, const std::string &s, int size, uint8_t style = ST_REG, Align a = LEFT, uint8_t color = INK);  // wraps, returns height
