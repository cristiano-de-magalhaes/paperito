// Mobipocket: MOBI, PRC, AZW (KF7) and AZW3 (KF8). No DRM.
#include "i18n.h"
#include "book.h"
#include "image.h"
#include <algorithm>
#include <cstring>

namespace {
uint32_t B16(const uint8_t *p) { return p[0] << 8 | p[1]; }
uint32_t B32(const uint8_t *p) { return (uint32_t)p[0] << 24 | p[1] << 16 | p[2] << 8 | p[3]; }

class Huff {
 public:
  bool load(const std::string &h) {
    const uint8_t *p = (const uint8_t *)h.data();
    if (h.size() < 24 || h.compare(0, 4, "HUFF")) return false;
    uint32_t a = B32(p + 8), b = B32(p + 12);
    if (a + 1024 > h.size() || b + 256 > h.size()) return false;
    for (int i = 0; i < 256; i++) {
      uint32_t v = B32(p + a + i * 4), len = v & 31;
      if (!len) return false;
      d1[i] = {(uint8_t)len, (v & 0x80) != 0, (uint32_t)((((uint64_t)(v >> 8) + 1) << (32 - len)) - 1)};
    }
    minc[0] = 0; maxc[0] = 0xffffffff;
    for (int i = 1; i <= 32; i++) {
      minc[i] = (uint64_t)B32(p + b + (i - 1) * 8) << (32 - i);
      maxc[i] = (uint32_t)((((uint64_t)B32(p + b + (i - 1) * 8 + 4) + 1) << (32 - i)) - 1);
    }
    return true;
  }
  bool addCdic(std::string c) {
    const uint8_t *p = (const uint8_t *)c.data();
    if (c.size() < 16 || c.compare(0, 4, "CDIC")) return false;
    uint32_t phrases = B32(p + 8), bits = B32(p + 12), n = std::min<uint64_t>(1ull << std::min<uint32_t>(bits, 24), phrases - dict.size());
    for (uint32_t i = 0; i < n && 18 + i * 2 <= c.size(); i++) dict.push_back({(uint16_t)cd.size(), (uint16_t)B16(p + 16 + i * 2)});
    cd.push_back(std::move(c));
    return true;
  }
  void unpack(const uint8_t *d, size_t n, std::string &out, int depth = 0) {
    if (depth > 24) return;
    int64_t left = (int64_t)n * 8;
    size_t pos = 0;
    int s = 32;
    auto word = [&](size_t i) { uint32_t v = 0; for (int k = 0; k < 4; k++) v = v << 8 | (i + k < n ? d[i + k] : 0); return v; };
    uint64_t x = (uint64_t)word(0) << 32 | word(4);
    while (out.size() < 70000) {
      if (s <= 0) { pos += 4; x = (uint64_t)word(pos) << 32 | word(pos + 4); s += 32; }
      uint32_t code = (uint32_t)(x >> s);
      const D1 &e = d1[code >> 24];
      int len = e.len;
      uint32_t mx = e.max;
      if (!e.term) { while (len < 32 && code < minc[len]) len++; mx = maxc[len]; }
      s -= len; left -= len;
      if (left < 0) break;
      uint32_t r = (mx - code) >> (32 - len);
      if (r >= dict.size()) break;
      const std::string &c = cd[dict[r].rec];
      size_t o = 16 + dict[r].off;
      if (o + 2 > c.size()) break;
      uint32_t bl = B16((const uint8_t *)c.data() + o), l = std::min<size_t>(bl & 0x7fff, c.size() - o - 2);
      if (bl & 0x8000) out.append(c, o + 2, l);
      else unpack((const uint8_t *)c.data() + o + 2, l, out, depth + 1);
    }
  }
 private:
  struct D1 { uint8_t len; bool term; uint32_t max; } d1[256];
  uint32_t minc[33], maxc[33];
  struct Ref { uint16_t rec, off; };
  std::vector<Ref> dict;
  std::vector<std::string> cd;
};

void palmDoc(const uint8_t *d, size_t n, std::string &o) {
  size_t start = o.size();
  for (size_t i = 0; i < n;) {
    uint8_t c = d[i++];
    if (c >= 1 && c <= 8) { size_t k = std::min<size_t>(c, n - i); o.append((const char *)d + i, k); i += k; }
    else if (c < 0x80) o += (char)c;
    else if (c >= 0xc0) { o += ' '; o += (char)(c ^ 0x80); }
    else if (i < n) {
      int v = c << 8 | d[i++], dist = (v >> 3) & 0x7ff, len = (v & 7) + 3;
      if (!dist || (size_t)dist > o.size() - start) continue;
      while (len--) o += o[o.size() - dist];
    }
  }
}

struct IdxEntry { std::string text; std::vector<std::pair<uint8_t, std::vector<uint32_t>>> tags;
  uint32_t get(int tag, size_t i = 0, uint32_t def = 0) const { for (auto &t : tags) if (t.first == tag && i < t.second.size()) return t.second[i]; return def; } };

class Mobi : public Book {
 public:
  FILE *f = nullptr;
  std::vector<uint32_t> rec;
  uint32_t fileLen = 0;
  int base = 0;               // record 0 of the part in use (KF7 or KF8)
  int comp = 1, nrec = 0, cp = 65001, version = 6;
  uint32_t textLen = 0, extra = 0;
  int firstImg = 0;
  uint32_t coverAt = 0xffffffff;   // from the first picture
  std::unique_ptr<ByteSrc> cover() override { return coverAt < 65536 ? resource(0, "rec:" + std::to_string(coverAt + 1)) : nullptr; }
  std::unique_ptr<Huff> huff;
  // KF7: evenly cut text; KF8: skeleton files
  struct Part { uint32_t begin, end; };
  std::vector<Part> parts;
  struct Skel { uint32_t pos, len; int frag, nfrag; };
  struct Frag { uint32_t insert, len; };
  std::vector<Skel> skels;
  std::vector<Frag> frags;
  std::vector<uint32_t> recPos;     // start of each record in the text, KF8 records are not all full

