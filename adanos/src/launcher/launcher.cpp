// G3PadAdanos.exe: starts Adanos with the controller layer, without touching any Adanos file.
#include <windows.h>
#include <commdlg.h>
#include <tlhelp32.h>

#include <cstdio>
#include <string>
#include <vector>

#include "common/ini.h"
#include "common/log.h"
#include "common/paths.h"
#include "default_ini.h"

using namespace g3pad;

namespace {

int message(const std::wstring& text, UINT icon, DWORD timeoutMs) {
  using Fn = int(WINAPI*)(HWND, LPCWSTR, LPCWSTR, UINT, WORD, DWORD);
  auto fn = reinterpret_cast<Fn>(GetProcAddress(GetModuleHandleW(L"user32.dll"), "MessageBoxTimeoutW"));
  if (fn) return fn(nullptr, text.c_str(), L"Gothic 3 Gamepad for Adanos", MB_OK | MB_SETFOREGROUND | icon, 0, timeoutMs);
  return MessageBoxW(nullptr, text.c_str(), L"Gothic 3 Gamepad for Adanos", MB_OK | icon);
}

// "SDL-3.4.20-release..." inside adanos.exe -> {3,4,20}
bool sdlVersionOf(const std::wstring& exe, int v[3]) {
  std::string bin;
  if (!readFileBytes(exe, bin)) return false;
  size_t pos = 0;
  while ((pos = bin.find("SDL-3.", pos)) != std::string::npos) {
    if (sscanf_s(bin.c_str() + pos, "SDL-%d.%d.%d", &v[0], &v[1], &v[2]) == 3) return true;
    pos += 6;
  }
  return false;
}

bool newer(const int a[3], const int b[3]) {
  for (int i = 0; i < 3; ++i)
    if (a[i] != b[i]) return a[i] > b[i];
  return false;
}

void rememberAdanos(const std::wstring& iniPath, const std::wstring& exe) {
  std::string text;
  readFileBytes(iniPath, text);
  std::string line = "AdanosExe = " + toUtf8(exe);
  size_t pos = text.find("AdanosExe");
  if (pos != std::string::npos && (pos == 0 || text[pos - 1] == '\n')) {
    size_t end = text.find_first_of("\r\n", pos);
    text.replace(pos, (end == std::string::npos ? text.size() : end) - pos, line);
  } else {
    text += "\r\n[Launcher]\r\n" + line + "\r\n";
  }
  HANDLE h = CreateFileW(iniPath.c_str(), GENERIC_WRITE, 0, nullptr, CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, nullptr);
  if (h == INVALID_HANDLE_VALUE) return;
  DWORD w = 0;
  WriteFile(h, text.data(), static_cast<DWORD>(text.size()), &w, nullptr);
  CloseHandle(h);
}

std::wstring askForAdanos() {
  wchar_t file[MAX_PATH] = L"adanos.exe";
  OPENFILENAMEW ofn{sizeof ofn};
  ofn.lpstrFilter = L"Adanos (adanos.exe)\0adanos.exe\0";
  ofn.lpstrFile = file;
  ofn.nMaxFile = MAX_PATH;
  ofn.lpstrTitle = L"Where is adanos.exe?";
  ofn.Flags = OFN_FILEMUSTEXIST | OFN_PATHMUSTEXIST;
  return GetOpenFileNameW(&ofn) ? std::wstring(file) : std::wstring();
}

bool adanosRunning() {
  HANDLE snap = CreateToolhelp32Snapshot(TH32CS_SNAPPROCESS, 0);
  if (snap == INVALID_HANDLE_VALUE) return false;
  PROCESSENTRY32W pe{sizeof pe};
  bool found = false;
  for (BOOL ok = Process32FirstW(snap, &pe); ok && !found; ok = Process32NextW(snap, &pe))
    found = _wcsicmp(pe.szExeFile, L"adanos.exe") == 0;
  CloseHandle(snap);
  return found;
}

bool logMentions(const char* needle) {
  std::string text;
  return readFileBytes(logPath(), text) && text.find(needle) != std::string::npos;
}

}  // namespace

