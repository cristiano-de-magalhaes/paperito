#include "html.h"
#include "files.h"
#include <algorithm>
#include <cmath>
#include <cstring>
extern "C" {
#include "mupdf/fitz.h"
}

// ---------------------------------------------------------------- scanning
static bool ws(char c) { return c == ' ' || c == '\n' || c == '\t' || c == '\r' || c == '\f'; }
static bool nameCh(char c) { return isalnum((uint8_t)c) || c == ':' || c == '-' || c == '_'; }

static size_t findStr(const char *p, size_t from, size_t n, const char *s) {
  size_t k = strlen(s);
  for (size_t i = from; i + k <= n; i++) if (p[i] == s[0] && !strncasecmp(p + i, s, k)) return i;
  return n;
}

HtmlScan::Kind HtmlScan::next() {
  while (pos < n) {
    if (p[pos] != '<' || pos + 1 >= n || !(isalpha((uint8_t)p[pos + 1]) || strchr("/!?", p[pos + 1]))) {
      textBegin = pos++;
      while (pos < n && p[pos] != '<') pos++;
      textEnd = pos;
      return TEXT;
    }
    size_t b = pos;
    if (!strncmp(p + b, "<!--", std::min<size_t>(4, n - b))) { pos = std::min(n, findStr(p, b + 4, n, "-->") + 3); continue; }
    if (n - b > 9 && !strncmp(p + b, "<![CDATA[", 9)) {
      textBegin = b + 9; textEnd = findStr(p, b + 9, n, "]]>"); pos = std::min(n, textEnd + 3);
      return TEXT;
    }
    if (p[b + 1] == '!' || p[b + 1] == '?') { while (pos < n && p[pos] != '>') pos++; if (pos < n) pos++; continue; }
    tag = Tag();
    tag.src = p; tag.begin = b;
    size_t i = b + 1;
    if (p[i] == '/') { tag.close = true; i++; }
    size_t nb = i;
    while (i < n && nameCh(p[i])) i++;
    tag.name = lower(std::string(p + nb, i - nb));
    if (tag.name.compare(0, 4, "mbp:")) { size_t c = tag.name.rfind(':'); if (c != std::string::npos) tag.name = tag.name.substr(c + 1); }
    char q = 0;
    while (i < n && (q || p[i] != '>')) { if (q) { if (p[i] == q) q = 0; } else if (p[i] == '"' || p[i] == '\'') q = p[i]; i++; }
    tag.selfClose = i > b && i < n && p[i - 1] == '/';
    pos = tag.end = std::min(n, i + 1);
    if (!tag.close && !tag.selfClose && (tag.name == "script" || tag.name == "style")) {
      std::string e = "</" + tag.name;
      textBegin = pos;
      textEnd = pos = findStr(p, pos, n, e.c_str());
    }
    return TAG;
  }
  return END;
}

std::string Tag::attr(const char *key) const {
  if (!src || close) return "";
  size_t i = begin + 1, k = strlen(key);
  while (i < end && nameCh(src[i])) i++;
  while (i < end) {
    while (i < end && !nameCh(src[i])) { if (src[i] == '>') return ""; i++; }
    size_t a = i;
    while (i < end && nameCh(src[i])) i++;
    size_t ae = i;
    while (i < end && ws(src[i])) i++;
    std::string v;
    if (i < end && src[i] == '=') {
      i++;
      while (i < end && ws(src[i])) i++;
      size_t vb = i, ve;
      if (i < end && (src[i] == '"' || src[i] == '\'')) { char q = src[i++]; vb = i; while (i < end && src[i] != q) i++; ve = i++; }
      else { while (i < end && !ws(src[i]) && src[i] != '>') i++; ve = i; }
      if (ae - a == k && !strncasecmp(src + a, key, k)) return htmlDecode(src + vb, ve - vb);
    } else if (ae - a == k && !strncasecmp(src + a, key, k)) return "";
  }
  return "";
}

