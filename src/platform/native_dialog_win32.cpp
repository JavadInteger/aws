#include "platform/native_dialog.h"
#if defined(_WIN32)
#include <windows.h>
#include <commdlg.h>
namespace ws::native {
namespace {
std::wstring toWide(const std::string& s)
{
    if (s.empty()) return L"";
    int n = MultiByteToWideChar(CP_UTF8, 0, s.c_str(), -1, nullptr, 0);
    std::wstring w(n, 0);
    MultiByteToWideChar(CP_UTF8, 0, s.c_str(), -1, &w[0], n);
    return w;
}
std::string fromWide(const wchar_t* w)
{
    int n = WideCharToMultiByte(CP_UTF8, 0, w, -1, nullptr, 0, nullptr, nullptr);
    if (n <= 0) return {};
    std::string s(n - 1, 0);
    WideCharToMultiByte(CP_UTF8, 0, w, -1, &s[0], n, nullptr, nullptr);
    return s;
}
}
std::string openFileDialog(const std::string& title,
                           const std::string& filterDesc,
                           const std::string& filterExts,
                           const std::string& startDir)
{
    std::string pattern = "*." + filterExts;
    for (size_t i = 0; i < pattern.size(); ++i)
        if (pattern[i] == ';') pattern.replace(i, 1, ";*.");
    std::wstring wFilter;
    for (char c : filterDesc) wFilter.push_back(c);
    wFilter.push_back(L'\0');
    for (char c : pattern) wFilter.push_back(c);
    wFilter.push_back(L'\0');
    for (char c : std::string("All Files")) wFilter.push_back(c);
    wFilter.push_back(L'\0');
    for (char c : std::string("*.*")) wFilter.push_back(c);
    wFilter.push_back(L'\0');
    wchar_t buf[MAX_PATH] = {};
    if (!startDir.empty()) {
        std::wstring wStart = toWide(startDir + "/");
        wcsncpy(buf, wStart.c_str(), MAX_PATH - 1);
    }
    OPENFILENAMEW ofn = {};
    ofn.lStructSize = sizeof(ofn);
    ofn.lpstrFilter = wFilter.c_str();
    ofn.lpstrFile = buf;
    ofn.nMaxFile = MAX_PATH;
    std::wstring wTitle = toWide(title);
    ofn.lpstrTitle = wTitle.c_str();
    ofn.Flags = OFN_FILEMUSTEXIST | OFN_PATHMUSTEXIST | OFN_NOCHANGEDIR;
    if (GetOpenFileNameW(&ofn)) return fromWide(buf);
    return {};
}
void showError(const std::string& title, const std::string& message)
{
    MessageBoxW(nullptr, toWide(message).c_str(), toWide(title).c_str(),
                MB_ICONERROR | MB_OK);
}
}
#endif