int WINAPI wWinMain(HINSTANCE, HINSTANCE, PWSTR cmdLine, int) {
  const std::wstring dir = moduleDir(nullptr);
  const std::wstring iniPath = dir + L"\\G3PadAdanos.ini";
  // A second Adanos would share this folder's log and fight over the controller.
  if (adanosRunning()) {
    message(L"Adanos is already running.", MB_ICONINFORMATION, 8000);
    return 0;
  }
  // Keep the last session's log for troubleshooting, then start a fresh one.
  const std::wstring logFile = dir + L"\\G3PadAdanos.log";
  MoveFileExW(logFile.c_str(), (dir + L"\\G3PadAdanos.previous.log").c_str(), MOVEFILE_REPLACE_EXISTING);
  logInit(logFile, true);
  logf("G3PadAdanos launcher %s, bundled SDL %s", G3PAD_VERSION, G3PAD_SDL_VERSION);

  // The settings file is not in the ZIP, so unpacking an update over this folder never resets it.
  if (!fileExists(iniPath)) {
    std::string text;
    for (const char* p = kDefaultIni; *p; ++p) {
      if (*p == '\n' && (p == kDefaultIni || p[-1] != '\r')) text += '\r';
      text += *p;
    }
    HANDLE h = CreateFileW(iniPath.c_str(), GENERIC_WRITE, 0, nullptr, CREATE_NEW, FILE_ATTRIBUTE_NORMAL, nullptr);
    DWORD w = 0;
    const bool ok = h != INVALID_HANDLE_VALUE &&
                    WriteFile(h, text.data(), static_cast<DWORD>(text.size()), &w, nullptr) && w == text.size();
    if (h != INVALID_HANDLE_VALUE) CloseHandle(h);
    logf(ok ? "Created G3PadAdanos.ini with the default settings" : "Cannot create G3PadAdanos.ini (error %lu)",
         GetLastError());
  }

  Ini ini;
  ini.load(iniPath);
  // Where people put this folder: inside the Adanos folder, beside it, or with the files mixed in.
  std::vector<std::wstring> candidates = {fromUtf8(ini.get("Launcher", "AdanosExe")), dir + L"\\adanos.exe",
                                          dir + L"\\..\\adanos.exe", dir + L"\\..\\Adanos\\adanos.exe"};
  WIN32_FIND_DATAW fd;
  HANDLE find = FindFirstFileW((dir + L"\\..\\Adanos*").c_str(), &fd);  // Adanos-1.1.0, Adanos Engine, ...
  if (find != INVALID_HANDLE_VALUE) {
    do
      if (fd.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY)
        candidates.push_back(dir + L"\\..\\" + fd.cFileName + L"\\adanos.exe");
    while (FindNextFileW(find, &fd));
    FindClose(find);
  }
  std::wstring exe;
  for (const std::wstring& c : candidates) {
    if (!c.empty() && fileExists(c)) {
      exe = c;
      break;
    }
  }
  if (exe.empty()) {
    exe = askForAdanos();
    if (exe.empty()) {
      logf("No adanos.exe chosen");
      return 1;
    }
    rememberAdanos(iniPath, exe);
  }
  wchar_t full[MAX_PATH];
  GetFullPathNameW(exe.c_str(), MAX_PATH, full, nullptr);
  exe = full;
  const std::wstring adanosDir = exe.substr(0, exe.find_last_of(L"\\/"));
  logf("Adanos: %s", toUtf8(exe).c_str());

  // Decide whether the layer can be used.
  std::wstring why;
  int bundled[3] = {0, 0, 0}, inside[3] = {0, 0, 0};
  sscanf_s(G3PAD_SDL_VERSION, "%d.%d.%d", &bundled[0], &bundled[1], &bundled[2]);
  const std::wstring layer = dir + L"\\G3PadLayer.dll";
  if (!fileExists(layer) || !fileExists(dir + L"\\SDL3.dll")) {
    why = L"G3PadLayer.dll or SDL3.dll is missing beside G3PadAdanos.exe.";
  } else if (!sdlVersionOf(exe, inside)) {
    why = L"This adanos.exe has no SDL 3 version string, so the layer cannot tell whether it fits.";
  } else if (newer(inside, bundled)) {
    wchar_t buf[256];
    swprintf_s(buf, L"This Adanos uses SDL %d.%d.%d, newer than the layer's SDL %d.%d.%d. The layer needs an update.",
               inside[0], inside[1], inside[2], bundled[0], bundled[1], bundled[2]);
    why = buf;
  }
  if (inside[0]) logf("SDL inside adanos.exe: %d.%d.%d", inside[0], inside[1], inside[2]);

  if (why.empty()) {
    // SDL loads the layer with LoadLibraryA, so give it a path without non-ANSI characters.
    wchar_t shortW[MAX_PATH] = {};
    if (!GetShortPathNameW(layer.c_str(), shortW, MAX_PATH)) wcscpy_s(shortW, layer.c_str());
    char ansi[MAX_PATH] = {};
    BOOL lossy = FALSE;
    WideCharToMultiByte(CP_ACP, WC_NO_BEST_FIT_CHARS, shortW, -1, ansi, MAX_PATH, nullptr, &lossy);
    if (lossy) why = L"The layer's folder path cannot be passed to SDL. Move the folder to a plain path like C:\\Games.";
    else {
      SetEnvironmentVariableA("SDL3_DYNAMIC_API", ansi);
      logf("SDL3_DYNAMIC_API=%s", ansi);
    }
  }
  if (!why.empty()) {
    SetEnvironmentVariableW(L"SDL3_DYNAMIC_API", nullptr);
    logf("Starting Adanos without the layer: %s", toUtf8(why).c_str());
    message(why + L"\n\nAdanos starts now with its own controller support only.", MB_ICONWARNING, 10000);
  }

  std::wstring cl = L"\"" + exe + L"\"";
  if (cmdLine && *cmdLine) cl += std::wstring(L" ") + cmdLine;
  STARTUPINFOW si{sizeof si};
  PROCESS_INFORMATION pi{};
  if (!CreateProcessW(exe.c_str(), cl.data(), nullptr, nullptr, FALSE, 0, nullptr, adanosDir.c_str(), &si, &pi)) {
    logf("Cannot start Adanos (error %lu)", GetLastError());
    message(L"Adanos could not be started.", MB_ICONERROR, 15000);
    return 1;
  }
  CloseHandle(pi.hThread);
  logf("Adanos started (process %lu)", pi.dwProcessId);

  // The first start after an Adanos update can take a minute (it rebuilds its caches) before SDL starts.
  if (why.empty()) {
    bool active = false;
    for (int s = 0; s < 180 && !active && WaitForSingleObject(pi.hProcess, 1000) == WAIT_TIMEOUT; ++s)
      active = logMentions("Layer active");
    if (!active && WaitForSingleObject(pi.hProcess, 0) == WAIT_TIMEOUT)
      logf("The layer has not reported itself after 3 minutes; Adanos may have its SDL override switched off");
  }
  WaitForSingleObject(pi.hProcess, INFINITE);
  DWORD code = 0;
  GetExitCodeProcess(pi.hProcess, &code);
  CloseHandle(pi.hProcess);
  logf("Adanos exited with code %lu", code);
  return static_cast<int>(code);
}