  ~Mobi() override { if (f) fclose(f); }
  std::string record(int i) {
    if (i < 0 || i >= (int)rec.size()) return "";
    uint32_t a = rec[i], b = i + 1 < (int)rec.size() ? rec[i + 1] : fileLen;
    if (b <= a || b - a > 4u << 20) return "";
    std::string s(b - a, 0);
    fseek(f, a, SEEK_SET);
    s.resize(fread(&s[0], 1, s.size(), f));
    return s;
  }
  static size_t trailing(const std::string &r, uint32_t flags) {
    size_t n = 0;
    for (uint32_t x = flags >> 1; x; x >>= 1) if (x & 1) {
      uint32_t v = 0; int sh = 0; size_t i = r.size() - n;
      while (i > 0) { uint8_t c = r[--i]; v |= (uint32_t)(c & 0x7f) << sh; sh += 7; if ((c & 0x80) || sh >= 28) break; }
      n += v;
      if (n >= r.size()) return r.size();
    }
    if (flags & 1 && n < r.size()) n += (r[r.size() - n - 1] & 3) + 1;
    return std::min(n, r.size());
  }
  std::string textRec(int i) {
    std::string r = record(base + 1 + i), o;
    r.resize(r.size() - trailing(r, extra));
    if (comp == 1) return r;
    if (comp == 2) palmDoc((const uint8_t *)r.data(), r.size(), o);
    else huff->unpack((const uint8_t *)r.data(), r.size(), o);
    return o;
  }
  std::string text(uint32_t a, uint32_t b) {
    std::string o;
    o.reserve(b > a ? b - a + 64 : 0);
    int i = 0;
    if (recPos.empty()) i = a / 4096; else i = std::upper_bound(recPos.begin(), recPos.end(), a) - recPos.begin() - 1;
    for (; i < nrec; i++) {
      uint32_t p = recPos.empty() ? (uint32_t)i * 4096 : recPos[i];
      if (p >= b) break;
      std::string t = textRec(i);
      uint32_t s = a > p ? a - p : 0, e = std::min<uint32_t>(t.size(), b - p);
      if (s < e) o.append(t, s, e - s);
    }
    return o;
  }
  std::string conv(std::string s) { return cp == 1252 ? cp1252ToUtf8(s.data(), s.size()) : s; }

