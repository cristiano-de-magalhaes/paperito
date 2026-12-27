// The part of TOML that the settings files need: tables, arrays of tables, strings, numbers, booleans, arrays.
#pragma once
#include <functional>
#include <string>
#include <vector>

// Called for every `key = value`; an array gives several values. A [[table]] header comes as an empty key.
using TomlFn = std::function<void(const std::string &table, const std::string &key, const std::vector<std::string> &v)>;
void tomlRead(const std::string &s, const TomlFn &f);
std::string tomlStr(const std::string &s);   // quoted and escaped
