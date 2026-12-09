#include "common/log.h"

#include <windows.h>

#include <cstdarg>
#include <cstdio>
#include <mutex>

namespace g3pad {
namespace {
std::mutex g_mx;
std::wstring g_path;
}  // namespace

void logInit(const std::wstring& path, bool truncate) {
  std::lock_guard lock(g_mx);
  g_path = path;
  if (truncate) {
    HANDLE h = CreateFileW(path.c_str(), GENERIC_WRITE, FILE_SHARE_READ | FILE_SHARE_WRITE, nullptr,
                           CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, nullptr);
    if (h != INVALID_HANDLE_VALUE) CloseHandle(h);
  }
}

const std::wstring& logPath() { return g_path; }

void logf(const char* fmt, ...) {
  char body[2048];
  va_list ap;
  va_start(ap, fmt);
  vsnprintf(body, sizeof body, fmt, ap);
  va_end(ap);

  SYSTEMTIME t;
  GetLocalTime(&t);
  char line[2200];
  int n = snprintf(line, sizeof line, "%02u:%02u:%02u.%03u [%lu] %s\r\n", t.wHour, t.wMinute, t.wSecond,
                   t.wMilliseconds, GetCurrentProcessId(), body);
  if (n < 0) return;
  if (n > static_cast<int>(sizeof line) - 1) n = static_cast<int>(sizeof line) - 1;

  std::lock_guard lock(g_mx);
  OutputDebugStringA(line);
  if (g_path.empty()) return;
  HANDLE h = CreateFileW(g_path.c_str(), FILE_APPEND_DATA, FILE_SHARE_READ | FILE_SHARE_WRITE, nullptr,
                         OPEN_ALWAYS, FILE_ATTRIBUTE_NORMAL, nullptr);
  if (h == INVALID_HANDLE_VALUE) return;
  DWORD written = 0;
  WriteFile(h, line, static_cast<DWORD>(n), &written, nullptr);
  CloseHandle(h);
}

}  // namespace g3pad
