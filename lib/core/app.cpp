#include "i18n.h"
#include "app.h"
#include "plat.h"
#include "qrcode.h"
#include "version.h"
#include <algorithm>
#include <cstring>
#include <dirent.h>
#include <sys/stat.h>

// ---------------------------------------------------------------- geometry
static constexpr int TAB_H = 68, STATS_H = 74;
static const Rect ALL = {0, 0, SCREEN_W, SCREEN_H};
static const Rect TABS = {0, SCREEN_H - TAB_H, SCREEN_W, TAB_H};
static const Rect STATS = {0, SCREEN_H - TAB_H - STATS_H, SCREEN_W, STATS_H};
static const Rect PAGE = {0, 0, SCREEN_W, SCREEN_H - TAB_H - STATS_H};
static const Rect BADGE = {0, 0, SCREEN_W, SCREEN_H - TAB_H};
static constexpr int CORNER = 112;     // bookmark areas, about 12 mm
static constexpr int ROW = 56;

// ---------------------------------------------------------------- icons
static void icBook(Canvas &c, int x, int y, uint8_t k, uint8_t bg) {
  c.roundFrame({x, y + 3, 15, 22}, 3, k, bg); c.roundFrame({x + 13, y + 3, 15, 22}, 3, k, bg);
  c.fill({x + 4, y + 9, 7, 2}, k); c.fill({x + 4, y + 14, 7, 2}, k); c.fill({x + 17, y + 9, 7, 2}, k); c.fill({x + 17, y + 14, 7, 2}, k);
}
static void icBadge(Canvas &c, int x, int y, uint8_t k, uint8_t bg) {
  c.roundFrame({x + 3, y + 5, 22, 23}, 4, k, bg); c.roundRect({x + 10, y, 8, 8}, 2, k);
  c.circle(x + 14, y + 14, 3.5f, k); c.roundRect({x + 8, y + 19, 12, 5}, 2, k);
}
static void icTool(Canvas &c, int x, int y, uint8_t k, uint8_t bg) {
  for (int i = 0; i < 4; i++) c.roundFrame({x + (i & 1) * 15, y + 2 + (i >> 1) * 15, 12, 12}, 3, k, i == 3 ? k : bg);
}
static void icFolder(Canvas &c, int x, int y) { c.roundRect({x, y + 2, 16, 10}, 3, DARK); c.roundRect({x, y + 7, 38, 25}, 4, DARK); c.roundRect({x + 2, y + 12, 34, 18}, 3, LIGHT); }
static void icFile(Canvas &c, int x, int y, const std::string &ext) {
  c.roundFrame({x, y, 40, 36}, 4, INK, PAPER);
  std::string e; for (char ch : ext.substr(0, 4)) e += toupper(ch);
  uiText(c, {x - 4, y, 48, 36}, e, 13, ST_BOLD, CENTER);
}
static void icStore(Canvas &c, int x, int y, bool sd) {
  if (sd) { c.roundFrame({x + 5, y, 28, 36}, 4, INK, PAPER); for (int i = 0; i < 4; i++) c.fill({x + 10 + i * 5, y + 5, 3, 8}, INK); }
  else { c.roundFrame({x + 4, y + 3, 30, 30}, 4, INK, PAPER); c.fill({x + 12, y + 11, 14, 14}, INK); for (int i = 0; i < 4; i++) { c.fill({x, y + 7 + i * 7, 5, 2}, INK); c.fill({x + 33, y + 7 + i * 7, 5, 2}, INK); } }
}
static void icRibbon(Canvas &c, int x, int y, int w, int h, uint8_t k) {
  for (int i = 0; i < w; i++) { int cut = std::min(i, w - 1 - i); c.fill({x + i, y, 1, h - cut}, k); }
}
static void arrow(Canvas &c, int cx, int cy, int s, int dir, uint8_t k) { c.line(cx - dir * s / 2, cy - s, cx + dir * s / 2, cy, 3.5f, k); c.line(cx + dir * s / 2, cy, cx - dir * s / 2, cy + s, 3.5f, k); }
static void icX(Canvas &c, int cx, int cy, int s, uint8_t k) { c.line(cx - s, cy - s, cx + s, cy + s, 3, k); c.line(cx - s, cy + s, cx + s, cy - s, 3, k); }

static std::string shorten(const std::string &s, size_t max) {   // an address may be endless
  if (s.size() <= max) return s;
  size_t n = max;
  while (n && ((uint8_t)s[n] & 0xc0) == 0x80) n--;
  return s.substr(0, n) + "…";
}

static std::string dur(int min) {
  if (min < 60) return (min < 1 ? "<" : "") + tr("%1 min", std::max(min, 1));
  char m[4];
  snprintf(m, sizeof m, "%02d", min % 60);
  return tr("%1 h %2", min / 60, m);
}

// ---------------------------------------------------------------- start
void App::begin(uint8_t *fb) {
  cv.w = SCREEN_W; cv.h = SCREEN_H; cv.px = fb; cv.clip = ALL;
  set.load();
  for (auto &r : {sdRoot(), intRoot()}) if (!r.empty()) fontAddFolder(r + "/fonts");
  reader.resize(PAGE.w, PAGE.h);
  lastTouch = nowMs();
  // A book that crashed the device while opening is not opened again on its own.
  std::string guard = stateDir() + "/opening";
  bool crashed = exists(guard);
  if (crashed) { remove(guard.c_str()); set.book.clear(); set.badge.clear(); }
  if (!set.book.empty() && exists(set.book)) {
    toast(tr("Abrindo %1…", baseName(set.book)));
    writeFile(guard, "1");
    std::string err;
    if (!reader.open(set.book, err)) set.book.clear(); else reader.page();
    platQuiet(); remove(guard.c_str());
  }
  draw(Refresh::CLEAN);
  if (crashed) message(tr("Algo deu errado"), tr("O último arquivo fez o aparelho reiniciar e foi fechado. Ele pode estar corrompido ou ser grande demais para a memória."));
}

void App::beforeSleep() { reader.saveIfDirty(); set.save(); }

void App::tick() {
  if (resting || set.tab || modal != NONE || !reader.isOpen()) return;
  Clock c = platClock();
  if (!c.valid || c.minute == shownMinute) return;
  drawStats(STATS.y);
  show({360, STATS.y + 40, 180, STATS_H - 40});
}

void App::powerDown(bool cover) {
  if (resting) { platPowerOff(); return; }                   // the picture is already there
  modal = NONE;
  barsShown = false;
  if (cover) { toast(tr("Carregando…")); set.tab = 0; }        // it wakes up in the book
  beforeSleep();
  hits.clear();
  cv.fill(ALL, PAPER);
  bool picture = cover || (set.tab == 1 && !set.badge.empty());
  if (cover) drawCover();
  else if (picture) drawBadge();                             // nothing but the badge stays on the panel
  else {
    draw();
    cv.fill(TABS, PAPER);
    cv.fill({0, TABS.y, SCREEN_W, 2}, INK);
    uiText(cv, TABS, tr("Desligado. Aperte o botão lateral para ligar."), 22, ST_REG, CENTER, DARK);
  }
  show(ALL, Refresh::CLEAN);
  platPowerOff();
  // still here: running on USB power
  resting = picture;
  if (!resting) draw(Refresh::CLEAN);
}

