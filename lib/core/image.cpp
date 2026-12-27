#include "i18n.h"
#include "image.h"
#include "plat.h"
#include <algorithm>
#include <csetjmp>
#include <cstring>
#include <memory>
#include <zlib.h>
extern "C" {
#include "mupdf/fitz.h"
#include "jpeglib.h"
#include "jpegint.h"
#include "jmemsys.h"
#include "source/fitz/jmemcust.h"
#include "jerror.h"
}

fz_context *g_fz = nullptr;

static void *fzM(void *, size_t n) { return bigAlloc(n); }
static void *fzR(void *, void *p, size_t n) { return bigRealloc(p, n); }
static void fzF(void *, void *p) { bigFree(p); }
static void fzWarn(void *, const char *m) { logf_("mupdf: %s", m); }

bool mupdfInit() {
  if (g_fz) return true;
  static const fz_alloc_context alloc = {nullptr, fzM, fzR, fzF};
  g_fz = fz_new_context(&alloc, nullptr, 1536 * 1024);  // resource cache limit
  if (!g_fz) return false;
  fz_set_warning_callback(g_fz, fzWarn, nullptr);
  fz_set_error_callback(g_fz, fzWarn, nullptr);
  fz_disable_icc(g_fz);
  return true;
}

// Receives source rows and produces a dw x dh image: area average when shrinking,
// bilinear when enlarging.
class Scaler {
 public:
  Scaler(int sw, int sh, int dw, int dh, Bitmap &o) : sw(sw), sh(sh), dw(dw), dh(dh), out(o) {
    out.w = dw; out.h = dh;
    out.px.assign(dw * dh, 255);
    shrink = dw <= sw && dh <= sh;
    if (shrink) { sum.assign(dw, 0); cnt.assign(dw, 0); }
    else src.resize((size_t)sw * sh);
  }
  void row(const uint8_t *g) {
    if (y >= sh) return;
    if (!shrink) { memcpy(&src[(size_t)y * sw], g, sw); y++; if (y == sh) enlarge(); return; }
    int ty = (int)((int64_t)y * dh / sh);
    if (ty != oy) { emit(); oy = ty; }
    for (int x = 0, e = 0, d = 0; x < sw; x++) {
      sum[d] += g[x]; cnt[d]++;
      e += dw;
      while (e >= sw) { e -= sw; if (d < dw - 1) d++; }
    }
    if (++y == sh) emit();
  }
 private:
  int sw, sh, dw, dh, y = 0, oy = 0;
  bool shrink;
  Bitmap &out;
  std::vector<uint32_t> sum, cnt;
  std::vector<uint8_t> src;
  void emit() {
    uint8_t *o = &out.px[(size_t)oy * dw];
    for (int i = 0; i < dw; i++) { if (cnt[i]) o[i] = sum[i] / cnt[i]; sum[i] = cnt[i] = 0; }
  }
  void enlarge() {
    for (int j = 0; j < dh; j++) {
      int fy = std::max(0, (int)(((int64_t)(2 * j + 1) * sh * 128) / dh) - 128), y0 = std::min(fy >> 8, sh - 1), y1 = std::min(y0 + 1, sh - 1);
      for (int i = 0; i < dw; i++) {
        int fx = std::max(0, (int)(((int64_t)(2 * i + 1) * sw * 128) / dw) - 128), x0 = std::min(fx >> 8, sw - 1), x1 = std::min(x0 + 1, sw - 1);
        int u = fx & 255, v = fy & 255;
        int a = src[y0 * sw + x0] * (256 - u) + src[y0 * sw + x1] * u, b = src[y1 * sw + x0] * (256 - u) + src[y1 * sw + x1] * u;
        out.px[j * dw + i] = (a * (256 - v) + b * v) >> 16;
      }
    }
  }
};

static inline uint8_t gray(int r, int g, int b) { return (r * 77 + g * 150 + b * 29) >> 8; }

