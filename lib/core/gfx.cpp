#include "plat.h"
#include "gfx.h"
#include <algorithm>
#include <cmath>
#include <cstring>

static Rect cut(const Rect &a, const Rect &b) {
  int x0 = std::max(a.x, b.x), y0 = std::max(a.y, b.y);
  int x1 = std::min(a.x + a.w, b.x + b.w), y1 = std::min(a.y + a.h, b.y + b.h);
  return {x0, y0, std::max(0, x1 - x0), std::max(0, y1 - y0)};
}

void Canvas::fill(Rect r, uint8_t c) {
  r = cut(r, clip);
  if (r.w <= 0) return;
  for (int y = r.y; y < r.y + r.h; y++) memset(px + y * w + r.x, c, r.w);
}

void Canvas::frame(Rect r, uint8_t c, int t) {
  fill({r.x, r.y, r.w, t}, c);
  fill({r.x, r.y + r.h - t, r.w, t}, c);
  fill({r.x, r.y, t, r.h}, c);
  fill({r.x + r.w - t, r.y, t, r.h}, c);
}

void Canvas::roundRect(Rect r, int rad, uint8_t c) {
  rad = std::min(rad, std::min(r.w, r.h) / 2);
  fill({r.x, r.y + rad, r.w, r.h - 2 * rad}, c);
  for (int j = 0; j < rad; j++) {
    float dy = rad - j - 0.5f, dx = rad - sqrtf(rad * rad - dy * dy);
    int i = (int)dx, a = (int)((1.f - (dx - i)) * 255);
    for (int y : {r.y + j, r.y + r.h - 1 - j}) {
      fill({r.x + i + 1, y, r.w - 2 * (i + 1), 1}, c);
      mix(r.x + i, y, c, a);
      mix(r.x + r.w - 1 - i, y, c, a);
    }
  }
}

void Canvas::roundFrame(Rect r, int rad, uint8_t c, uint8_t bg, int t) {
  roundRect(r, rad, c);
  roundRect({r.x + t, r.y + t, r.w - 2 * t, r.h - 2 * t}, std::max(0, rad - t), bg);
}

void Canvas::line(float x0, float y0, float x1, float y1, float t, uint8_t c) {
  float dx = x1 - x0, dy = y1 - y0, l2 = dx * dx + dy * dy, hw = t / 2;
  int ax = floorf(std::min(x0, x1) - hw - 1), bx = ceilf(std::max(x0, x1) + hw + 1);
  int ay = floorf(std::min(y0, y1) - hw - 1), by = ceilf(std::max(y0, y1) + hw + 1);
  for (int y = ay; y <= by; y++)
    for (int x = ax; x <= bx; x++) {
      float px_ = x + .5f - x0, py_ = y + .5f - y0;
      float u = l2 > 0 ? std::clamp((px_ * dx + py_ * dy) / l2, 0.f, 1.f) : 0.f;
      float d = hypotf(px_ - u * dx, py_ - u * dy);
      float a = std::clamp(hw - d + .5f, 0.f, 1.f);
      if (a > 0) mix(x, y, c, a * 255);
    }
}

void Canvas::circle(float cx, float cy, float r, uint8_t c) { line(cx, cy, cx, cy, r * 2, c); }

void Canvas::dim(Rect r) {
  r = cut(r, clip);
  for (int y = r.y; y < r.y + r.h; y++)
    for (int x = r.x; x < r.x + r.w; x++) {
      uint8_t &p = px[y * w + x];
      p = 150 + p * 105 / 255;
    }
}

void blit(Canvas &c, const Bitmap &b, int x, int y) {
  Rect r = cut({x, y, b.w, b.h}, c.clip);
  for (int j = r.y; j < r.y + r.h && r.w > 0; j++)
    memcpy(c.px + j * c.w + r.x, b.px.data() + (j - y) * b.w + (r.x - x), r.w);
}

// ---- interface text ----
std::string ellipsize(const std::string &s, int fam, uint8_t st, int size, int maxW) {
  if (textWidth(fam, st, size, s.data(), s.size()) <= maxW) return s;
  int room = (maxW - textWidth(fam, st, size, "…", 3)) * 64, acc = 0;
  const char *p = s.data(), *e = p + s.size(), *cutAt = p;
  while (p < e) {
    uint32_t cp = utf8Next(p, e);
    acc += glyphAdvance64(fam, st, size, cp);
    if (acc > room) break;
    cutAt = p;
  }
  return std::string(s.data(), cutAt - s.data()) + "…";
}

void uiText(Canvas &c, Rect r, const std::string &s0, int size, uint8_t st, Align a, uint8_t color) {
  std::string s = ellipsize(s0, FONT_UI, st, size, r.w);
#ifdef LOG_CUTS   // finds texts that do not fit, in any language
  if (s != s0) logf_("CUT %s", s0.c_str());
#endif
  int tw = a == LEFT ? 0 : textWidth(FONT_UI, st, size, s.data(), s.size());
  int x = a == LEFT ? r.x : a == CENTER ? r.x + (r.w - tw) / 2 : r.x + r.w - tw;
  drawText(c, FONT_UI, st, size, x, r.y + (r.h + size * 7 / 10) / 2, s.data(), s.size(), color);
}

bool noLineStart(uint32_t c) {
  static const char L[] = "、。，．：；！？）」』】〉》”’…ー々ぁぃぅぇぉっゃゅょァィゥェォッャュョ.,!?:;)]}%·";
  for (const char *p = L, *e = L + sizeof L - 1; p < e;) if (utf8Next(p, e) == c) return true;
  return false;
}

int uiParagraph(Canvas &c, Rect r, const std::string &s, int size, uint8_t st, Align a, uint8_t color) {
  int lh = size * 14 / 10, y = r.y;
  std::string cur;
  auto flush = [&] {
    uiText(c, {r.x, y, r.w, lh}, cur, size, st, a, color);
    y += lh;
    cur.clear();
  };
  size_t i = 0;
  while (i < s.size()) {
    if (s[i] == '\n') { flush(); i++; continue; }
    size_t j = i;
    uint32_t last = 0;
    while (j < s.size() && s[j] != ' ' && s[j] != '\n') {
      const char *p = s.data() + j;
      uint32_t c = utf8Next(p, s.data() + s.size());
      // Chinese and Japanese break between characters, Korean at the spaces
      bool han = isCjk(c) && !(c >= 0xac00 && c < 0xd7b0), was = isCjk(last) && !(last >= 0xac00 && last < 0xd7b0);
      if (last && (han || was) && !noLineStart(c) && !noLineEnd(last)) break;
      last = c;
      j = p - s.data();
    }
    bool space = i && s[i - 1] == ' ';
    std::string word = s.substr(i, j - i), t = cur.empty() ? word : cur + (space ? " " : "") + word;
    if (!cur.empty() && textWidth(FONT_UI, st, size, t.data(), t.size()) > r.w) { flush(); t = word; }
    while (textWidth(FONT_UI, st, size, t.data(), t.size()) > r.w) {   // a web address: cut it anywhere
      const char *p = t.data(), *e = p + t.size(), *at = p;
      while (p < e) { utf8Next(p, e); if (at > t.data() && textWidth(FONT_UI, st, size, t.data(), p - t.data()) > r.w) break; at = p; }
      if (at >= e) break;
      cur = t.substr(0, at - t.data());
      t.erase(0, cur.size());
      flush();
    }
    cur = t;
    i = j < s.size() && s[j] == ' ' ? j + 1 : j;
  }
  if (!cur.empty()) flush();
  return y - r.y;
}