void App::drawCover() {
  constexpr int FOOT = STATS_H + 8, H = SCREEN_H - FOOT;
  Bitmap b;
  if (reader.book->paged()) { if (!reader.book->renderPage(0, b, SCREEN_W, H, false)) b.w = 0; }
  else for (bool declared : {true, false}) {
    auto s = declared ? reader.book->cover() : reader.book->firstPicture();
    ImageInfo i;
    if (b.w || !s || !imageSize(*s, i) || i.w < 100 || i.h < 100) continue;
    float k = std::min((float)SCREEN_W / i.w, (float)H / i.h);
    if (!imageDecode(*s, i.w * k + .5f, i.h * k + .5f, b)) b.w = 0;
  }
  if (b.w) blit(cv, b, (SCREEN_W - b.w) / 2, (H - b.h) / 2);
  else {                                                     // a plain cover for a book without one
    cv.roundFrame({24, 24, SCREEN_W - 48, H - 40}, 14, INK, PAPER, 4);
    cv.roundFrame({36, 36, SCREEN_W - 72, H - 64}, 8, INK, PAPER, 1);
    std::string t = reader.book->title.empty() ? baseName(reader.path) : reader.book->title;
    int h = uiParagraph(cv, {70, 250, SCREEN_W - 140, 0}, shorten(t, 160), 44, ST_BOLD, CENTER);
    cv.fill({SCREEN_W / 2 - 50, 250 + h + 24, 100, 3}, INK);
    uiParagraph(cv, {70, 250 + h + 50, SCREEN_W - 140, 0}, shorten(reader.book->author, 120), 28, ST_REG, CENTER, DARK);
  }
  drawStats(H + 2, false);
}

void App::toast(const std::string &s) {
  Rect r = {70, 380, 400, 90};
  cv.roundFrame(r, 14, INK, PAPER, 3);
  uiText(cv, {r.x + 20, r.y, r.w - 40, r.h}, s, 26, ST_BOLD, CENTER);
  show(r);
}
void App::message(const std::string &t, const std::string &b) { msgTitle = t; msgBody = b; openModal(MSG); }

// ---------------------------------------------------------------- touch
void App::touch(Touch t, int x, int y) {
  lastTouch = nowMs();
  if (resting) { resting = false; draw(Refresh::CLEAN); return; }
  if (t == Touch::TAP) {
    for (int i = (int)hits.size() - 1; i >= 0; i--)
      if (hits[i].r.has(x, y)) { auto f = hits[i].f; if (f) f(); return; }
  }
  if (modal == FILES && t == Touch::HOLD) {
    for (int i = (int)hits.size() - 1; i >= 0; i--) if (hits[i].r.has(x, y) && hits[i].r.h == 76 && !dir.empty()) {
      size_t k = filePage * 9 + (hits[i].r.y - 130) / 76;
      if (k < ents.size() && !ents[k].isDir) { actFile = dir + "/" + ents[k].name; openModal(FILE_ACT); }
      return;
    }
  }
  if (modal != NONE) {
    if (t == Touch::LEFT || t == Touch::RIGHT) {   // swipe through lists
      int d = t == Touch::LEFT ? 1 : -1;
      if (modal == FILES) { filePage = std::max(0, filePage + d); draw(); }
      if (modal == MARKS || modal == TOC) { listPage = std::max(0, listPage + d); draw(); }
    }
    return;
  }
  if (TABS.has(x, y) && !(set.tab == 1 && set.badgeFull && !barsShown)) return;
  if (set.tab == 0) {
    if (t == Touch::HOLD) { openModal(MENU); return; }
    if (!reader.isOpen()) return;
    if (t == Touch::LEFT) turnPage(1);
    else if (t == Touch::RIGHT) turnPage(-1);
    else if (t == Touch::TAP) {
      if (y < CORNER && x >= SCREEN_W - CORNER) openModal(MARK_POP);
      else if (y < CORNER && x < CORNER) { listPage = 0; openModal(MARKS); }
      else if (STATS.has(x, y) && !backs.empty()) goBack();
      else if (STATS.has(x, y)) { gotoVal = reader.permille(); openModal(GOTO); }
      else {
        std::string to = reader.linkAt(x - PAGE.x, y - PAGE.y);
        if (!to.empty()) openLink(to); else turnPage(x >= SCREEN_W / 2 ? 1 : -1);
      }
    }
  } else if (set.tab == 1) {
    if (t == Touch::HOLD) openModal(BADGE_MENU);
    else if (t == Touch::TAP && set.badgeFull) { barsShown = !barsShown; draw(); }
  }
}

void App::turnPage(int dir) {
  if (!reader.turn(dir)) { toast(dir > 0 ? tr("Fim do livro") : tr("Início do livro")); return; }
  if (++backTurns > 8) backs.clear();
  bool clean = ++partTurns >= set.cleanEvery;
  if (clean) partTurns = 0;
  hits.clear();
  drawReader();
  drawTabs();
  show(clean ? ALL : Rect{0, 0, SCREEN_W, SCREEN_H - TAB_H}, clean ? Refresh::CLEAN : Refresh::PART);
}

bool App::idle() {
  uint32_t quiet = nowMs() - lastTouch;
  if (quiet < 700) return true;
  if (resting) return false;
  if (prefsAt != lastTouch) { prefsAt = lastTouch; set.savePrefs(); }   // before anything long: the side button cuts the power
  if (modal != NONE) return quiet < 3000;
  if (set.tab == 0 && reader.isOpen()) {
    bool was = reader.totalKnown();
    if (reader.idle()) { numbersStale = true; return true; }
    if (numbersStale || !was) {   // counting finished: show the exact numbers
      numbersStale = false;
      hits.clear(); drawReader(); drawTabs(); show(STATS);
    }
  }
  if (quiet > 5000) reader.saveIfDirty();
  return quiet < 5500;
}

// ---------------------------------------------------------------- drawing
void App::draw(Refresh m) {
  // Partial updates leave traces of what was there. Clean when a whole screen changes, and now and then.
  if (modal != FILE_ACT && modal != ASK) {
    bool big = modal == FILES || modal == TOC || modal == MSG || modal == LINK || modal == QR;
    if (big != wasBig || modal == MSG || modal == QR) m = Refresh::CLEAN;
    wasBig = big;
  }
  if (m == Refresh::PART && ++partDraws >= 5) m = Refresh::CLEAN;
  if (m == Refresh::CLEAN) partDraws = 0;
  hits.clear();
  cv.clip = ALL;
  cv.fill(ALL, PAPER);
  if (set.tab == 0) drawReader(); else if (set.tab == 1) drawBadge(); else drawUtilities();
  if (!(set.tab == 1 && set.badgeFull && !barsShown && modal == NONE)) drawTabs();
  if (modal != NONE) hits.clear();
  switch (modal) {
    case MENU: drawMenu(); break;
    case BADGE_MENU: drawBadgeMenu(); break;
    case FILES: drawFiles(); break;
    case FILE_ACT: drawFileActions(); break;
    case MARK_POP: drawMarkPop(); break;
    case MARKS: drawMarks(); break;
    case TOC: drawToc(); break;
    case GOTO: drawGoto(); break;
    case MSG: drawMsg(); break;
    case ASK: drawAsk(); break;
    case LINK: drawLink(); break;
    case QR: drawQr(); break;
    case LANGUAGE: drawLanguages(); break;
    case NONE: break;
  }
  show(ALL, m);
}