// ---- JPEG: libjpeg, straight to grayscale, scaled in the DCT ----
namespace {
struct JErr { jpeg_error_mgr m; jmp_buf jb; char msg[JMSG_LENGTH_MAX]; };
void jExit(j_common_ptr c) { JErr *e = (JErr *)c->err; c->err->format_message(c, e->msg); longjmp(e->jb, 1); }
void jQuiet(j_common_ptr) {}
struct JSrc { jpeg_source_mgr m; ByteSrc *s; uint8_t buf[4096]; };
boolean jFill(j_decompress_ptr c) {
  JSrc *s = (JSrc *)c->src;
  size_t n = s->s->read(s->buf, sizeof s->buf);
  if (!n) { s->buf[0] = 0xff; s->buf[1] = JPEG_EOI; n = 2; }
  s->m.next_input_byte = s->buf; s->m.bytes_in_buffer = n;
  return TRUE;
}
void jSkip(j_decompress_ptr c, long n) {
  while (n > (long)c->src->bytes_in_buffer) { n -= c->src->bytes_in_buffer; jFill(c); }
  if (n > 0) { c->src->next_input_byte += n; c->src->bytes_in_buffer -= n; }
}
void jNop(j_decompress_ptr) {}

// Progressive files need every coefficient at once. Past the memory limit, libjpeg
// spills them to a temporary file.
void *jGet(j_common_ptr, size_t n) { return bigAlloc(n); }
void jFree(j_common_ptr, void *p, size_t) { bigFree(p); }
long jInit(j_common_ptr) { return 0; }
void jTerm(j_common_ptr) {}
long jAvail(j_common_ptr) { return 1200 * 1024; }
// One file per colour channel, open at the same time.
int tmpCount = 0;
std::string tmpName() { std::string r = sdRoot(); return (r.empty() ? intRoot() : r) + "/.paperito" + std::to_string(tmpCount++ % 8) + ".tmp"; }
void bsRead(j_common_ptr c, backing_store_ptr i, void *b, long off, long n) {
  if (fseek(i->temp_file, off, SEEK_SET) || fread(b, 1, n, i->temp_file) != (size_t)n) ERREXIT(c, JERR_TFILE_READ);
}
void bsWrite(j_common_ptr c, backing_store_ptr i, void *b, long off, long n) {
  if (fseek(i->temp_file, off, SEEK_SET) || fwrite(b, 1, n, i->temp_file) != (size_t)n) ERREXIT(c, JERR_TFILE_WRITE);
}
void bsClose(j_common_ptr, backing_store_ptr i) { fclose(i->temp_file); remove(i->temp_name); }
void bsOpen(j_common_ptr c, backing_store_ptr i, long) {
  snprintf(i->temp_name, sizeof i->temp_name, "%s", tmpName().c_str());
  i->temp_file = openFile(i->temp_name, "w+b");
  if (!i->temp_file) ERREXITS(c, JERR_TFILE_CREATE, "");
  i->read_backing_store = bsRead; i->write_backing_store = bsWrite; i->close_backing_store = bsClose;
}

bool jpegRun(ByteSrc &s, int dw, int dh, Bitmap *out, ImageInfo *info, std::string *err) {
  // Everything that changes after setjmp lives on the heap, so it survives the longjmp.
  struct State { jpeg_decompress_struct c{}; JErr e{}; JSrc src{}; jpeg_cust_mem_data mem{}; std::unique_ptr<Scaler> sc; std::vector<uint8_t> row, g; };
  const std::unique_ptr<State> st(new State());
  jpeg_decompress_struct *const c = &st->c;
  JErr *const e = &st->e;
  JSrc *const src = &st->src;
  auto &sc = st->sc;
  auto &row = st->row, &g = st->g;
  c->err = jpeg_std_error(&e->m);
  e->m.error_exit = jExit;
  e->m.output_message = jQuiet;
  if (setjmp(e->jb)) {
    if (err) *err = e->msg;
    jpeg_destroy_decompress(c);
    return false;
  }
  jpeg_cust_mem_init(&st->mem, nullptr, jInit, jTerm, jAvail, jGet, jFree, jGet, jFree, bsOpen);
  c->client_data = &st->mem;
  jpeg_create_decompress(c);
  src->s = &s;
  src->m.init_source = jNop; src->m.fill_input_buffer = jFill; src->m.skip_input_data = jSkip;
  src->m.resync_to_restart = jpeg_resync_to_restart; src->m.term_source = jNop;
  c->src = &src->m;
  jpeg_read_header(c, TRUE);
  if (info) { info->w = c->image_width; info->h = c->image_height; }
  if (out) {
    bool cmyk = c->num_components == 4;
    if (cmyk) c->out_color_space = JCS_CMYK;
    else if (c->jpeg_color_space == JCS_RGB) c->out_color_space = JCS_RGB;
    else c->out_color_space = JCS_GRAYSCALE;
    c->scale_num = 1; c->scale_denom = 1;
    while (c->scale_denom < 8 && (int)c->image_width / (int)(c->scale_denom * 2) >= dw && (int)c->image_height / (int)(c->scale_denom * 2) >= dh) c->scale_denom *= 2;
    c->dct_method = JDCT_IFAST;
    jpeg_start_decompress(c);
    int w = c->output_width, k = c->output_components;
    sc.reset(new Scaler(w, c->output_height, dw, dh, *out));
    row.resize(w * k); g.resize(w);
    while (c->output_scanline < c->output_height) {
      JSAMPROW r = row.data();
      jpeg_read_scanlines(c, &r, 1);
      if (k == 1) sc->row(r);
      else {
        for (int x = 0; x < w; x++) {
          uint8_t *p = r + x * k;
          g[x] = k == 3 ? gray(p[0], p[1], p[2]) : gray(p[0] * p[3] / 255, p[1] * p[3] / 255, p[2] * p[3] / 255);  // Adobe inverted CMYK
        }
        sc->row(g.data());
      }
    }
  }
  jpeg_destroy_decompress(c);
  return true;
}

// ---- PNG: row by row ----
uint32_t be32(const uint8_t *p) { return (uint32_t)p[0] << 24 | p[1] << 16 | p[2] << 8 | p[3]; }
bool full(ByteSrc &s, uint8_t *b, size_t n) { while (n) { size_t k = s.read(b, n); if (!k) return false; b += k; n -= k; } return true; }

int pngRun(ByteSrc &s, int dw, int dh, Bitmap &out) {  // 1 ok, 0 error, -1 interlaced
  uint8_t h[8 + 25];
  if (!full(s, h, sizeof h)) return 0;
  int w = be32(h + 16), hgt = be32(h + 20), bits = h[24], type = h[25];
  if (h[28]) return -1;
  int ch = type == 2 ? 3 : type == 4 ? 2 : type == 6 ? 4 : 1;
  if (w <= 0 || hgt <= 0 || w > 20000 || hgt > 20000) return 0;
  size_t bpp = std::max(1, ch * bits / 8), stride = ((size_t)w * ch * bits + 7) / 8;
  std::vector<uint8_t> cur(stride + 1), prev(stride + 1), g(w), in(4096);
  uint8_t pal[256] = {}, alpha[256];
  memset(alpha, 255, sizeof alpha);
  int key = -1;
  Scaler sc(w, hgt, dw, dh, out);
  z_stream z{};
  if (inflateInit(&z) != Z_OK) return 0;
  int y = 0, ret = 0;
  z.next_out = cur.data(); z.avail_out = stride + 1;
  for (;;) {
    uint8_t c[8];
    if (!full(s, c, 8)) break;
    uint32_t len = be32(c);
    std::string id((char *)c + 4, 4);
    if (id == "IEND") break;
    if (id == "PLTE" || id == "tRNS") {
      if (len > 768) break;
      uint8_t b[768];
      if (!full(s, b, len)) break;
      if (id == "PLTE") for (uint32_t i = 0; i < len / 3; i++) pal[i] = gray(b[i * 3], b[i * 3 + 1], b[i * 3 + 2]);
      else if (type == 3) memcpy(alpha, b, std::min<uint32_t>(len, 256));
      else if (type == 0 && len >= 2) key = b[0] << 8 | b[1];
      len = 0;
    }
    bool idat = id == "IDAT";
    while (len) {
      size_t k = s.read(in.data(), std::min<size_t>(len, in.size()));
      if (!k) goto done;
      len -= k;
      if (!idat) continue;
      z.next_in = in.data(); z.avail_in = k;
      while (y < hgt) {
        int r = inflate(&z, Z_NO_FLUSH);
        if (r == Z_BUF_ERROR) break;   // needs the next piece of the file
        if (!z.avail_out) {
          uint8_t *p = cur.data() + 1, *q = prev.data() + 1;
          switch (cur[0]) {
            case 1: for (size_t i = bpp; i < stride; i++) p[i] += p[i - bpp]; break;
            case 2: for (size_t i = 0; i < stride; i++) p[i] += q[i]; break;
            case 3: for (size_t i = 0; i < stride; i++) p[i] += ((i >= bpp ? p[i - bpp] : 0) + q[i]) / 2; break;
            case 4: for (size_t i = 0; i < stride; i++) {
              int a = i >= bpp ? p[i - bpp] : 0, b = q[i], cc = i >= bpp ? q[i - bpp] : 0, pa = abs(b - cc), pb = abs(a - cc), pc = abs(a + b - 2 * cc);
              p[i] += pa <= pb && pa <= pc ? a : pb <= pc ? b : cc;
            }
          }
          int m = bits == 16 ? 2 : 1;
          for (int x = 0; x < w; x++) {
            int v, a = 255;
            if (bits < 8) {
              int raw = p[x * bits / 8] >> (8 - bits - x * bits % 8) & ((1 << bits) - 1);
              if (type == 3) { v = pal[raw]; a = alpha[raw]; } else { v = raw * 255 / ((1 << bits) - 1); if (raw == key) a = 0; }
            } else {
              uint8_t *t = p + (size_t)x * ch * m;
              if (type == 3) { v = pal[t[0]]; a = alpha[t[0]]; }
              else if (ch >= 3) { v = gray(t[0], t[m], t[2 * m]); if (ch == 4) a = t[3 * m]; }
              else { v = t[0]; if (ch == 2) a = t[m]; else if ((bits == 8 ? t[0] : t[0] << 8 | t[1]) == key) a = 0; }
            }
            g[x] = a == 255 ? v : 255 + (v - 255) * a / 255;
          }
          sc.row(g.data());
          std::swap(cur, prev);
          z.next_out = cur.data(); z.avail_out = stride + 1;
          y++;
        } else if (r != Z_OK) goto done;
        else if (!z.avail_in) break;
      }
    }
    if (y >= hgt) { ret = 1; break; }
    if (!full(s, c, 4)) break;  // CRC
  }
done:
  inflateEnd(&z);
  return ret || y > 0;  // a truncated file still shows what it has
}

// ---- everything else through MuPDF ----
bool fzRun(ByteSrc &s, int dw, int dh, Bitmap *out, ImageInfo *info, std::string *err) {
  std::string data;
  uint8_t b[2048];
  while (size_t n = s.read(b, sizeof b)) {
    data.append((char *)b, n);
    if (data.size() > 4u << 20) { if (err) *err = tr("arquivo grande demais"); return false; }
  }
  fz_context *ctx = g_fz;
  fz_buffer *buf = nullptr; fz_image *im = nullptr; fz_pixmap *pm = nullptr, *gp = nullptr;
  bool ok = false;
  fz_var(buf); fz_var(im); fz_var(pm); fz_var(gp); fz_var(ok);
  fz_try(ctx) {
    buf = fz_new_buffer_from_shared_data(ctx, (const unsigned char *)data.data(), data.size());
    im = fz_new_image_from_buffer(ctx, buf);
    if (info) { info->w = im->w; info->h = im->h; }
    if (out) {
      if ((int64_t)im->w * im->h > 1400000) fz_throw(ctx, FZ_ERROR_LIMIT, "imagem grande demais. Converta para JPG ou PNG");
      pm = fz_get_pixmap_from_image(ctx, im, nullptr, nullptr, nullptr, nullptr);
      gp = fz_convert_pixmap(ctx, pm, fz_device_gray(ctx), nullptr, nullptr, fz_default_color_params, 1);
      int w = fz_pixmap_width(ctx, gp), h = fz_pixmap_height(ctx, gp), n = fz_pixmap_components(ctx, gp), st = fz_pixmap_stride(ctx, gp);
      const uint8_t *p = fz_pixmap_samples(ctx, gp);
      Scaler sc(w, h, dw, dh, *out);
      std::vector<uint8_t> g(w);
      for (int y = 0; y < h; y++, p += st) {
        for (int x = 0; x < w; x++) g[x] = n == 2 ? p[x * 2] + 255 - p[x * 2 + 1] : p[x * n];
        sc.row(g.data());
      }
    }
    ok = true;
  }
  fz_always(ctx) { fz_drop_pixmap(ctx, gp); fz_drop_pixmap(ctx, pm); fz_drop_image(ctx, im); fz_drop_buffer(ctx, buf); }
  fz_catch(ctx) { if (err) *err = tr(fz_caught_message(ctx)); }
  return ok;
}
}  // namespace

