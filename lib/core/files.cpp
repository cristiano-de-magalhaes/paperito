#include "i18n.h"
#include "files.h"
#include "gfx.h"
#include "plat.h"
#include <algorithm>
#include <cstring>
#include <sys/stat.h>
#include <unistd.h>
#include <zlib.h>

FILE *openFile(const std::string &path, const char *mode) {
  platQuiet();
  FILE *f = fopen(path.c_str(), mode);
  if (f) setvbuf(f, nullptr, _IOFBF, 4096);   // the default of the device is 128 bytes
  return f;
}

size_t MemSrc::read(uint8_t *b, size_t k) {
  k = std::min(k, n - i);
  memcpy(b, p + i, k);
  i += k;
  return k;
}

static uint32_t u16(const uint8_t *p) { return p[0] | p[1] << 8; }
static uint32_t u32(const uint8_t *p) { return u16(p) | u16(p + 2) << 16; }

bool Zip::open(const std::string &path) {
  f = openFile(path, "rb");
  if (!f) return false;
  fseek(f, 0, SEEK_END);
  long len = ftell(f), tail = std::min(len, 66000L);
  std::vector<uint8_t> b(tail);
  fseek(f, len - tail, SEEK_SET);
  if (fread(b.data(), 1, tail, f) != (size_t)tail) return false;
  long i = tail - 22;
  while (i >= 0 && u32(&b[i]) != 0x06054b50) i--;
  if (i < 0) return false;
  uint32_t count = u16(&b[i + 10]), size = u32(&b[i + 12]), off = u32(&b[i + 16]);
  if (size > 4u << 20 || off > (uint32_t)len) return false;
  b.resize(size);
  fseek(f, off, SEEK_SET);
  if (fread(b.data(), 1, size, f) != size) return false;
  size_t p = 0;
  entries.reserve(count);
  while (p + 46 <= size && u32(&b[p]) == 0x02014b50) {
    uint32_t n = u16(&b[p + 28]), x = u16(&b[p + 30]), c = u16(&b[p + 32]);
    if (p + 46 + n > size) break;
    ZipEntry e;
    e.method = u16(&b[p + 10]);
    e.csize = u32(&b[p + 20]);
    e.size = u32(&b[p + 24]);
    e.offset = u32(&b[p + 42]);
    e.name.assign((char *)&b[p + 46], n);
    entries.push_back(std::move(e));
    p += 46 + n + x + c;
  }
  return !entries.empty();
}

int Zip::find(const std::string &name) const {
  for (size_t i = 0; i < entries.size(); i++) if (entries[i].name == name) return i;
  std::string l = lower(name);
  for (size_t i = 0; i < entries.size(); i++) if (lower(entries[i].name) == l) return i;
  return -1;
}

bool Zip::seekData(const ZipEntry &e) {
  uint8_t h[30];
  return !fseek(f, e.offset, SEEK_SET) && fread(h, 1, 30, f) == 30 && u32(h) == 0x04034b50 &&
         !fseek(f, u16(h + 26) + u16(h + 28), SEEK_CUR);
}

struct ZipSrc : ByteSrc {
  Zip &z; ZipEntry e; z_stream s{}; uint8_t in[4096]; uint32_t left = 0, pos = 0; bool live = false, end = false;
  ZipSrc(Zip &zip, const ZipEntry &en) : z(zip), e(en) { rewind(); }
  ~ZipSrc() override { if (live) inflateEnd(&s); }
  bool rewind() override {
    if (live) inflateEnd(&s);
    live = end = false;
    if (!z.seekData(e)) { end = true; return false; }
    pos = ftell(z.f);
    left = e.csize;
    if (e.method == 8) {
      memset(&s, 0, sizeof s);
      live = inflateInit2(&s, -15) == Z_OK;
    }
    return end = !(live || e.method == 0), !end;
  }
  size_t raw(uint8_t *b, size_t n) {   // the FILE is shared, so seek every time
    n = std::min<size_t>(n, left);
    if (ftell(z.f) != (long)pos) fseek(z.f, pos, SEEK_SET);
    n = fread(b, 1, n, z.f);
    pos += n; left -= n;
    return n;
  }
  size_t read(uint8_t *b, size_t n) override {
    if (end) return 0;
    if (!live) return raw(b, n);
    s.next_out = b; s.avail_out = n;
    while (s.avail_out && !end) {
      if (!s.avail_in) { s.next_in = in; s.avail_in = raw(in, sizeof in); if (!s.avail_in) { end = true; break; } }
      if (inflate(&s, Z_NO_FLUSH) != Z_OK) end = true;
    }
    return n - s.avail_out;
  }
};