void App::drawTabs() {
  static const char *N[] = {"e-reader", "e-badge", "utilities"};
  cv.fill(TABS, PAPER);
  cv.fill({0, TABS.y, SCREEN_W, 2}, INK);
  for (int i = 0; i < 3; i++) {
    Rect r = {i * 180, TABS.y, 180, TAB_H};
    bool on = i == set.tab;
    if (on) cv.fill(r, INK); else if (i && i != set.tab + 1) cv.fill({r.x, r.y + 14, 1, TAB_H - 28}, MID);
    uint8_t k = on ? PAPER : INK, bg = on ? INK : PAPER;
    int tw = textWidth(FONT_UI, ST_BOLD, 24, N[i], strlen(N[i])), x = r.x + (180 - tw - 38) / 2;
    if (i == 0) icBook(cv, x, r.y + 20, k, bg); else if (i == 1) icBadge(cv, x, r.y + 19, k, bg); else icTool(cv, x, r.y + 19, k, bg);
    uiText(cv, {x + 38, r.y, tw + 4, TAB_H}, N[i], 24, ST_BOLD, LEFT, k);
    hit(r, [this, i] {
      if (set.tab == i && modal == NONE) return;
      set.tab = i; modal = NONE; barsShown = false;
      reader.saveIfDirty(); set.save();
      draw(Refresh::CLEAN);
    });
  }
}

void App::drawReader() {
  cv.fill({0, 0, SCREEN_W, SCREEN_H - TAB_H}, PAPER);
  if (!reader.isOpen()) {
    icBook(cv, 256, 250, INK, PAPER);
    uiText(cv, {40, 300, 460, 50}, tr("Nenhum livro aberto"), 34, ST_BOLD, CENTER);
    uiParagraph(cv, {70, 360, 400, 120}, tr("Toque e segure em qualquer lugar da tela para abrir o menu."), 25, ST_REG, CENTER, DARK);
    if (modal == NONE) {
      button({150, 470, 240, 64}, tr("Abrir livro"), [this] { pickBadge = false; listDir(""); openModal(FILES); }, true, 26);
      int y = 600;
      bool any = false;
      for (auto &p : set.recent) if (exists(p) && y < 860) {
        if (!any) { uiText(cv, {40, y - 40, 460, 30}, tr("Recentes"), 22, ST_BOLD, LEFT, DARK); any = true; }
        cv.fill({40, y, 460, 1}, MID);
        uiText(cv, {40, y, 460, 60}, baseName(p), 24);
        std::string q = p;
        hit({40, y, 460, 60}, [this, q] { openPath(q); });
        y += 60;
      }
    }
    return;
  }
  const Bitmap &b = reader.page();
  blit(cv, b, (PAGE.w - b.w) / 2, (PAGE.h - b.h) / 2);
  if (reader.findMark() >= 0) icRibbon(cv, SCREEN_W - 38, 0, 28, 20, INK);
  drawStats(STATS.y);
}

void App::drawStats(int top, bool live) {
  Rect s = {0, top, SCREEN_W, STATS_H};
  cv.fill(s, PAPER);
  int pm = reader.permille(), n = reader.pageNumber(), t = reader.pageTotal(), left = reader.chapterLeft();
  // progress bar, one tick per chapter
  Rect bar = {12, s.y + 6, SCREEN_W - 24, 6};
  cv.fill(bar, LIGHT);
  cv.fill({bar.x, bar.y, bar.w * pm / 1000, bar.h}, INK);
  std::string l1 = tr("Página %1 de %2", n, (reader.totalKnown() ? "" : "~") + std::to_string(t)), ch = reader.chapter();
  char pct[12];
  snprintf(pct, sizeof pct, "%d%%", pm / 10);
  uiText(cv, {12, s.y + 14, 260, 30}, l1, 21, ST_BOLD);
  uiText(cv, {SCREEN_W - 72, s.y + 14, 60, 30}, pct, 21, ST_BOLD, RIGHT);
  if (!ch.empty()) uiText(cv, {256, s.y + 14, 206, 30}, ch, 19, ST_REG, RIGHT, DARK);
  std::string l2 = tr("Hoje %1 · faltam %2", dur(set.daySecs / 60), dur(reader.minutesLeft()));
  if (live && !backs.empty()) l2 = "‹ " + tr("Voltar à página %1", reader.pageAt(backs.back()));
  else if (left > 0) l2 += tr(" · %1 pág. no cap.", left); else if (!left) l2 += tr(" · fim do capítulo");
  Clock c = platClock();
  int bat = platBattery();
  std::string rt;
  if (live && c.valid) { char b[8]; snprintf(b, sizeof b, "%02d:%02d", c.hour, c.minute); rt = b; shownMinute = c.minute; }
  int rx = SCREEN_W - 12;
  if (live && bat >= 0) {
    Rect k = {rx - 30, s.y + 49, 27, 14};
    cv.roundFrame(k, 3, INK, PAPER); cv.fill({k.x + k.w, k.y + 4, 3, 6}, INK);
    cv.fill({k.x + 4, k.y + 4, (k.w - 8) * bat / 100, k.h - 8}, INK);
    rx -= 38;
  }
  int cw = rt.empty() ? 0 : textWidth(FONT_UI, ST_REG, 19, rt.data(), rt.size());
  if (cw) uiText(cv, {rx - cw, s.y + 42, cw + 2, 28}, rt, 19);
  uiText(cv, {12, s.y + 42, rx - cw - 24, 28}, l2, 19, live && !backs.empty() ? ST_BOLD : ST_REG, LEFT, INK);
}

// ---------------------------------------------------------------- widgets
void App::button(Rect r, const std::string &s, std::function<void()> f, bool solid, int size) {
  cv.roundFrame(r, 10, INK, solid ? INK : PAPER);
  uiText(cv, {r.x + 6, r.y, r.w - 12, r.h}, s, size, ST_BOLD, CENTER, solid ? PAPER : INK);
  hit(r, std::move(f));
}

void App::header(Rect b, const std::string &title) {
  uiText(cv, {b.x + 24, b.y, b.w - 90, 60}, title, 27, ST_BOLD);
  icX(cv, b.x + b.w - 34, b.y + 30, 10, INK);
  hit({b.x + b.w - 72, b.y, 72, 60}, [this] { closeModal(); });
}

void App::stepper(int y, const std::string &name, const std::string &val, std::function<void()> dn, std::function<void()> up) {
  cv.fill({24, y, SCREEN_W - 48, 1}, MID);
  uiText(cv, {26, y, 210, ROW}, name, 24);
  Rect a = {240, y + 5, 58, ROW - 10}, b = {SCREEN_W - 24 - 58, y + 5, 58, ROW - 10};
  for (auto &r : {a, b}) cv.roundFrame(r, 9, INK, PAPER);
  arrow(cv, a.x + 28, a.y + 23, 9, -1, INK);
  arrow(cv, b.x + 30, b.y + 23, 9, 1, INK);
  uiText(cv, {a.x + 60, y, b.x - a.x - 62, ROW}, val, 24, ST_BOLD, CENTER);
  hit({a.x - 12, y, a.w + 30, ROW}, std::move(dn));
  hit({b.x - 18, y, b.w + 42, ROW}, std::move(up));
}

void App::pager(Rect b, int &page, int pages) {
  if (pages < 2) return;
  int y = b.y + b.h - 64;
  cv.fill({b.x + 20, y, b.w - 40, 1}, MID);
  int *p = &page;
  if (page > 0) { arrow(cv, b.x + 60, y + 32, 10, -1, INK); hit({b.x, y, 170, 64}, [this, p] { --*p; draw(); }); }
  if (page < pages - 1) { arrow(cv, b.x + b.w - 60, y + 32, 10, 1, INK); hit({b.x + b.w - 170, y, 170, 64}, [this, p] { ++*p; draw(); }); }
  uiText(cv, {b.x + 170, y, b.w - 340, 64}, tr("%1 de %2", page + 1, pages), 23, ST_REG, CENTER, DARK);
}

// ---------------------------------------------------------------- reader menu
void App::relayout() { reader.applySettings(); draw(); }

