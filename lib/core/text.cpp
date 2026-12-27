// Glyph rendering with FreeType (the copy bundled with MuPDF).
#include "gfx.h"
#include "plat.h"
#include <algorithm>
#include <cstring>
#include <dirent.h>
#include <unordered_map>
#include <ft2build.h>
#include FT_FREETYPE_H
#include FT_OUTLINE_H
#include FT_MODULE_H

#define ASSET(n) extern "C" const uint8_t asset_##n[], asset_##n##_end[];
ASSET(literata_r) ASSET(literata_b) ASSET(literata_i) ASSET(literata_z)
ASSET(bitter_r) ASSET(bitter_b) ASSET(bitter_i) ASSET(bitter_z)
ASSET(atkinson_r) ASSET(atkinson_b) ASSET(atkinson_i) ASSET(atkinson_z)
ASSET(sans_r) ASSET(sans_b) ASSET(cjk)

namespace {
struct Family {
  std::string name, path;                         // path: user font on disk
  const uint8_t *mem[4] = {}, *end[4] = {};       // regular, bold, italic, bold italic
  FT_Face face[4] = {};
};
struct Glyph {
  int16_t adv;              // 26.6
  int8_t left, top;         // bitmap offset, px
  uint8_t w, h;
  int32_t bits;             // offset in the coverage pool, -1 = not rendered yet
};

FT_Library lib;
std::vector<Family> fams;
Family cyrillic, cjk;       // for what the other families lack
std::unordered_map<uint64_t, Glyph> cache;
std::vector<uint8_t> pool;
constexpr size_t POOL_MAX = 384 * 1024, CACHE_MAX = 9000;

void *ftAlloc(FT_Memory, long n) { return bigAlloc(n); }
void ftFree(FT_Memory, void *p) { bigFree(p); }
void *ftRealloc(FT_Memory, long, long n, void *p) { return bigRealloc(p, n); }
FT_MemoryRec_ ftMem = {nullptr, ftAlloc, ftFree, ftRealloc};

FT_Face getFace(Family &f, int st) {
  if (!f.face[st]) {
    if (!f.path.empty()) {
      if (st) return getFace(f, 0);
      if (FT_New_Face(lib, f.path.c_str(), 0, &f.face[0])) f.face[0] = nullptr;
    } else if (FT_New_Memory_Face(lib, f.mem[st], f.end[st] - f.mem[st], 0, &f.face[st])) {
      f.face[st] = nullptr;
    }
    if (f.face[st]) FT_Select_Charmap(f.face[st], FT_ENCODING_UNICODE);
  }
  return f.face[st];
}
FT_Face getFace(int fam, int st) { return getFace(fams[fam], st); }

Glyph *lookup(int fam, uint8_t st, int size, uint32_t cp, bool bits) {
  uint64_t key = ((uint64_t)fam << 40) | ((uint64_t)st << 36) | ((uint64_t)size << 24) | cp;
  auto it = cache.find(key);
  if (it != cache.end() && (!bits || it->second.bits >= 0)) return &it->second;

  FT_Face f = getFace(fam, st);
  FT_UInt gi = f ? FT_Get_Char_Index(f, cp) : 0;
  bool synthBold = !fams[fam].path.empty(), synthItalic = synthBold;
  auto other = [&](Family &a, int style) {
    FT_Face g = gi ? nullptr : getFace(a, style);
    FT_UInt k = g ? FT_Get_Char_Index(g, cp) : 0;
    if (!k) return;
    f = g; gi = k;
    synthBold = !a.path.empty() || &a == &cjk;
    synthItalic = !a.path.empty() || &a == &cyrillic;
  };
  if (fam == FONT_UI) other(cyrillic, st & ST_BOLD ? 1 : 0);
  if (!isCjk(cp)) for (int i : {0, 1}) other(fams[i], st);   // families with wider coverage
  other(cjk, 0);
  for (size_t i = 3; i < fams.size() && !gi; i++) other(fams[i], 0);   // fonts on the card
  Glyph g = {0, 0, 0, 0, 0, bits ? 0 : -1};
  if (f) {
    FT_Set_Pixel_Sizes(f, 0, size);
    if (!FT_Load_Glyph(f, gi, FT_LOAD_NO_HINTING | FT_LOAD_NO_BITMAP)) {
      FT_GlyphSlot s = f->glyph;
      int extra = synthBold && (st & ST_BOLD) ? size * 64 / 28 : 0;
      g.adv = (int16_t)std::min<long>(s->linearHoriAdvance / 1024 + extra, 32767);
      if (bits && s->format == FT_GLYPH_FORMAT_OUTLINE) {
        if (synthItalic && (st & ST_ITALIC)) {
          FT_Matrix m = {0x10000, 0x3600, 0, 0x10000};
          FT_Outline_Transform(&s->outline, &m);
        }
        if (extra) FT_Outline_Embolden(&s->outline, extra);
        if (!FT_Render_Glyph(s, FT_RENDER_MODE_NORMAL)) {
          FT_Bitmap &b = s->bitmap;
          int w = std::min<int>(b.width, 255), h = std::min<int>(b.rows, 255);
          if (pool.size() + w * h > POOL_MAX || cache.size() > CACHE_MAX) {
            pool.clear();
            cache.clear();
          }
          g.left = std::clamp(s->bitmap_left, -128, 127);
          g.top = std::clamp(s->bitmap_top, -128, 127);
          g.w = w; g.h = h; g.bits = pool.size();
          for (int y = 0; y < h; y++) pool.insert(pool.end(), b.buffer + y * b.pitch, b.buffer + y * b.pitch + w);
        }
      }
    }
  }
  return &(cache[key] = g);
}
}  // namespace

