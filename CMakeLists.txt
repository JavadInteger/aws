cmake_minimum_required(VERSION 3.16)

project(AWS
    VERSION 1.0.0
    DESCRIPTION "ArSaCiA Workshop - GTA: San Andreas asset workshop"
    LANGUAGES C CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)
set(CMAKE_POSITION_INDEPENDENT_CODE ON)

if(NOT CMAKE_BUILD_TYPE AND NOT CMAKE_CONFIGURATION_TYPES)
    set(CMAKE_BUILD_TYPE "Release" CACHE STRING "Build type" FORCE)
endif()

# ---------------------------------------------------------------------------
# Options
# ---------------------------------------------------------------------------
option(AWS_FETCH_DEPS     "Fetch Dear ImGui + GLFW with FetchContent" ON)
option(AWS_STATIC_RUNTIME "Statically link libgcc/libstdc++ on MinGW" ON)
option(AWS_USE_LIBRW      "Enable librw based DFF rendering (WIP, off by default)" OFF)
option(AWS_CONSOLE        "Keep the console window on Windows" ON)

# Enable CTest integration for local and CI verification.
include(CTest)

# ---------------------------------------------------------------------------
# Sources
# ---------------------------------------------------------------------------
set(WS_SOURCES
    src/main.cpp
    src/app.cpp

    src/core/log.cpp
    src/core/aws_file_integrity.cpp

    src/formats/img_archive.cpp
    src/formats/txd.cpp
    src/formats/dxt.cpp
    src/formats/dff.cpp
    src/formats/png_io.cpp
    src/formats/dxt_encoder.cpp
    src/formats/image_effects.cpp
    src/formats/image_resampler.cpp
    src/third_party/stb_impl.cpp

    src/render/gl_texture.cpp
    src/render/soft_mesh.cpp

    src/gui/theme.cpp
    src/gui/widgets.cpp
    src/gui/file_browser.cpp
    src/gui/img_editor.cpp
    src/gui/txd_editor.cpp
    src/gui/dff_editor.cpp
)

add_executable(aws_workshop ${WS_SOURCES})



target_include_directories(aws_workshop PRIVATE src)

if(WIN32)
    target_compile_definitions(aws_workshop PRIVATE
        _WIN32_WINNT=0x0601   # Windows 7 API baseline
        WINVER=0x0601
        NOMINMAX
        WIN32_LEAN_AND_MEAN)

    # ShellExecuteA is provided by Shell32.
    target_link_libraries(aws_workshop PRIVATE shell32)
endif()

if(MINGW AND AWS_STATIC_RUNTIME)
    target_link_options(aws_workshop PRIVATE -static-libgcc -static-libstdc++)
endif()

if(WIN32 AND NOT AWS_CONSOLE)
    if(MINGW)
        target_link_options(aws_workshop PRIVATE -mwindows)
    elseif(MSVC)
        set_target_properties(aws_workshop PROPERTIES
            WIN32_EXECUTABLE TRUE)
    endif()
endif()

if(AWS_USE_LIBRW)
    target_compile_definitions(aws_workshop PRIVATE AWS_USE_LIBRW=1)
    # Drop librw into third_party/librw and add its subdirectory here.
    # add_subdirectory(third_party/librw EXCLUDE_FROM_ALL)
    # target_link_libraries(aws_workshop PRIVATE librw)
    message(STATUS "librw support requested (integration point is prepared, see docs)")
endif()

# ---------------------------------------------------------------------------
# Dependencies
# ---------------------------------------------------------------------------
# ---------------------------------------------------------------------------
# stb single-header libraries (PNG I/O + DXT compression)
# ---------------------------------------------------------------------------
set(AWS_STB_DIR "${CMAKE_CURRENT_BINARY_DIR}/_stb")
file(MAKE_DIRECTORY "${AWS_STB_DIR}")

set(AWS_HAVE_STB TRUE)
foreach(_stb stb_image.h stb_image_write.h stb_dxt.h)
    if(NOT EXISTS "${AWS_STB_DIR}/${_stb}")
        message(STATUS "Downloading ${_stb}...")
        file(DOWNLOAD
            "https://raw.githubusercontent.com/nothings/stb/master/${_stb}"
            "${AWS_STB_DIR}/${_stb}"
            TIMEOUT 20
            STATUS _stb_status)
        list(GET _stb_status 0 _stb_code)
        if(NOT _stb_code EQUAL 0)
            message(WARNING "Could not download ${_stb}: ${_stb_status}")
            set(AWS_HAVE_STB FALSE)
        endif()
    endif()
endforeach()

if(AWS_HAVE_STB)
    target_include_directories(aws_workshop PRIVATE "${AWS_STB_DIR}")
    target_compile_definitions(aws_workshop PRIVATE AWS_HAVE_STB=1)
    message(STATUS "stb available -> PNG import/export enabled")
else()
    message(STATUS "stb unavailable -> PNG features disabled")