void App::drawMenu() {
  bool open = reader.isOpen(), pdf = open && reader.book->paged(), text = open && !reader.rendered();
  int rows = open ? 2 + (pdf ? 1 : 0) + (text ? 7 : 0) : 1;
  int h = 60 + 78 + rows * ROW + 16;
  Rect box = {0, SCREEN_H - TAB_H - h, SCREEN_W, h};
  hit({0, 0, SCREEN_W, box.y}, [this] { closeModal(); });
  hit(box, nullptr);
  cv.fill({0, box.y - 5, SCREEN_W, 5}, INK);
  cv.fill(box, PAPER);
  header(box, open ? reader.book->title : tr("Leitor"));
  int y = box.y + 62;
  int bw = open ? 158 : 492;
  button({24, y, bw, 58}, tr("Abrir livro"), [this] { pickBadge = false; listDir(reader.isOpen() ? dirName(reader.path) : ""); openModal(FILES); }, true);
  if (open) {
    button({191, y, 158, 58}, tr("Sumário"), [this] {
      if (reader.book->toc.empty()) { message(tr("Sumário"), tr("Este arquivo não traz um sumário. Use “Ir para” para avançar pelo livro.")); return; }
      listPage = 0;
      openModal(TOC);
    });
    button({358, y, 158, 58}, tr("Ir para"), [this] { gotoVal = reader.permille(); openModal(GOTO); });
  }
  y += 76;
  auto cyc = [&](const std::string &name, std::string val, std::function<void(int)> f) {
    stepper(y, name, val, [this, f] { f(-1); }, [this, f] { f(1); });
    y += ROW;
  };
  if (pdf) {
    static const char *V[] = {"Página", "Sem bordas", "Só texto"};
    cyc(tr("Modo do PDF"), tr(V[set.pdfView]), [this](int d) { set.pdfView = (set.pdfView + d + 3) % 3; reader.pos.off = 0; relayout(); });
  }
  if (text) {
    cyc(tr("Fonte"), fontName(reader.cfg.family), [this](int d) { int n = fontCount(); set.font = fontName((reader.cfg.family + d + n) % n); relayout(); });
    cyc(tr("Tamanho"), std::to_string(set.size), [this](int d) { set.size = std::clamp(set.size + d * 2, 18, 60); relayout(); });
    char v[16];
    snprintf(v, sizeof v, "%d%c%02d", set.line / 100, decimalMark(), set.line % 100);
    cyc(tr("Entrelinhas"), v, [this](int d) { set.line = std::clamp(set.line + d * 5, 100, 220); relayout(); });
    cyc(tr("Entre parágrafos"), set.para ? std::to_string(set.para) + "%" : tr("Sem espaço"), [this](int d) { set.para = std::clamp(set.para + d * 25, 0, 200); relayout(); });
    cyc(tr("Recuo"), set.indent ? std::to_string(set.indent) + "%" : tr("Sem recuo"), [this](int d) { set.indent = std::clamp(set.indent + d * 40, 0, 400); relayout(); });
    cyc(tr("Alinhamento"), set.justify ? tr("Justificado") : tr("À esquerda"), [this](int) { set.justify = !set.justify; relayout(); });
    cyc(tr("Hifenização"), set.hyphen ? tr("Ligada") : tr("Desligada"), [this](int) { set.hyphen = !set.hyphen; relayout(); });
  }
  if (open) {
    cyc(tr("Margem"), std::to_string(set.marginMm) + " mm", [this](int d) { set.marginMm = std::clamp(set.marginMm + d, 1, 8); relayout(); });
    cyc(tr("Limpar a cada"), tr("%1 pág.", set.cleanEvery), [this](int d) { static const int S[] = {1, 2, 4, 8, 12, 20, 50}; int i = 0; while (i < 6 && S[i] < set.cleanEvery) i++; set.cleanEvery = S[std::clamp(i + d, 0, 6)]; draw(); });
  } else
    cyc(tr("Desligar após"), set.sleepMin ? std::to_string(set.sleepMin) + " min" : tr("Nunca"), [this](int d) { static const int S[] = {0, 5, 15, 30, 60}; int i = 0; while (i < 4 && S[i] < set.sleepMin) i++; set.sleepMin = S[std::clamp(i + d, 0, 4)]; draw(); });
}

// ---------------------------------------------------------------- files
void App::listDir(const std::string &d) {
  dir = d;
  ents.clear();
  filePage = 0;
  if (d.empty()) { platRemountSd(); if (set.adoptCard()) { badgeOk = false; reader.applySettings(); } return; }
  DIR *h = opendir(d.c_str());
  if (!h) { dir.clear(); return; }
  while (dirent *e = readdir(h)) {
    std::string n = e->d_name;
    if (n.empty() || n[0] == '.' || n == "System Volume Information" || n == "paperito_cnfg") continue;
    bool isDir = e->d_type == DT_DIR;
    if (e->d_type == DT_UNKNOWN) { struct stat s; isDir = !stat((d + "/" + n).c_str(), &s) && S_ISDIR(s.st_mode); }
    if (isDir || (pickBadge ? isBadgeFile(n) : isBookFile(n))) ents.push_back({n, isDir});
    if (ents.size() >= 1500) break;
  }
  closedir(h);
  std::sort(ents.begin(), ents.end(), [](const Ent &a, const Ent &b) { return a.isDir != b.isDir ? a.isDir : strcasecmp(a.name.c_str(), b.name.c_str()) < 0; });
}

void App::pick(const std::string &p) {
  if (!pickBadge) { openPath(p); return; }
  set.badge = p; set.badgePage = 0;
  badgeOk = false;
  modal = NONE;
  toast(tr("Carregando…"));
  std::string guard = stateDir() + "/opening";
  writeFile(guard, "1");
  loadBadge();
  if (!badgeErr.empty() && platSdRecover()) loadBadge();
  platQuiet(); remove(guard.c_str());
  set.save();
  draw(Refresh::CLEAN);
}

void App::openPath(const std::string &p) {
  modal = NONE;
  toast(tr("Abrindo…"));
  backs.clear();
  std::string err, guard = stateDir() + "/opening";
  writeFile(guard, "1");
  bool ok = reader.open(p, err);
  if (!ok && platSdRecover()) { err.clear(); ok = reader.open(p, err); }
  if (ok) reader.page();
  platQuiet(); remove(guard.c_str());
  if (!ok) { set.book.clear(); message(tr("Não foi possível abrir"), err); return; }
  set.save();
  partTurns = 0;
  draw(Refresh::CLEAN);
}

static std::string volName(const std::string &p) {   // path as the reader sees it
  for (auto &v : {std::make_pair(sdRoot(), std::string(tr("Cartão SD"))), std::make_pair(intRoot(), std::string(tr("Memória interna")))})
    if (!v.first.empty() && !p.compare(0, v.first.size(), v.first)) return v.second + p.substr(v.first.size());
  return p;
}

