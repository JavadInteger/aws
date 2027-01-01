#include "core/log.h"
#include <chrono>
#include <cstdio>
#include <mutex>
namespace ws {
namespace {
constexpr size_t kMaxEntries = 4000;
std::mutex g_mutex;
std::vector<LogEntry> g_entries;
unsigned long long g_revision = 0;
double nowSeconds()
{
    using clock = std::chrono::steady_clock;
    static const clock::time_point start = clock::now();
    return std::chrono::duration<double>(clock::now() - start).count();
}
} 
void Log::add(LogLevel level, const char* fmt, va_list ap)
{
    char buffer[2048];
    std::vsnprintf(buffer, sizeof(buffer), fmt, ap);
    if (level == LogLevel::Error)
        std::fprintf(stderr, "[error] %s\n", buffer);
    else if (level == LogLevel::Warn)
        std::fprintf(stderr, "[warn]  %s\n", buffer);
    LogEntry e;
    e.level = level;
    e.text = buffer;
    e.time = nowSeconds();
    std::lock_guard<std::mutex> lock(g_mutex);
    if (g_entries.size() >= kMaxEntries)
        g_entries.erase(g_entries.begin(), g_entries.begin() + (kMaxEntries / 4));
    g_entries.push_back(std::move(e));
    ++g_revision;
}
void Log::info(const char* fmt, ...)
{
    va_list ap;
    va_start(ap, fmt);
    add(LogLevel::Info, fmt, ap);
    va_end(ap);
}
void Log::warn(const char* fmt, ...)
{
    va_list ap;
    va_start(ap, fmt);
    add(LogLevel::Warn, fmt, ap);
    va_end(ap);
}
void Log::error(const char* fmt, ...)
{
    va_list ap;
    va_start(ap, fmt);
    add(LogLevel::Error, fmt, ap);
    va_end(ap);
}
void Log::clear()
{
    std::lock_guard<std::mutex> lock(g_mutex);
    g_entries.clear();
    ++g_revision;
}
std::vector<LogEntry> Log::snapshot()
{
    std::lock_guard<std::mutex> lock(g_mutex);
    return g_entries;
}
unsigned long long Log::revision()
{
    std::lock_guard<std::mutex> lock(g_mutex);
    return g_revision;
}
} 