uint32_t htmlEntity(const char *&p, const char *e) {
  static const struct { const char *n; uint16_t c; } T[] = {
    {"amp", '&'}, {"lt", '<'}, {"gt", '>'}, {"quot", '"'}, {"apos", '\''}, {"nbsp", 0xa0}, {"mdash", 0x2014}, {"ndash", 0x2013}, {"hellip", 0x2026},
    {"lsquo", 0x2018}, {"rsquo", 0x2019}, {"ldquo", 0x201c}, {"rdquo", 0x201d}, {"sbquo", 0x201a}, {"bdquo", 0x201e}, {"laquo", 0xab}, {"raquo", 0xbb},
    {"bull", 0x2022}, {"middot", 0xb7}, {"copy", 0xa9}, {"reg", 0xae}, {"trade", 0x2122}, {"deg", 0xb0}, {"euro", 0x20ac}, {"pound", 0xa3}, {"sect", 0xa7},
    {"para", 0xb6}, {"times", 0xd7}, {"divide", 0xf7}, {"frac12", 0xbd}, {"frac14", 0xbc}, {"frac34", 0xbe}, {"shy", 0xad}, {"ensp", 0x2002}, {"emsp", 0x2003},
    {"thinsp", 0x2009}, {"zwnj", 0x200c}, {"zwj", 0x200d}, {"dagger", 0x2020}, {"Dagger", 0x2021}, {"iexcl", 0xa1}, {"iquest", 0xbf}, {"ordf", 0xaa}, {"ordm", 0xba},
    {"sup1", 0xb9}, {"sup2", 0xb2}, {"sup3", 0xb3}, {"szlig", 0xdf}, {"oelig", 0x153}, {"OElig", 0x152}, {"scaron", 0x161}, {"Scaron", 0x160}, {"larr", 0x2190}, {"rarr", 0x2192},
    {"aelig", 0xe6}, {"AElig", 0xc6}, {"oslash", 0xf8}, {"Oslash", 0xd8}, {"aring", 0xe5}, {"Aring", 0xc5}, {"eth", 0xf0}, {"thorn", 0xfe}, {"minus", 0x2212}, {"prime", 0x2032}, {"tilde", 0x2dc}, {"circ", 0x2c6}};
  const char *s = p + 1, *q = s;
  while (q < e && q - s < 10 && (isalnum((uint8_t)*q) || *q == '#')) q++;
  if (q > s && q < e && *q == ';') {
    std::string n(s, q - s);
    uint32_t c = 0;
    if (n[0] == '#') {
      c = n.size() > 1 && (n[1] == 'x' || n[1] == 'X') ? strtoul(n.c_str() + 2, nullptr, 16) : strtoul(n.c_str() + 1, nullptr, 10);
      if (c >= 0x80 && c < 0xa0) { char b = c; std::string u = cp1252ToUtf8(&b, 1); const char *t = u.data(); c = utf8Next(t, t + u.size()); }
    } else {
      for (auto &t : T) if (n == t.n) c = t.c;
      if (!c && n.size() > 3) {  // accented letters: base letter + accent name
        static const char *acc[] = {"grave", "acute", "circ", "tilde", "uml", "cedil"};
        static const char *L = "AEIOUNCYaeiouncy";
        static const uint16_t M[6][16] = {
          {0xc0, 0xc8, 0xcc, 0xd2, 0xd9, 0, 0, 0, 0xe0, 0xe8, 0xec, 0xf2, 0xf9, 0, 0, 0}, {0xc1, 0xc9, 0xcd, 0xd3, 0xda, 0, 0, 0xdd, 0xe1, 0xe9, 0xed, 0xf3, 0xfa, 0, 0, 0xfd},
          {0xc2, 0xca, 0xce, 0xd4, 0xdb, 0, 0, 0, 0xe2, 0xea, 0xee, 0xf4, 0xfb, 0, 0, 0}, {0xc3, 0, 0, 0xd5, 0, 0xd1, 0, 0, 0xe3, 0, 0, 0xf5, 0, 0xf1, 0, 0},
          {0xc4, 0xcb, 0xcf, 0xd6, 0xdc, 0, 0, 0, 0xe4, 0xeb, 0xef, 0xf6, 0xfc, 0, 0, 0xff}, {0, 0, 0, 0, 0, 0, 0xc7, 0, 0, 0, 0, 0, 0, 0, 0xe7, 0}};
        const char *l = strchr(L, n[0]);
        for (int i = 0; l && i < 6; i++) if (n.compare(1, std::string::npos, acc[i]) == 0) c = M[i][l - L];
      }
    }
    if (c) { p = q + 1; return c; }
  }
  p++;
  return 0;
}

std::string htmlDecode(const char *p, size_t n) {
  std::string o;
  for (const char *e = p + n; p < e;) {
    if (*p == '&') { uint32_t c = htmlEntity(p, e); if (c) utf8Put(o, c); else o += '&'; }
    else o += *p++;
  }
  return o;
}

std::string htmlEscape(const std::string &s) {
  std::string o;
  for (char c : s) { if (c == '&') o += "&amp;"; else if (c == '<') o += "&lt;"; else o += c; }
  return o;
}

bool isBlockTag(const std::string &n) {
  static const char *T[] = {"p", "div", "h1", "h2", "h3", "h4", "h5", "h6", "li", "ul", "ol", "blockquote", "section", "article", "body", "table", "tr", "pre", "hr", "dl", "dt", "dd",
                            "figure", "figcaption", "center", "header", "footer", "aside", "nav", "mbp:pagebreak", "title", "epigraph", "poem", "stanza", "v", "subtitle", "text-author", "cite", "main", "address", "html"};
  for (auto t : T) if (n == t) return true;
  return false;
}

// ---------------------------------------------------------------- CSS
void Decl::merge(const Decl &o) {
  if (o.has & ALIGN) align = o.align;
  if (o.has & BOLD) bold = o.bold;
  if (o.has & ITALIC) italic = o.italic;
  if (o.has & INDENT) indent = o.indent;
  if (o.has & SIZE) size = o.size;
  if (o.has & HIDDEN) hidden = o.hidden;
  if (o.has & MTOP) mtop = o.mtop;
  if (o.has & MBOT) mbot = o.mbot;
  if (o.has & MLEFT) mleft = o.mleft;
  if (o.has & BREAK) brk = o.brk;
  if (o.has & ULINE) uline = o.uline;
  has |= o.has;
}