void App::drawFiles() {
  Rect box = {0, 0, SCREEN_W, SCREEN_H - TAB_H};
  hit(box, nullptr);
  cv.fill(box, PAPER);
  header(box, pickBadge ? tr("Escolher imagem ou PDF") : tr("Abrir livro"));
  cv.fill({0, 60, SCREEN_W, 2}, INK);
  if (dir.empty()) {
    int y = 90;
    struct V { std::string root, name; bool sd; };
    for (auto &v : {V{intRoot(), tr("Memória interna"), false}, V{sdRoot(), tr("Cartão SD"), true}}) {
      uint64_t t = 0, u = 0;
      bool ok = !v.root.empty() && platDiskInfo(v.root, t, u);
      cv.roundFrame({24, y, SCREEN_W - 48, 96}, 12, ok ? INK : MID, PAPER);
      icStore(cv, 48, y + 30, v.sd);
      uiText(cv, {106, y + 14, 380, 36}, v.name, 27, ST_BOLD, LEFT, ok ? INK : DARK);
      uiText(cv, {106, y + 50, 380, 30}, ok ? tr("%1 livres de %2", humanSize(t - u), humanSize(t)) : v.sd ? tr("Nenhum cartão encontrado") : tr("Indisponível nesta instalação"), 21, ST_REG, LEFT, DARK);
      if (ok) { std::string r = v.root; hit({24, y, SCREEN_W - 48, 96}, [this, r] { listDir(r); draw(); }); }
      y += 114;
    }
    if (!pickBadge) {
      y += 24;
      bool any = false;
      for (auto &p : set.recent) if (exists(p)) {
        if (!any) { uiText(cv, {26, y, 460, 36}, tr("Recentes"), 22, ST_BOLD, LEFT, DARK); y += 40; any = true; }
        cv.fill({24, y, SCREEN_W - 48, 1}, MID);
        icFile(cv, 28, y + 18, extOf(p));
        uiText(cv, {86, y + 8, 420, 34}, baseName(p), 24);
        uiText(cv, {86, y + 40, 420, 26}, volName(dirName(p)), 18, ST_REG, LEFT, DARK);
        std::string q = p;
        hit({0, y, SCREEN_W, 74}, [this, q] { openPath(q); });
        y += 74;
      }
    }
    return;
  }
  // path and "up"
  arrow(cv, 40, 95, 10, -1, INK);
  uiText(cv, {66, 64, 450, 62}, volName(dir), 22, ST_REG, LEFT, DARK);
  hit({0, 62, SCREEN_W, 66}, [this] { listDir(dir == sdRoot() || dir == intRoot() ? "" : dirName(dir)); draw(); });
  constexpr int N = 9, H = 76, Y = 130;
  int pages = std::max(1, ((int)ents.size() + N - 1) / N);
  filePage = std::clamp(filePage, 0, pages - 1);
  if (ents.empty()) uiParagraph(cv, {60, 330, 420, 200}, pickBadge ? tr("Nenhuma imagem ou PDF nesta pasta.") : tr("Nenhum livro nesta pasta."), 26, ST_REG, CENTER, DARK);
  for (int i = 0; i < N && filePage * N + i < (int)ents.size(); i++) {
    const Ent &e = ents[filePage * N + i];
    int y = Y + i * H;
    std::string p = dir + "/" + e.name;
    cv.fill({24, y, SCREEN_W - 48, 1}, MID);
    if (e.isDir) { icFolder(cv, 30, y + 20); uiText(cv, {86, y, 380, H}, e.name, 25, ST_BOLD); arrow(cv, SCREEN_W - 44, y + H / 2, 7, 1, DARK); }
    else {
      icFile(cv, 28, y + 20, extOf(e.name));
      uiText(cv, {86, y + 8, 430, 36}, e.name.substr(0, e.name.rfind('.')), 24);
      int64_t z = fileSize(p);
      uiText(cv, {86, y + 42, 430, 26}, humanSize(z < 0 ? 0 : z), 18, ST_REG, LEFT, DARK);
    }
    bool isDir = e.isDir;
    hit({0, y, SCREEN_W, H}, [this, p, isDir] { if (isDir) { listDir(p); draw(); } else pick(p); });
  }
  pager(box, filePage, pages);
}

void App::drawFileActions() {
  modal = FILES; std::vector<Hit> keep; drawFiles(); modal = FILE_ACT;   // the list stays visible behind
  hits.clear();
  cv.dim({0, 0, SCREEN_W, SCREEN_H - TAB_H});
  hit(ALL, [this] { openModal(FILES); });
  bool onSd = !sdRoot().empty() && !actFile.compare(0, sdRoot().size(), sdRoot());
  std::string other = onSd ? intRoot() : sdRoot();
  int n = other.empty() ? 2 : 3;
  Rect b = {40, 300, SCREEN_W - 80, 80 + n * 74};
  cv.roundFrame(b, 14, INK, PAPER, 3);
  hit(b, nullptr);
  uiText(cv, {b.x + 24, b.y + 6, b.w - 48, 60}, baseName(actFile), 24, ST_BOLD, CENTER);
  int y = b.y + 68;
  std::string f = actFile;
  button({b.x + 24, y, b.w - 48, 60}, tr("Abrir"), [this, f] { pick(f); }, true); y += 74;
  if (!other.empty()) {
    button({b.x + 24, y, b.w - 48, 60}, onSd ? tr("Copiar para a memória interna") : tr("Copiar para o cartão SD"), [this, f, other] {
      uint64_t t = 0, u = 0;
      platDiskInfo(other, t, u);
      if ((int64_t)(t - u) < fileSize(f) + 32768) { message(tr("Sem espaço livre"), tr("O arquivo tem %1 e restam %2 no destino.", humanSize(fileSize(f)), humanSize(t - u))); return; }
      std::string to = other + "/" + baseName(f);
      if (exists(to)) { message(tr("Já existe"), tr("Já há um arquivo com esse nome no destino.")); return; }
      toast(tr("Copiando…"));
      if (copyFile(f, to)) message(tr("Copiado"), tr("%1 está em %2.", baseName(f), volName(dirName(to))));
      else message(tr("A cópia falhou"), tr("O arquivo não foi copiado por completo."));
    });
    y += 74;
  }
  button({b.x + 24, y, b.w - 48, 60}, tr("Excluir"), [this, f] {
    askText = tr("Excluir “%1”? Não é possível desfazer.", baseName(f));
    askYes = tr("Excluir");
    askDo = [this, f] {
      if (reader.path == f) { reader.close(); set.book.clear(); }
      platQuiet(); remove(f.c_str());
      std::string d = dir;
      listDir(d);
      openModal(FILES);
    };
    openModal(ASK);
  });
}

// ---------------------------------------------------------------- bookmarks, contents, go to
void App::drawMarkPop() {
  bool has = reader.findMark() >= 0;
  hit(ALL, [this] { closeModal(); });
  Rect b = {SCREEN_W - 356, 56, 340, 88};
  for (int i = 0; i < 14; i++) cv.fill({SCREEN_W - 42 - i, 43 + i, 2 * i + 1, 1}, INK);
  cv.roundFrame(b, 14, INK, PAPER, 3);
  icRibbon(cv, b.x + 28, b.y + 26, 24, 36, INK);
  if (has) { icRibbon(cv, b.x + 31, b.y + 29, 18, 28, PAPER); }
  uiText(cv, {b.x + 68, b.y, b.w - 80, b.h}, has ? tr("Remover bookmark") : tr("Adicionar bookmark"), 25, ST_BOLD);
  hit(b, [this] { reader.toggleMark(); closeModal(); });
}

