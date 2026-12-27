// HTML scanning, a small CSS subset, and page layout.
#pragma once
#include "gfx.h"
#include "image.h"
#include <functional>
#include <map>
#include <string>
#include <vector>

struct Tag {
  std::string name;          // lower case, without namespace prefix
  bool close = false, selfClose = false;
  size_t begin = 0, end = 0;
  const char *src = nullptr;
  std::string attr(const char *key) const;  // entities decoded
};

class HtmlScan {
 public:
  enum Kind { END, TEXT, TAG };
  HtmlScan(const char *p, size_t begin, size_t end) : p(p), n(end), pos(begin) {}
  Kind next();
  Tag tag;
  size_t textBegin = 0, textEnd = 0;
  size_t at() const { return pos; }
 private:
  const char *p;
  size_t n, pos;
};
uint32_t htmlEntity(const char *&p, const char *end);  // p at '&'; 0 = not an entity (p moves by one)
std::string htmlDecode(const char *p, size_t n);       // text with entities resolved
std::string htmlEscape(const std::string &s);
bool isBlockTag(const std::string &n);

struct Decl {
  enum { ALIGN = 1, BOLD = 2, ITALIC = 4, INDENT = 8, SIZE = 16, HIDDEN = 32, MTOP = 64, MBOT = 128, MLEFT = 256, BREAK = 512, ULINE = 1024 };
  uint16_t has = 0;
  uint8_t align = 0;                       // 0 left 1 center 2 right 3 justify
  bool bold = false, italic = false, hidden = false, brk = false, uline = false;
  float indent = 0, size = 1, mtop = 0, mbot = 0, mleft = 0;  // em
  void merge(const Decl &o);
};
class Css {
 public:
  void add(const std::string &sheet);
  static Decl parse(const char *p, size_t n);
  void apply(const std::string &tag, const std::string &cls, Decl &d) const;
  bool empty() const { return rules.empty(); }
 private:
  std::map<std::string, Decl> rules;
};

struct LayoutCfg {
  int w = 522, h = 800;
  int family = 0, size = 30;
  int lineSpacing = 130;      // % of the font size
  int paraSpacing = 0;        // % of the font size, extra between paragraphs
  int indent = 120;           // % of the font size
  bool justify = true, hyphenate = true, images = true;
  std::string lang;
  uint32_t key() const;       // identifies a pagination
};

struct Word { uint32_t text, src; uint16_t len; int16_t x; uint8_t style, size; uint16_t link; };  // link: 1 + index in Laid::links
enum : uint8_t { W_ULINE = 4, W_SUP = 8, W_SUB = 16, W_JOIN = 32, W_SOFT = 64 };  // JOIN: no space before it, SOFT: ends in a hyphen we added
// on top of ST_BOLD / ST_ITALIC
struct Line { uint32_t word, src; uint16_t n; int16_t h, base; int16_t img; uint8_t flags; };
enum : uint8_t { L_KEEP = 1, L_BREAK = 2, L_RULE = 4, L_SPACE = 8 };
struct PageRef { uint32_t line, n, src; };
struct ImgRef { std::string path; int w, h; };

struct Laid {
  std::string text;
  std::vector<Word> words;
  std::vector<Line> lines;
  std::vector<PageRef> pages;
  std::vector<ImgRef> imgs;
  std::vector<std::string> links;
  int pageOf(uint32_t src) const;
};

using ImgSize = std::function<bool(const std::string &path, ImageInfo &out)>;
void layoutHtml(const std::string &html, size_t begin, size_t end, const std::string &prefix, const Css &css,
                const LayoutCfg &cfg, const ImgSize &imgSize, Laid &out);
using ImgDraw = std::function<void(const ImgRef &, Rect)>;
void drawPage(Canvas &c, const Laid &l, int page, const LayoutCfg &cfg, int x, int y, const ImgDraw &img);

// Cuts a long chapter so that layout time and memory stay bounded.
struct Chunk { uint32_t begin, end; std::string prefix; };
std::vector<Chunk> splitHtml(const std::string &html, size_t target = 60000);
