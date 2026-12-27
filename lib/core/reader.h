// The open book: position, pagination, bookmarks and reading statistics.
#pragma once
#include "book.h"
#include "gfx.h"
#include <memory>
#include <string>
#include <vector>

struct Settings {
  std::string font = "Literata";
  int size = 30, line = 135, para = 0, indent = 120, marginMm = 1;
  bool justify = true, hyphen = true;
  int pdfView = 0;            // PdfView
  int cleanEvery = 8;         // full refresh every N page turns
  int sleepMin = 15;          // power off after N idle minutes, 0 = never
  int tab = 0;
  std::string book;           // open book
  std::vector<std::string> recent;
  std::string badge;
  int badgePage = 0, badgeRot = 0;
  bool badgeFill = false, badgeFull = false;
  std::string day;            // statistics of the day
  int daySecs = 0, dayPages = 0;
  // <root>/paperito_cnfg/settings.toml holds the preferences, state.toml where things were left. The root is the
  // card's, so that both outlive a new installation; a copy in the internal memory serves when the card is out.
  void load();
  void save();                // writes only what changed
  void savePrefs();
  bool adoptCard();           // true when a card that arrived later brought its own preferences
 private:
  bool onCard = false;
  std::string prefsWritten, stateWritten;
  std::string prefs() const, state() const;
  bool read(const std::string &root);
};
std::string stateDir();       // caches: internal memory, or the card when there is none
std::string configDir();      // paperito_cnfg on the card, or in the internal memory when there is none

struct Pos { int spine = 0; uint32_t off = 0; };
struct Mark { Pos pos; int permille; std::string date, snippet; };

class Reader {
 public:
  explicit Reader(Settings &s) : set(s) {}
  bool open(const std::string &path, std::string &err);
  void close();
  bool isOpen() const { return book != nullptr; }
  bool rendered() const { return book && book->paged() && set.pdfView != (int)PdfView::TEXT; }

  void resize(int w, int h);            // content area, margins included
  void applySettings();                 // re-paginates around the current position
  const Bitmap &page();                 // current page, drawn on demand
  bool turn(int dir);                   // false at either end of the book
  void go(Pos p);
  void goPermille(int v);
  void goToc(int i);
  std::string linkAt(int x, int y) const;   // address of the link at a point of the content area, "" if none

  std::string chapter() const { return chapterAt(pos); }
  std::string chapterAt(Pos p) const;
  int permille() const;
  int pageNumber() const;               // 1-based, over the whole book
  int pageTotal() const;
  bool totalKnown() const;
  int chapterLeft() const;              // pages to the end of the chapter

  int findMark() const;                 // bookmark on this page, -1 if none
  void toggleMark();
  int pageAt(Pos p) const;              // estimated page number of a position
  std::vector<Mark> marks;

  void touched();                       // the reader did something: account the time
  void saveIfDirty();
  bool idle();                          // one short background step; false when there is nothing left
  int minutesLeft() const;
  int bookSecs = 0, turns = 0;

  std::unique_ptr<Book> book;
  std::string path;
  Pos pos;
  LayoutCfg cfg;
  Settings &set;

 private:
  std::string html;
  int htmlSpine = -1;
  std::vector<Chunk> chunks;
  int chunk = 0, pg = 0;
  Laid laid;
  int areaW = 540, areaH = 820;
  Bitmap cur, ahead;
  int aheadPage = -1;
  bool curOk = false, dirty = false;
  std::vector<bool> resolved;                 // spine items whose contents anchors are known
  float secsPerPage = 45;
  uint32_t lastTurn = 0;
  std::vector<std::vector<uint16_t>> counts;  // pages per chunk of every spine item
  int todo = 0;                               // next spine item to count
  std::string wHtml; std::vector<Chunk> wChunks; size_t wAt = 0;

  int margin() const { return std::max(4, (int)(set.marginMm * PX_PER_MM + .5f)); }
  void loadSpine(int s);
  void layChunk(int c);
  void layInto(const std::string &h, const Chunk &c, int spine, Laid &out);
  void locate();                              // spine/chunk/page from pos
  int est(int spine) const;                   // pages in a spine item, known or estimated
  void setPos();
  std::string bookKey() const;
  bool loadLegacy(const std::string &file);
  void loadState();
  void saveState();
  void loadCounts();
  void saveCounts() const;
};
