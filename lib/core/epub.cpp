// EPUB 2 and 3.
#include "i18n.h"
#include "book.h"
#include <algorithm>
#include <cstring>
#include <map>

uint32_t findAnchor(const std::string &h, const std::string &id) {
  if (id.empty()) return 0;
  for (size_t i = 0; (i = h.find(id, i)) != std::string::npos; i++) {
    size_t e = i + id.size();
    if (i < 5 || e >= h.size() || (h[i - 1] != '"' && h[i - 1] != '\'') || h[e] != h[i - 1]) continue;
    size_t k = i - 1;
    while (k && (h[k - 1] == '=' || h[k - 1] == ' ')) k--;
    if (k >= 2 && (!h.compare(k - 2, 2, "id") || (k >= 4 && !h.compare(k - 4, 4, "name")) || (k >= 3 && !h.compare(k - 3, 3, "aid")))) {
      size_t lt = h.rfind('<', i);
      return lt == std::string::npos ? 0 : lt;
    }
  }
  return 0;
}

// An address with a scheme (http:, mailto:...) leads out of the book.
LinkTarget Book::target(int spine, const std::string &href0) {
  std::string href = trim(href0);
  size_t i = 0;
  while (i < href.size() && (isalnum((uint8_t)href[i]) || strchr("+.-", href[i]))) i++;
  bool scheme = i > 1 && i < href.size() && href[i] == ':' && isalpha((uint8_t)href[0]);
  LinkTarget t;
  if ((scheme && href.compare(0, 7, "kindle:") && href.compare(0, 8, "filepos:")) || !href.compare(0, 2, "//")) {
    t.external = t.found = true;
    t.full = scheme ? href : "https:" + href;
    return t;
  }
  t = inside(spine, href);
  if (t.full.empty()) t.full = href;
  return t;
}

std::unique_ptr<ByteSrc> Book::firstPicture() {
  for (int s = 0; s < std::min(2, spineCount()); s++) {
    if (spineSize(s) > 300000) break;
    std::string h = spineHtml(s);
    HtmlScan sc(h.data(), 0, h.size());
    while (auto k = sc.next()) if (k == HtmlScan::TAG && (sc.tag.name == "img" || sc.tag.name == "image")) {
      std::string p;
      for (const char *a : {"src", "xlink:href", "l:href", "href"}) if (p.empty()) p = sc.tag.attr(a);
      if (p.empty() && !sc.tag.attr("recindex").empty()) p = "rec:" + sc.tag.attr("recindex");
      if (auto r = p.empty() ? nullptr : resource(s, p)) return r;
    }
  }
  return nullptr;
}

namespace {
class Epub : public Book {
 public:
  Zip zip;
  struct Item { std::string path; int entry; };
  std::vector<Item> spine;
  std::map<int, std::string> anchors;  // toc index -> fragment id

  int coverEntry = -1;
  std::unique_ptr<ByteSrc> cover() override { return zip.stream(coverEntry); }

  int spineCount() override { return spine.size(); }
  uint32_t spineSize(int i) override { return zip.entries[spine[i].entry].size; }
  std::string spineHtml(int i) override { return toUtf8(zip.read(spine[i].entry, 3u << 20)); }
  std::unique_ptr<ByteSrc> resource(int s, const std::string &p) override {
    return zip.stream(zip.find(joinPath(dirName(spine[s].path), p.substr(0, p.find('#')))));
  }
  LinkTarget inside(int s, const std::string &href) override {
    LinkTarget t;
    size_t h = href.find('#');
    std::string file = href.substr(0, h), id = h == std::string::npos ? "" : joinPath("", href.substr(h + 1));   // decodes %xx
    file = file.substr(0, file.find('?'));
    std::string p = file.empty() ? spine[s].path : joinPath(dirName(spine[s].path), file);
    t.full = p + (id.empty() ? "" : "#" + id);
    for (size_t i = 0; i < spine.size() && !t.found; i++) if (lower(spine[i].path) == lower(p)) {
      t.found = true; t.spine = i;
      if (!id.empty()) t.off = findAnchor(spineHtml(i), id);
    }
    return t;
  }
  bool resolve(TocItem &t, const std::string &html) override {
    auto it = anchors.find(&t - toc.data());
    if (it != anchors.end()) t.off = findAnchor(html, it->second);
    return true;
  }

  void addToc(const std::string &dir, const std::string &href, const std::string &label, int level) {
    size_t h = href.find('#');
    std::string p = joinPath(dir, href.substr(0, h));
    for (size_t i = 0; i < spine.size(); i++) if (spine[i].path == p) {
      if (h != std::string::npos) anchors[toc.size()] = href.substr(h + 1);
      std::string l;
      for (char c : trim(label)) if (!((c == '\n' || c == '\t' || c == ' ' || c == '\r') && !l.empty() && l.back() == ' ')) l += c == '\n' || c == '\t' || c == '\r' ? ' ' : c;
      if (!l.empty()) toc.push_back({l, (int)i, 0, level});
      return;
    }
  }
};
}  // namespace

