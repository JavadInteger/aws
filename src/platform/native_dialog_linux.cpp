#include "platform/native_dialog.h"
#include <cstdio>
#include <cstdlib>
#include <string>
namespace ws::native {
namespace {
bool commandExists(const char* cmd)
{
    std::string check = std::string("command -v ") + cmd + " >/dev/null 2>&1";
    return std::system(check.c_str()) == 0;
}
std::string runCapture(const std::string& cmd)
{
    FILE* fp = popen(cmd.c_str(), "r");
    if (!fp) return {};
    std::string out;
    char buf[2048];
    while (std::fgets(buf, sizeof(buf), fp)) out += buf;
    pclose(fp);
    while (!out.empty() && (out.back()=='\n'||out.back()=='\r'||out.back()==' '))
        out.pop_back();
    return out;
}
}
std::string openFileDialog(const std::string& title,
                           const std::string& filterDesc,
                           const std::string& filterExts,
                           const std::string& startDir)
{
    std::fprintf(stderr, "[native] openFileDialog title='%s' exts='%s'\n",
                 title.c_str(), filterExts.c_str());
    std::string pattern = "*." + filterExts;
    for (size_t i = 0; i < pattern.size(); ++i)
        if (pattern[i] == ';') pattern.replace(i, 1, ";*.");
    if (commandExists("zenity")) {
        std::string cmd = "zenity --file-selection --title=\"" + title + "\"";
        cmd += " --file-filter=\"" + filterDesc + " | " + pattern + "\"";
        cmd += " --file-filter=\"All files | *\"";
        if (!startDir.empty()) cmd += " --filename=\"" + startDir + "/\"";
        cmd += " 2>/dev/null";
        std::string r = runCapture(cmd);
        std::fprintf(stderr, "[native] zenity -> '%s'\n", r.c_str());
        return r;
    }
    if (commandExists("kdialog")) {
        std::string cmd = "kdialog --title=\"" + title + "\" --getopenfilename "
            "\"" + (startDir.empty() ? std::string(".") : startDir) + "\" "
            "\"" + pattern + "|" + filterDesc + "\" 2>/dev/null";
        std::string r = runCapture(cmd);
        std::fprintf(stderr, "[native] kdialog -> '%s'\n", r.c_str());
        return r;
    }
    if (commandExists("yad")) {
        std::string cmd = "yad --file --title=\"" + title + "\" --file-filter=\""
            + pattern + "\"";
        if (!startDir.empty()) cmd += " --filename=\"" + startDir + "/\"";
        cmd += " 2>/dev/null";
        std::string r = runCapture(cmd);
        std::fprintf(stderr, "[native] yad -> '%s'\n", r.c_str());
        return r;
    }
    std::fprintf(stderr, "[native] no native dialog found (need zenity/kdialog/yad)\n");
    return {};
}
void showError(const std::string& title, const std::string& message)
{
    if (commandExists("zenity"))
        std::system(("zenity --error --title=\"" + title + "\" --text=\"" +
                     message + "\" 2>/dev/null &").c_str());
    else if (commandExists("kdialog"))
        std::system(("kdialog --title=\"" + title + "\" --error \"" +
                     message + "\" 2>/dev/null &").c_str());
    std::fprintf(stderr, "[native] ERROR %s: %s\n", title.c_str(), message.c_str());
}
}
