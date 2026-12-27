// Screens, menus and touch.
#pragma once
#include "reader.h"
#include <functional>

enum class Touch { TAP, HOLD, LEFT, RIGHT, UP, DOWN };
enum class Refresh { PART, CLEAN };   // CLEAN flashes the panel and removes ghosting
void platPresent(const Canvas &c, Rect r, Refresh m);

class App {
 public:
  void begin(uint8_t *fb);
  void touch(Touch t, int x, int y);
  bool idle();                        // background work; false when the device may sleep
  void beforeSleep();                 // save everything
  void tick();                        // called about once a minute: keeps the clock right
  void powerDown(bool cover = false); // leaves the page, the badge or the cover of the book on the panel
  void pickFile(const std::string &p) { pickBadge = set.tab == 1; pick(p); }   // simulator
  int sleepMinutes() const { return set.sleepMin; }
  Settings set;
  Reader reader{set};
  Canvas cv;

 private:
  enum Modal { NONE, MENU, FILES, FILE_ACT, MARK_POP, MARKS, TOC, GOTO, MSG, BADGE_MENU, ASK, LANGUAGE, LINK, QR };
  Modal modal = NONE;
  struct Hit { Rect r; std::function<void()> f; };
  std::vector<Hit> hits;              // rebuilt by every draw, last one wins
  int partTurns = 0;
  uint32_t lastTouch = 0, prefsAt = 0;
  bool resting = false;               // "off" on USB power: the picture stays until a touch
  int shownMinute = -1;
  bool numbersStale = false;
  bool barsShown = false;             // full-screen badge with the tabs brought back by a tap

  bool wasBig = false;
  int partDraws = 0;
  void draw(Refresh m = Refresh::PART);
  void show(Rect r, Refresh m = Refresh::PART) { platPresent(cv, r, m); }
  void hit(Rect r, std::function<void()> f) { hits.push_back({r, std::move(f)}); }
  void openModal(Modal m) { modal = m; draw(); }
  void closeModal() { modal = NONE; draw(); }
  void toast(const std::string &s);
  void message(const std::string &title, const std::string &body);

  void drawTabs();
  void drawReader();
  void drawStats(int y, bool live = true);   // live: with the clock, the battery and the way back
  void drawBadge();
  void drawCover();
  void drawUtilities();
  void drawLanguages();
  void testSd();
  void drawMenu();
  void drawBadgeMenu();
  void drawFiles();
  void drawFileActions();
  void drawMarkPop();
  void drawMarks();
  void drawToc();
  void drawGoto();
  void drawMsg();
  void drawAsk();
  void drawLink();
  void drawQr();

  void header(Rect box, const std::string &title);
  void button(Rect r, const std::string &s, std::function<void()> f, bool solid = false, int size = 24);
  void stepper(int y, const std::string &name, const std::string &val, std::function<void()> dn, std::function<void()> up);
  void pager(Rect box, int &page, int pages);
  void relayout();
  void openPath(const std::string &p);
  void turnPage(int dir);

  // files
  bool pickBadge = false;
  std::string dir;                    // "" lists the storages
  struct Ent { std::string name; bool isDir; };
  std::vector<Ent> ents;
  int filePage = 0;
  std::string actFile;
  void listDir(const std::string &d);
  void pick(const std::string &p);

  // links
  LinkTarget link;
  std::vector<Pos> backs;             // where the followed links were
  int backTurns = 0;
  void openLink(const std::string &href);
  void followLink();
  void goBack();

  int listPage = 0, gotoVal = 0;
  std::string msgTitle, msgBody;
  std::string askText, askYes;
  std::function<void()> askDo;

  // badge
  Bitmap badge;
  int badgePages = 1;
  std::string badgeErr;
  bool badgeOk = false;
  void loadBadge();
};
