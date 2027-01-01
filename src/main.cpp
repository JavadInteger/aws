#include "app.h"
#include "core/log.h"
#include "imgui.h"
#include "imgui_impl_glfw.h"
#include "imgui_impl_opengl2.h"
#if defined(_WIN32)
#  include <windows.h>
#endif
#include <GLFW/glfw3.h>
#include <cstdio>
static ws::App* g_appForDrop = nullptr;
namespace {
void glfwErrorCallback(int code, const char* description)
{
    std::fprintf(stderr, "[glfw] error %d: %s\n", code, description);
}
}
int main(int, char**)
{
    glfwSetErrorCallback(glfwErrorCallback);
    if (!glfwInit()) { std::fprintf(stderr, "Failed to initialise GLFW\n"); return 1; }
    glfwWindowHint(GLFW_CONTEXT_VERSION_MAJOR, 2);
    glfwWindowHint(GLFW_CONTEXT_VERSION_MINOR, 1);
    glfwWindowHint(GLFW_SAMPLES, 0);
    GLFWwindow* window = glfwCreateWindow(1500, 920, "AWS (ArSaCiA Workshop)  -  GTA San Andreas Workshop", nullptr, nullptr);
    if (!window) { std::fprintf(stderr, "Failed to create a window (OpenGL 2.1 required)\n"); glfwTerminate(); return 1; }
    glfwMakeContextCurrent(window);
    glfwSwapInterval(1);
    IMGUI_CHECKVERSION();
    ImGui::CreateContext();
    ImGuiIO& io = ImGui::GetIO();
    io.IniFilename = "aws_layout.ini";
    io.ConfigFlags |= ImGuiConfigFlags_NavEnableKeyboard;
    ImGui_ImplGlfw_InitForOpenGL(window, true);
    ImGui_ImplOpenGL2_Init();
    ws::App app;
    app.init();
    g_appForDrop = &app;
    glfwSetDropCallback(window, [](GLFWwindow*, int count, const char** paths) {
        if (!g_appForDrop || count <= 0) return;
        for (int i = 0; i < count; ++i) g_appForDrop->handleDrop(paths[i]);
    });
    while (!glfwWindowShouldClose(window) && !app.shouldClose()) {
        glfwPollEvents();
        ImGui_ImplOpenGL2_NewFrame();
        ImGui_ImplGlfw_NewFrame();
        ImGui::NewFrame();
        app.draw();
        ImGui::Render();
        int fbW = 0, fbH = 0;
        glfwGetFramebufferSize(window, &fbW, &fbH);
        glViewport(0, 0, fbW, fbH);
        glClearColor(0.05f, 0.055f, 0.07f, 1.0f);
        glClear(GL_COLOR_BUFFER_BIT);
        ImGui_ImplOpenGL2_RenderDrawData(ImGui::GetDrawData());
        glfwSwapBuffers(window);
    }
    app.shutdown();
    ImGui_ImplOpenGL2_Shutdown();
    ImGui_ImplGlfw_Shutdown();
    ImGui::DestroyContext();
    glfwDestroyWindow(window);
    glfwTerminate();
    return 0;
}
