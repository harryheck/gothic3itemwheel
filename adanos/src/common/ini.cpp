#include "common/ini.h"

#include <cstdlib>

#include "common/paths.h"

namespace g3pad {

bool Ini::load(const std::wstring& path) {
  std::string text;
  if (!readFileBytes(path, text)) return false;
  parse(text);
  return true;
}

void Ini::parse(const std::string& text) {
  data_.clear();
  std::string section;
  size_t pos = 0;
  if (text.rfind("\xEF\xBB\xBF", 0) == 0) pos = 3;
  while (pos < text.size()) {
    size_t end = text.find('\n', pos);
    if (end == std::string::npos) end = text.size();
    std::string line = trim(text.substr(pos, end - pos));
    pos = end + 1;
    if (line.empty() || line[0] == ';' || line[0] == '#') continue;
    if (line[0] == '[') {
      size_t close = line.find(']');
      section = lower(trim(line.substr(1, close == std::string::npos ? std::string::npos : close - 1)));
      continue;
    }
    size_t eq = line.find('=');
    if (eq == std::string::npos) continue;
    data_[section][lower(trim(line.substr(0, eq)))] = trim(line.substr(eq + 1));
  }
}

bool Ini::has(const std::string& section, const std::string& key) const {
  auto s = data_.find(lower(section));
  return s != data_.end() && s->second.count(lower(key));
}

std::string Ini::get(const std::string& section, const std::string& key, const std::string& def) const {
  auto s = data_.find(lower(section));
  if (s == data_.end()) return def;
  auto k = s->second.find(lower(key));
  return k == s->second.end() ? def : k->second;
}

std::vector<std::pair<std::string, std::string>> Ini::entries(const std::string& section) const {
  auto s = data_.find(lower(section));
  if (s == data_.end()) return {};
  return {s->second.begin(), s->second.end()};
}

double Ini::getDouble(const std::string& section, const std::string& key, double def) const {
  std::string v = get(section, key);
  if (v.empty()) return def;
  char* end = nullptr;
  double d = std::strtod(v.c_str(), &end);
  return end == v.c_str() ? def : d;
}

}  // namespace g3pad