void App::drawMarks() {
  constexpr int N = 8, H = 88;
  int n = reader.marks.size(), pages = std::max(1, (n + N - 1) / N), rows = std::min(n, N);
  listPage = std::clamp(listPage, 0, pages - 1);
  int h = n ? 64 + rows * H + (pages > 1 ? 64 : 8) : 250;
  Rect b = {0, 0, SCREEN_W, h};
  hit(ALL, [this] { closeModal(); });
  hit(b, nullptr);
  cv.fill(b, PAPER);
  cv.fill({0, h, SCREEN_W, 5}, INK);
  header(b, n ? tr("Bookmarks (%1)", n) : tr("Bookmarks"));
  if (!n) uiParagraph(cv, {60, 90, 420, 140}, tr("Nenhum bookmark ainda. Toque no canto superior direito da página para adicionar."), 24, ST_REG, CENTER, DARK);
  for (int i = 0; i < N && listPage * N + i < n; i++) {
    int k = listPage * N + i, y = 62 + i * H;
    const Mark &m = reader.marks[k];
    cv.fill({24, y, SCREEN_W - 48, 1}, MID);
    icRibbon(cv, 28, y + 14, 16, 28, INK);
    std::string t = tr("Página %1", reader.pageAt(m.pos)) + "  ·  " + std::to_string(m.permille / 10) + "%" + (m.date.empty() ? "" : "  ·  " + uiDate(m.date));
    uiText(cv, {60, y + 8, 400, 32}, t, 22, ST_BOLD);
    uiText(cv, {60, y + 42, 400, 32}, m.snippet.empty() ? "—" : m.snippet, 21, ST_REG, LEFT, DARK);
    hit({0, y, SCREEN_W - 72, H}, [this, k] { reader.go(reader.marks[k].pos); closeModal(); });
    icX(cv, SCREEN_W - 36, y + H / 2, 7, DARK);
    hit({SCREEN_W - 72, y, 72, H}, [this, k] {
      askText = tr("Remover o bookmark da página %1?", reader.pageAt(reader.marks[k].pos));
      askYes = tr("Remover");
      askDo = [this, k] { Pos back = reader.pos; reader.go(reader.marks[k].pos); if (reader.findMark() >= 0) reader.toggleMark(); reader.go(back); openModal(MARKS); };
      openModal(ASK);
    });
  }
  pager(b, listPage, pages);
}

void App::drawToc() {
  constexpr int N = 12, H = 62;
  auto &toc = reader.book->toc;
  int n = toc.size(), pages = std::max(1, (n + N - 1) / N);
  listPage = std::clamp(listPage, 0, pages - 1);
  Rect b = {0, 0, SCREEN_W, SCREEN_H - TAB_H};
  hit(b, nullptr);
  cv.fill(b, PAPER);
  header(b, tr("Sumário"));
  cv.fill({0, 60, SCREEN_W, 2}, INK);
  std::string now = reader.chapter();
  for (int i = 0; i < N && listPage * N + i < n; i++) {
    int k = listPage * N + i, y = 66 + i * H, in = std::min(toc[k].level, 3) * 26;
    if (i) cv.fill({24, y, SCREEN_W - 48, 1}, MID);
    bool cur = toc[k].title == now;
    uiText(cv, {26 + in, y, 420 - in, H}, toc[k].title, 23, cur || !toc[k].level ? ST_BOLD : ST_REG);
    uiText(cv, {450, y, 66, H}, std::to_string(reader.pageAt({toc[k].spine, toc[k].off})), 21, ST_REG, RIGHT, DARK);
    if (cur) cv.fill({8, y + 12, 6, H - 24}, INK);
    hit({0, y, SCREEN_W, H}, [this, k] { reader.goToc(k); closeModal(); });
  }
  pager(b, listPage, pages);
}

void App::drawGoto() {
  int h = 270;
  Rect b = {0, SCREEN_H - TAB_H - h, SCREEN_W, h};
  hit(ALL, [this] { closeModal(); });
  hit(b, nullptr);
  cv.fill({0, b.y - 5, SCREEN_W, 5}, INK);
  cv.fill(b, PAPER);
  header(b, tr("Ir para"));
  int t = reader.pageTotal(), pg = 1 + (int)((int64_t)gotoVal * (t - 1) / 1000);
  uiText(cv, {24, b.y + 58, 492, 40}, tr("Página %1 de %2", pg, t) + "  ·  " + std::to_string(gotoVal / 10) + "%", 26, ST_BOLD, CENTER);
  Rect bar = {40, b.y + 122, SCREEN_W - 80, 10};
  cv.roundRect(bar, 5, MID);
  cv.roundRect({bar.x, bar.y, std::max(10, bar.w * gotoVal / 1000), 10}, 5, INK);
  cv.circle(bar.x + bar.w * gotoVal / 1000.f, bar.y + 5, 14, INK);
  for (int i = 0; i < 46; i++)
    hit({bar.x - 10 + i * 10, bar.y - 26, 11, 62}, [this, i] { gotoVal = std::clamp((i * 10 + 5 - 10) * 1000 / (SCREEN_W - 80), 0, 1000); draw(); });
  int step = std::max(1, 10000 / std::max(1, t - 1));   // ten pages
  button({24, b.y + 184, 108, 60}, "−10", [this, step] { gotoVal = std::max(0, gotoVal - step); draw(); });
  button({144, b.y + 184, 252, 60}, tr("Ir"), [this] { reader.goPermille(gotoVal); closeModal(); }, true, 27);
  button({408, b.y + 184, 108, 60}, "+10", [this, step] { gotoVal = std::min(1000, gotoVal + step); draw(); });
}

void App::drawMsg() {
  cv.dim({0, 0, SCREEN_W, SCREEN_H - TAB_H});
  hit(ALL, [this] { closeModal(); });
  Rect b = {40, 240, SCREEN_W - 80, 400};
  cv.roundFrame(b, 14, INK, PAPER, 3);
  uiText(cv, {b.x + 24, b.y + 14, b.w - 48, 50}, msgTitle, 28, ST_BOLD, CENTER);
  uiParagraph(cv, {b.x + 30, b.y + 76, b.w - 60, 240}, msgBody, 23, ST_REG, CENTER);
  button({b.x + 130, b.y + b.h - 80, b.w - 260, 58}, tr("OK"), [this] { closeModal(); }, true);
}

void App::drawAsk() {
  cv.dim({0, 0, SCREEN_W, SCREEN_H - TAB_H});
  hit(ALL, [this] { closeModal(); });
  Rect b = {40, 320, SCREEN_W - 80, 240};
  cv.roundFrame(b, 14, INK, PAPER, 3);
  hit(b, nullptr);
  uiParagraph(cv, {b.x + 30, b.y + 28, b.w - 60, 130}, askText, 24, ST_REG, CENTER);
  button({b.x + 24, b.y + b.h - 80, 196, 58}, tr("Cancelar"), [this] { closeModal(); });
  button({b.x + b.w - 220, b.y + b.h - 80, 196, 58}, askYes, [this] { auto f = askDo; f(); }, true);
}

// ---------------------------------------------------------------- links
void App::openLink(const std::string &href) {
  link = reader.book->target(reader.pos.spine, href);
  openModal(LINK);
}

void App::followLink() {
  if (link.external) { openModal(QR); return; }
  if (backs.size() >= 16) backs.erase(backs.begin());
  backs.push_back(reader.pos);
  backTurns = 0;
  reader.go({link.spine, link.off});
  closeModal();
}

void App::goBack() {
  Pos p = backs.back();
  backs.pop_back();
  backTurns = 0;
  reader.go(p);
  draw();
}

void App::drawLink() {
  cv.dim({0, 0, SCREEN_W, SCREEN_H - TAB_H});
  hit(ALL, [this] { closeModal(); });
  std::string what, to = shorten(link.full, 420);
  if (link.external) what = tr("O Paperito não tem navegador. Ao seguir, aparece um QR code para abrir o link no celular.");
  else if (!link.found) what = tr("O destino deste link não está neste livro.");
  else {
    what = tr("Página %1", reader.pageAt({link.spine, link.off}));
    std::string c = reader.chapterAt({link.spine, link.off});
    if (!c.empty()) what += "  ·  " + shorten(c, 120);
  }
  constexpr int W = SCREEN_W - 60, T = W - 56;
  Canvas none = cv;
  none.clip = {0, 0, 0, 0};                     // only to measure
  int h1 = uiParagraph(none, {0, 0, T, 0}, to, 22, ST_BOLD), h2 = uiParagraph(none, {0, 0, T, 0}, what, 22), h = 76 + h1 + 16 + h2 + 24 + 82;
  Rect b = {30, std::max(20, (SCREEN_H - TAB_H - h) / 2), W, h};
  cv.roundFrame(b, 14, INK, PAPER, 3);
  hit(b, nullptr);
  uiText(cv, {b.x + 28, b.y + 14, T, 50}, link.found ? tr("Seguir este link?") : tr("Link"), 28, ST_BOLD);
  uiParagraph(cv, {b.x + 28, b.y + 76, T, h1}, to, 22, ST_BOLD);
  uiParagraph(cv, {b.x + 28, b.y + 76 + h1 + 16, T, h2}, what, 22, ST_REG, LEFT, DARK);
  int y = b.y + b.h - 80;
  if (!link.found) { button({b.x + 28, y, T, 58}, tr("OK"), [this] { closeModal(); }, true); return; }
  button({b.x + 28, y, T / 2 - 8, 58}, tr("Cancelar"), [this] { closeModal(); });
  button({b.x + 28 + T / 2 + 8, y, T / 2 - 8, 58}, tr("Seguir"), [this] { followLink(); }, true);
}

