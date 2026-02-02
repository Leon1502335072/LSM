#pragma once
#if 1
#ifndef FMT_UNICODE
#define FMT_UNICODE 0
#endif
#include <filesystem>
#include <string>
#include <fmt/chrono.h>
#include <fmt/core.h>

static std::string GetFileName(const char *file_path_char);
static std::string GetLocalTimeString();

// 时间 级别 文件名 行号 内容
#define LOG_INFO(...) \
    fmt::print("[{}][INFO][{}:{}] {}", \
        GetLocalTimeString(), GetFileName(__FILE__), __LINE__, fmt::format(__VA_ARGS__));

#define LOG_DEBUG(...) \
    fmt::print("[{}][DEBUG][{}:{}] {}", \
        GetLocalTimeString(), GetFileName(__FILE__), __LINE__, fmt::format(__VA_ARGS__));
#define LOG_WARN(...) \
    fmt::print("[{}][ERROR][{}:{}] {}", \
        GetLocalTimeString(), GetFileName(__FILE__), __LINE__, fmt::format(__VA_ARGS__));
#define LOG_ERROR(...) \
    fmt::print("[{}][ERROR][{}:{}] {}", \
        GetLocalTimeString(), GetFileName(__FILE__), __LINE__, fmt::format(__VA_ARGS__));
#else

#define LOG_INFO(...)

#define LOG_DEBUG(...)

#define LOG_WARN(...)

#define LOG_ERROR(...)

#endif

std::string GetFileName(const char *file_path_char)
{
    std::filesystem::path file_path(file_path_char);
    return file_path.filename().string();
}
// 获取本地时间并格式化为字符串
static std::string GetLocalTimeString()
{
    auto now = std::chrono::system_clock::now();
    auto time_t_now = std::chrono::system_clock::to_time_t(now);
    auto tm_local = *std::localtime(&time_t_now);
    
    // 格式化：年-月-日 时:分:秒.毫秒
    return fmt::format("{:%Y-%m-%d %H:%M:%S}", tm_local);
}