static bool cssLen(const std::string &v, float &em, bool size = false) {
  char *e;
  float f = strtof(v.c_str(), &e);
  if (e == v.c_str()) {
    if (!size) return false;
    static const struct { const char *n; float f; } S[] = {{"xx-small", .65f}, {"x-small", .75f}, {"small", .85f}, {"medium", 1}, {"large", 1.2f}, {"x-large", 1.45f}, {"xx-large", 1.8f}, {"smaller", .85f}, {"larger", 1.2f}};
    for (auto &s : S) if (v == s.n) { em = s.f; return true; }
    return false;
  }
  std::string u = e;
  if (!u.compare(0, 2, "em") || !u.compare(0, 3, "rem")) em = f;
  else if (u[0] == '%') em = size ? f / 100 : f / 100 * 18;   // of a line about 18 em wide
  else if (!u.compare(0, 2, "pt")) em = f / 12;
  else if (!u.compare(0, 2, "px")) em = f / 16;
  else if (f == 0) em = 0;
  else return false;
  return true;
}

Decl Css::parse(const char *p, size_t n) {
  Decl d;
  std::string s = lower(std::string(p, n));
  for (size_t i = 0; i < s.size();) {
    size_t e = std::min(s.find(';', i), s.size()), c = s.find(':', i);
    if (c != std::string::npos && c < e) {
      std::string k = trim(s.substr(i, c - i)), v = trim(s.substr(c + 1, e - c - 1));
      size_t imp = v.find("!");
      if (imp != std::string::npos) v = trim(v.substr(0, imp));
      float f;
      if (k == "text-align") { d.has |= Decl::ALIGN; d.align = v == "center" ? 1 : v == "right" || v == "end" ? 2 : v == "justify" ? 3 : 0; }
      else if (k == "font-weight") { d.has |= Decl::BOLD; d.bold = v == "bold" || v == "bolder" || atoi(v.c_str()) >= 600; }
      else if (k == "font-style") { d.has |= Decl::ITALIC; d.italic = v == "italic" || v == "oblique"; }
      else if (k == "text-decoration" || k == "text-decoration-line") { d.has |= Decl::ULINE; d.uline = v.find("underline") != std::string::npos; }
      else if (k == "text-indent") { if (cssLen(v, f)) { d.has |= Decl::INDENT; d.indent = std::clamp(f, 0.f, 4.f); } }
      else if (k == "font-size") { if (cssLen(v, f, true)) { d.has |= Decl::SIZE; d.size = std::clamp(f, .6f, 2.2f); } }
      else if (k == "display") { d.has |= Decl::HIDDEN; d.hidden = v == "none"; }
      else if (k == "margin-top") { if (cssLen(v, f)) { d.has |= Decl::MTOP; d.mtop = std::clamp(f, 0.f, 4.f); } }
      else if (k == "margin-bottom") { if (cssLen(v, f)) { d.has |= Decl::MBOT; d.mbot = std::clamp(f, 0.f, 4.f); } }
      else if (k == "margin-left") { if (cssLen(v, f)) { d.has |= Decl::MLEFT; d.mleft = std::clamp(f, 0.f, 3.f); } }
      else if (k == "margin") {
        std::vector<std::string> t;
        for (size_t a = 0; a < v.size();) { size_t b = std::min(v.find(' ', a), v.size()); if (b > a) t.push_back(v.substr(a, b - a)); a = b + 1; }
        if (!t.empty()) {
          const std::string &bo = t.size() > 2 ? t[2] : t[0], &le = t.size() > 3 ? t[3] : t.size() > 1 ? t[1] : t[0];
          if (cssLen(t[0], f)) { d.has |= Decl::MTOP; d.mtop = std::clamp(f, 0.f, 4.f); }
          if (cssLen(bo, f)) { d.has |= Decl::MBOT; d.mbot = std::clamp(f, 0.f, 4.f); }
          if (cssLen(le, f)) { d.has |= Decl::MLEFT; d.mleft = std::clamp(f, 0.f, 3.f); }
        }
      }
      else if (k == "page-break-before" || k == "break-before") { d.has |= Decl::BREAK; d.brk = v == "always" || v == "page" || v == "left" || v == "right"; }
    }
    i = e + 1;
  }
  return d;
}

void Css::add(const std::string &s0) {
  std::string s;
  for (size_t i = 0; i < s0.size();) {   // drop comments
    if (!s0.compare(i, 2, "/*")) { size_t e = s0.find("*/", i + 2); i = e == std::string::npos ? s0.size() : e + 2; }
    else s += s0[i++];
  }
  for (size_t i = 0; i < s.size();) {
    size_t o = s.find('{', i);
    if (o == std::string::npos) break;
    std::string sel = trim(s.substr(i, o - i));
    size_t semi = sel.rfind(';');          // @import / @charset before the selector
    if (semi != std::string::npos) sel = trim(sel.substr(semi + 1));
    if (!sel.empty() && sel[0] == '@') {
      if (!sel.compare(0, 6, "@media") && sel.find("print") == std::string::npos && sel.find("amzn-mobi") == std::string::npos) { i = o + 1; continue; }  // read the inner rules
      int depth = 1; i = o + 1;
      while (i < s.size() && depth) { if (s[i] == '{') depth++; if (s[i] == '}') depth--; i++; }
      continue;
    }
    size_t e = std::min(s.find('}', o), s.size());
    while (!sel.empty() && (sel[0] == '}' || ws(sel[0]))) sel.erase(0, 1);
    Decl d = parse(s.data() + o + 1, e - o - 1);
    if (d.has && rules.size() < 3000)
      for (size_t a = 0; a <= sel.size();) {
        size_t b = std::min(sel.find(',', a), sel.size());
        std::string one = trim(sel.substr(a, b - a));
        // only plain "tag", ".class" and "tag.class" selectors
        if (!one.empty() && one.find_first_of(" >+~:[*#") == std::string::npos && std::count(one.begin(), one.end(), '.') <= 1) {
          size_t dot = one.find('.');
          std::string key = dot == std::string::npos ? lower(one) : lower(one.substr(0, dot)) + one.substr(dot);
          rules[key].merge(d);
        }
        a = b + 1;
      }
    i = e + 1;
  }
}

