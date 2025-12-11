#pragma once

#include <chrono>
#include <deque>
#include <fstream>
#include <filesystem>
#include <mutex>
#include <atomic>
#include <string>
#include <iomanip>
#include <sstream>
#include <cmath>

namespace thermal_capture {

class LatencyTracker {
public:
    using Clock = std::chrono::high_resolution_clock;
    using TimePoint = Clock::time_point;
    using Duration = std::chrono::microseconds;

    struct LatencyStats {
        double current_ms = 0.0;
        double average_ms = 0.0;
        double min_ms = 0.0;
        double max_ms = 0.0;
        double jitter_ms = 0.0;
        uint64_t frame_count = 0;
        uint64_t dropped_frames = 0;
        double fps = 0.0;
    };

    LatencyTracker(int measure_interval = 30, bool log_to_file = false, 
                   const std::string& log_directory = "")
        : measure_interval_(measure_interval)
        , log_to_file_(log_to_file)
        , frame_count_(0)
        , dropped_frames_(0)
        , total_latency_us_(0)
        , min_latency_us_(UINT64_MAX)
        , max_latency_us_(0)
    {
        if (log_to_file_ && !log_directory.empty()) {
            // Create directory if it doesn't exist
            try {
                if (!std::filesystem::exists(log_directory)) {
                    std::filesystem::create_directories(log_directory);
                }
            } catch (...) {
                // Ignore directory creation errors
            }
            
            // Generate timestamped filename
            std::string log_path = generateLogFilename(log_directory);
            log_file_.open(log_path, std::ios::out | std::ios::app);
            if (log_file_.is_open()) {
                log_file_ << "timestamp,frame,latency_ms,avg_ms,min_ms,max_ms,jitter_ms,fps,dropped\n";
                log_filename_ = log_path;
            }
        }
        start_time_ = Clock::now();
        last_fps_time_ = start_time_;
    }
    
    std::string getLogFilename() const { return log_filename_; }

    ~LatencyTracker() {
        if (log_file_.is_open()) {
            log_file_.close();
        }
    }

    // Call when frame capture starts
    TimePoint markCaptureStart() {
        return Clock::now();
    }

    // Call when frame is written to file
    void markFrameWritten(TimePoint capture_start) {
        std::lock_guard<std::mutex> lock(mutex_);
        
        auto now = Clock::now();
        auto latency = std::chrono::duration_cast<Duration>(now - capture_start);
        uint64_t latency_us = latency.count();

        frame_count_++;
        current_latency_us_ = latency_us;
        total_latency_us_ += latency_us;

        if (latency_us < min_latency_us_) min_latency_us_ = latency_us;
        if (latency_us > max_latency_us_) max_latency_us_ = latency_us;

        // Keep last N samples for jitter calculation
        latency_samples_.push_back(latency_us);
        if (latency_samples_.size() > static_cast<size_t>(measure_interval_)) {
            latency_samples_.pop_front();
        }

        // Calculate FPS
        frames_in_period_++;
        auto fps_elapsed = std::chrono::duration_cast<std::chrono::milliseconds>(now - last_fps_time_);
        if (fps_elapsed.count() >= 1000) {
            current_fps_ = frames_in_period_ * 1000.0 / fps_elapsed.count();
            frames_in_period_ = 0;
            last_fps_time_ = now;
        }

        // Log periodically
        if (log_to_file_ && log_file_.is_open() && 
            (frame_count_ % measure_interval_ == 0)) {
            logStats();
        }
    }

    void markFrameDropped() {
        std::lock_guard<std::mutex> lock(mutex_);
        dropped_frames_++;
    }

    // Record latency directly in nanoseconds (from GStreamer clock)
    void recordLatencyNs(uint64_t latency_ns) {
        std::lock_guard<std::mutex> lock(mutex_);
        
        uint64_t latency_us = latency_ns / 1000;  // Convert to microseconds
        
        frame_count_++;
        current_latency_us_ = latency_us;
        total_latency_us_ += latency_us;

        if (latency_us < min_latency_us_) min_latency_us_ = latency_us;
        if (latency_us > max_latency_us_) max_latency_us_ = latency_us;

        // Keep last N samples for jitter calculation
        latency_samples_.push_back(latency_us);
        if (latency_samples_.size() > static_cast<size_t>(measure_interval_)) {
            latency_samples_.pop_front();
        }

        // Calculate FPS using wall clock
        auto now = Clock::now();
        frames_in_period_++;
        auto fps_elapsed = std::chrono::duration_cast<std::chrono::milliseconds>(now - last_fps_time_);
        if (fps_elapsed.count() >= 1000) {
            current_fps_ = frames_in_period_ * 1000.0 / fps_elapsed.count();
            frames_in_period_ = 0;
            last_fps_time_ = now;
        }

        // Log periodically
        if (log_to_file_ && log_file_.is_open() && 
            (frame_count_ % measure_interval_ == 0)) {
            logStats();
        }
    }

