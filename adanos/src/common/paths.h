#pragma once
#include <windows.h>

#include <string>
#include <string_view>

namespace g3pad {

std::wstring moduleDir(HMODULE module);         // folder of a loaded module, no trailing slash
std::wstring documentsDir();                    // the user's Documents folder
std::wstring localAppDataDir();                 // %LOCALAPPDATA%
std::string toUtf8(std::wstring_view s);
std::wstring fromUtf8(std::string_view s);
bool readFileBytes(const std::wstring& path, std::string& out);
bool fileExists(const std::wstring& path);
std::wstring trimW(std::wstring s);
std::string trim(std::string s);
std::string lower(std::string s);

}  // namespace g3pad
