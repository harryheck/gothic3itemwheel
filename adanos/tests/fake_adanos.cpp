// A stand-in adanos.exe for checking where the launcher finds Adanos: it carries an SDL version string like
// the real one, writes how it was started into started.txt beside itself, and exits at once without a window.
#include <windows.h>

#include <cstdlib>
#include <string>

extern "C" __declspec(dllexport) const char g_sdlRevision[] = "SDL-3.4.20-release-3.4.20";

int WINAPI wWinMain(HINSTANCE, HINSTANCE, PWSTR cmdLine, int) {
  wchar_t self[MAX_PATH], cwd[MAX_PATH], layer[MAX_PATH] = L"";
  GetModuleFileNameW(nullptr, self, MAX_PATH);
  GetCurrentDirectoryW(MAX_PATH, cwd);
  GetEnvironmentVariableW(L"SDL3_DYNAMIC_API", layer, MAX_PATH);
  std::wstring out = self;
  out = out.substr(0, out.find_last_of(L'\\')) + L"\\started.txt";
  const std::wstring text =
      std::wstring(L"cwd=") + cwd + L"\r\nargs=" + cmdLine + L"\r\nlayer=" + layer + L"\r\n";
  HANDLE h = CreateFileW(out.c_str(), GENERIC_WRITE, 0, nullptr, CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, nullptr);
  if (h != INVALID_HANDLE_VALUE) {
    DWORD w = 0;
    WriteFile(h, text.data(), static_cast<DWORD>(text.size() * sizeof(wchar_t)), &w, nullptr);
    CloseHandle(h);
  }
  return g_sdlRevision[0] == 'S' ? 7 : 0;
}