    LatencyStats getStats() const {
        std::lock_guard<std::mutex> lock(mutex_);
        return getStatsUnlocked();
    }

    std::string getStatsString() const {
        auto stats = getStats();
        std::ostringstream oss;
        oss << std::fixed << std::setprecision(2);
        oss << "Frame: " << stats.frame_count 
            << " | Latency: " << stats.current_ms << "ms"
            << " (avg: " << stats.average_ms << "ms"
            << ", min: " << stats.min_ms << "ms"
            << ", max: " << stats.max_ms << "ms)"
            << " | Jitter: " << stats.jitter_ms << "ms"
            << " | FPS: " << stats.fps
            << " | Dropped: " << stats.dropped_frames;
        return oss.str();
    }

    void reset() {
        std::lock_guard<std::mutex> lock(mutex_);
        frame_count_ = 0;
        dropped_frames_ = 0;
        total_latency_us_ = 0;
        current_latency_us_ = 0;
        min_latency_us_ = UINT64_MAX;
        max_latency_us_ = 0;
        latency_samples_.clear();
        start_time_ = Clock::now();
        last_fps_time_ = start_time_;
        frames_in_period_ = 0;
        current_fps_ = 0.0;
    }

private:
    // Internal version without locking - caller must hold mutex_
    LatencyStats getStatsUnlocked() const {
        LatencyStats stats;
        stats.frame_count = frame_count_;
        stats.dropped_frames = dropped_frames_;
        stats.current_ms = current_latency_us_ / 1000.0;
        stats.fps = current_fps_;

        if (frame_count_ > 0) {
            stats.average_ms = (total_latency_us_ / frame_count_) / 1000.0;
            stats.min_ms = (min_latency_us_ == UINT64_MAX ? 0 : min_latency_us_) / 1000.0;
            stats.max_ms = max_latency_us_ / 1000.0;
            stats.jitter_ms = calculateJitter() / 1000.0;
        }

        return stats;
    }

    double calculateJitter() const {
        if (latency_samples_.size() < 2) return 0.0;

        double mean = 0.0;
        for (auto sample : latency_samples_) {
            mean += sample;
        }
        mean /= latency_samples_.size();

        double variance = 0.0;
        for (auto sample : latency_samples_) {
            double diff = sample - mean;
            variance += diff * diff;
        }
        variance /= latency_samples_.size();

        return std::sqrt(variance);
    }

    // Note: Must be called while holding mutex_
    void logStats() {
        auto stats = getStatsUnlocked();  // Use unlocked version to avoid deadlock
        auto now = std::chrono::system_clock::now();
        auto time_t = std::chrono::system_clock::to_time_t(now);
        
        log_file_ << std::put_time(std::localtime(&time_t), "%Y-%m-%d %H:%M:%S") << ","
                  << stats.frame_count << ","
                  << stats.current_ms << ","
                  << stats.average_ms << ","
                  << stats.min_ms << ","
                  << stats.max_ms << ","
                  << stats.jitter_ms << ","
                  << stats.fps << ","
                  << stats.dropped_frames << "\n";
        log_file_.flush();
    }
    
    std::string generateLogFilename(const std::string& directory) {
        auto now = std::chrono::system_clock::now();
        auto time_t = std::chrono::system_clock::to_time_t(now);
        
        std::ostringstream oss;
        oss << directory << "/"
            << "latency_"
            << std::put_time(std::localtime(&time_t), "%Y%m%d_%H%M%S")
            << ".csv";
        
        return oss.str();
    }

    int measure_interval_;
    bool log_to_file_;
    std::ofstream log_file_;
    std::string log_filename_;
    
    mutable std::mutex mutex_;
    
    uint64_t frame_count_;
    uint64_t dropped_frames_;
    uint64_t total_latency_us_;
    uint64_t current_latency_us_ = 0;
    uint64_t min_latency_us_;
    uint64_t max_latency_us_;
    
    std::deque<uint64_t> latency_samples_;
    
    TimePoint start_time_;
    TimePoint last_fps_time_;
    int frames_in_period_ = 0;
    double current_fps_ = 0.0;
};

} // namespace thermal_capture

