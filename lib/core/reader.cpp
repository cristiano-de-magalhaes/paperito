#include "i18n.h"
#include "reader.h"
#include "plat.h"
#include "toml.h"
#include <algorithm>
#include <cmath>
#include <cstring>
#include <sys/stat.h>

// ---------------------------------------------------------------- settings
std::string stateDir() {
  std::string r = intRoot();
  if (r.empty()) r = sdRoot();
  if (r.empty()) return "";
  std::string d = r + "/.paperito";
  mkdir(d.c_str(), 0777);
  return d;
}

template <class F> static void eachLine(const std::string &s, F f) {
  for (size_t i = 0; i < s.size();) {
    size_t e = std::min(s.find('\n', i), s.size()), q = s.find('=', i);
    if (q != std::string::npos && q < e) f(s.substr(i, q - i), s.substr(q + 1, e - q - 1));
    i = e + 1;
  }
}

// Up to 0.2.0 everything was in one file of the internal memory.
static void loadLegacySettings(Settings &s) {
  eachLine(readFile(stateDir() + "/settings.txt"), [&](const std::string &k, const std::string &v) {
    int n = atoi(v.c_str());
    if (k == "font") s.font = v; else if (k == "size") s.size = std::clamp(n, 18, 60); else if (k == "line") s.line = std::clamp(n, 100, 220);
    else if (k == "para") s.para = std::clamp(n, 0, 200); else if (k == "indent") s.indent = std::clamp(n, 0, 400);
    else if (k == "margin") s.marginMm = std::clamp(n, 1, 8); else if (k == "justify") s.justify = n; else if (k == "hyphen") s.hyphen = n;
    else if (k == "pdfview") s.pdfView = std::clamp(n, 0, 2); else if (k == "clean") s.cleanEvery = std::clamp(n, 1, 50); else if (k == "sleep") s.sleepMin = std::max(0, n);
    else if (k == "tab") s.tab = std::clamp(n, 0, 2); else if (k == "book") s.book = v; else if (k == "recent") s.recent.push_back(v);
    else if (k == "badge") s.badge = v; else if (k == "badgepage") s.badgePage = std::max(0, n); else if (k == "badgerot") s.badgeRot = n & 3;
    else if (k == "badgefill") s.badgeFill = n; else if (k == "badgefull") s.badgeFull = n;
    else if (k == "lang") { for (int i = 0; i < LANGS; i++) if (v == LANG_CODE[i]) uiLang = i; }
    else if (k == "day") s.day = v; else if (k == "daysecs") s.daySecs = n; else if (k == "daypages") s.dayPages = n;
  });
}

static const char *const PDF_VIEW[] = {"page", "crop", "text"};

bool Settings::read(const std::string &root) {
  if (root.empty()) return false;
  std::string dir = root + "/paperito_cnfg", src = readFile(dir + "/settings.toml");
  if (src.empty()) src = readFile(dir + "/settings.toml.tmp");     // the power went out between two names
  int known = 0;
  tomlRead(src, [&](const std::string &t, const std::string &k, const std::vector<std::string> &a) {
    if (a.empty()) return;
    const std::string &v = a[0];
    int n = atoi(v.c_str());
    bool on = v == "true";
    known++;
    if (t.empty() && k == "language") { for (int i = 0; i < LANGS; i++) if (v == LANG_CODE[i]) uiLang = i; }
    else if (t == "reader") {
      if (k == "font") font = v; else if (k == "font_size") size = std::clamp(n, 18, 60);
      else if (k == "line_spacing") line = std::clamp((int)(atof(v.c_str()) * 100 + .5), 100, 220);
      else if (k == "paragraph_spacing") para = std::clamp(n, 0, 200); else if (k == "indent") indent = std::clamp(n, 0, 400);
      else if (k == "margin_mm") marginMm = std::clamp(n, 1, 8); else if (k == "justify") justify = on; else if (k == "hyphenation") hyphen = on;
      else if (k == "pdf_view") { for (int i = 0; i < 3; i++) if (v == PDF_VIEW[i]) pdfView = i; }
      else known--;
    } else if (t == "device") {
      if (k == "full_refresh_every") cleanEvery = std::clamp(n, 1, 50); else if (k == "power_off_after_min") sleepMin = std::max(0, n);
      else known--;
    } else if (t == "badge") {
      if (k == "file") badge = v; else if (k == "page") badgePage = std::max(0, n - 1); else if (k == "rotation") badgeRot = n / 90 & 3;
      else if (k == "fill") badgeFill = on; else if (k == "full_screen") badgeFull = on;
      else known--;
    } else known--;
  });
  if (!known) return false;
  src = readFile(dir + "/state.toml");
  if (src.empty()) src = readFile(dir + "/state.toml.tmp");
  tomlRead(src, [&](const std::string &t, const std::string &k, const std::vector<std::string> &a) {
    if (k == "recent") { recent = a; if (recent.size() > 4) recent.resize(4); }
    if (a.empty()) return;
    int n = atoi(a[0].c_str());
    if (k == "tab") tab = std::clamp(n, 0, 2); else if (k == "book") book = a[0];
    else if (t == "today") { if (k == "date") day = a[0]; else if (k == "seconds") daySecs = n; else if (k == "pages") dayPages = n; }
  });
  return true;
}