void App::drawQr() {
  // bytes that fit in each version with the lowest error correction
  static const uint16_t CAP[] = {17, 32, 53, 78, 106, 134, 154, 192, 230, 271, 321, 367, 425, 458, 520, 586, 644, 718, 792, 858, 929, 1003, 1091, 1171, 1273};
  cv.fill({0, 0, SCREEN_W, SCREEN_H - TAB_H}, PAPER);
  hit(ALL, [this] { closeModal(); });
  header({0, 0, SCREEN_W, SCREEN_H - TAB_H}, tr("Abrir no celular"));
  cv.fill({0, 60, SCREEN_W, 2}, INK);
  int v = 0;
  while (v < 25 && CAP[v] < link.full.size()) v++;
  if (v++ == 25) uiParagraph(cv, {60, 200, 420, 200}, tr("Este link é longo demais para um QR code."), 25, ST_REG, CENTER);
  else {
    std::vector<uint8_t> m(paperito_qr_getBufferSize(v));
    QRCode q;
    paperito_qr_initBytes(&q, m.data(), v, ECC_LOW, (uint8_t *)link.full.data(), link.full.size());
    int k = 440 / q.size, x0 = (SCREEN_W - k * q.size) / 2, y0 = 110 + (440 - k * q.size) / 2;
    for (int y = 0; y < q.size; y++) for (int x = 0; x < q.size; x++) if (paperito_qr_getModule(&q, x, y)) cv.fill({x0 + x * k, y0 + y * k, k, k}, INK);
  }
  uiParagraph(cv, {40, 590, 460, 200}, shorten(link.full, 240), 21, ST_REG, CENTER);
  button({150, 800, 240, 60}, tr("OK"), [this] { closeModal(); }, true);
}

// ---------------------------------------------------------------- badge
void App::loadBadge() {
  badgeErr.clear();
  badgePages = 1;
  badgeOk = true;
  int W = SCREEN_W, H = set.badgeFull ? SCREEN_H : BADGE.h;
  badge.w = badge.h = 0;
  if (!exists(set.badge)) { badgeErr = tr("O arquivo do crachá não foi encontrado: %1. O cartão SD está no aparelho?", baseName(set.badge)); return; }
  bool side = set.badgeRot & 1;
  int bw = side ? H : W, bh = side ? W : H;     // box before turning
  if (extOf(set.badge) == "pdf") {
    std::string err;
    // the reader may hold most of the memory
    auto b = openBook(set.badge, err);
    if (!b) { badgeErr = err; return; }
    badgePages = b->spineCount();
    set.badgePage = std::clamp(set.badgePage, 0, badgePages - 1);
    if (!b->renderPage(set.badgePage, badge, bw, bh, set.badgeFill)) { badgeErr = tr("Não foi possível desenhar este PDF."); badge.w = 0; return; }
  } else {
    FileSrc f(set.badge);
    ImageInfo i;
    std::string err;
    if (!imageSize(f, i)) { badgeErr = blankFile(set.badge) ? tr("O arquivo ocupa %1, mas só tem zeros. A cópia no cartão parece incompleta. Copie de novo ou use utilities > Testar cartão SD.", humanSize(std::max<int64_t>(fileSize(set.badge), 0))) : tr("Formato de imagem não reconhecido. Use PNG, JPG, BMP ou GIF."); return; }
    float kx = (float)bw / i.w, ky = (float)bh / i.h, k = set.badgeFill ? std::max(kx, ky) : std::min(kx, ky);
    int w = std::max(1, (int)(i.w * k + .5f)), h = std::max(1, (int)(i.h * k + .5f));
    if ((int64_t)w * h > 2500000) { w = std::min(w, bw); h = std::min(h, bh); }
    if (!imageDecode(f, w, h, badge, &err)) { badgeErr = tr("Esta imagem não pôde ser carregada: %1", err); badge.w = 0; return; }
    if (w > bw || h > bh) {                       // keep the centre
      Bitmap c; c.w = std::min(w, bw); c.h = std::min(h, bh); c.px.resize(c.w * c.h);
      for (int y = 0; y < c.h; y++) memcpy(&c.px[y * c.w], &badge.px[(y + (h - c.h) / 2) * w + (w - c.w) / 2], c.w);
      std::swap(badge, c);
    }
  }
  for (int r = 0; r < set.badgeRot; r++) rotate90(badge);
}

void App::drawBadge() {
  if (set.badge.empty()) {
    icBadge(cv, 256, 300, INK, PAPER);
    uiText(cv, {40, 350, 460, 50}, tr("Nenhum crachá escolhido"), 34, ST_BOLD, CENTER);
    uiParagraph(cv, {70, 410, 400, 120}, tr("Toque e segure para escolher uma imagem ou um PDF."), 25, ST_REG, CENTER, DARK);
    return;
  }
  if (!badgeOk) loadBadge();
  if (!badgeErr.empty()) {
    uiText(cv, {40, 330, 460, 50}, tr("Crachá indisponível"), 32, ST_BOLD, CENTER);
    uiParagraph(cv, {60, 390, 420, 200}, badgeErr, 24, ST_REG, CENTER, DARK);
    return;
  }
  int H = set.badgeFull ? SCREEN_H : BADGE.h;
  blit(cv, badge, (SCREEN_W - badge.w) / 2, (H - badge.h) / 2);
}

void App::drawBadgeMenu() {
  bool has = !set.badge.empty(), multi = has && badgePages > 1;
  int rows = has ? 3 + multi : 0, h = 60 + 76 + rows * ROW + (has ? 82 : 0) + 8;
  Rect box = {0, SCREEN_H - TAB_H - h, SCREEN_W, h};
  hit({0, 0, SCREEN_W, box.y}, [this] { closeModal(); });
  hit(box, nullptr);
  cv.fill({0, box.y - 5, SCREEN_W, 5}, INK);
  cv.fill(box, PAPER);
  header(box, has ? baseName(set.badge) : tr("Crachá"));
  int y = box.y + 62;
  button({24, y, SCREEN_W - 48, 58}, tr("Escolher imagem ou PDF"), [this] { pickBadge = true; listDir(set.badge.empty() || !exists(set.badge) ? "" : dirName(set.badge)); openModal(FILES); }, true);
  y += 74;
  if (!has) return;
  auto redo = [this] { badgeOk = false; set.save(); draw(); };
  if (multi) { stepper(y, tr("Página"), tr("%1 de %2", set.badgePage + 1, badgePages), [this, redo] { set.badgePage = std::max(0, set.badgePage - 1); redo(); }, [this, redo] { set.badgePage = std::min(badgePages - 1, set.badgePage + 1); redo(); }); y += ROW; }
  auto fill = [this, redo] { set.badgeFill = !set.badgeFill; redo(); };
  stepper(y, tr("Ajuste"), set.badgeFill ? tr("Preencher") : tr("Inteira"), fill, fill); y += ROW;
  static const char *R[] = {"Normal", "90°", "180°", "270°"};
  stepper(y, tr("Girar"), tr(R[set.badgeRot]), [this, redo] { set.badgeRot = (set.badgeRot + 3) & 3; redo(); }, [this, redo] { set.badgeRot = (set.badgeRot + 1) & 3; redo(); }); y += ROW;
  auto full = [this, redo] { set.badgeFull = !set.badgeFull; barsShown = false; redo(); };
  stepper(y, tr("Tela cheia"), set.badgeFull ? tr("Sim") : tr("Não"), full, full); y += ROW;
  cv.fill({24, y, SCREEN_W - 48, 1}, MID);
  button({24, y + 14, SCREEN_W - 48, 58}, tr("Desligar e manter o crachá na tela"), [this] { powerDown(); });
}