void Css::apply(const std::string &tag, const std::string &cls, Decl &d) const {
  if (rules.empty()) return;
  auto it = rules.find(tag);
  if (it != rules.end()) d.merge(it->second);
  for (size_t i = 0; i < cls.size();) {
    size_t e = i;
    while (e < cls.size() && !ws(cls[e])) e++;
    if (e > i) {
      std::string c = "." + cls.substr(i, e - i);
      if ((it = rules.find(c)) != rules.end()) d.merge(it->second);
      if ((it = rules.find(tag + c)) != rules.end()) d.merge(it->second);
    }
    i = e + 1;
  }
}

// ---------------------------------------------------------------- hyphenation
#define HYPH(l) extern "C" const uint8_t asset_hyph_##l[], asset_hyph_##l##_end[];
HYPH(pt) HYPH(en) HYPH(es) HYPH(fr) HYPH(it)
static fz_hyphenator *hyphFor(const std::string &lang) {
  static const struct { const char *l; const uint8_t *b, *e; } T[] = {{"pt", asset_hyph_pt, asset_hyph_pt_end}, {"en", asset_hyph_en, asset_hyph_en_end}, {"es", asset_hyph_es, asset_hyph_es_end}, {"fr", asset_hyph_fr, asset_hyph_fr_end}, {"it", asset_hyph_it, asset_hyph_it_end}};
  static fz_hyphenator *cur;
  static std::string curLang;
  std::string l = lower(lang.substr(0, 2));
  if (l == "po") l = "pt";
  if (l == curLang) return cur;
  if (cur) fz_drop_hyphenator(g_fz, cur);
  cur = nullptr;
  curLang = l;
  for (auto &t : T) if (l == t.l) {
    fz_stream *s = nullptr;
    fz_hyphenator *h = nullptr;
    fz_var(s); fz_var(h);
    fz_try(g_fz) { s = fz_open_memory(g_fz, t.b, t.e - t.b); h = fz_new_hyphenator_from_stream(g_fz, s); }
    fz_always(g_fz) fz_drop_stream(g_fz, s);
    fz_catch(g_fz) h = nullptr;
    cur = h;
  }
  return cur;
}

// ---------------------------------------------------------------- layout
uint32_t LayoutCfg::key() const {
  char b[160];
  snprintf(b, sizeof b, "v3 %d %d %s %d %d %d %d %d %d %d", w, h, fontName(family), size, lineSpacing, paraSpacing, indent, justify, hyphenate, images);
  return hash32(b);
}

int Laid::pageOf(uint32_t src) const {
  int lo = 0, hi = (int)pages.size() - 1;
  while (lo < hi) { int m = (lo + hi + 1) / 2; if (pages[m].src <= src) lo = m; else hi = m - 1; }
  return std::max(0, lo);
}

namespace {
struct Style { bool bold = false, italic = false, uline = false, sup = false, sub = false, hidden = false, pre = false; float size = 1; int align = -1; float left = 0; float indent = -1; uint16_t link = 0; };
struct Open { std::string name; Style saved; float mbot; bool block; int list; };
struct Tok { uint32_t text, src; uint16_t len; int32_t w64; uint8_t style, size; bool space; uint16_t link; };  // space: a gap comes before it

class Builder {
 public:
  Builder(const LayoutCfg &cfg, Laid &o, const ImgSize &is) : cfg(cfg), o(o), imgSize(is) {}
  Style st;
  int heading = 0;
  std::string marker;            // list bullet for the next paragraph
  bool breakNext = false;

  int px(float mul) const { return std::clamp((int)(cfg.size * mul + .5f), 12, 120); }
  int spaceW(int fam, int size) const { return glyphAdvance64(fam, 0, size, ' '); }

  void text(const char *p, size_t b, size_t e) {
    if (st.hidden) return;
    const char *s = p + b, *end = p + e;
    while (s < end) {
      uint32_t src = s - p;
      uint32_t cp;
      if (*s == '&') { cp = htmlEntity(s, end); if (!cp) cp = '&'; } else cp = utf8Next(s, end);
      if (cp == '\n' && st.pre) { endToken(); flush(false); continue; }
      if (cp == ' ' || cp == '\n' || cp == '\t' || cp == '\r' || cp == 0x2002 || cp == 0x2003 || cp == 0x2009) {
        endToken();
        if (st.pre && !toks.empty()) { put(0xa0, src); } else gap = true;
        continue;
      }
      if (cp == 0xad || cp == 0x200b || cp == 0x200c || cp == 0x200d || cp == 0xfeff || cp < 32) continue;
      if (!open && !gap && !toks.empty() && noLineStart(cp)) open = true;   // stays on the line of the character before it
      put(cp, src);
      if (cp == '-' || cp == 0x2014 || cp == 0x2013 || cp == '/' || (isCjk(cp) && !noLineEnd(cp))) endToken();   // may break after
    }
  }
  void endToken() { open = false; }
  void cell(uint32_t src) { if (toks.empty()) return; endToken(); gap = true; put(0xa0, src); endToken(); gap = true; }