void Settings::load() {
  onCard = !sdRoot().empty();
  if (!read(sdRoot()) && !read(intRoot())) loadLegacySettings(*this);
}

bool Settings::adoptCard() {
  if (onCard || sdRoot().empty()) return false;
  onCard = true;
  prefsWritten.clear(); stateWritten.clear();      // it has none of ours yet
  std::string b = book;
  bool ok = read(sdRoot());
  book = b;
  return ok;
}

std::string Settings::prefs() const {
  std::string s = "# Paperito: preferences. Edit them with the card in a computer.\n\n";
  auto put = [&](const char *k, const std::string &v) { s += std::string(k) + " = " + v + "\n"; };
  auto num = [&](const char *k, int v) { put(k, std::to_string(v)); };
  auto flag = [&](const char *k, bool v) { put(k, v ? "true" : "false"); };
  char l[16];
  snprintf(l, sizeof l, "%d.%02d", line / 100, line % 100);
  put("language", tomlStr(LANG_CODE[uiLang]));
  s += "\n[reader]\n";
  put("font", tomlStr(font)); num("font_size", size); put("line_spacing", l);
  num("paragraph_spacing", para); num("indent", indent); num("margin_mm", marginMm);
  flag("justify", justify); flag("hyphenation", hyphen); put("pdf_view", tomlStr(PDF_VIEW[pdfView]));
  s += "\n[device]\n";
  num("full_refresh_every", cleanEvery); num("power_off_after_min", sleepMin);
  s += "\n[badge]\n";
  put("file", tomlStr(badge)); num("page", badgePage + 1); num("rotation", badgeRot * 90);
  flag("fill", badgeFill); flag("full_screen", badgeFull);
  return s;
}

std::string Settings::state() const {
  std::string s = "# Paperito: where you left off. Written by the device.\n\ntab = " + std::to_string(tab) + "\nbook = " + tomlStr(book) + "\nrecent = [";
  for (size_t i = 0; i < recent.size(); i++) s += (i ? ", " : "") + tomlStr(recent[i]);
  return s + "]\n\n[today]\ndate = " + tomlStr(day) + "\nseconds = " + std::to_string(daySecs) + "\npages = " + std::to_string(dayPages) + "\n";
}

static bool writeConfig(const char *name, const std::string &s, std::string &written) {
  if (s == written) return true;
  bool ok = false;
  for (auto &r : {sdRoot(), intRoot()}) if (!r.empty()) {
    std::string d = r + "/paperito_cnfg";
    mkdir(d.c_str(), 0777);
    ok |= writeFile(d + "/" + name, s);
  }
  if (ok) written = s; else logf_("%s was not saved", name);
  return ok;
}
void Settings::savePrefs() { writeConfig("settings.toml", prefs(), prefsWritten); }
void Settings::save() { savePrefs(); writeConfig("state.toml", state(), stateWritten); }

std::string configDir() {
  std::string r = sdRoot();
  if (r.empty()) r = intRoot();
  if (r.empty()) return "";
  r += "/paperito_cnfg";
  mkdir(r.c_str(), 0777);
  return r;
}

// ---------------------------------------------------------------- opening
std::string Reader::bookKey() const {
  char b[16];
  snprintf(b, sizeof b, "%08x", (unsigned)hash32(baseName(path) + std::to_string(fileSize(path))));  // follows the file when it moves
  return b;
}