bool textInit() {
  if (FT_New_Library(&ftMem, &lib)) return false;
  FT_Add_Default_Modules(lib);
  pool.reserve(POOL_MAX);
#define FAM(NAME, n) { Family f; f.name = NAME; \
    f.mem[0] = asset_##n##_r; f.end[0] = asset_##n##_r_end; f.mem[1] = asset_##n##_b; f.end[1] = asset_##n##_b_end; \
    f.mem[2] = asset_##n##_i; f.end[2] = asset_##n##_i_end; f.mem[3] = asset_##n##_z; f.end[3] = asset_##n##_z_end; \
    fams.push_back(f); }
  FAM("Literata", literata) FAM("Bitter", bitter) FAM("Atkinson", atkinson)
  cyrillic.mem[0] = asset_sans_r; cyrillic.end[0] = asset_sans_r_end; cyrillic.mem[1] = asset_sans_b; cyrillic.end[1] = asset_sans_b_end;
  cjk.mem[0] = asset_cjk; cjk.end[0] = asset_cjk_end;
  return getFace(FONT_UI, 0) != nullptr;
}

void fontAddFolder(const std::string &dir) {
  DIR *d = opendir(dir.c_str());
  if (!d) return;
  while (dirent *e = readdir(d)) {
    std::string n = e->d_name;
    if (n.size() < 5 || n[0] == '.' || fams.size() >= 12) continue;
    std::string ext = n.substr(n.size() - 4);
    for (char &c : ext) c = tolower(c);
    if (ext != ".ttf" && ext != ".otf") continue;
    Family f;
    f.name = n.substr(0, n.size() - 4);
    f.path = dir + "/" + n;
    fams.push_back(f);
    if (!getFace(fams.size() - 1, 0)) fams.pop_back();
  }
  closedir(d);
}

int fontCount() { return fams.size(); }
const char *fontName(int i) { return fams[i].name.c_str(); }

FontMetrics fontMetrics(int fam, int size) {
  FT_Face f = getFace(fam, 0);
  if (!f || !f->units_per_EM) return {size, size / 4};
  return {(int)(f->ascender * size / f->units_per_EM), (int)(-f->descender * size / f->units_per_EM)};
}

int glyphAdvance64(int fam, uint8_t st, int size, uint32_t cp) { return lookup(fam, st, size, cp, false)->adv; }

int textWidth(int fam, uint8_t st, int size, const char *s, size_t n) {
  int x = 0;
  for (const char *e = s + n; s < e;) x += glyphAdvance64(fam, st, size, utf8Next(s, e));
  return (x + 63) / 64;
}

int drawText(Canvas &c, int fam, uint8_t st, int size, int x0, int base, const char *s, size_t n, uint8_t color) {
  int x = x0 * 64;
  for (const char *e = s + n; s < e;) {
    Glyph *g = lookup(fam, st, size, utf8Next(s, e), true);
    int gx = ((x + 32) >> 6) + g->left, gy = base - g->top;
    const uint8_t *b = pool.data() + g->bits;
    for (int j = 0; j < g->h; j++)
      for (int i = 0; i < g->w; i++, b++)
        if (*b) c.mix(gx + i, gy + j, color, *b);
    x += g->adv;
  }
  return (x + 63) / 64 - x0;
}

// ---- UTF-8 ----
uint32_t utf8Next(const char *&p, const char *e) {
  uint8_t c = *p++;
  if (c < 0x80) return c;
  int n = c >= 0xf0 ? 3 : c >= 0xe0 ? 2 : c >= 0xc0 ? 1 : 0;
  if (!n) return 0xfffd;
  uint32_t cp = c & (0x3f >> n);
  while (n-- && p < e && (*p & 0xc0) == 0x80) cp = cp << 6 | (*p++ & 0x3f);
  return cp;
}

void utf8Put(std::string &s, uint32_t c) {
  if (c < 0x80) s += (char)c;
  else if (c < 0x800) { s += (char)(0xc0 | c >> 6); s += (char)(0x80 | (c & 63)); }
  else if (c < 0x10000) { s += (char)(0xe0 | c >> 12); s += (char)(0x80 | (c >> 6 & 63)); s += (char)(0x80 | (c & 63)); }
  else { s += (char)(0xf0 | c >> 18); s += (char)(0x80 | (c >> 12 & 63)); s += (char)(0x80 | (c >> 6 & 63)); s += (char)(0x80 | (c & 63)); }
}

bool utf8Valid(const char *p, size_t n) {
  for (size_t i = 0; i < n;) {
    uint8_t c = p[i++];
    int k = c < 0x80 ? 0 : (c & 0xe0) == 0xc0 ? 1 : (c & 0xf0) == 0xe0 ? 2 : (c & 0xf8) == 0xf0 ? 3 : -1;
    if (k < 0) return false;
    for (; k; k--, i++) {
      if (i >= n) return true;  // cut at the end of a sample
      if ((p[i] & 0xc0) != 0x80) return false;
    }
  }
  return true;
}
