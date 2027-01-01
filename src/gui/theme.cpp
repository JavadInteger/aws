#include "gui/theme.h"
#include <cctype>
#include <cstdio>
#include <cstring>
#include <filesystem>
namespace ws::gui {
namespace {
constexpr float kAccentR = 0.353f;
constexpr float kAccentG = 0.478f;
constexpr float kAccentB = 1.000f;
bool fileExists(const char* path)
{
    std::error_code ec;
    return std::filesystem::is_regular_file(path, ec);
}
ImFont* tryLoadSystemFont(float size)
{
    ImGuiIO& io = ImGui::GetIO();
    const char* candidates[] = {
#ifdef _WIN32
        "C:/Windows/Fonts/segoeui.ttf",
        "C:/Windows/Fonts/tahoma.ttf",
        "C:/Windows/Fonts/arial.ttf",
        "C:/Windows/Fonts/verdana.ttf",
        "C:/Windows/Fonts/calibri.ttf",
#endif
        "/usr/share/fonts/truetype/dejavu/DejaVuSans.ttf",
        "/usr/share/fonts/truetype/liberation/LiberationSans-Regular.ttf",
        "/usr/share/fonts/truetype/noto/NotoSans-Regular.ttf",
        "/usr/share/fonts/TTF/DejaVuSans.ttf",
        "/usr/share/fonts/truetype/ubuntu/Ubuntu-R.ttf",
        "/usr/share/fonts/truetype/freefont/FreeSans.ttf",
        "/usr/share/fonts/truetype/inter/Inter-Regular.ttf",
        "/System/Library/Fonts/SFNS.ttf",
        nullptr
    };
    ImFontConfig cfg;
    cfg.OversampleH = 3;
    cfg.OversampleV = 2;
    cfg.PixelSnapH = false;
    cfg.GlyphOffset = ImVec2(0.0f, 1.0f);
    for (const char** p = candidates; *p; ++p) {
        if (!fileExists(*p)) continue;
        ImFont* f = io.Fonts->AddFontFromFileTTF(*p, size, &cfg);
        if (f) {
            std::printf("[aws_workshop] font loaded: %s @ %.0fpx\n", *p, size);
            return f;
        }
    }
    std::printf("[aws_workshop] no system TTF found, using scaled default font @ %.0fpx\n", size);
    return nullptr;
}
}
void drawAccentBar(ImDrawList* dl, const ImVec2& pos, float height, float width)
{
    dl->AddRectFilled(pos, ImVec2(pos.x + width, pos.y + height),
                      IM_COL32(90, 122, 255, 255), width * 0.5f);
}
void applyTheme()
{
    ImGuiIO& io = ImGui::GetIO();
    ImFont* modern = tryLoadSystemFont(16.0f);
    if (!modern) {
        ImFontConfig cfg;
        cfg.SizePixels = 16.0f;
        cfg.OversampleH = 2;
        cfg.OversampleV = 2;
        io.Fonts->AddFontDefault(&cfg);
    }
    ImGuiStyle& s = ImGui::GetStyle();
    s.WindowRounding    = 12.0f;
    s.ChildRounding     = 10.0f;
    s.FrameRounding     = 8.0f;
    s.PopupRounding     = 14.0f;
    s.GrabRounding      = 7.0f;
    s.TabRounding       = 8.0f;
    s.ScrollbarRounding = 12.0f;
    s.WindowPadding        = ImVec2(14.0f, 14.0f);
    s.FramePadding         = ImVec2(10.0f, 6.0f);
    s.ItemSpacing          = ImVec2(10.0f, 8.0f);
    s.ItemInnerSpacing     = ImVec2(8.0f, 6.0f);
    s.IndentSpacing        = 20.0f;
    s.ScrollbarSize        = 14.0f;
    s.GrabMinSize          = 12.0f;
    s.WindowBorderSize     = 1.0f;
    s.ChildBorderSize      = 1.0f;
    s.PopupBorderSize      = 1.0f;
    s.FrameBorderSize      = 0.0f;
    s.TabBorderSize        = 0.0f;
    ImVec4* c = s.Colors;
    c[ImGuiCol_Text]                 = ImVec4(0.93f, 0.94f, 0.97f, 1.00f);
    c[ImGuiCol_TextDisabled]         = ImVec4(0.52f, 0.55f, 0.62f, 1.00f);
    c[ImGuiCol_WindowBg]             = ImVec4(0.071f, 0.078f, 0.098f, 1.00f);
    c[ImGuiCol_ChildBg]              = ImVec4(0.086f, 0.094f, 0.118f, 1.00f);
    c[ImGuiCol_PopupBg]              = ImVec4(0.110f, 0.121f, 0.149f, 1.00f);
    c[ImGuiCol_Border]               = ImVec4(1.00f, 1.00f, 1.00f, 0.08f);
    c[ImGuiCol_BorderShadow]         = ImVec4(0.00f, 0.00f, 0.00f, 0.00f);
    c[ImGuiCol_FrameBg]              = ImVec4(0.133f, 0.145f, 0.176f, 1.00f);
    c[ImGuiCol_FrameBgHovered]       = ImVec4(0.169f, 0.184f, 0.220f, 1.00f);
    c[ImGuiCol_FrameBgActive]        = ImVec4(0.196f, 0.216f, 0.259f, 1.00f);
    c[ImGuiCol_TitleBg]              = ImVec4(0.086f, 0.094f, 0.118f, 1.00f);
    c[ImGuiCol_TitleBgActive]        = ImVec4(0.110f, 0.121f, 0.149f, 1.00f);
    c[ImGuiCol_TitleBgCollapsed]     = ImVec4(0.086f, 0.094f, 0.118f, 1.00f);
    c[ImGuiCol_MenuBarBg]            = ImVec4(0.086f, 0.094f, 0.118f, 1.00f);
    c[ImGuiCol_ScrollbarBg]          = ImVec4(0.00f, 0.00f, 0.00f, 0.00f);
    c[ImGuiCol_ScrollbarGrab]        = ImVec4(1.00f, 1.00f, 1.00f, 0.14f);
    c[ImGuiCol_ScrollbarGrabHovered] = ImVec4(1.00f, 1.00f, 1.00f, 0.26f);
    c[ImGuiCol_ScrollbarGrabActive]  = ImVec4(kAccentR, kAccentG, kAccentB, 0.85f);
    c[ImGuiCol_CheckMark]            = ImVec4(kAccentR, kAccentG, kAccentB, 1.00f);
    c[ImGuiCol_SliderGrab]           = ImVec4(kAccentR, kAccentG, kAccentB, 0.92f);
    c[ImGuiCol_SliderGrabActive]     = ImVec4(kAccentR, kAccentG, kAccentB, 1.00f);
    c[ImGuiCol_Button]               = ImVec4(0.176f, 0.192f, 0.231f, 1.00f);
    c[ImGuiCol_ButtonHovered]        = ImVec4(kAccentR, kAccentG, kAccentB, 0.85f);
    c[ImGuiCol_ButtonActive]         = ImVec4(kAccentR, kAccentG, kAccentB, 1.00f);
    c[ImGuiCol_Header]               = ImVec4(kAccentR, kAccentG, kAccentB, 0.26f);
    c[ImGuiCol_HeaderHovered]        = ImVec4(kAccentR, kAccentG, kAccentB, 0.42f);
    c[ImGuiCol_HeaderActive]         = ImVec4(kAccentR, kAccentG, kAccentB, 0.60f);
    c[ImGuiCol_Separator]            = ImVec4(1.00f, 1.00f, 1.00f, 0.09f);
    c[ImGuiCol_SeparatorHovered]     = ImVec4(kAccentR, kAccentG, kAccentB, 0.70f);
    c[ImGuiCol_SeparatorActive]      = ImVec4(kAccentR, kAccentG, kAccentB, 1.00f);
    c[ImGuiCol_ResizeGrip]           = ImVec4(1.00f, 1.00f, 1.00f, 0.08f);
    c[ImGuiCol_ResizeGripHovered]    = ImVec4(kAccentR, kAccentG, kAccentB, 0.55f);
    c[ImGuiCol_ResizeGripActive]     = ImVec4(kAccentR, kAccentG, kAccentB, 0.90f);
    c[ImGuiCol_Tab]                  = ImVec4(0.110f, 0.121f, 0.149f, 1.00f);
    c[ImGuiCol_TabHovered]           = ImVec4(kAccentR, kAccentG, kAccentB, 0.65f);
    c[ImGuiCol_TabActive]            = ImVec4(kAccentR, kAccentG, kAccentB, 0.95f);
    c[ImGuiCol_TabUnfocused]         = ImVec4(0.098f, 0.110f, 0.133f, 1.00f);
    c[ImGuiCol_TabUnfocusedActive]   = ImVec4(0.157f, 0.172f, 0.208f, 1.00f);
    c[ImGuiCol_TableHeaderBg]        = ImVec4(0.122f, 0.133f, 0.163f, 1.00f);
    c[ImGuiCol_TableBorderStrong]    = ImVec4(1.00f, 1.00f, 1.00f, 0.10f);
    c[ImGuiCol_TableBorderLight]     = ImVec4(1.00f, 1.00f, 1.00f, 0.05f);
    c[ImGuiCol_TableRowBg]           = ImVec4(0.00f, 0.00f, 0.00f, 0.00f);
    c[ImGuiCol_TableRowBgAlt]        = ImVec4(1.00f, 1.00f, 1.00f, 0.025f);
    c[ImGuiCol_TextSelectedBg]       = ImVec4(kAccentR, kAccentG, kAccentB, 0.35f);
    c[ImGuiCol_NavHighlight]         = ImVec4(kAccentR, kAccentG, kAccentB, 1.00f);
    c[ImGuiCol_NavWindowingHighlight]= ImVec4(1.00f, 1.00f, 1.00f, 0.70f);
    c[ImGuiCol_NavWindowingDimBg]    = ImVec4(0.80f, 0.80f, 0.80f, 0.20f);
    c[ImGuiCol_ModalWindowDimBg]     = ImVec4(0.03f, 0.03f, 0.04f, 0.72f);
}
ImU32 accentU32(float alpha)
{
    return ImGui::ColorConvertFloat4ToU32(accentVec4(alpha));
}
ImVec4 accentVec4(float alpha)
{
    return ImVec4(kAccentR, kAccentG, kAccentB, alpha);
}
ImU32 panelBorderU32()
{
    return IM_COL32(255, 255, 255, 22);
}
ImU32 typeColorU32(const char* kind)
{
    if (!kind || !*kind) return IM_COL32(140, 145, 160, 255);
    std::string k(kind);
    for (char& ch : k) ch = static_cast<char>(std::toupper(static_cast<unsigned char>(ch)));
    if (k == "DFF") return IM_COL32(120, 165, 255, 255);
    if (k == "TXD") return IM_COL32(120, 220, 150, 255);
    if (k == "COL") return IM_COL32(255, 175, 100, 255);
    if (k == "IPL") return IM_COL32(190, 140, 255, 255);
    if (k == "IDE") return IM_COL32(170, 130, 240, 255);
    if (k == "IFP") return IM_COL32(240, 140, 210, 255);
    if (k == "GXT") return IM_COL32(255, 220, 120, 255);
    if (k == "IMG") return IM_COL32(255, 130, 130, 255);
    return IM_COL32(160, 165, 180, 255);
}
} 