  int spineCount() override { return skels.empty() ? parts.size() : skels.size(); }
  uint32_t spineSize(int i) override {
    if (skels.empty()) return parts[i].end - parts[i].begin;
    return (i + 1 < (int)skels.size() ? skels[i + 1].pos : flow0()) - skels[i].pos;
  }
  uint32_t flowEnd = 0;
  uint32_t flow0() const { return flowEnd ? flowEnd : textLen; }

  std::string assemble(int i) {  // KF8: skeleton with its fragments inserted
    const Skel &s = skels[i];
    std::string sk = text(s.pos, s.pos + s.len);
    uint32_t p = s.pos + s.len;
    for (int k = s.frag; k < s.frag + s.nfrag && k < (int)frags.size(); k++) {
      size_t at = std::min<size_t>(frags[k].insert > s.pos ? frags[k].insert - s.pos : 0, sk.size());
      sk.insert(at, text(p, p + frags[k].len));
      p += frags[k].len;
    }
    return sk;
  }
  std::string spineHtml(int i) override {
    if (!skels.empty()) return conv(assemble(i));
    return conv(text(parts[i].begin, parts[i].end));
  }

  LinkTarget inside(int, const std::string &href) override {
    LinkTarget t;
    unsigned at = 0;
    char fid[16] = "", off[16] = "0";
    if (sscanf(href.c_str(), "filepos:%u", &at) == 1 && skels.empty()) {
      for (size_t k = 0; k < parts.size(); k++) if (parts[k].begin <= at && at < parts[k].end) { t.found = true; t.spine = k; t.off = at - parts[k].begin; }
    } else if (sscanf(href.c_str(), "kindle:pos:fid:%15[0-9A-Za-z]:off:%15[0-9A-Za-z]", fid, off) >= 1) {
      uint32_t f = strtoul(fid, nullptr, 32);
      for (size_t k = 0; k < skels.size() && f < frags.size(); k++) if ((int)f >= skels[k].frag && (int)f < skels[k].frag + skels[k].nfrag) {
        t.found = true; t.spine = k; t.off = frags[f].insert - skels[k].pos + strtoul(off, nullptr, 32);
      }
    }
    return t;
  }
  std::unique_ptr<ByteSrc> resource(int, const std::string &p) override {
    int n = -1;
    if (!p.compare(0, 4, "rec:")) n = atoi(p.c_str() + 4);
    else if (!p.compare(0, 13, "kindle:embed:")) {
      n = 0;
      for (size_t i = 13; i < p.size() && isalnum((uint8_t)p[i]); i++) n = n * 32 + (isdigit((uint8_t)p[i]) ? p[i] - '0' : toupper(p[i]) - 'A' + 10);
    }
    if (n < 1) return nullptr;
    struct Own : MemSrc { std::string d; explicit Own(std::string s) : MemSrc(nullptr, 0), d(std::move(s)) { this->p = (const uint8_t *)d.data(); this->n = d.size(); } };
    std::string d = record(firstImg + n - 1);
    if (d.empty()) return nullptr;
    return std::unique_ptr<ByteSrc>(new Own(std::move(d)));
  }

  static uint32_t vwi(const std::string &d, size_t &i) { uint32_t v = 0; while (i < d.size()) { uint8_t c = d[i++]; v = v << 7 | (c & 0x7f); if (c & 0x80) break; } return v; }