std::unique_ptr<Book> openEpub(const std::string &path, std::string &err) {
  std::unique_ptr<Epub> b(new Epub());
  if (!b->zip.open(path)) { err = tr("Este EPUB está corrompido ou incompleto."); return nullptr; }
  Zip &z = b->zip;
  std::string enc = z.read("META-INF/encryption.xml");
  if (z.find("META-INF/rights.xml") >= 0 || enc.find("http://ns.adobe.com/adept") != std::string::npos || z.find("META-INF/license.lcpl") >= 0) {
    err = tr("Este EPUB tem proteção DRM e não pode ser aberto."); return nullptr;
  }
  std::string opfPath, c = z.read("META-INF/container.xml");
  HtmlScan sc(c.data(), 0, c.size());
  while (auto k = sc.next()) if (k == HtmlScan::TAG && sc.tag.name == "rootfile" && opfPath.empty()) opfPath = sc.tag.attr("full-path");
  if (opfPath.empty()) for (auto &e : z.entries) if (extOf(e.name) == "opf") opfPath = e.name;
  std::string opf = toUtf8(z.read(opfPath));
  if (opf.empty()) { err = tr("Este EPUB não tem um índice de conteúdo válido."); return nullptr; }

  std::string dir = dirName(opfPath), ncx, nav, text, in, coverId, coverPath;
  struct M { std::string href, type; };
  std::map<std::string, M> man;
  std::vector<std::string> css;
  std::vector<std::string> order;
  HtmlScan o(opf.data(), 0, opf.size());
  while (auto k = o.next()) {
    if (k == HtmlScan::TEXT) { if (!in.empty()) text += htmlDecode(opf.data() + o.textBegin, o.textEnd - o.textBegin); continue; }
    const Tag &t = o.tag;
    if (t.name == "title" || t.name == "creator" || t.name == "language") {
      if (!t.close) { in = t.name; text.clear(); }
      else {
        std::string &dst = in == "title" ? b->title : in == "creator" ? b->author : b->lang;
        if (dst.empty()) dst = trim(text);
        in.clear();
      }
    } else if (t.name == "item" && !t.close) {
      M m{joinPath(dir, t.attr("href")), t.attr("media-type")};
      std::string id = t.attr("id");
      if (t.attr("properties").find("nav") != std::string::npos) nav = m.href;
      if ((" " + t.attr("properties") + " ").find(" cover-image ") != std::string::npos) coverPath = m.href;
      if (m.type == "text/css") css.push_back(m.href);
      if (m.type == "application/x-dtbncx+xml") ncx = m.href;
      man[id] = m;
    } else if (t.name == "meta" && t.attr("name") == "cover") coverId = t.attr("content");
    else if (t.name == "itemref" && !t.close) order.push_back(t.attr("idref"));
  }
  if (coverPath.empty()) {
    auto it = man.find(coverId);
    if (it != man.end()) coverPath = it->second.href;
    else for (auto &m : man) if (!m.second.type.compare(0, 6, "image/") && lower(m.first).find("cover") != std::string::npos) coverPath = m.second.href;
  }
  if (!coverPath.empty()) b->coverEntry = z.find(coverPath);
  for (auto &id : order) {
    auto it = man.find(id);
    int e = it == man.end() ? -1 : z.find(it->second.href);
    if (e >= 0) b->spine.push_back({it->second.href, e});
  }
  if (b->spine.empty()) { err = tr("Este EPUB não tem capítulos legíveis."); return nullptr; }
  size_t total = 0;
  for (auto &p : css) { std::string s = z.read(p, 256 * 1024); total += s.size(); if (total > 400 * 1024) break; b->css.add(s); }

  if (!ncx.empty()) {
    std::string x = toUtf8(z.read(ncx));
    HtmlScan n(x.data(), 0, x.size());
    int level = 0; bool lab = false;
    std::string label;
    while (auto k = n.next()) {
      if (k == HtmlScan::TEXT) { if (lab) label += htmlDecode(x.data() + n.textBegin, n.textEnd - n.textBegin); continue; }
      if (n.tag.name == "navpoint") level += n.tag.close ? -1 : 1;
      else if (n.tag.name == "navlabel") { lab = !n.tag.close; if (lab) label.clear(); }
      else if (n.tag.name == "content" && !n.tag.close) b->addToc(dirName(ncx), n.tag.attr("src"), label, level - 1);
      else if (n.tag.name == "pagelist") break;
    }
  }
  if (b->toc.empty() && !nav.empty()) {
    std::string x = toUtf8(z.read(nav));
    HtmlScan n(x.data(), 0, x.size());
    int level = 0; bool a = false, on = false;
    std::string label, href;
    while (auto k = n.next()) {
      if (k == HtmlScan::TEXT) { if (a) label += htmlDecode(x.data() + n.textBegin, n.textEnd - n.textBegin); continue; }
      const Tag &t = n.tag;
      if (t.name == "nav") { std::string ty = t.attr("epub:type"); on = !t.close && (ty.empty() || ty == "toc"); level = 0; }
      else if (t.name == "ol") level += t.close ? -1 : 1;
      else if (t.name == "a" && on) {
        if (!t.close) { a = true; label.clear(); href = t.attr("href"); }
        else { a = false; b->addToc(dirName(nav), href, label, level - 1); }
      }
    }
  }
  return b;
}