bool Reader::open(const std::string &p, std::string &err) {
  close();
  uint32_t t0 = nowMs();
  auto b = openBook(p, err);
  if (!b) return false;
  book = std::move(b);
  path = p;
  pos = Pos();
  marks.clear();
  bookSecs = turns = 0;
  secsPerPage = 45;
  resolved.assign(book->paged() ? 0 : book->spineCount(), false);
  loadState();
  applySettings();
  if (!rendered() && laid.pages.empty()) { err = tr("Não há texto legível neste livro."); book.reset(); return false; }
  set.book = p;
  set.recent.erase(std::remove(set.recent.begin(), set.recent.end(), p), set.recent.end());
  set.recent.insert(set.recent.begin(), p);
  if (set.recent.size() > 4) set.recent.resize(4);
  lastTurn = nowMs();
  logf_("open %s: %u ms, %d sections", baseName(p).c_str(), (unsigned)(nowMs() - t0), book->spineCount());
  return true;
}

void Reader::close() {
  if (book) { dirty = true; saveIfDirty(); }
  book.reset();
  html.clear(); html.shrink_to_fit();
  wHtml.clear(); wHtml.shrink_to_fit();
  chunks.clear(); wChunks.clear();
  laid = Laid();
  counts.clear();
  htmlSpine = aheadPage = -1;
  curOk = false;
}

bool Reader::loadLegacy(const std::string &file) {   // up to 0.2.0
  std::string s = readFile(file);
  eachLine(s, [&](const std::string &k, const std::string &v) {
    if (k == "pos") { unsigned o = 0; sscanf(v.c_str(), "%d %u", &pos.spine, &o); pos.off = o; }
    else if (k == "secs") bookSecs = atoi(v.c_str());
    else if (k == "turns") turns = atoi(v.c_str());
    else if (k == "spp") secsPerPage = std::clamp((float)atof(v.c_str()), 3.f, 180.f);
    else if (k == "mark") {
      Mark m; unsigned o = 0; int n = 0; char date[24] = "";
      if (sscanf(v.c_str(), "%d %u %d %23[^|]|%n", &m.pos.spine, &o, &m.permille, date, &n) >= 3) {
        m.pos.off = o; m.date = trim(date); if (n) m.snippet = v.substr(n);
        if (m.date == "-") m.date.clear();
        if (m.pos.spine >= 0 && m.pos.spine < book->spineCount()) marks.push_back(m);
      }
    }
  });
  return !s.empty();
}

void Reader::loadState() {
  std::string src, key = bookKey();
  for (auto &r : {sdRoot(), intRoot()}) for (const char *end : {".toml", ".toml.tmp"})
    if (src.empty() && !r.empty()) src = readFile(r + "/paperito_cnfg/books/" + key + end);
  if (src.empty()) loadLegacy(stateDir() + "/" + key + ".txt");
  tomlRead(src, [&](const std::string &t, const std::string &k, const std::vector<std::string> &a) {
    if (t == "bookmark") {
      if (k.empty()) { marks.push_back(Mark{Pos(), 0, "", ""}); return; }
      if (marks.empty() || a.empty()) return;
      Mark &m = marks.back();
      if (k == "section") m.pos.spine = atoi(a[0].c_str()); else if (k == "offset") m.pos.off = strtoul(a[0].c_str(), nullptr, 10);
      else if (k == "permille") m.permille = atoi(a[0].c_str()); else if (k == "date") m.date = a[0]; else if (k == "text") m.snippet = a[0];
    } else if (t.empty() && !a.empty()) {
      if (k == "section") pos.spine = atoi(a[0].c_str()); else if (k == "offset") pos.off = strtoul(a[0].c_str(), nullptr, 10);
      else if (k == "seconds_read") bookSecs = atoi(a[0].c_str()); else if (k == "pages_turned") turns = atoi(a[0].c_str());
      else if (k == "seconds_per_page") secsPerPage = std::clamp((float)atof(a[0].c_str()), 3.f, 180.f);
    }
  });
  int n = book->spineCount();
  marks.erase(std::remove_if(marks.begin(), marks.end(), [n](const Mark &m) { return m.pos.spine < 0 || m.pos.spine >= n; }), marks.end());
  pos.spine = std::clamp(pos.spine, 0, n - 1);
}

