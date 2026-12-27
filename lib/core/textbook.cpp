// TXT, HTML and FB2, plus the format dispatcher.
#include "i18n.h"
#include "book.h"
#include "gfx.h"
#include <cstring>
#include <map>
#include <zlib.h>

namespace {
class TextBook : public Book {
 public:
  std::string html;
  std::vector<uint32_t> cut;     // section starts, last = size
  std::string dir;
  std::map<std::string, std::pair<size_t, size_t>> bin;  // FB2 pictures (base64)
  std::string coverRef;
  std::unique_ptr<ByteSrc> cover() override { return coverRef.empty() ? nullptr : resource(0, coverRef); }
  int spineCount() override { return cut.size() - 1; }
  uint32_t spineSize(int i) override { return cut[i + 1] - cut[i]; }
  std::string spineHtml(int i) override { return html.substr(cut[i], cut[i + 1] - cut[i]); }
  LinkTarget inside(int, const std::string &href) override {
    LinkTarget t;
    if (href.size() < 2 || href[0] != '#') return t;
    uint32_t at = findAnchor(html, joinPath("", href.substr(1)));
    if (!at) return t;
    t.found = true;
    while (t.spine + 2 < (int)cut.size() && cut[t.spine + 1] <= at) t.spine++;
    t.off = at - cut[t.spine];
    return t;
  }
  std::unique_ptr<ByteSrc> resource(int, const std::string &p) override {
    if (!p.empty() && p[0] == '#') {
      auto it = bin.find(p.substr(1));
      if (it == bin.end()) return nullptr;
      struct Own : MemSrc { std::string d; explicit Own(std::string s) : MemSrc(nullptr, 0), d(std::move(s)) { this->p = (const uint8_t *)d.data(); n = d.size(); } };
      std::string o; uint32_t acc = 0; int bits = 0;
      for (size_t i = it->second.first; i < it->second.second; i++) {
        char c = html[i];
        int v = c >= 'A' && c <= 'Z' ? c - 'A' : c >= 'a' && c <= 'z' ? c - 'a' + 26 : c >= '0' && c <= '9' ? c - '0' + 52 : c == '+' ? 62 : c == '/' ? 63 : -1;
        if (v < 0) continue;
        acc = acc << 6 | v; bits += 6;
        if (bits >= 8) { bits -= 8; o += (char)(acc >> bits); }
      }
      return std::unique_ptr<ByteSrc>(new Own(std::move(o)));
    }
    std::unique_ptr<FileSrc> f(new FileSrc("/" + joinPath(dir, p)));
    if (!f->f) return nullptr;
    return f;
  }
};
constexpr size_t MAX_TEXT = 3u << 20;

// TXT to paragraphs, line by line: a second copy of a 3 MB file would not fit.
bool textToHtml(const std::string &path, std::string &h) {
  bool wrapped, utf8;
  size_t size;
  std::string wide;                            // only for UTF-16
  {
    std::string raw = readFile(path, MAX_TEXT);
    if (raw.empty()) return false;
    if (raw.size() > 1 && ((uint8_t)raw[0] ^ (uint8_t)raw[1]) == 1 && (uint8_t)raw[0] >= 0xfe) { wide = toUtf8(std::move(raw)); raw = wide; }
    utf8 = !wide.empty() || utf8Valid(raw.data(), raw.size());
    // Paragraphs: blank lines when the file has hard-wrapped lines, otherwise every line.
    size_t lines = 1, blanks = 0, longLines = 0, last = 0, high = 0;
    for (size_t i = 0; i < raw.size(); i++) {
      high += (uint8_t)raw[i] >= 0x80;
      if (raw[i] == '\n') { size_t l = i - last; if (l <= 1) blanks++; if (l > 100) longLines++; lines++; last = i + 1; }
    }
    wrapped = blanks > lines / 20 && longLines < lines / 20;
    size = raw.size() + (utf8 ? 0 : high + high / 4) + (wrapped ? blanks : lines) * 8 + 64;
  }
  h.reserve(size);
  h = "<p>";
  FILE *f = wide.empty() ? openFile(path, "rb") : nullptr;
  if (wide.empty() && !f) return false;
  std::string buf = std::move(wide);
  bool blank = false, first = true, eof = !f;
  size_t i = 0;
  for (;;) {
    size_t e = buf.find('\n', i);
    if (e == std::string::npos && !eof) {
      buf.erase(0, i); i = 0;
      size_t have = buf.size();
      buf.resize(have + 16384);
      size_t n = fread(&buf[have], 1, 16384, f);
      buf.resize(have + n);
      eof = !n;
      continue;
    }
    if (e == std::string::npos) e = buf.size();
    std::string l = buf.substr(i, e - i);
    if (first && !l.compare(0, 3, "\xef\xbb\xbf")) l.erase(0, 3);
    first = false;
    while (!l.empty() && (l.back() == '\r' || l.back() == ' ')) l.pop_back();
    if (l.find_first_not_of(" \t") == std::string::npos) blank = true;
    else {
      if (!wrapped || blank || l[0] == '\t' || !l.compare(0, 2, "  ")) h += "</p>\n<p>"; else h += ' ';
      h += htmlEscape(utf8 ? l : cp1252ToUtf8(l.data(), l.size()));
      blank = false;
    }
    if (e >= buf.size() && eof) break;
    i = e + 1;
  }
  if (f) fclose(f);
  h += "</p>";
  return true;
}

std::string baseTitle(const std::string &p) { std::string b = baseName(p); return b.substr(0, b.rfind('.')); }
}  // namespace