// ---------------------------------------------------------------- utilities (reserved)
// Tells a card or connection that fails from files that were badly copied.
void App::testSd() {
  toast(tr("Testando o cartão…"));
  if (!platRemountSd()) { message(tr("Cartão SD"), tr("O cartão não respondeu. Tire, recoloque e tente de novo.")); return; }
  const std::string t = sdRoot() + "/paperito-teste.tmp";
  const int BLOCKS = 128;                       // of 8 KB
  std::vector<uint32_t> b(2048);
  auto word = [](uint32_t i) { i *= 2654435761u; return i ^ i >> 15; };
  bool wrote = false;
  int bad = 0;
  if (FILE *f = openFile(t, "wb")) {
    wrote = true;
    for (int k = 0; k < BLOCKS && wrote; k++) {
      for (int i = 0; i < 2048; i++) b[i] = word(k * 2048 + i + 1);
      wrote = fwrite(b.data(), 1, 8192, f) == 8192;
    }
    wrote = !fclose(f) && wrote;
  }
  if (wrote) {
    FILE *f = openFile(t, "rb");
    for (int k = 0; k < BLOCKS; k++) {
      std::fill(b.begin(), b.end(), 0);
      bool ok = f && fread(b.data(), 1, 8192, f) == 8192;
      for (int i = 0; i < 2048 && ok; i++) ok = b[i] == word(k * 2048 + i + 1);
      bad += !ok;
    }
    if (f) fclose(f);
  }
  platQuiet(); remove(t.c_str());
  // the books and pictures that are already there
  int files = 0, blank = 0;
  std::vector<std::string> todo = {sdRoot()};
  while (!todo.empty() && files < 100) {
    std::string d = todo.back(); todo.pop_back();
    DIR *h = opendir(d.c_str());
    if (!h) continue;
    std::vector<std::string> names;
    while (dirent *e = readdir(h)) {
      std::string n = e->d_name;
      if (n.empty() || n[0] == '.') continue;
      if (e->d_type == DT_DIR) { if (todo.size() < 200) todo.push_back(d + "/" + n); }
      else if ((isBookFile(n) || isBadgeFile(n)) && names.size() < 100) names.push_back(d + "/" + n);
    }
    closedir(h);
    for (auto &n : names) if (files < 100) { files++; blank += blankFile(n); }
  }
  std::string r = !wrote ? tr("Gravação: falhou.") : bad ? tr("Gravação e leitura: %1 de %2 blocos errados.", bad, BLOCKS) : tr("Gravação e leitura: sem erros.");
  r += " " + tr("Livros e imagens só com zeros: %1 de %2.", blank, files) + " ";
  if (!wrote || bad) r += tr("O cartão ou o contato dele está falhando. Teste outro cartão.");
  else if (blank) r += tr("O cartão funciona aqui, mas esses arquivos chegaram vazios. Copie de novo pelo computador e ejete o cartão antes de tirar.");
  else r += tr("Está tudo certo com o cartão.");
  logf_("sd test: %s", r.c_str());
  message(tr("Teste do cartão SD"), r);
}

void App::drawLanguages() {
  constexpr int H = 76;
  Rect b = {0, 0, SCREEN_W, SCREEN_H - TAB_H};
  hit(b, nullptr);
  cv.fill(b, PAPER);
  header(b, uiLang == LANG_EN ? tr("Idioma") : tr("Idioma") + " / Language");
  cv.fill({0, 60, SCREEN_W, 2}, INK);
  for (int i = 0; i < LANGS; i++) {
    int y = 66 + i * H;
    if (i) cv.fill({24, y, SCREEN_W - 48, 1}, MID);
    std::string n = LANG_NAME[i];
    if (i != LANG_EN) n += std::string(" / ") + LANG_ENGLISH[i];
    uiText(cv, {26, y, 492, H}, n + " (" + LANG_CODE[i] + ")", 20, i == uiLang ? ST_BOLD : ST_REG);
    if (i == uiLang) cv.fill({8, y + 14, 6, H - 28}, INK);
    hit({0, y, SCREEN_W, H}, [this, i] {
      uiLang = i;
      badgeOk = false;                          // its message is in the old language
      modal = NONE;
      set.save();
      draw(Refresh::CLEAN);
    });
  }
}

void App::drawUtilities() {
  uiText(cv, {40, 40, 460, 50}, "Paperito", 36, ST_BOLD, CENTER);
  uiText(cv, {40, 94, 460, 32}, tr("por %1", PAPERITO_AUTHOR), 25, ST_REG, CENTER);
  uiText(cv, {40, 130, 460, 32}, PAPERITO_URL, 23, ST_REG, CENTER, DARK);
  int y = 200;
  auto row = [&](const std::string &a, const std::string &b, int room = 0) {
    cv.fill({40, y, 460, 1}, MID);
    uiText(cv, {42, y, 230, 58}, a, 23);
    uiText(cv, {240, y, 258 - room, 58}, b, 23, ST_BOLD, RIGHT);
    y += 58;
  };
  int bat = platBattery();
  row(tr("Bateria"), bat < 0 ? "—" : platCharging() ? tr("%1, carregando", std::to_string(bat) + "%") : std::to_string(bat) + "%");
  uint64_t t = 0, u = 0;
  row(tr("Memória interna"), !intRoot().empty() && platDiskInfo(intRoot(), t, u) ? tr("%1 livres", humanSize(t - u)) : tr("Indisponível"));
  row(tr("Cartão SD"), !sdRoot().empty() && platDiskInfo(sdRoot(), t, u) ? tr("%1 livres", humanSize(t - u)) : tr("Sem cartão"));
  row(tr("Versão"), PAPERITO_VERSION);
  // the way back from a language one cannot read
  row(uiLang == LANG_EN ? tr("Idioma") : tr("Idioma") + " / Language", LANG_NAME[uiLang], 24);
  cv.fill({40, y, 460, 1}, MID);
  arrow(cv, 492, y - 29, 8, 1, INK);
  if (modal != NONE) return;
  hit({0, y - 58, SCREEN_W, 58}, [this] { openModal(LANGUAGE); });
  if (!sdRoot().empty()) button({40, 524, 460, 66}, tr("Testar cartão SD"), [this] { testSd(); }, false, 25);
  button({40, 604, 460, 66}, tr("Reiniciar (volta ao M5Launcher)"), [this] { beforeSleep(); toast(tr("Reiniciando…")); platRestart(); }, false, 25);
  button({40, 684, 460, 66}, tr("Desligar com a capa do livro"), [this] {
    if (reader.isOpen()) powerDown(true); else message(tr("Nenhum livro aberto"), tr("Abra um livro no e-reader para usar a capa dele."));
  }, false, 25);
  button({40, 764, 460, 66}, tr("Desligar"), [this] { powerDown(); }, false, 25);
}