std::unique_ptr<ByteSrc> Zip::stream(int i) {
  if (i < 0) return nullptr;
  return std::unique_ptr<ByteSrc>(new ZipSrc(*this, entries[i]));
}

std::string Zip::read(int i, size_t maxSize) {
  if (i < 0 || entries[i].size > maxSize) return "";
  std::string out(entries[i].size, 0);
  ZipSrc s(*this, entries[i]);
  size_t n = 0, k;
  while (n < out.size() && (k = s.read((uint8_t *)&out[n], out.size() - n)) > 0) n += k;
  out.resize(n);
  return out;
}

// ---- paths and files ----
std::string lower(std::string s) { for (char &c : s) if (c >= 'A' && c <= 'Z') c += 32; return s; }
std::string baseName(const std::string &p) { size_t i = p.rfind('/'); return i == std::string::npos ? p : p.substr(i + 1); }
std::string dirName(const std::string &p) { size_t i = p.rfind('/'); return i == std::string::npos ? "" : p.substr(0, i); }
std::string extOf(const std::string &p) {
  std::string b = baseName(p);
  size_t i = b.rfind('.');
  return i == std::string::npos ? "" : lower(b.substr(i + 1));
}
std::string joinPath(const std::string &dir, const std::string &rel0) {
  std::string rel;
  for (size_t i = 0; i < rel0.size(); i++)
    if (rel0[i] == '%' && i + 2 < rel0.size() && isxdigit((uint8_t)rel0[i + 1]) && isxdigit((uint8_t)rel0[i + 2])) {
      rel += (char)strtol(rel0.substr(i + 1, 2).c_str(), nullptr, 16);
      i += 2;
    } else rel += rel0[i];
  std::string full = !rel.empty() && rel[0] == '/' ? rel.substr(1) : dir.empty() ? rel : dir + "/" + rel;
  std::vector<std::string> parts;
  for (size_t i = 0; i <= full.size();) {
    size_t j = std::min(full.find('/', i), full.size());
    std::string s = full.substr(i, j - i);
    if (s == "..") { if (!parts.empty()) parts.pop_back(); }
    else if (!s.empty() && s != ".") parts.push_back(s);
    i = j + 1;
  }
  std::string out;
  for (auto &s : parts) out += (out.empty() ? "" : "/") + s;
  return out;
}