void Reader::saveState() {
  std::string d = configDir();
  if (d.empty()) return;
  mkdir((d += "/books").c_str(), 0777);
  char b[160];
  std::string s = "title = " + tomlStr(book->title) + "\n";
  snprintf(b, sizeof b, "section = %d\noffset = %u\nseconds_read = %d\npages_turned = %d\nseconds_per_page = %.1f\n", pos.spine, (unsigned)pos.off, bookSecs, turns, secsPerPage);
  s += b;
  for (auto &m : marks) {
    snprintf(b, sizeof b, "\n[[bookmark]]\nsection = %d\noffset = %u\npermille = %d\n", m.pos.spine, (unsigned)m.pos.off, m.permille);
    s += b;
    s += "date = " + tomlStr(m.date) + "\ntext = " + tomlStr(m.snippet) + "\n";
  }
  if (!writeFile(d + "/" + bookKey() + ".toml", s)) dirty = true;      // the next turn tries again
}

void Reader::saveIfDirty() {
  if (!dirty || !book) return;
  dirty = false;
  saveState();
  set.save();
}

// ---------------------------------------------------------------- layout
void Reader::resize(int w, int h) { areaW = w; areaH = h; }

void Reader::applySettings() {
  if (!book) return;
  int fam = 0;
  for (int i = 0; i < fontCount(); i++) if (set.font == fontName(i)) fam = i;
  cfg.family = fam;
  cfg.w = areaW - 2 * margin(); cfg.h = areaH - 2 * margin();
  cfg.size = set.size; cfg.lineSpacing = set.line; cfg.paraSpacing = set.para; cfg.indent = set.indent;
  cfg.justify = set.justify; cfg.hyphenate = set.hyphen;
  cfg.lang = book->lang.empty() ? "pt" : book->lang;
  htmlSpine = -1;
  laid = Laid();
  curOk = false;
  aheadPage = -1;
  counts.assign(rendered() ? 0 : book->spineCount(), {});
  wHtml.clear(); wChunks.clear(); wAt = 0; todo = 0;
  if (!rendered()) loadCounts();
  locate();
}

void Reader::layInto(const std::string &h, const Chunk &c, int spine, Laid &out) {
  out = Laid();
  layoutHtml(h, c.begin, c.end, c.prefix, book->css, cfg, [&](const std::string &p, ImageInfo &i) {
    auto s = book->resource(spine, p);
    return s && imageSize(*s, i);
  }, out);
}

void Reader::loadSpine(int s) {
  if (htmlSpine == s) return;
  html = book->spineHtml(s);
  chunks = splitHtml(html);
  htmlSpine = s;
  chunk = -1;
  if (s < (int)resolved.size() && !resolved[s]) {
    resolved[s] = true;
    for (auto &t : book->toc) if (t.spine == s) book->resolve(t, html);
  }
}

void Reader::layChunk(int c) {
  if (chunk == c) return;
  layInto(html, chunks[c], htmlSpine, laid);
  chunk = c;
  auto &k = counts[htmlSpine];
  if (k.size() != chunks.size()) k.assign(chunks.size(), 0xffff);
  k[c] = laid.pages.size();
}

void Reader::locate() {
  curOk = false;
  if (rendered()) { pos.spine = std::clamp(pos.spine, 0, book->spineCount() - 1); pos.off = 0; return; }
  int s = pos.spine;
  loadSpine(s);
  int c = 0;
  while (c + 1 < (int)chunks.size() && chunks[c + 1].begin <= pos.off) c++;
  layChunk(c);
  if (laid.pages.empty()) {  // blank section: move on to the next text
    for (int dir : {1, -1})
      for (int k = s; k >= 0 && k < book->spineCount(); k += dir) {
        loadSpine(k);
        for (size_t i = 0; i < chunks.size(); i++) { layChunk(i); if (!laid.pages.empty()) { pg = 0; setPos(); return; } }
      }
    return;
  }
  pg = laid.pageOf(pos.off);
}

void Reader::setPos() {
  pos.spine = htmlSpine;
  // keep offset 0 for the first page, so that it stays put when the layout changes
  pos.off = pg == 0 && chunk == 0 ? 0 : laid.pages[pg].src;
}

