#pragma once
#include <iostream>
#include <string>
#include <chrono>
#include <iomanip>
#include <ctime>

// 简单的日志封装，类似于glog，但更简单
enum class LogLevel {
    INFO,
    WARNING,
    ERROR,
    FATAL
};

class Logger {
public:
    Logger(LogLevel level, const char* file, int line) : _level(level) {
        auto now = std::chrono::system_clock::now();
        auto now_c = std::chrono::system_clock::to_time_t(now);
        auto ms = std::chrono::duration_cast<std::chrono::milliseconds>(now.time_since_epoch()) % 1000;
        std::tm local_tm = *std::localtime(&now_c);
        
        switch (level) {
            case LogLevel::INFO:
                std::cout << "I ";
                std::cout << std::put_time(&local_tm, "%Y-%m-%d %H:%M:%S.") << std::setw(3) << std::setfill('0') << ms.count() << " ";
                std::cout << file << ":" << line << " ";
                break;
            case LogLevel::WARNING:
                std::cout << "W ";
                std::cout << std::put_time(&local_tm, "%Y-%m-%d %H:%M:%S.") << std::setw(3) << std::setfill('0') << ms.count() << " ";
                std::cout << file << ":" << line << " ";
                break;
            case LogLevel::ERROR:
                std::cerr << "\033[31mE ";
                std::cerr << std::put_time(&local_tm, "%Y-%m-%d %H:%M:%S.") << std::setw(3) << std::setfill('0') << ms.count() << " ";
                std::cerr << file << ":" << line << " ";
                break;
            case LogLevel::FATAL:
                std::cerr << "\033[31mF ";
                std::cerr << std::put_time(&local_tm, "%Y-%m-%d %H:%M:%S.") << std::setw(3) << std::setfill('0') << ms.count() << " ";
                std::cerr << file << ":" << line << " ";
                break;
        }
    }

    ~Logger() {
        if (_level == LogLevel::ERROR || _level == LogLevel::FATAL) {
            std::cerr << "\033[0m" << std::endl;
        } else {
            std::cout << std::endl;
        }
    }

    // 支持链式调用
    template <typename T>
    Logger& operator<<(const T& value) {
        if (_level == LogLevel::ERROR || _level == LogLevel::FATAL) {
            std::cerr << value;
        } else {
            std::cout << value;
        }
        return *this;
    }

private:
    LogLevel _level;
};

#define LOG(level) Logger(LogLevel::level, __FILE__, __LINE__)

#define LOG_INFO LOG(INFO)
#define LOG_WARNING LOG(WARNING)
#define LOG_ERROR LOG(ERROR)
#define LOG_FATAL LOG(FATAL)