std::unique_ptr<Book> openText(const std::string &path, std::string &err) {
  std::unique_ptr<TextBook> b(new TextBook());
  int64_t n = fileSize(path);
  if (n <= 0) { err = tr("O arquivo está vazio ou não pôde ser lido."); return nullptr; }
  if ((uint64_t)n > MAX_TEXT) { err = tr("Arquivos de texto acima de 3 MB não cabem na memória. Converta para EPUB."); return nullptr; }
  std::string ext = extOf(path);
  b->title = baseTitle(path);
  b->dir = dirName(path);
  if (ext == "txt" || ext == "md") {
    if (!textToHtml(path, b->html)) { err = tr("O arquivo não pôde ser lido."); return nullptr; }
    b->lang = "pt";
  } else {
    std::string raw = readFile(path, MAX_TEXT);
    // encoding declared in the file, for old HTML and FB2
    std::string head = lower(raw.substr(0, 1024));
    if (head.find("windows-1251") != std::string::npos) {
      std::string o; static const uint16_t H[] = {0x402,0x403,0x201a,0x453,0x201e,0x2026,0x2020,0x2021,0x20ac,0x2030,0x409,0x2039,0x40a,0x40c,0x40b,0x40f,0x452,0x2018,0x2019,0x201c,0x201d,0x2022,0x2013,0x2014,0x98,0x2122,0x459,0x203a,0x45a,0x45c,0x45b,0x45f,0xa0,0x40e,0x45e,0x408,0xa4,0x490,0xa6,0xa7,0x401,0xa9,0x404,0xab,0xac,0xad,0xae,0x407,0xb0,0xb1,0x406,0x456,0x491,0xb5,0xb6,0xb7,0x451,0x2116,0x454,0xbb,0x458,0x405,0x455,0x457};
      for (uint8_t c : raw) if (c < 0x80) o += (char)c; else utf8Put(o, c < 0xc0 ? H[c - 0x80] : 0x410 + c - 0xc0);
      b->html = o;
    } else b->html = toUtf8(std::move(raw));
  }

  const std::string &h = b->html;
  b->cut.push_back(0);
  bool fb2 = ext == "fb2";
  size_t lastCut = 0, bodyEnd = h.size();
  int sect = 0; bool inTitle = false, meta = false, inCover = false; std::string text, field; int titleSec = 0;
  HtmlScan s(h.data(), 0, h.size());
  while (auto k = s.next()) {
    const Tag &t = s.tag;
    if (k == HtmlScan::TEXT) { if (inTitle || meta) text += htmlDecode(h.data() + s.textBegin, s.textEnd - s.textBegin) + " "; continue; }
    // Text without chapters: sections of a size that can be laid out comfortably.
    if (t.name == "p" && !t.close && t.begin - lastCut > 200000 && t.begin < bodyEnd) { b->cut.push_back(t.begin); lastCut = t.begin; }
    if (fb2) {
      if (t.name == "binary" && !t.close) {
        size_t e = h.find("</binary", t.end);
        if (e == std::string::npos) e = h.size();
        b->bin[t.attr("id")] = {t.end, e};
        bodyEnd = std::min(bodyEnd, t.begin);
      }
      if (t.name == "coverpage") inCover = !t.close;
      if (inCover && t.name == "image" && b->coverRef.empty()) for (const char *a : {"l:href", "xlink:href", "href"}) if (b->coverRef.empty()) b->coverRef = t.attr(a);
      if (t.name == "body" && !t.close && b->cut.size() == 1 && t.begin) { b->cut.push_back(t.begin); lastCut = t.begin; }
      if (t.name == "book-title" || t.name == "last-name" || t.name == "first-name" || t.name == "lang") {
        if (!t.close) { meta = true; text.clear(); }
        else {
          meta = false;
          std::string v = trim(text);
          if (t.name == "book-title") b->title = v;
          else if (t.name == "lang") b->lang = v;
          else if (b->cut.size() == 1 && b->author.size() < 60) b->author += (b->author.empty() ? "" : " ") + v;
        }
      }
      if (t.name == "section") {
        if (!t.close) { sect++; titleSec = sect; if (sect <= 2 && t.begin - lastCut > 1500) { b->cut.push_back(t.begin); lastCut = t.begin; } }
        else sect--;
      }
      if (t.name == "title" && sect && sect <= 3) {
        if (!t.close) { inTitle = true; text.clear(); field = std::to_string(t.begin); }
        else { inTitle = false; uint32_t at = strtoul(field.c_str(), nullptr, 10); if (!trim(text).empty()) b->toc.push_back({trim(text), (int)b->cut.size() - 1, at - b->cut.back(), titleSec - 1}); }
      }
    } else {
      bool h12 = t.name == "h1" || t.name == "h2" || t.name == "h3";
      if (t.name == "style" && !t.close) b->css.add(h.substr(s.textBegin, s.textEnd - s.textBegin));
      if (t.name == "title" && !t.close) { std::string v = trim(htmlDecode(h.data() + t.end, std::min(h.find('<', t.end), h.size()) - t.end)); if (!v.empty()) b->title = v; }
      if (h12) {
        if (!t.close) { inTitle = true; text.clear(); if (t.begin - lastCut > 1500 && t.name != "h3") { b->cut.push_back(t.begin); lastCut = t.begin; } titleSec = t.begin; }
        else if (inTitle) { inTitle = false; if (!trim(text).empty()) b->toc.push_back({trim(text), (int)b->cut.size() - 1, (uint32_t)titleSec - b->cut.back(), t.name[1] - '1'}); }
      }
    }
  }
  if (fb2 && b->cut.size() > 1) b->cut.erase(b->cut.begin());  // the description block is not text
  if (fb2) for (auto &t : b->toc) t.spine = std::max(0, t.spine - 1);
  if (b->cut.back() < bodyEnd) b->cut.push_back(bodyEnd);
  if (b->cut.size() < 2) { err = tr("Não há texto legível neste arquivo."); return nullptr; }
  return b;
}