void Reader::go(Pos p) { pos = p; pos.spine = std::clamp(pos.spine, 0, book->spineCount() - 1); locate(); dirty = true; lastTurn = nowMs(); }

bool Reader::turn(int dir) {
  if (!book) return false;
  if (rendered()) {
    int n = pos.spine + dir;
    if (n < 0 || n >= book->spineCount()) return false;
    pos = {n, 0};
    curOk = false;
  } else {
    if (pg + dir >= 0 && pg + dir < (int)laid.pages.size()) pg += dir;
    else {
      Pos back = pos;
      int s = htmlSpine, c = chunk;
      for (;;) {
        c += dir;
        if (c < 0 || c >= (int)chunks.size()) {
          s += dir;
          if (s < 0 || s >= book->spineCount()) { pos = back; locate(); return false; }
          loadSpine(s);
          c = dir > 0 ? 0 : (int)chunks.size() - 1;
        }
        layChunk(c);
        if (!laid.pages.empty()) break;
      }
      pg = dir > 0 ? 0 : (int)laid.pages.size() - 1;
    }
    setPos();
    curOk = false;
  }
  touched();
  turns++;
  set.dayPages++;
  dirty = true;
  return true;
}

void Reader::touched() {
  uint32_t now = nowMs();
  float s = (now - lastTurn) / 1000.f;
  lastTurn = now;
  if (s < 1.5f) return;          // leafing through
  if (s > 180) s = 60;           // left on the table
  else secsPerPage = secsPerPage * .9f + s * .1f;
  Clock c = platClock();
  char d[16];
  snprintf(d, sizeof d, "%04d-%02d-%02d", c.year, c.month, c.day);
  if (set.day != d) { set.day = d; set.daySecs = set.dayPages = 0; }
  bookSecs += (int)(s + .5f);
  set.daySecs += (int)(s + .5f);
}

const Bitmap &Reader::page() {
  if (curOk) return cur;
  curOk = true;
  if (rendered()) {
    int m = margin();
    if (aheadPage == pos.spine) { std::swap(cur, ahead); aheadPage = -1; return cur; }
    if (!book->renderPage(pos.spine, cur, areaW - 2 * m, areaH - 2 * m, set.pdfView == (int)PdfView::CROP)) {
      Canvas c; c.w = cur.w; c.h = cur.h; c.px = cur.px.data(); c.clip = {0, 0, c.w, c.h};
      uiParagraph(c, {20, c.h / 2 - 40, c.w - 40, 100}, tr("Não foi possível desenhar esta página. Ela pode ser grande demais para a memória do aparelho."), 24, ST_REG, CENTER, DARK);
    }
    return cur;
  }
  cur.w = areaW; cur.h = areaH;
  cur.px.assign(areaW * areaH, 255);
  Canvas c; c.w = areaW; c.h = areaH; c.px = cur.px.data(); c.clip = {0, 0, areaW, areaH};
  drawPage(c, laid, pg, cfg, margin(), margin(), [&](const ImgRef &r, Rect q) {
    auto s = book->resource(htmlSpine, r.path);
    Bitmap b;
    if (s && imageDecode(*s, q.w, q.h, b)) blit(c, b, q.x, q.y);
    else { c.frame(q, MID, 1); uiText(c, q, tr("imagem"), 22, ST_REG, CENTER, DARK); }
  });
  return cur;
}

