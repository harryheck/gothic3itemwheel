#pragma once
#include <map>
#include <string>
#include <utility>
#include <vector>

namespace g3pad {

// Minimal INI reader: [Section], key = value, full-line comments with ; or #.
// Section and key names are case-insensitive. UTF-8 (a BOM is skipped).
class Ini {
 public:
  bool load(const std::wstring& path);
  void parse(const std::string& text);
  bool has(const std::string& section, const std::string& key) const;
  std::string get(const std::string& section, const std::string& key, const std::string& def = {}) const;
  double getDouble(const std::string& section, const std::string& key, double def) const;
  // Every key (lower case) and value of a section.
  std::vector<std::pair<std::string, std::string>> entries(const std::string& section) const;

 private:
  std::map<std::string, std::map<std::string, std::string>> data_;
};

}  // namespace g3pad
