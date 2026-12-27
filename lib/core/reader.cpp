#include "i18n.h"
#include "reader.h"
#include "plat.h"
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

void Settings::load() {
  eachLine(readFile(stateDir() + "/settings.txt"), [&](const std::string &k, const std::string &v) {
    int n = atoi(v.c_str());
    if (k == "font") font = v; else if (k == "size") size = std::clamp(n, 18, 60); else if (k == "line") line = std::clamp(n, 100, 220);
    else if (k == "para") para = std::clamp(n, 0, 200); else if (k == "indent") indent = std::clamp(n, 0, 400);
    else if (k == "margin") marginMm = std::clamp(n, 1, 8); else if (k == "justify") justify = n; else if (k == "hyphen") hyphen = n;
    else if (k == "pdfview") pdfView = std::clamp(n, 0, 2); else if (k == "clean") cleanEvery = std::clamp(n, 1, 50); else if (k == "sleep") sleepMin = std::max(0, n);
    else if (k == "tab") tab = std::clamp(n, 0, 2); else if (k == "book") book = v; else if (k == "recent") recent.push_back(v);
    else if (k == "badge") badge = v; else if (k == "badgepage") badgePage = std::max(0, n); else if (k == "badgerot") badgeRot = n & 3;
    else if (k == "badgefill") badgeFill = n; else if (k == "badgefull") badgeFull = n;
    else if (k == "lang") { for (int i = 0; i < LANGS; i++) if (v == LANG_CODE[i]) uiLang = i; }
    else if (k == "day") day = v; else if (k == "daysecs") daySecs = n; else if (k == "daypages") dayPages = n;
  });
}

void Settings::save() const {
  std::string s;
  auto put = [&](const char *k, const std::string &v) { s += std::string(k) + "=" + v + "\n"; };
  auto num = [&](const char *k, int v) { put(k, std::to_string(v)); };
  put("font", font); num("size", size); num("line", line); num("para", para); num("indent", indent); num("margin", marginMm);
  num("justify", justify); num("hyphen", hyphen); num("pdfview", pdfView); num("clean", cleanEvery); num("sleep", sleepMin); num("tab", tab);
  put("lang", LANG_CODE[uiLang]);
  put("book", book);
  for (auto &r : recent) put("recent", r);
  put("badge", badge); num("badgepage", badgePage); num("badgerot", badgeRot); num("badgefill", badgeFill); num("badgefull", badgeFull);
  put("day", day); num("daysecs", daySecs); num("daypages", dayPages);
  std::string d = stateDir();
  if (!d.empty() && readFile(d + "/settings.txt") != s) writeFile(d + "/settings.txt", s);
}

// ---------------------------------------------------------------- opening
std::string Reader::stateFile() const {
  char b[16];
  snprintf(b, sizeof b, "%08x", (unsigned)hash32(baseName(path) + std::to_string(fileSize(path))));  // follows the file when it moves
  std::string d = stateDir();
  return d.empty() ? "" : d + "/" + b;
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

void Reader::loadState() {
  std::string f = stateFile();
  if (f.empty()) return;
  eachLine(readFile(f + ".txt"), [&](const std::string &k, const std::string &v) {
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
  pos.spine = std::clamp(pos.spine, 0, book->spineCount() - 1);
}

void Reader::saveState() {
  std::string f = stateFile();
  if (f.empty()) return;
  char b[96];
  std::string s = "title=" + book->title + "\n";
  snprintf(b, sizeof b, "pos=%d %u\nsecs=%d\nturns=%d\nspp=%.1f\n", pos.spine, (unsigned)pos.off, bookSecs, turns, secsPerPage);
  s += b;
  for (auto &m : marks) {
    snprintf(b, sizeof b, "mark=%d %u %d %s|", m.pos.spine, (unsigned)m.pos.off, m.permille, m.date.empty() ? "-" : m.date.c_str());
    s += b + m.snippet + "\n";
  }
  writeFile(f + ".txt", s);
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
std::string Reader::chapter() const { int i = book ? tocAt(*book, pos) : -1; return i < 0 ? "" : book->toc[i].title; }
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
  std::string f = stateFile();
  if (f.empty()) return;
  std::string s = readFile(f + ".pg");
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
  std::string f = stateFile(), s = std::to_string(cfg.key()) + "\n";
  if (f.empty()) return;
  for (auto &k : counts) { for (uint16_t v : k) s += std::to_string(v) + " "; s += "\n"; }
  writeFile(f + ".pg", s);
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
