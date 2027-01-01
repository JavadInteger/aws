#pragma once
#include <string>
namespace ws::native {
std::string openFileDialog(const std::string& title,
                           const std::string& filterDesc,
                           const std::string& filterExts,
                           const std::string& startDir = "");
void showError(const std::string& title, const std::string& message);
}