  bool index(uint32_t n, std::vector<IdxEntry> &out, std::vector<std::string> *cncx) {
    if (n == 0xffffffff) return false;
    std::string h = record(base + n);
    const uint8_t *p = (const uint8_t *)h.data();
    if (h.size() < 56 || h.compare(0, 4, "INDX")) return false;
    uint32_t cnt = B32(p + 24), nc = B32(p + 52), t = B32(p + 4);
    struct Tg { uint8_t tag, vals, mask, end; };
    std::vector<Tg> tg;
    if (t + 12 > h.size() || h.compare(t, 4, "TAGX")) return false;
    uint32_t tl = B32(p + t + 4), ctrl = B32(p + t + 8);
    for (uint32_t i = 12; i + 4 <= tl && t + i + 4 <= h.size(); i += 4) tg.push_back({p[t + i], p[t + i + 1], p[t + i + 2], p[t + i + 3]});
    if (cncx) for (uint32_t i = 0; i < nc; i++) cncx->push_back(record(base + n + cnt + 1 + i));
    for (uint32_t r = 1; r <= cnt; r++) {
      std::string d = record(base + n + r);
      const uint8_t *q = (const uint8_t *)d.data();
      if (d.size() < 28 || d.compare(0, 4, "INDX")) return false;
      uint32_t ix = B32(q + 20), ne = B32(q + 24);
      for (uint32_t e = 0; e < ne && ix + 6 + e * 2 <= d.size(); e++) {
        size_t s = B16(q + ix + 4 + e * 2);
        if (s >= d.size()) break;
        IdxEntry en;
        size_t tlen = q[s];
        en.text = d.substr(s + 1, tlen);
        size_t c = s + 1 + tlen, i = c + ctrl;
        struct P { uint8_t tag; int count; uint32_t bytes; uint8_t vals; };
        std::vector<P> ps;
        for (auto &g : tg) {
          if (g.end) { c++; continue; }
          uint8_t v = (c < d.size() ? q[c] : 0) & g.mask;
          if (!v) continue;
          if (v == g.mask) {
            if (__builtin_popcount(g.mask) > 1) ps.push_back({g.tag, -1, vwi(d, i), g.vals}); else ps.push_back({g.tag, 1, 0, g.vals});
          } else { uint8_t m = g.mask; while (!(m & 1)) { m >>= 1; v >>= 1; } ps.push_back({g.tag, v, 0, g.vals}); }
        }
        for (auto &x : ps) {
          std::vector<uint32_t> v;
          if (x.count >= 0) for (int k = 0; k < x.count * x.vals; k++) v.push_back(vwi(d, i));
          else { size_t stop = i + x.bytes; while (i < stop && i < d.size()) v.push_back(vwi(d, i)); }
          en.tags.push_back({x.tag, v});
        }
        out.push_back(std::move(en));
      }
    }
    return true;
  }

