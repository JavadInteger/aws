#include "gui/widgets.h"
#include "gui/theme.h"
#include <algorithm>
#include <cctype>
#include <cstdarg>
#include <cstdio>
#include <cstring>
namespace ws::gui {
void paneHeader(const char* title, const char* subtitle)
{
    const ImVec2 start = ImGui::GetCursorScreenPos();
    const float lineH = ImGui::GetTextLineHeight() + 8.0f;
    ImDrawList* dl = ImGui::GetWindowDrawList();
    drawAccentBar(dl, ImVec2(start.x, start.y + 2.0f), lineH - 4.0f, 3.0f);
    ImGui::SetCursorScreenPos(ImVec2(start.x + 10.0f, start.y));
    ImGui::PushStyleColor(ImGuiCol_Text, ImVec4(0.96f, 0.97f, 1.0f, 1.0f));
    ImGui::TextUnformatted(title);
    ImGui::PopStyleColor();
    if (subtitle && *subtitle) {
        ImGui::SameLine();
        ImGui::TextDisabled("  %s", subtitle);
    }
    ImGui::Spacing();
    ImGui::Separator();
    ImGui::Spacing();
}
void keyValue(const char* key, const char* fmt, ...)
{
    char buffer[1024];
    va_list ap;
    va_start(ap, fmt);
    std::vsnprintf(buffer, sizeof(buffer), fmt, ap);
    va_end(ap);
    ImGui::TextDisabled("%s", key);
    ImGui::SameLine(150.0f);
    ImGui::TextWrapped("%s", buffer);
}
void helpMarker(const char* text)
{
    ImGui::SameLine();
    ImGui::TextDisabled("(?)");
    if (ImGui::IsItemHovered()) {
        ImGui::BeginTooltip();
        ImGui::PushTextWrapPos(ImGui::GetFontSize() * 28.0f);
        ImGui::TextUnformatted(text);
        ImGui::PopTextWrapPos();
        ImGui::EndTooltip();
    }
}
void drawHexDump(const uint8_t* data, size_t size, size_t maxBytes)
{
    if (!data || size == 0) { ImGui::TextDisabled("(empty)"); return; }
    const size_t limit = std::min(size, maxBytes);
    ImGui::PushStyleVar(ImGuiStyleVar_ItemSpacing, ImVec2(0.0f, 1.0f));
    for (size_t off = 0; off < limit; off += 16) {
        char line[128];
        int written = std::snprintf(line, sizeof(line), "%08zX  ", off);
        for (size_t i = 0; i < 16; ++i) {
            if (off + i < limit)
                written += std::snprintf(line + written, sizeof(line) - written, "%02X ", data[off + i]);
            else
                written += std::snprintf(line + written, sizeof(line) - written, "   ");
            if (i == 7) written += std::snprintf(line + written, sizeof(line) - written, " ");
        }
        written += std::snprintf(line + written, sizeof(line) - written, " |");
        for (size_t i = 0; i < 16 && off + i < limit; ++i) {
            const uint8_t c = data[off + i];
            line[written++] = (c >= 0x20 && c <= 0x7E) ? static_cast<char>(c) : '.';
        }
        line[written++] = '|';
        line[written] = '\0';
        ImGui::TextUnformatted(line);
    }
    ImGui::PopStyleVar();
    if (limit < size) ImGui::TextDisabled("... %s more", formatBytes(size - limit).c_str());
}
void drawCheckerboard(ImDrawList* dl, const ImVec2& a, const ImVec2& b, float cell)
{
    dl->AddRectFilled(a, b, IM_COL32(26, 28, 34, 255), 8.0f);
    const ImU32 dark = IM_COL32(34, 37, 45, 255);
    const ImU32 light = IM_COL32(44, 48, 58, 255);
    int row = 0;
    for (float y = a.y; y < b.y; y += cell, ++row) {
        int col = 0;
        for (float x = a.x; x < b.x; x += cell, ++col) {
            const ImVec2 p0(x, y);
            const ImVec2 p1(std::min(x + cell, b.x), std::min(y + cell, b.y));
            dl->AddRectFilled(p0, p1, ((row + col) & 1) ? light : dark);
        }
    }
}
std::string formatBytes(uint64_t bytes)
{
    char buf[64];
    if (bytes < 1024ull) std::snprintf(buf, sizeof(buf), "%llu B", static_cast<unsigned long long>(bytes));
    else if (bytes < 1024ull * 1024ull) std::snprintf(buf, sizeof(buf), "%.1f KB", static_cast<double>(bytes) / 1024.0);
    else if (bytes < 1024ull * 1024ull * 1024ull) std::snprintf(buf, sizeof(buf), "%.2f MB", static_cast<double>(bytes) / (1024.0 * 1024.0));
    else std::snprintf(buf, sizeof(buf), "%.2f GB", static_cast<double>(bytes) / (1024.0 * 1024.0 * 1024.0));
    return buf;
}
const char* assetKind(const std::string& fileName)
{
    const size_t dot = fileName.find_last_of('.');
    if (dot == std::string::npos) return "binary";
    std::string ext = fileName.substr(dot + 1);
    for (char& c : ext) c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
    if (ext == "dff") return "DFF";
    if (ext == "txd") return "TXD";
    if (ext == "col") return "COL";
    if (ext == "ipl") return "IPL";
    if (ext == "ide") return "IDE";
    if (ext == "ifp") return "IFP";
    if (ext == "gxt") return "GXT";
    if (ext == "img") return "IMG";
    if (ext == "wav") return "WAV";
    if (ext == "mp3") return "MP3";
    if (ext == "txt") return "TXT";
    return "binary";
}
} 
