#pragma once
#include <string>

namespace g3pad {

// One log file shared by the launcher and the layer. Each line is appended with
// its own open/close, so two processes can write to it safely.
void logInit(const std::wstring& path, bool truncate);
void logf(const char* fmt, ...);
const std::wstring& logPath();

}  // namespace g3pad