  bool header(int b, std::string &err) {
    std::string h = record(b);
    const uint8_t *p = (const uint8_t *)h.data();
    if (h.size() < 16) { err = tr("Arquivo MOBI incompleto."); return false; }
    base = b;
    comp = B16(p); textLen = B32(p + 4); nrec = B16(p + 8);
    if (B16(p + 12)) { err = tr("Este livro tem proteção DRM da Amazon e não pode ser aberto."); return false; }
    extra = 0; cp = 1252;
    uint32_t ncx = 0xffffffff, fragI = 0xffffffff, skelI = 0xffffffff, fdst = 0xffffffff, nflow = 0;
    if (h.size() >= 132 && !h.compare(16, 4, "MOBI")) {
      uint32_t hl = B32(p + 20);
      cp = B32(p + 28);
      version = B32(p + 36);
      int fi = B32(p + 108);
      if (!firstImg) firstImg = b + fi;
      if (hl >= 0xe4 && h.size() > 0xf4) extra = B16(p + 0xf2);
      if (h.size() >= 0xf8) ncx = B32(p + 0xf4);
      if (version >= 8 && h.size() >= 0x100) { fdst = B32(p + 0xc0); nflow = B32(p + 0xc4); fragI = B32(p + 0xf8); skelI = B32(p + 0xfc); }
      uint32_t to = B32(p + 84), tn = B32(p + 88);
      if (to + tn <= h.size()) title = conv(h.substr(to, tn));
      if (B32(p + 128) & 0x40) {
        size_t e = 16 + hl;
        if (e + 12 <= h.size() && !h.compare(e, 4, "EXTH")) {
          uint32_t n = B32(p + e + 8);
          size_t i = e + 12;
          author.clear();
          for (; n-- && i + 8 <= h.size();) {
            uint32_t t = B32(p + i), l = B32(p + i + 4);
            if (l < 8 || i + l > h.size()) break;
            std::string v = h.substr(i + 8, l - 8);
            if (t == 100) author += (author.empty() ? "" : ", ") + conv(v);
            else if (t == 503) title = conv(v);
            else if (t == 524) lang = v;
            else if (t == 201 && l == 12) coverAt = B32((const uint8_t *)v.data());
            else if (t == 121 && l == 12) boundary = B32((const uint8_t *)v.data());
            i += l;
          }
        }
      }
      if (lang.empty()) { int l = B32(p + 92) & 0xff; lang = l == 22 ? "pt" : l == 9 ? "en" : l == 10 ? "es" : l == 12 ? "fr" : l == 16 ? "it" : ""; }
      if (comp == 17480) {
        huff.reset(new Huff());
        uint32_t hr = B32(p + 112), hc = B32(p + 116);
        bool ok = huff->load(record(b + hr));
        for (uint32_t i = 1; ok && i < hc; i++) ok = huff->addCdic(record(b + hr + i));
        if (!ok) { err = tr("Dicionário de compressão inválido neste MOBI."); return false; }
      }
    }
    if (comp != 1 && comp != 2 && comp != 17480) { err = tr("Compressão MOBI desconhecida."); return false; }
    if (nrec <= 0) { err = tr("Este MOBI não tem texto."); return false; }
    ncxI = ncx;
    if (version >= 8 && skelI != 0xffffffff) {
      // flows: 0 is the text, the others are style sheets and SVG
      std::vector<IdxEntry> sk, fr;
      if (!index(skelI, sk, nullptr)) { err = tr("Índice KF8 inválido."); return false; }
      index(fragI, fr, nullptr);
      int at = 0;
      for (auto &e : sk) { Skel s{e.get(6, 0), e.get(6, 1), at, (int)e.get(1, 0)}; at += s.nfrag; skels.push_back(s); }
      for (auto &e : fr) frags.push_back({(uint32_t)strtoul(e.text.c_str(), nullptr, 10), e.get(6, 1)});
      std::string fd = fdst != 0xffffffff && nflow > 1 ? record(b + fdst) : "";
      if (fd.size() >= 12 && !fd.compare(0, 4, "FDST")) {
        const uint8_t *q = (const uint8_t *)fd.data();
        uint32_t n = std::min<uint32_t>(B32(q + 8), (fd.size() - 12) / 8);
        if (n) flowEnd = B32(q + 16);
        size_t total = 0;
        for (uint32_t i = 1; i < n; i++) {
          uint32_t a = B32(q + 12 + i * 8), z = B32(q + 16 + i * 8);
          if (z <= a || z - a > 256 * 1024 || total > 400 * 1024) continue;
          std::string s = text(a, z);
          total += s.size();
          if (s.find("<svg") == std::string::npos) css.add(s);
        }
      }
    }
    return true;
  }
  uint32_t boundary = 0xffffffff, ncxI = 0xffffffff;