bool isBookFile(const std::string &n) {
  std::string e = extOf(n);
  for (auto x : {"epub", "mobi", "azw", "azw3", "prc", "pdf", "txt", "fb2", "html", "htm", "xhtml", "md"}) if (e == x) return true;
  return false;
}
bool isBadgeFile(const std::string &n) {
  std::string e = extOf(n);
  for (auto x : {"png", "jpg", "jpeg", "bmp", "gif", "pdf", "tif", "tiff"}) if (e == x) return true;
  return false;
}

std::unique_ptr<Book> openBook(const std::string &path, std::string &err) {
  FileSrc f(path);
  uint8_t h[68] = {};
  if (!f.f) { err = tr("O arquivo não foi encontrado."); return nullptr; }
  size_t got = f.read(h, sizeof h);
  if (got < 4) {
    int64_t n = fileSize(path);
    err = n == 0 ? tr("O arquivo está vazio (0 bytes). Copie o livro de novo para o cartão.")
                 : tr("Não consegui ler o arquivo (%1 de %2). Tire e recoloque o cartão SD e tente de novo.", got, humanSize(std::max<int64_t>(n, 0)));
    return nullptr;
  }
  if (!memcmp(h, "\0\0\0\0\0\0\0", 8) && blankFile(path)) { err = tr("O arquivo ocupa %1, mas só tem zeros. A cópia no cartão parece incompleta. Copie de novo ou use utilities > Testar cartão SD.", humanSize(std::max<int64_t>(fileSize(path), 0))); return nullptr; }
  std::string e = extOf(path), sig((char *)h, 4), pdb((char *)h + 60, 8);
  std::unique_ptr<Book> b;
  // trust the content more than the extension
  if (sig == "%PDF" || e == "pdf") b = openPdf(path, err);
  else if (sig == std::string("PK\3\4", 4)) b = openEpub(path, err);
  else if (pdb == "BOOKMOBI" || pdb == "TEXtREAd") b = openMobi(path, err);
  else if (!sig.compare(0, 4, "\xeaRBE") || pdb.compare(0, 4, "CONT") == 0 || !sig.compare(0, 4, "CONT")) err = tr("Formato KFX da Amazon: não há leitor aberto para ele. Converta para EPUB ou AZW3.");
  else if (e == "epub" || e == "mobi" || e == "azw" || e == "azw3" || e == "prc") {
    char x[80]; snprintf(x, sizeof x, "%02X %02X %02X %02X %02X %02X", h[0], h[1], h[2], h[3], h[4], h[5]);
    err = tr("O conteúdo do arquivo não corresponde a um livro .%1. Início: %2, %3.", e, x, humanSize(std::max<int64_t>(fileSize(path), 0)));
  }
  else b = openText(path, err);
  if (b && trim(b->title).empty()) b->title = baseTitle(path);
  return b;
}