  void image(const std::string &path, uint32_t src) {
    if (st.hidden || !cfg.images) return;
    flush(false);
    ImageInfo i;
    if (!imgSize(path, i) || i.w < 3 || i.h < 3) return;
    float k = std::min({(float)cfg.w / i.w, (float)(cfg.h - 8) / i.h, 2.2f});
    ImgRef r{path, std::max(1, (int)(i.w * k)), std::max(1, (int)(i.h * k))};
    o.imgs.push_back(r);
    Line l{};
    l.word = o.words.size(); l.src = src; l.h = std::min(cfg.h, r.h + 8); l.img = o.imgs.size() - 1;
    addLine(l);
  }
  void rule(uint32_t src) { flush(true); Line l{}; l.word = o.words.size(); l.src = src; l.h = cfg.size; l.img = -1; l.flags = L_RULE; addLine(l); }
  void space(float em) { pending = std::max(pending, em * cfg.size); }

  // Ends the paragraph. `last`: the next text starts a new one, so it gets an indent.
  void flush(bool newPara) {
    endToken();
    gap = false;
    if (!toks.empty()) breakLines();
    toks.clear();
    if (newPara) first = true;
  }

  void paginate() {
    // drop blank space at the end
    while (!o.lines.empty() && (o.lines.back().flags & L_SPACE)) o.lines.pop_back();
    size_t i = 0, n = o.lines.size();
    while (i < n) {
      while (i < n && (o.lines[i].flags & L_SPACE)) i++;
      if (i >= n) break;
      size_t j = i;
      int y = 0;
      while (j < n && (j == i || (y + o.lines[j].h <= cfg.h && !(o.lines[j].flags & L_BREAK)))) y += o.lines[j++].h;
      if (j < n && !(o.lines[j].flags & L_BREAK)) {   // do not leave a heading alone at the bottom
        size_t k = j;
        while (k > i + 1 && (o.lines[k - 1].flags & (L_KEEP | L_SPACE))) k--;
        bool any = false;
        for (size_t t = k; t < j; t++) any |= o.lines[t].flags & L_KEEP;
        if (any && k > i) j = k;
      }
      o.pages.push_back({(uint32_t)i, (uint32_t)(j - i), o.lines[i].src});
      i = j;
    }
  }

 private:
  const LayoutCfg &cfg;
  Laid &o;
  const ImgSize &imgSize;
  std::vector<Tok> toks;
  bool open = false, gap = false, first = true;
  float pending = 0;

  void put(uint32_t cp, uint32_t src) {
    uint8_t style = (st.bold ? ST_BOLD : 0) | (st.italic ? ST_ITALIC : 0) | (st.uline ? W_ULINE : 0) | (st.sup ? W_SUP : 0) | (st.sub ? W_SUB : 0);
    uint8_t size = px(st.size * (st.sup || st.sub ? .65f : 1));
    if (!open || toks.back().style != style || toks.back().size != size || toks.back().link != st.link || toks.back().len > 200) {
      if (!open && toks.empty()) gap = false;
      toks.push_back({(uint32_t)o.text.size(), src, 0, 0, style, size, gap, st.link});
      // glued to the previous token when there is no space and no break opportunity
      if (open) toks.back().space = false, glue.push_back(true); else glue.push_back(false);
      if (toks.size() == 1) glue.assign(1, false);
      gap = false;
      open = true;
    }
    Tok &t = toks.back();
    size_t b = o.text.size();
    utf8Put(o.text, cp);
    t.len += o.text.size() - b;
    t.w64 += glyphAdvance64(cfg.family, style & 3, size, cp == 0xa0 ? ' ' : cp);
  }
  std::vector<bool> glue;

  void addLine(Line l) {
    if (pending > 0) {
      if (!o.lines.empty()) {
        Line s{};
        s.word = l.word; s.src = l.src; s.h = (int16_t)pending; s.img = -1;
        s.flags = L_SPACE | (o.lines.back().flags & L_KEEP);
        if (breakNext) s.flags |= L_BREAK;
        o.lines.push_back(s);
      }
      pending = 0;
    }
    if (breakNext) { l.flags |= L_BREAK; breakNext = false; }
    if (!o.lines.empty() && (l.flags & L_BREAK) && (o.lines.back().flags & L_SPACE)) o.lines.pop_back();
    o.lines.push_back(l);
  }

