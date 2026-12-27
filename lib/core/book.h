// One interface over every book format.
#pragma once
#include "files.h"
#include "gfx.h"
#include "html.h"
#include <memory>
#include <string>
#include <vector>

struct TocItem { std::string title; int spine; uint32_t off; int level; };

struct LinkTarget {
  bool external = false, found = false;      // outside the book / a place in it
  int spine = 0;
  uint32_t off = 0;
  std::string full;                          // the whole address, for the reader to see
};

enum class PdfView { PAGE = 0, CROP = 1, TEXT = 2 };

class Book {
 public:
  virtual ~Book() {}
  std::string title, author, lang;
  std::vector<TocItem> toc;
  Css css;

  virtual int spineCount() = 0;
  virtual uint32_t spineSize(int i) = 0;                 // relative weight, in bytes
  virtual std::string spineHtml(int i) = 0;              // UTF-8
  virtual std::unique_ptr<ByteSrc> resource(int spine, const std::string &path) { return nullptr; }
  virtual std::unique_ptr<ByteSrc> cover() { return nullptr; }     // the picture the file declares as its cover
  std::unique_ptr<ByteSrc> firstPicture();                         // the one that opens the text
  LinkTarget target(int spine, const std::string &href);
  virtual LinkTarget inside(int spine, const std::string &href) { return {}; }   // links within the book
  virtual bool resolve(TocItem &t, const std::string &html) { return true; }  // late lookup of anchors

  // fixed pages (PDF)
  virtual bool paged() const { return false; }
  virtual bool renderPage(int i, Bitmap &out, int w, int h, bool crop) { return false; }
};

// Returns null and fills `err` with a message for the reader when the file cannot be opened.
std::unique_ptr<Book> openBook(const std::string &path, std::string &err);
bool isBookFile(const std::string &name);
bool isBadgeFile(const std::string &name);

std::unique_ptr<Book> openEpub(const std::string &path, std::string &err);
std::unique_ptr<Book> openMobi(const std::string &path, std::string &err);
std::unique_ptr<Book> openPdf(const std::string &path, std::string &err);
std::unique_ptr<Book> openText(const std::string &path, std::string &err);
uint32_t findAnchor(const std::string &html, const std::string &id);