// ---------------------------------------------------------------- numbers
int Reader::est(int s) const {
  if (rendered()) return 1;
  const auto &k = counts[s];
  int n = 0, unknown = 0;
  for (uint16_t v : k) if (v == 0xffff) unknown++; else n += v;
  if (!k.empty() && !unknown) return n;
  uint32_t bytes = 0, pages = 0;
  for (size_t i = 0; i < counts.size(); i++) {
    int kn = 0; bool full = !counts[i].empty();
    for (uint16_t v : counts[i]) if (v == 0xffff) full = false; else kn += v;
    if (full && kn) { bytes += book->spineSize(i); pages += kn; }
  }
  float per = pages ? (float)bytes / pages : 1500;
  return std::max(1, (int)(book->spineSize(s) / per + .5f));
}
bool Reader::totalKnown() const { return rendered() || todo >= (int)counts.size(); }
int Reader::pageTotal() const { if (!book) return 0; int n = 0; for (int i = 0; i < book->spineCount(); i++) n += est(i); return std::max(1, n); }
int Reader::pageAt(Pos p) const {
  int n = 0;
  for (int i = 0; i < p.spine && i < book->spineCount(); i++) n += est(i);
  if (rendered()) return n + 1;
  if (p.spine == htmlSpine) {
    const auto &k = counts[htmlSpine];
    size_t c = 0;
    while (c + 1 < chunks.size() && chunks[c + 1].begin <= p.off) c++;
    for (size_t i = 0; i < c; i++) n += k[i] != 0xffff ? k[i] : est(htmlSpine) / chunks.size();
    if ((int)c == chunk) return n + laid.pageOf(p.off) + 1;
  }
  uint32_t sz = std::max<uint32_t>(1, book->spineSize(p.spine));
  return n + std::min(est(p.spine), (int)((uint64_t)p.off * est(p.spine) / sz) + 1);
}
int Reader::pageNumber() const { return book ? pageAt(pos) : 0; }
int Reader::permille() const {
  int t = pageTotal(), n = pageNumber();
  return t <= 1 ? 1000 : std::clamp((n - 1) * 1000 / (t - 1), 0, 1000);
}
int Reader::minutesLeft() const { return (int)((pageTotal() - pageNumber()) * secsPerPage / 60); }

static int tocAt(const Book &b, Pos p) {
  int r = -1;
  for (size_t i = 0; i < b.toc.size(); i++) if (b.toc[i].spine < p.spine || (b.toc[i].spine == p.spine && b.toc[i].off <= p.off)) r = i;
  return r;
}
std::string Reader::chapterAt(Pos p) const { int i = book ? tocAt(*book, p) : -1; return i < 0 ? "" : book->toc[i].title; }
int Reader::chapterLeft() const {
  if (!book || book->toc.empty()) return -1;
  int here = pageNumber();
  for (auto &t : book->toc) if (t.spine > pos.spine || (t.spine == pos.spine && t.off > pos.off)) return std::max(0, pageAt({t.spine, t.off}) - here - 1);
  return pageTotal() - here;
}

void Reader::goPermille(int v) {
  int target = (int)((int64_t)v * (pageTotal() - 1) / 1000), s = 0;
  while (s + 1 < book->spineCount() && target >= est(s)) target -= est(s++);
  if (rendered()) { go({s, 0}); return; }
  uint32_t off = (uint64_t)target * book->spineSize(s) / std::max(1, est(s));
  go({s, off});
  setPos();
}
void Reader::goToc(int i) {
  TocItem &t = book->toc[i];
  if (!rendered() && !book->paged()) loadSpine(t.spine);
  go({t.spine, t.off});
}

std::string Reader::linkAt(int x, int y) const {
  if (!book || rendered() || pg >= (int)laid.pages.size()) return "";
  const PageRef &p = laid.pages[pg];
  int top = margin(), best = 18 * 18 + 1, link = 0;      // a finger is wider than a footnote number
  for (uint32_t i = p.line; i < p.line + p.n; top += laid.lines[i++].h)
    for (uint32_t w = laid.lines[i].word; w < laid.lines[i].word + laid.lines[i].n; w++) {
      const Word &k = laid.words[w];
      if (!k.link) continue;
      int l = margin() + k.x, r = l + textWidth(cfg.family, k.style & 3, k.size, laid.text.data() + k.text, k.len);
      int dx = std::max({l - x, x - r, 0}), dy = std::max({top - y, y - top - laid.lines[i].h, 0}), d = dx * dx + dy * dy;
      if (d < best) { best = d; link = k.link; }
    }
  return link ? laid.links[link - 1] : "";
}

