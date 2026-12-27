// PDF through MuPDF: rendered pages, or the text reflowed.
#include "i18n.h"
#include "book.h"
#include "image.h"
#include "plat.h"
#include <algorithm>
#include <cmath>
extern "C" {
#include "mupdf/fitz.h"
#include "mupdf/pdf.h"
}

namespace {
// Images larger than this many pixels would not fit in memory.
class Pdf : public Book {
 public:
  fz_document *doc = nullptr;
  int pages = 0;
  int cropPage = -1;
  fz_rect cropBox{};

  ~Pdf() override {
    fz_drop_document(g_fz, doc);
    fz_empty_store(g_fz);
  }
  bool paged() const override { return true; }
  int spineCount() override { return pages; }
  uint32_t spineSize(int) override { return 1000; }

  bool renderPage(int n, Bitmap &out, int w, int h, bool crop) override {
    fz_context *ctx = g_fz;
    fz_page *pg = nullptr;
    fz_pixmap *pm = nullptr;
    fz_device *dev = nullptr;
    bool ok = false;
    fz_var(pg); fz_var(pm); fz_var(dev); fz_var(ok);
    out.w = w; out.h = h;
    out.px.assign((size_t)w * h, 255);
    uint32_t t0 = nowMs();
    fz_try(ctx) {
      pg = fz_load_page(ctx, doc, n);
      fz_rect box = fz_bound_page(ctx, pg);
      if (crop) {
        if (cropPage != n) {
          fz_rect r = fz_empty_rect;
          dev = fz_new_bbox_device(ctx, &r);
          fz_run_page(ctx, pg, dev, fz_identity, nullptr);
          fz_close_device(ctx, dev);
          fz_drop_device(ctx, dev);
          dev = nullptr;
          cropBox = r; cropPage = n;
        }
        fz_rect r = fz_intersect_rect(cropBox, box);
        // a page with almost no content keeps its shape
        if (r.x1 - r.x0 > (box.x1 - box.x0) * .3f && r.y1 - r.y0 > (box.y1 - box.y0) * .1f) box = r;
      }
      float bw = box.x1 - box.x0, bh = box.y1 - box.y0, z = std::min(w / bw, h / bh);
      int pw = std::min(w, (int)ceilf(bw * z)), ph = std::min(h, (int)ceilf(bh * z));
      fz_matrix m = fz_concat(fz_translate(-box.x0, -box.y0), fz_scale(z, z));
      pm = fz_new_pixmap(ctx, fz_device_gray(ctx), pw, ph, nullptr, 0);
      fz_clear_pixmap_with_value(ctx, pm, 255);
      dev = fz_new_draw_device(ctx, m, pm);
      fz_run_page(ctx, pg, dev, fz_identity, nullptr);
      fz_close_device(ctx, dev);
      const uint8_t *s = fz_pixmap_samples(ctx, pm);
      int st = fz_pixmap_stride(ctx, pm), ox = (w - pw) / 2, oy = crop ? 0 : (h - ph) / 2;
      static uint8_t lut[256];
      if (!lut[255]) for (int i = 0; i < 256; i++) lut[i] = (uint8_t)(255 * powf(i / 255.f, 1.5f) + .5f);  // small type needs more ink on e-paper
      for (int y = 0; y < ph; y++) for (int x = 0; x < pw; x++) out.px[(size_t)(y + oy) * w + x + ox] = lut[s[y * st + x]];
      ok = true;
    }
    fz_always(ctx) { fz_drop_device(ctx, dev); fz_drop_pixmap(ctx, pm); fz_drop_page(ctx, pg); }
    fz_catch(ctx) logf_("pdf page %d: %s", n + 1, fz_caught_message(ctx));
    logf_("pdf page %d: %u ms", n + 1, (unsigned)(nowMs() - t0));
    return ok;
  }

