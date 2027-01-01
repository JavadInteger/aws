#pragma once
#include <cstdarg>
#include <string>
#include <vector>
namespace ws {
enum class LogLevel { Info, Warn, Error };
struct LogEntry {
    LogLevel level = LogLevel::Info;
    std::string text;
    double time = 0.0;
};
class Log {
public:
    static void info(const char* fmt, ...);
    static void warn(const char* fmt, ...);
    static void error(const char* fmt, ...);
    static void clear();
    static std::vector<LogEntry> snapshot();
    static unsigned long long revision();
private:
    static void add(LogLevel level, const char* fmt, va_list ap);
};
} 