  // Splits token i so that its first part plus a hyphen fits in `room`.
  bool hyphenate(size_t i, int room) {
    Tok &t = toks[i];
    if (!cfg.hyphenate || t.len < 5 || t.len > 90 || heading) return false;
    if ((i + 1 < toks.size() && glue[i + 1]) || glue[i]) return false;
    fz_hyphenator *h = hyphFor(cfg.lang);
    if (!h) return false;
    char out[400];
    bool ok = true;
    fz_var(ok);
    fz_try(g_fz) fz_hyphenate_word(g_fz, h, o.text.data() + t.text, t.len, out, sizeof out);
    fz_catch(g_fz) ok = false;
    if (!ok) return false;
    int hw = glyphAdvance64(cfg.family, t.style & 3, t.size, '-'), w = 0, bestW = 0, letters = 0;
    size_t in = 0, best = 0, total = strlen(out);
    for (const char *p = out, *e = out + total; p < e;) {
      const char *q = p;
      uint32_t c = utf8Next(p, e);
      if (c == 0xad) { if (w + hw <= room && letters >= 2) { best = in; bestW = w; } continue; }
      in += p - q; letters++;
      w += glyphAdvance64(cfg.family, t.style & 3, t.size, c);
      if (w > room) break;
    }
    if (!best || t.len - best < 2) return false;
    Tok rest = t;   // may be split again on the next line
    rest.text += best; rest.src += best; rest.len -= best; rest.w64 -= bestW; rest.space = false;
    t.style |= W_SOFT;
    // the visible part, with its hyphen, moves to the end of the text pool
    std::string part = o.text.substr(t.text, best) + "-";
    t.text = o.text.size(); t.len = part.size(); t.w64 = bestW + hw;
    o.text += part;
    toks.insert(toks.begin() + i + 1, rest);
    glue.insert(glue.begin() + i + 1, false);
    return true;
  }

  void splitLong(size_t i, int room) {  // a word wider than the line
    Tok &t = toks[i];
    const char *b = o.text.data() + t.text, *p = b, *e = b + t.len;
    int w = 0;
    while (p < e) {
      const char *q = p;
      int a = glyphAdvance64(cfg.family, t.style & 3, t.size, utf8Next(q, e));
      if (w + a > room && p > b) break;
      w += a; p = q;
    }
    if (p >= e) return;
    Tok r = t;
    uint16_t k = p - b;
    r.text += k; r.src += k; r.len -= k; r.w64 -= w; r.space = false;
    t.len = k; t.w64 = w;
    toks.insert(toks.begin() + i + 1, r);
    glue.insert(glue.begin() + i + 1, false);
  }

  void breakLines() {
    int left = (int)(st.left * cfg.size), align = st.align;
    if (align < 0 || align == 3 || align == 0) align = cfg.justify && !heading && !st.pre ? 3 : 0;
    float ind = first && !heading && (align == 3 || align == 0) && marker.empty() && !st.pre ? (st.indent >= 0 ? st.indent : cfg.indent / 100.f) : 0;
    if (cfg.indent == 0) ind = 0;
    if (first && !heading) pending = std::max(pending, cfg.paraSpacing * cfg.size / 100.f);
    int x0 = left + (int)(ind * cfg.size);
    int markerW = 0;
    if (!marker.empty()) markerW = textWidth(cfg.family, 0, cfg.size, marker.data(), marker.size()) + cfg.size / 4;
    size_t i = 0;
    bool lead = first;
    first = false;
    while (i < toks.size()) {
      int avail = (cfg.w - (lead ? x0 : left)) * 64, w = 0, gaps = 0;
      size_t j = i;
      while (j < toks.size()) {
        size_t k = j + 1;                              // unit: a token plus everything glued to it
        int uw = toks[j].w64;
        while (k < toks.size() && glue[k]) uw += toks[k++].w64;
        int sp = j > i && toks[j].space ? spaceW(cfg.family, toks[j].size) : 0;
        if (w + sp + uw <= avail) { w += sp + uw; gaps += sp > 0; j = k; continue; }
        if (hyphenate(j, avail - w - sp)) { w += sp + toks[j].w64; gaps += sp > 0; j++; break; }
        if (j == i) {                                  // nothing fits: cut it
          if (k - j > 1 && toks[j].w64 <= avail) { while (j + 1 < k && w + toks[j].w64 <= avail) w += toks[j++].w64; glue[j] = false; }
          else { splitLong(j, avail); w += toks[j].w64; j++; if (j < glue.size()) glue[j] = false; }
        }
        break;
      }
      bool lastLine = j >= toks.size();
      int extra = avail - w, x = (lead ? x0 : left) * 64;
      if (align == 1) x += extra / 2;
      else if (align == 2) x += extra;
      int maxSize = 0, stretch = align == 3 && !lastLine && gaps && extra < avail * 2 / 5 && extra / gaps < cfg.size * 64 * 9 / 10 ? extra : 0;
      Line l{};
      l.word = o.words.size(); l.src = toks[i].src; l.img = -1;
      if (lead && markerW) {
        o.words.push_back({(uint32_t)o.text.size(), l.src, (uint16_t)marker.size(), (int16_t)std::max(0, left - markerW), 0, (uint8_t)px(st.size), 0});
        o.text += marker;
        marker.clear();
      }
      int g = 0;
      for (size_t t = i; t < j; t++) {
        Tok &k = toks[t];
        if (t > i && k.space) { x += spaceW(cfg.family, k.size); g++; x += stretch * g / gaps - stretch * (g - 1) / gaps; }
        o.words.push_back({k.text, k.src, k.len, (int16_t)((x + 32) >> 6), (uint8_t)(k.style | (k.space || !t ? 0 : W_JOIN)), k.size, k.link});
        x += k.w64;
        maxSize = std::max<int>(maxSize, (k.style & (W_SUP | W_SUB)) ? px(st.size) : k.size);
      }
      l.n = o.words.size() - l.word;
      l.h = std::max(maxSize * cfg.lineSpacing / 100, maxSize);
      FontMetrics m = fontMetrics(cfg.family, maxSize);
      l.base = (l.h - (m.ascent + m.descent)) / 2 + m.ascent;
      if (heading) l.flags = L_KEEP;
      addLine(l);
      lead = false;
      i = j;
    }
  }
};
}  // namespace

