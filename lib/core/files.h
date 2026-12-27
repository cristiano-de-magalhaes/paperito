// File helpers, ZIP reader and byte sources.
#pragma once
#include <cstdint>
#include <cstdio>
#include <memory>
#include <string>
#include <vector>

FILE *openFile(const std::string &path, const char *mode);  // buffered; waits for the panel

struct ByteSrc {  // sequential reader
  virtual ~ByteSrc() {}
  virtual size_t read(uint8_t *b, size_t n) = 0;
  virtual bool rewind() = 0;
};
struct FileSrc : ByteSrc {
  FILE *f;
  explicit FileSrc(const std::string &path) : f(openFile(path, "rb")) {}
  ~FileSrc() override { if (f) fclose(f); }
  size_t read(uint8_t *b, size_t n) override { return f ? fread(b, 1, n, f) : 0; }
  bool rewind() override { return f && !fseek(f, 0, SEEK_SET); }
};
struct MemSrc : ByteSrc {
  const uint8_t *p; size_t n, i = 0;
  MemSrc(const void *d, size_t len) : p((const uint8_t *)d), n(len) {}
  size_t read(uint8_t *b, size_t k) override;
  bool rewind() override { i = 0; return true; }
};

struct ZipEntry { std::string name; uint32_t offset, csize, size; uint16_t method; };
class Zip {
 public:
  ~Zip() { if (f) fclose(f); }
  bool open(const std::string &path);
  int find(const std::string &name) const;            // exact, then case-insensitive
  std::string read(int i, size_t maxSize = 6u << 20);
  std::string read(const std::string &name, size_t maxSize = 6u << 20) { return read(find(name), maxSize); }
  std::unique_ptr<ByteSrc> stream(int i);
  std::vector<ZipEntry> entries;
 private:
  FILE *f = nullptr;
  bool seekData(const ZipEntry &e);
  friend struct ZipSrc;
};

std::string lower(std::string s);
std::string extOf(const std::string &path);           // lower case, without the dot
std::string baseName(const std::string &path);
std::string dirName(const std::string &path);
std::string joinPath(const std::string &dir, const std::string &rel);  // resolves ../ and %xx
std::string readFile(const std::string &path, size_t maxSize = 1u << 20);
bool writeFile(const std::string &path, const std::string &data);      // through a temporary file
bool exists(const std::string &path);
int64_t fileSize(const std::string &path);
bool copyFile(const std::string &from, const std::string &to);
bool blankFile(const std::string &path);               // nothing but zeros in 16 places along the file
std::string humanSize(uint64_t n);
std::string trim(const std::string &s);
uint32_t hash32(const std::string &s);
std::string cp1252ToUtf8(const char *p, size_t n);
std::string toUtf8(std::string raw);                  // BOM, UTF-16, UTF-8 or CP1252
bool utf8Valid(const char *p, size_t n);