// ---------------------------------------------------------------- bookmarks
int Reader::findMark() const {
  for (size_t i = 0; i < marks.size(); i++) {
    if (marks[i].pos.spine != pos.spine) continue;
    if (rendered()) return i;
    uint32_t o = marks[i].pos.off, a = pos.off, e = pg + 1 < (int)laid.pages.size() ? laid.pages[pg + 1].src : chunk >= 0 && chunk < (int)chunks.size() ? chunks[chunk].end : 0;
    if (o >= a && o < std::max(e, a + 1)) return i;
  }
  return -1;
}
void Reader::toggleMark() {
  int i = findMark();
  if (i >= 0) marks.erase(marks.begin() + i);
  else {
    Mark m;
    m.pos = pos;
    m.permille = permille();
    Clock c = platClock();
    char d[24] = "";
    if (c.valid) snprintf(d, sizeof d, "%02d/%02d/%04d", c.day, c.month, c.year);
    m.date = d;
    if (!rendered()) {
      const PageRef &p = laid.pages[pg];
      for (uint32_t l = p.line; l < p.line + p.n && m.snippet.size() < 90; l++)
        for (uint32_t w = laid.lines[l].word; w < laid.lines[l].word + laid.lines[l].n; w++) {
          const Word &k = laid.words[w];
          if (!m.snippet.empty() && !(k.style & W_JOIN)) m.snippet += ' ';
          m.snippet += laid.text.substr(k.text, k.style & W_SOFT ? k.len - 1 : k.len);
          if (w + 1 == laid.lines[l].word + laid.lines[l].n && (laid.lines[l].flags & L_KEEP)) m.snippet += " –";
        }
      while (m.snippet.size() > 110) m.snippet.pop_back();
      while (!m.snippet.empty() && !utf8Valid(m.snippet.data(), m.snippet.size())) m.snippet.pop_back();
      if (!m.snippet.empty() && ((uint8_t)m.snippet.back() & 0xc0) == 0xc0) m.snippet.pop_back();
    }
    marks.push_back(m);
    std::sort(marks.begin(), marks.end(), [](const Mark &a, const Mark &b) { return a.pos.spine != b.pos.spine ? a.pos.spine < b.pos.spine : a.pos.off < b.pos.off; });
  }
  dirty = true;
  saveIfDirty();
}

// ---------------------------------------------------------------- background work
void Reader::loadCounts() {
  std::string s = readFile(stateDir() + "/" + bookKey() + ".pg");
  if (atoll(s.c_str()) != (long long)cfg.key()) return;
  size_t i = s.find('\n');
  for (size_t k = 0; k < counts.size() && i != std::string::npos; k++) {
    size_t e = s.find('\n', i + 1);
    if (e == std::string::npos) return;
    const char *p = s.c_str() + i + 1, *q = s.c_str() + e;
    while (p < q) { char *n; long v = strtol(p, &n, 10); if (n == p) break; counts[k].push_back(v); p = n; }
    i = e;
    todo = k + 1;
  }
}
void Reader::saveCounts() const {
  std::string d = stateDir(), s = std::to_string(cfg.key()) + "\n";
  if (d.empty()) return;
  for (auto &k : counts) { for (uint16_t v : k) s += std::to_string(v) + " "; s += "\n"; }
  writeFile(d + "/" + bookKey() + ".pg", s);
}

bool Reader::idle() {
  if (!book) return false;
  if (rendered()) {     // prepare the next page
    int n = pos.spine + 1, m = margin();
    if (!curOk || aheadPage == n || n >= book->spineCount()) return false;
    if (!book->renderPage(n, ahead, areaW - 2 * m, areaH - 2 * m, set.pdfView == (int)PdfView::CROP)) return false;
    aheadPage = n;
    return false;
  }
  if (book->paged()) { todo = counts.size(); return false; }   // PDF as text: estimates are enough
  if (todo >= (int)counts.size()) return false;
  // count one chunk per call
  auto &k = counts[todo];
  bool done = !k.empty() && std::find(k.begin(), k.end(), 0xffff) == k.end();
  if (!done) {
    if (wChunks.empty()) { wHtml = book->spineHtml(todo); wChunks = splitHtml(wHtml); wAt = 0; if (k.size() != wChunks.size()) k.assign(wChunks.size(), 0xffff); }
    while (wAt < wChunks.size() && k[wAt] != 0xffff) wAt++;
    if (wAt < wChunks.size()) { Laid l; layInto(wHtml, wChunks[wAt], todo, l); k[wAt++] = l.pages.size(); }
    done = std::find(k.begin(), k.end(), 0xffff) == k.end();
  }
  if (done) {
    wHtml.clear(); wHtml.shrink_to_fit(); wChunks.clear();
    if (++todo >= (int)counts.size()) { saveCounts(); return false; }
  }
  return true;
}
