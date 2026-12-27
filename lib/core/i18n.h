// Interface languages. The source holds the Portuguese text, i18n.cpp the others;
// test/check_i18n.py fails when one is missing.
#pragma once
#include <string>

enum { LANG_EN, LANG_PT, LANG_ES, LANG_IT, LANG_DE, LANG_JA, LANG_ZH, LANG_KO, LANG_RU, LANGS };
extern int uiLang;
extern const char *const LANG_CODE[LANGS];   // as saved in the settings
extern const char *const LANG_NAME[LANGS], *const LANG_ENGLISH[LANGS];   // in its own language and in English

std::string tr(const char *pt);              // the text itself when it has no translation
std::string trFill(std::string s, const std::string *args, int n);
inline std::string trArg(const std::string &s) { return s; }
inline std::string trArg(const char *s) { return s; }
template <class T> std::string trArg(T n) { return std::to_string(n); }
template <class... A> std::string tr(const char *pt, const A &...a) {   // %1, %2... are the arguments
  const std::string v[] = {trArg(a)...};
  return trFill(tr(pt), v, sizeof...(a));
}
char decimalMark();
std::string uiDate(const std::string &ddmmyyyy);