  void cutKf7() {
    constexpr uint32_t S = 120000;
    std::vector<uint32_t> c{0};
    for (uint32_t t = S; t + S / 3 < textLen; t += S) {
      std::string s = text(t, std::min(t + 16384, textLen));
      size_t i = s.find("<mbp:pagebreak");
      if (i == std::string::npos) i = s.find("<h");
      if (i == std::string::npos) i = s.find("<p");
      if (i == std::string::npos) i = s.find("<div");
      if (i == std::string::npos) { i = s.find('>'); if (i == std::string::npos) continue; i++; }
      if (t + i > c.back()) c.push_back(t + i);
    }
    c.push_back(textLen);
    for (size_t i = 0; i + 1 < c.size(); i++) parts.push_back({c[i], c[i + 1]});
  }

  void loadNcx() {
    std::vector<IdxEntry> n;
    std::vector<std::string> cn;
    if (!index(ncxI, n, &cn)) return;
    for (auto &e : n) {
      uint32_t lo = e.get(3, 0, 0xffffffff);
      if (lo == 0xffffffff || (lo >> 16) >= cn.size()) continue;
      const std::string &c = cn[lo >> 16];
      size_t i = lo & 0xffff;
      uint32_t len = vwi(c, i);
      if (i + len > c.size()) continue;
      TocItem t{conv(c.substr(i, len)), 0, 0, (int)e.get(4)};
      if (!skels.empty()) {
        uint32_t fid = e.get(6, 0, 0xffffffff), off = e.get(6, 1);
        if (fid < frags.size()) {
          uint32_t before = 0;
          for (size_t k = 0; k < skels.size(); k++) if ((int)fid >= skels[k].frag && (int)fid < skels[k].frag + skels[k].nfrag) t.spine = k;
          (void)before;
          t.off = frags[fid].insert - skels[t.spine].pos + off;
        } else { uint32_t pos = e.get(1); for (size_t k = 0; k < skels.size(); k++) if (skels[k].pos <= pos) t.spine = k; }
      } else {
        uint32_t pos = e.get(1);
        for (size_t k = 0; k < parts.size(); k++) if (parts[k].begin <= pos) { t.spine = k; t.off = pos - parts[k].begin; }
      }
      toc.push_back(t);
    }
    // the index lists all level-0 entries first; reading order is more useful
    std::stable_sort(toc.begin(), toc.end(), [](const TocItem &a, const TocItem &b) { return a.spine != b.spine ? a.spine < b.spine : a.off < b.off; });
  }
};
}  // namespace

std::unique_ptr<Book> openMobi(const std::string &path, std::string &err) {
  std::unique_ptr<Mobi> b(new Mobi());
  b->f = openFile(path, "rb");
  uint8_t h[78];
  err = tr("Este arquivo MOBI está corrompido.");
  if (!b->f || fread(h, 1, 78, b->f) != 78) return nullptr;
  int n = B16(h + 76);
  std::vector<uint8_t> t(n * 8);
  if (!n || fread(t.data(), 1, t.size(), b->f) != t.size()) return nullptr;
  for (int i = 0; i < n; i++) b->rec.push_back(B32(&t[i * 8]));
  b->fileLen = fileSize(path);
  if (!b->header(0, err)) return nullptr;
  if (b->version < 8) {  // files with both versions: the KF8 part looks better
    int k = b->boundary != 0xffffffff && (int)b->boundary < n ? (int)b->boundary : 0;
    if (k && b->record(k - 1).compare(0, 8, "BOUNDARY") == 0) {
      std::string t7 = b->title, a7 = b->author, e2;
      std::unique_ptr<Mobi> b8(new Mobi());
      b8->f = openFile(path, "rb");
      b8->rec = b->rec; b8->fileLen = b->fileLen; b8->firstImg = b->firstImg;
      if (b8->f && b8->header(k, e2) && !b8->skels.empty()) {
        if (b8->title.empty()) b8->title = t7;
        if (b8->author.empty()) b8->author = a7;
        b = std::move(b8);
      }
    }
  }
  if (b->skels.empty()) b->cutKf7();
  b->loadNcx();
  if (!b->spineCount()) return nullptr;
  err.clear();
  return b;
}