void layoutHtml(const std::string &html, size_t begin, size_t end, const std::string &prefix, const Css &css, const LayoutCfg &cfg, const ImgSize &is, Laid &out) {
  Builder b(cfg, out, is);
  std::vector<Open> stack;
  std::vector<int> lists;  // -1 bullets, otherwise the last number
  out.text.reserve((end - begin) + (end - begin) / 16);
  static const float HS[] = {1.6f, 1.4f, 1.2f, 1.1f, 1.f, 1.f};

  auto onTag = [&](const Tag &t, bool live) {
    const std::string &n = t.name;
    bool block = isBlockTag(n);
    if (t.close) {
      int k = (int)stack.size() - 1;
      while (k >= 0 && stack[k].name != n) k--;
      if (k < 0) { if (block) b.flush(true); return; }
      bool cell = n == "td" || n == "th";
      if (cell) b.cell(t.begin);
      while ((int)stack.size() > k) {
        Open &o = stack.back();
        if (o.block) { b.flush(true); b.space(o.mbot); b.heading = 0; }
        if (o.list) lists.pop_back();
        b.st = o.saved;
        stack.pop_back();
      }
      return;
    }
    if (n == "br") { b.flush(false); return; }
    if (n == "hr") { if (live) b.rule(t.begin); return; }
    if (n == "mbp:pagebreak") { b.flush(true); b.breakNext = true; return; }
    if (n == "img" || n == "image") {
      if (!live) return;
      std::string s = t.attr("src");
      if (s.empty()) s = t.attr("xlink:href");
      if (s.empty()) s = t.attr("href");
      if (s.empty()) s = t.attr("l:href");
      if (s.empty()) { s = t.attr("recindex"); if (!s.empty()) s = "rec:" + s; }
      if (!s.empty()) b.image(s, t.begin);
      return;
    }
    static const char *VOID[] = {"meta", "link", "input", "col", "area", "base", "wbr", "source", "embed", "param", "track", "empty-line"};
    for (auto v : VOID) if (n == v) { if (n == "empty-line") { b.flush(true); b.space(1); } return; }

    // HTML lets <p> and <li> close themselves
    if ((n == "p" || n == "li") && !stack.empty() && stack.back().name == n) {
      b.flush(true); b.space(stack.back().mbot); b.st = stack.back().saved; stack.pop_back();
    }
    Open o{n, b.st, 0, block, 0};
    if (block) b.flush(true);
    Style &s = b.st;
    Decl d;
    bool h = n.size() == 2 && n[0] == 'h' && n[1] >= '1' && n[1] <= '6';
    float base = s.size;
    if (h) { b.heading = n[1] - '0'; s.bold = true; s.size = HS[n[1] - '1']; s.align = -1; s.indent = 0; d.mtop = 1.f; d.mbot = .6f; base = 1; }
    else if (n == "title" || n == "subtitle") { b.heading = 2; s.bold = true; s.size = n == "title" ? 1.3f : 1.1f; s.align = 1; d.mtop = d.mbot = .8f; }  // FB2
    else if (n == "b" || n == "strong" || n == "th") s.bold = true;
    else if (n == "i" || n == "em" || n == "cite" || n == "dfn" || n == "var" || n == "emphasis" || n == "epigraph") s.italic = true;
    else if (n == "u" || n == "ins") s.uline = true;
    else if (n == "sup") s.sup = true;
    else if (n == "sub") s.sub = true;
    else if (n == "small") s.size *= .85f;
    else if (n == "big") s.size *= 1.2f;
    else if (n == "center") s.align = 1;
    else if (n == "text-author") { s.align = 2; s.italic = true; }
    else if (n == "pre") { s.pre = true; s.size *= .85f; s.align = 0; }
    else if (n == "head" || n == "script" || n == "style") s.hidden = true;
    else if (n == "blockquote" || n == "dd" || n == "epigraph") { s.left += 1; if (n == "blockquote") d.mtop = d.mbot = .5f; }
    else if (n == "ul" || n == "ol") { lists.push_back(n == "ul" ? -1 : 0); o.list = 1; s.left += 1.4f; s.indent = 0; if (lists.size() == 1) d.mtop = d.mbot = .4f; }
    else if (n == "li") {
      if (!lists.empty() && lists.back() >= 0) b.marker = std::to_string(++lists.back()) + "."; else b.marker = "•";
      s.indent = 0;
    }
    else if (n == "font") { std::string z = t.attr("size"); if (!z.empty()) { int v = atoi(z.c_str()); if (z[0] == '+' || z[0] == '-') v += 3; static const float F[] = {.7f, .7f, .85f, 1, 1.15f, 1.35f, 1.6f, 1.9f}; s.size = F[std::clamp(v, 0, 7)]; } }

    css.apply(n, t.attr("class"), d);
    std::string sty = t.attr("style");
    if (!sty.empty()) d.merge(Css::parse(sty.data(), sty.size()));
    std::string al = lower(t.attr("align"));
    if (!al.empty() && block) { d.has |= Decl::ALIGN; d.align = al == "center" ? 1 : al == "right" ? 2 : al == "justify" ? 3 : 0; }
    if (n == "p" && !t.attr("width").empty()) { float f; if (cssLen(t.attr("width"), f)) { d.has |= Decl::INDENT; d.indent = std::clamp(f, 0.f, 4.f); } }  // Mobipocket indent
    if (d.has & Decl::ALIGN) s.align = d.align;
    if (d.has & Decl::BOLD) s.bold = d.bold;
    if (d.has & Decl::ITALIC) s.italic = d.italic;
    if (d.has & Decl::ULINE) s.uline = d.uline;
    if (d.has & Decl::HIDDEN) s.hidden |= d.hidden;
    if (d.has & Decl::SIZE) s.size = std::clamp(base * d.size, .6f, 2.2f);
    if (d.has & Decl::INDENT) s.indent = d.indent;
    if (n == "a") {
      std::string to = t.attr("href");
      if (to.empty()) to = t.attr("xlink:href");
      if (to.empty()) to = t.attr("l:href");
      if (to.empty() && !t.attr("filepos").empty()) to = "filepos:" + t.attr("filepos");   // Mobipocket
      if (!to.empty() && out.links.size() < 65000) { out.links.push_back(to); s.link = out.links.size(); s.uline = true; }  // there is no color to tell it by
    }
    if (block && n != "body" && n != "html" && (d.has & Decl::MLEFT)) s.left = std::min(s.left + d.mleft, 5.f);
    if (block && d.brk && live && !out.lines.empty()) b.breakNext = true;
    if (block) { if (live) b.space(d.mtop); o.mbot = d.mbot; }
    if (t.selfClose) { if (o.list) lists.pop_back(); if (block) b.flush(true); b.heading = h ? 0 : b.heading; b.st = o.saved; return; }
    stack.push_back(std::move(o));
  };

  HtmlScan pre(prefix.data(), 0, prefix.size());
  while (auto k = pre.next()) if (k == HtmlScan::TAG) onTag(pre.tag, false);
  HtmlScan sc(html.data(), begin, end);
  while (auto k = sc.next()) {
    if (k == HtmlScan::TEXT) b.text(html.data(), sc.textBegin, sc.textEnd);
    else if (sc.tag.name != "html") onTag(sc.tag, true);
  }
  b.flush(true);
  b.paginate();
}

