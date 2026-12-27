#include "toml.h"
#include "gfx.h"
#include <cstring>

namespace {
struct In {
  const char *p, *e;
  void blanks(bool lines) {
    while (p < e) {
      if (*p == '#') while (p < e && *p != '\n') p++;
      else if (*p == ' ' || *p == '\t' || *p == '\r' || (lines && *p == '\n')) p++;
      else break;
    }
  }
  void restOfLine() { while (p < e && *p != '\n') p++; }
  std::string value() {
    std::string o;
    if (p < e && (*p == '"' || *p == '\'')) {
      char q = *p++;
      while (p < e && *p != q && *p != '\n') {
        if (q == '"' && *p == '\\' && p + 1 < e) {
          char c = p[1];
          p += 2;
          if (c == 'n') o += '\n'; else if (c == 't') o += '\t'; else if (c == 'r') o += '\r';
          else if (c == 'u' && e - p >= 4) { utf8Put(o, strtoul(std::string(p, 4).c_str(), nullptr, 16)); p += 4; }
          else o += c;
        } else o += *p++;
      }
      if (p < e && *p == q) p++;
    } else {
      while (p < e && !strchr(",]#\n\r", *p)) o += *p++;
      while (!o.empty() && (o.back() == ' ' || o.back() == '\t')) o.pop_back();
    }
    return o;
  }
};
}  // namespace

void tomlRead(const std::string &s, const TomlFn &f) {
  In in{s.data(), s.data() + s.size()};
  if (!s.compare(0, 3, "\xef\xbb\xbf")) in.p += 3;   // Windows editors
  std::string table;
  for (in.blanks(true); in.p < in.e; in.restOfLine(), in.blanks(true)) {
    const char *b = in.p;
    if (*b == '[') {
      bool array = b + 1 < in.e && b[1] == '[';
      b += array ? 2 : 1;
      while (in.p < in.e && *in.p != ']' && *in.p != '\n') in.p++;
      table.assign(b, std::max(b, in.p) - b);
      if (array) f(table, "", {});
      continue;
    }
    while (in.p < in.e && *in.p != '=' && *in.p != '\n') in.p++;
    if (in.p >= in.e || *in.p != '=') continue;
    std::string key(b, in.p - b);
    while (!key.empty() && (key.back() == ' ' || key.back() == '\t')) key.pop_back();
    in.p++;
    in.blanks(false);
    std::vector<std::string> v;
    if (in.p < in.e && *in.p == '[') {
      in.p++;
      for (;;) {
        in.blanks(true);
        if (in.p >= in.e) break;
        if (*in.p == ']') { in.p++; break; }
        const char *at = in.p;
        v.push_back(in.value());
        in.blanks(true);
        if (in.p < in.e && *in.p == ',') in.p++;
        else if (in.p == at) break;          // not an array after all
      }
    } else v.push_back(in.value());
    f(table, key, v);
  }
}

std::string tomlStr(const std::string &s) {
  std::string o = "\"";
  for (char c : s) {
    if (c == '"' || c == '\\') { o += '\\'; o += c; }
    else if ((uint8_t)c < 32 || c == 127) { char b[8]; snprintf(b, sizeof b, "\\u%04x", c); o += b; }
    else o += c;
  }
  return o + "\"";
}