bool imageSize(ByteSrc &s, ImageInfo &o) {
  uint8_t h[24];
  size_t n = 0, k;
  while (n < sizeof h && (k = s.read(h + n, sizeof h - n)) > 0) n += k;
  if (n < 12) return false;
  if (n == 24 && !memcmp(h, "\x89PNG", 4)) { o.w = be32(h + 16); o.h = be32(h + 20); return o.w > 0 && o.h > 0; }
  if (!memcmp(h, "GIF8", 4)) { o.w = h[6] | h[7] << 8; o.h = h[8] | h[9] << 8; return o.w > 0 && o.h > 0; }
  s.rewind();
  if (h[0] == 0xff && h[1] == 0xd8) return jpegRun(s, 0, 0, nullptr, &o, nullptr);
  return fzRun(s, 0, 0, nullptr, &o, nullptr);
}

bool imageDecode(ByteSrc &s, int dw, int dh, Bitmap &out, std::string *err) {
  uint8_t h[4] = {};
  dw = std::max(dw, 1); dh = std::max(dh, 1);
  s.rewind();
  if (!s.read(h, 4)) { if (err) *err = tr("arquivo vazio"); return false; }
  s.rewind();
  if (h[0] == 0xff && h[1] == 0xd8) return jpegRun(s, dw, dh, &out, nullptr, err);
  if (!memcmp(h, "\x89PNG", 4)) {
    int r = pngRun(s, dw, dh, out);
    if (r >= 0) { if (!r && err) *err = tr("PNG inválido"); return r; }
    s.rewind();
  }
  return fzRun(s, dw, dh, &out, nullptr, err);
}

void rotate90(Bitmap &b) {
  std::vector<uint8_t> o(b.px.size());
  for (int y = 0; y < b.h; y++) for (int x = 0; x < b.w; x++) o[x * b.h + (b.h - 1 - y)] = b.px[y * b.w + x];
  b.px.swap(o);
  std::swap(b.w, b.h);
}