std::string readFile(const std::string &path, size_t maxSize) {
  int64_t n = fileSize(path);
  if (n <= 0 || (uint64_t)n > maxSize) return "";
  FILE *f = openFile(path, "rb");
  if (!f) return "";
  std::string s(n, 0);
  s.resize(fread(&s[0], 1, n, f));
  fclose(f);
  return s;
}
bool writeFile(const std::string &path, const std::string &data) {
  std::string tmp = path + ".tmp";
  FILE *f = openFile(tmp, "wb");
  if (!f) return false;
  bool ok = fwrite(data.data(), 1, data.size(), f) == data.size();
  ok = !fclose(f) && ok;
  if (!ok) { remove(tmp.c_str()); return false; }
  if (rename(tmp.c_str(), path.c_str()) == 0) return true;
  remove(path.c_str());  // FAT does not replace on rename
  return rename(tmp.c_str(), path.c_str()) == 0;
}
bool exists(const std::string &p) { struct stat s; return !stat(p.c_str(), &s); }
int64_t fileSize(const std::string &p) { struct stat s; return stat(p.c_str(), &s) ? -1 : (int64_t)s.st_size; }
bool copyFile(const std::string &from, const std::string &to) {
  FileSrc in(from);
  FILE *o = in.f ? openFile(to, "wb") : nullptr;
  if (!o) return false;
  std::vector<uint8_t> b(16384);
  bool ok = true;
  while (size_t n = in.read(b.data(), b.size())) if (fwrite(b.data(), 1, n, o) != n) { ok = false; break; }
  ok = !fclose(o) && ok && fileSize(from) == fileSize(to);
  if (!ok) remove(to.c_str());
  return ok;
}
bool blankFile(const std::string &path) {
  int64_t n = fileSize(path);
  FILE *f = n > 0 ? openFile(path, "rb") : nullptr;
  if (!f) return false;
  bool blank = true;
  std::vector<uint8_t> b(512);
  for (int i = 0; i < 16 && blank; i++) {
    if (fseek(f, (long)(n * i / 16), SEEK_SET)) { blank = false; break; }
    size_t k = fread(b.data(), 1, b.size(), f);
    if (!k) blank = false;
    for (size_t j = 0; j < k; j++) if (b[j]) { blank = false; break; }
  }
  fclose(f);
  return blank;
}
std::string humanSize(uint64_t n) {
  char b[32];
  if (n < 1024) snprintf(b, sizeof b, "%d B", (int)n);
  else if (n < 1024 * 1024) snprintf(b, sizeof b, "%d KB", (int)(n >> 10));
  else if (n < 1024ull << 20) snprintf(b, sizeof b, "%d%c%d MB", (int)(n >> 20), decimalMark(), (int)((n >> 10 & 1023) * 10 / 1024));
  else snprintf(b, sizeof b, "%d%c%d GB", (int)(n >> 30), decimalMark(), (int)((n >> 20 & 1023) * 10 / 1024));
  return b;
}
std::string trim(const std::string &s) {
  size_t a = s.find_first_not_of(" \t\r\n"), b = s.find_last_not_of(" \t\r\n");
  return a == std::string::npos ? "" : s.substr(a, b - a + 1);
}
uint32_t hash32(const std::string &s) { uint32_t h = 2166136261u; for (uint8_t c : s) h = (h ^ c) * 16777619u; return h; }

// ---- encodings ----
std::string cp1252ToUtf8(const char *p, size_t n) {
  static const uint16_t hi[32] = {0x20ac, 0x81, 0x201a, 0x192, 0x201e, 0x2026, 0x2020, 0x2021, 0x2c6, 0x2030, 0x160, 0x2039, 0x152, 0x8d, 0x17d, 0x8f,
                                  0x90, 0x2018, 0x2019, 0x201c, 0x201d, 0x2022, 0x2013, 0x2014, 0x2dc, 0x2122, 0x161, 0x203a, 0x153, 0x9d, 0x17e, 0x178};
  std::string o;
  o.reserve(n + n / 16);
  for (size_t i = 0; i < n; i++) {
    uint8_t c = p[i];
    if (c < 0x80) o += (char)c; else utf8Put(o, c < 0xa0 ? hi[c - 0x80] : c);
  }
  return o;
}
std::string toUtf8(std::string s) {
  if (s.size() > 2 && !memcmp(s.data(), "\xef\xbb\xbf", 3)) return s.substr(3);
  if (s.size() > 1 && ((uint8_t)s[0] == 0xff || (uint8_t)s[0] == 0xfe) && ((uint8_t)s[0] ^ (uint8_t)s[1]) == 1) {
    bool le = (uint8_t)s[0] == 0xff;
    std::string o;
    for (size_t i = 2; i + 1 < s.size(); i += 2) {
      auto at = [&](size_t k) { return le ? (uint8_t)s[k] | (uint8_t)s[k + 1] << 8 : (uint8_t)s[k + 1] | (uint8_t)s[k] << 8; };
      uint32_t c = at(i);
      if (c >= 0xd800 && c < 0xdc00 && i + 3 < s.size()) { c = 0x10000 + ((c - 0xd800) << 10) + (at(i + 2) - 0xdc00); i += 2; }
      utf8Put(o, c);
    }
    return o;
  }
  return utf8Valid(s.data(), s.size()) ? s : cp1252ToUtf8(s.data(), s.size());
}