endif()

find_package(OpenGL REQUIRED)
target_link_libraries(aws_workshop PRIVATE OpenGL::GL)

if(AWS_FETCH_DEPS)
    include(FetchContent)
    set(FETCHCONTENT_QUIET OFF)

    # --- GLFW (windowing / input) -----------------------------------------
    set(GLFW_BUILD_DOCS     OFF CACHE BOOL "" FORCE)
    set(GLFW_BUILD_TESTS    OFF CACHE BOOL "" FORCE)
    set(GLFW_BUILD_EXAMPLES OFF CACHE BOOL "" FORCE)
    set(GLFW_INSTALL        OFF CACHE BOOL "" FORCE)
    FetchContent_Declare(glfw
        GIT_REPOSITORY https://github.com/glfw/glfw.git
        GIT_TAG        3.3.9
        GIT_SHALLOW    TRUE)
    FetchContent_MakeAvailable(glfw)

    # --- Dear ImGui (no CMakeLists upstream) ------------------------------
    FetchContent_Declare(imgui
        GIT_REPOSITORY https://github.com/ocornut/imgui.git
        GIT_TAG        v1.90.4
        GIT_SHALLOW    TRUE)
    FetchContent_GetProperties(imgui)
    if(NOT imgui_POPULATED)
        FetchContent_Populate(imgui)
    endif()

    add_library(imgui STATIC
        ${imgui_SOURCE_DIR}/imgui.cpp
        ${imgui_SOURCE_DIR}/imgui_draw.cpp
        ${imgui_SOURCE_DIR}/imgui_tables.cpp
        ${imgui_SOURCE_DIR}/imgui_widgets.cpp
        ${imgui_SOURCE_DIR}/imgui_demo.cpp
        ${imgui_SOURCE_DIR}/backends/imgui_impl_glfw.cpp
        ${imgui_SOURCE_DIR}/backends/imgui_impl_opengl2.cpp)
    target_include_directories(imgui PUBLIC
        ${imgui_SOURCE_DIR}
        ${imgui_SOURCE_DIR}/backends)
    target_compile_definitions(imgui PUBLIC IMGUI_DEFINE_MATH_OPERATORS)
    target_link_libraries(imgui PUBLIC glfw)

    target_link_libraries(aws_workshop PRIVATE imgui)
else()
    find_package(glfw3 3.3 REQUIRED)
    # Expect a system-wide ImGui at /usr/include/imgui (or provide IMGUI_ROOT).
    set(IMGUI_ROOT "/usr/include/imgui" CACHE PATH "Path to Dear ImGui sources")
    add_library(imgui STATIC
        ${IMGUI_ROOT}/imgui.cpp
        ${IMGUI_ROOT}/imgui_draw.cpp
        ${IMGUI_ROOT}/imgui_tables.cpp
        ${IMGUI_ROOT}/imgui_widgets.cpp
        ${IMGUI_ROOT}/imgui_demo.cpp
        ${IMGUI_ROOT}/backends/imgui_impl_glfw.cpp
        ${IMGUI_ROOT}/backends/imgui_impl_opengl2.cpp)
    target_include_directories(imgui PUBLIC ${IMGUI_ROOT} ${IMGUI_ROOT}/backends)
    target_compile_definitions(imgui PUBLIC IMGUI_DEFINE_MATH_OPERATORS)
    target_link_libraries(imgui PUBLIC glfw)
    target_link_libraries(aws_workshop PRIVATE imgui)
endif()

# ---------------------------------------------------------------------------
# Install
# ---------------------------------------------------------------------------
install(TARGETS aws_workshop RUNTIME DESTINATION bin)

message(STATUS "AWS - ArSaCiA Workshop ${PROJECT_VERSION} | build type: ${CMAKE_BUILD_TYPE}")

# ---- standalone parser test tool --------------------------------------------
add_executable(test_parsers
    tests/test_parsers.cpp
    src/formats/txd.cpp
    src/formats/dxt.cpp
    src/formats/dff.cpp
    src/formats/png_io.cpp
    src/formats/dxt_encoder.cpp
    src/formats/image_effects.cpp
    src/formats/image_resampler.cpp
    src/third_party/stb_impl.cpp
    src/formats/img_archive.cpp
    src/core/log.cpp
    src/core/aws_file_integrity.cpp)
target_include_directories(test_parsers PRIVATE src)

if(WIN32)
    target_compile_definitions(test_parsers PRIVATE
        NOMINMAX
        WIN32_LEAN_AND_MEAN)
endif()

if(AWS_HAVE_STB)
    target_include_directories(test_parsers PRIVATE "${AWS_STB_DIR}")
    target_compile_definitions(test_parsers PRIVATE AWS_HAVE_STB=1)
endif()

# The parser executable contains a deterministic built-in self-test.
if(BUILD_TESTING)
    add_test(
        NAME aws_parser_self_test
        COMMAND test_parsers --self-test)
endif()