void drawPage(Canvas &c, const Laid &l, int page, const LayoutCfg &cfg, int x, int y, const ImgDraw &img) {
  if (page < 0 || page >= (int)l.pages.size()) return;
  const PageRef &p = l.pages[page];
  for (uint32_t i = p.line; i < p.line + p.n; i++) {
    const Line &ln = l.lines[i];
    if (ln.img >= 0) {
      const ImgRef &r = l.imgs[ln.img];
      int off = p.n == 1 ? (cfg.h - r.h) / 2 : 4;      // a picture alone on its page is centred
      img(r, {x + (cfg.w - r.w) / 2, y + off, r.w, r.h});
    } else if (ln.flags & L_RULE) c.fill({x + cfg.w / 3, y + ln.h / 2, cfg.w / 3, 2}, MID);
    for (uint32_t w = ln.word; w < ln.word + ln.n; w++) {
      const Word &k = l.words[w];
      int by = y + ln.base - (k.style & W_SUP ? cfg.size * 35 / 100 : 0) + (k.style & W_SUB ? cfg.size * 15 / 100 : 0);
      int tw = drawText(c, cfg.family, k.style & 3, k.size, x + k.x, by, l.text.data() + k.text, k.len);
      if (k.style & W_ULINE) c.fill({x + k.x, by + std::max(2, k.size / 10), tw, 2}, INK);
    }
    y += ln.h;
  }
}

std::vector<Chunk> splitHtml(const std::string &h, size_t target) {
  std::vector<Chunk> out;
  Chunk cur{0, 0, ""};
  std::vector<std::pair<std::string, std::string>> open;  // name, source of the start tag
  HtmlScan s(h.data(), 0, h.size());
  while (auto k = s.next()) {
    if (k == HtmlScan::TEXT) {
      // text without tags (plain text files): cut at a blank
      while (s.textEnd - cur.begin > target * 2 && s.textEnd > cur.begin) {
        size_t c = std::max<size_t>(cur.begin + target, s.textBegin);
        while (c < s.textEnd && !ws(h[c])) c++;
        if (c >= s.textEnd) break;
        cur.end = c;
        out.push_back(cur);
        cur.begin = c;
        cur.prefix.clear();
        for (auto &o : open) cur.prefix += o.second;
      }
      continue;
    }
    const Tag &t = s.tag;
    bool block = isBlockTag(t.name);
    if (block && !t.close && t.begin - cur.begin > target) {
      cur.end = t.begin;
      out.push_back(cur);
      cur.begin = t.begin;
      cur.prefix.clear();
      for (auto &o : open) cur.prefix += o.second;
    }
    if (t.close) {
      for (int i = (int)open.size() - 1; i >= 0; i--) if (open[i].first == t.name) { open.resize(i); break; }
    } else if (!t.selfClose && t.name != "br" && t.name != "img" && t.name != "hr" && t.name != "meta" && t.name != "link" && t.name != "head") {
      if ((t.name == "p" || t.name == "li") && !open.empty() && open.back().first == t.name) open.pop_back();
      open.push_back({t.name, h.substr(t.begin, t.end - t.begin)});
    }
  }
  cur.end = h.size();
  if (cur.end > cur.begin || out.empty()) out.push_back(cur);
  return out;
}
