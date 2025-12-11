#pragma once

#include <string>
#include <fstream>
#include <iostream>
#include <mutex>
#include <chrono>
#include <iomanip>
#include <sstream>
#include <filesystem>

namespace thermal_capture {

enum class LogLevel {
    DEBUG = 0,
    INFO = 1,
    WARNING = 2,
    ERROR = 3
};

class Logger {
public:
    static Logger& instance() {
        static Logger logger;
        return logger;
    }

    void init(const std::string& log_directory, const std::string& level_str) {
        std::lock_guard<std::mutex> lock(mutex_);
        
        if (!log_directory.empty()) {
            // Create directory if it doesn't exist
            try {
                if (!std::filesystem::exists(log_directory)) {
                    std::filesystem::create_directories(log_directory);
                }
            } catch (...) {
                // Ignore directory creation errors
            }
            
            // Generate timestamped filename
            std::string log_file = generateLogFilename(log_directory, "capture");
            file_.open(log_file, std::ios::out | std::ios::app);
            use_file_ = file_.is_open();
            
            if (use_file_) {
                log_filename_ = log_file;
            }
        }
        
        if (level_str == "DEBUG") level_ = LogLevel::DEBUG;
        else if (level_str == "INFO") level_ = LogLevel::INFO;
        else if (level_str == "WARNING") level_ = LogLevel::WARNING;
        else if (level_str == "ERROR") level_ = LogLevel::ERROR;
        else level_ = LogLevel::INFO;
    }
    
    std::string getLogFilename() const { return log_filename_; }

    void log(LogLevel level, const std::string& message) {
        if (level < level_) return;
        
        std::lock_guard<std::mutex> lock(mutex_);
        
        std::string formatted = formatMessage(level, message);
        
        std::cout << formatted << std::endl;
        
        if (use_file_ && file_.is_open()) {
            file_ << formatted << std::endl;
            file_.flush();
        }
    }

    void debug(const std::string& msg) { log(LogLevel::DEBUG, msg); }
    void info(const std::string& msg) { log(LogLevel::INFO, msg); }
    void warning(const std::string& msg) { log(LogLevel::WARNING, msg); }
    void error(const std::string& msg) { log(LogLevel::ERROR, msg); }

private:
    Logger() = default;
    ~Logger() {
        if (file_.is_open()) {
            file_.close();
        }
    }

    std::string formatMessage(LogLevel level, const std::string& message) {
        auto now = std::chrono::system_clock::now();
        auto time_t = std::chrono::system_clock::to_time_t(now);
        auto ms = std::chrono::duration_cast<std::chrono::milliseconds>(
            now.time_since_epoch()) % 1000;

        std::ostringstream oss;
        oss << std::put_time(std::localtime(&time_t), "%Y-%m-%d %H:%M:%S")
            << "." << std::setfill('0') << std::setw(3) << ms.count()
            << " [" << levelToString(level) << "] " << message;
        return oss.str();
    }

    const char* levelToString(LogLevel level) {
        switch (level) {
            case LogLevel::DEBUG: return "DEBUG";
            case LogLevel::INFO: return "INFO";
            case LogLevel::WARNING: return "WARN";
            case LogLevel::ERROR: return "ERROR";
            default: return "UNKNOWN";
        }
    }
    
    std::string generateLogFilename(const std::string& directory, const std::string& prefix) {
        auto now = std::chrono::system_clock::now();
        auto time_t = std::chrono::system_clock::to_time_t(now);
        
        std::ostringstream oss;
        oss << directory << "/"
            << prefix << "_"
            << std::put_time(std::localtime(&time_t), "%Y%m%d_%H%M%S")
            << ".log";
        
        return oss.str();
    }

    std::mutex mutex_;
    std::ofstream file_;
    bool use_file_ = false;
    LogLevel level_ = LogLevel::INFO;
    std::string log_filename_;
};

#define LOG_DEBUG(msg) thermal_capture::Logger::instance().debug(msg)
#define LOG_INFO(msg) thermal_capture::Logger::instance().info(msg)
#define LOG_WARN(msg) thermal_capture::Logger::instance().warning(msg)
#define LOG_ERROR(msg) thermal_capture::Logger::instance().error(msg)

} // namespace thermal_capture