  // Text mode: rebuilds paragraphs from the positions of the lines.
  std::string spineHtml(int n) override {
    fz_context *ctx = g_fz;
    fz_page *pg = nullptr;
    fz_stext_page *tp = nullptr;
    fz_device *dev = nullptr;
    struct Ln { float x0, x1, y0, y1, size; bool bold; std::string s; int block; };
    std::vector<Ln> ls;
    fz_var(pg); fz_var(tp); fz_var(dev);
    fz_try(ctx) {
      pg = fz_load_page(ctx, doc, n);
      tp = fz_new_stext_page(ctx, fz_bound_page(ctx, pg));
      fz_stext_options o = {};
      dev = fz_new_stext_device(ctx, tp, &o);
      fz_run_page(ctx, pg, dev, fz_identity, nullptr);
      fz_close_device(ctx, dev);
      int bi = 0;
      for (fz_stext_block *b = tp->first_block; b; b = b->next, bi++) {
        if (b->type != FZ_STEXT_BLOCK_TEXT) continue;
        for (fz_stext_line *l = b->u.t.first_line; l; l = l->next) {
          Ln k{l->bbox.x0, l->bbox.x1, l->bbox.y0, l->bbox.y1, 0, true, "", bi};
          for (fz_stext_char *c = l->first_char; c; c = c->next) { utf8Put(k.s, c->c); k.size = std::max(k.size, c->size); if (c->c > 32 && !fz_font_is_bold(ctx, c->font)) k.bold = false; }
          k.s = trim(k.s);
          if (!k.s.empty()) ls.push_back(std::move(k));
        }
      }
    }
    fz_always(ctx) { fz_drop_device(ctx, dev); fz_drop_stext_page(ctx, tp); fz_drop_page(ctx, pg); }
    fz_catch(ctx) logf_("pdf text %d: %s", n + 1, fz_caught_message(ctx));
    if (ls.empty()) return "<p align=\"center\"><i>(" + tr("página %1 sem texto: use o modo Página", n + 1) + ")</i></p>";

    std::vector<float> sz;
    for (auto &l : ls) sz.push_back(l.size);
    std::nth_element(sz.begin(), sz.begin() + sz.size() / 2, sz.end());
    float body = sz[sz.size() / 2];
    std::string h, para;
    bool head = false;
    auto flush = [&] { if (!para.empty()) h += head ? "<h3>" + para + "</h3>\n" : "<p>" + para + "</p>\n"; para.clear(); };
    for (size_t i = 0; i < ls.size(); i++) {
      const Ln &l = ls[i];
      bool hd = l.size > body * 1.18f || (l.bold && l.s.size() < 90 && l.size >= body);
      bool nl = para.empty();
      if (i) {
        const Ln &p = ls[i - 1];
        float lh = p.y1 - p.y0;
        if (hd != head) nl = true;
        else if (l.block != p.block && (l.y0 - p.y1 > lh * .5f || l.y0 < p.y0 - lh)) {
          // a new column or a gap: join only when the sentence clearly goes on
          char e = p.s.back();
          nl = !(l.y0 < p.y0 && e != '.' && e != '!' && e != '?' && e != ':' && islower((uint8_t)l.s[0]));
        } else if (l.block == p.block) {
          float bx0 = 1e9, bx1 = 0;
          for (auto &q : ls) if (q.block == l.block) { bx0 = std::min(bx0, q.x0); bx1 = std::max(bx1, q.x1); }
          if (!hd && l.x0 > bx0 + body * .8f && p.x0 < bx0 + body * .8f) nl = true;            // first-line indent
          else if (!hd && p.x1 < bx1 - (bx1 - bx0) * .15f && strchr(".!?:;\"", p.s.back())) nl = true;  // short last line
          else if (fabsf(l.y0 - p.y0) < lh * .3f) nl = false;
        } else nl = l.block != p.block;
      }
      if (nl) { flush(); head = hd; }
      if (!para.empty()) {
        if (para.back() == '-' && para.size() > 1 && isalpha((uint8_t)para[para.size() - 2])) para.pop_back(); else para += ' ';
      }
      para += htmlEscape(l.s);
    }
    flush();
    return h;
  }

  void addOutline(fz_outline *o, int level) {
    for (; o && toc.size() < 600; o = o->next) {
      int p = fz_page_number_from_location(g_fz, doc, o->page);
      if (o->title && p >= 0) toc.push_back({o->title, p, 0, level});
      if (o->down && level < 4) addOutline(o->down, level + 1);
    }
  }
};
}  // namespace

std::unique_ptr<Book> openPdf(const std::string &path, std::string &err) {
  fz_context *ctx = g_fz;
  std::unique_ptr<Pdf> b(new Pdf());
  fz_outline *ol = nullptr;
  bool lock = false;
  fz_var(ol); fz_var(lock);
  Pdf *p = b.get();
  fz_try(ctx) {
    p->doc = (fz_document *)pdf_open_document(ctx, path.c_str());
    lock = fz_needs_password(ctx, p->doc) && !fz_authenticate_password(ctx, p->doc, "");
    if (!lock) {
      p->pages = fz_count_pages(ctx, p->doc);
      char t[256];
      if (fz_lookup_metadata(ctx, p->doc, FZ_META_INFO_TITLE, t, sizeof t) > 0) p->title = trim(t);
      if (fz_lookup_metadata(ctx, p->doc, FZ_META_INFO_AUTHOR, t, sizeof t) > 0) p->author = trim(t);
      if (lower(p->title) == "untitled" || lower(p->title).find("microsoft word") == 0) p->title.clear();
      if (lower(p->author).find("anonymous") != std::string::npos) p->author.clear();
      ol = fz_load_outline(ctx, p->doc);
      p->addOutline(ol, 0);
    }
  }
  fz_always(ctx) fz_drop_outline(ctx, ol);
  fz_catch(ctx) {
    if (!p->pages) { err = tr("Este PDF não pôde ser aberto: %1", fz_caught_message(ctx)); return nullptr; }
  }
  if (lock) { err = tr("Este PDF é protegido por senha."); return nullptr; }
  if (p->pages < 1) { err = tr("Este PDF não tem páginas."); return nullptr; }
  b->lang = "pt";
  return b;
}
