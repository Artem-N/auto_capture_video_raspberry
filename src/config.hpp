#pragma once

#include <string>
#include <fstream>
#include <filesystem>
#include <stdexcept>
#include <nlohmann/json.hpp>

namespace thermal_capture {

struct VideoCaptureConfig {
    std::string device = "/dev/video0";
    int width = 640;
    int height = 480;
    int framerate = 30;
    std::string format = "UYVY";
    int buffer_count = 4;
};

struct OutputConfig {
    std::string directory = "/home/pi/thermal_recordings";
    std::string filename_prefix = "thermal_capture";
    std::string format = "mkv";
    std::string encoder = "x264";
    int bitrate = 4000000;
    int max_file_duration_seconds = 600;
    bool create_directory_if_missing = true;
    int min_free_space_mb = 500;  // Stop recording if less than this MB free
};

struct LatencyConfig {
    int measure_interval_frames = 30;
    bool log_to_file = true;
    std::string log_directory = "/home/test/Desktop/thermal_logs";
    bool show_overlay = false;
};

struct PerformanceConfig {
    bool use_hardware_acceleration = true;
    bool drop_frames_on_delay = true;
    int max_latency_ms = 100;
    int queue_size = 200;
    bool leaky_queue = true;
};

struct LoggingConfig {
    std::string level = "INFO";
    std::string log_directory = "/home/test/Desktop/thermal_logs";
};

struct AppConfig {
    VideoCaptureConfig video;
    OutputConfig output;
    LatencyConfig latency;
    PerformanceConfig performance;
    LoggingConfig logging;

    static AppConfig load(const std::string& config_path) {
        AppConfig config;
        
        if (!std::filesystem::exists(config_path)) {
            throw std::runtime_error("Config file not found: " + config_path);
        }

        std::ifstream file(config_path);
        if (!file.is_open()) {
            throw std::runtime_error("Cannot open config file: " + config_path);
        }

        nlohmann::json j;
        file >> j;

        // Video capture settings
        if (j.contains("video_capture")) {
            auto& vc = j["video_capture"];
            if (vc.contains("device")) config.video.device = vc["device"];
            if (vc.contains("width")) config.video.width = vc["width"];
            if (vc.contains("height")) config.video.height = vc["height"];
            if (vc.contains("framerate")) config.video.framerate = vc["framerate"];
            if (vc.contains("format")) config.video.format = vc["format"];
            if (vc.contains("buffer_count")) config.video.buffer_count = vc["buffer_count"];
        }

        // Output settings
        if (j.contains("output")) {
            auto& out = j["output"];
            if (out.contains("directory")) config.output.directory = out["directory"];
            if (out.contains("filename_prefix")) config.output.filename_prefix = out["filename_prefix"];
            if (out.contains("format")) config.output.format = out["format"];
            if (out.contains("encoder")) config.output.encoder = out["encoder"];
            if (out.contains("bitrate")) config.output.bitrate = out["bitrate"];
            if (out.contains("max_file_duration_seconds")) config.output.max_file_duration_seconds = out["max_file_duration_seconds"];
            if (out.contains("create_directory_if_missing")) config.output.create_directory_if_missing = out["create_directory_if_missing"];
            if (out.contains("min_free_space_mb")) config.output.min_free_space_mb = out["min_free_space_mb"];
        }

        // Latency settings
        if (j.contains("latency")) {
            auto& lat = j["latency"];
            if (lat.contains("measure_interval_frames")) config.latency.measure_interval_frames = lat["measure_interval_frames"];
            if (lat.contains("log_to_file")) config.latency.log_to_file = lat["log_to_file"];
            if (lat.contains("log_directory")) config.latency.log_directory = lat["log_directory"];
            if (lat.contains("show_overlay")) config.latency.show_overlay = lat["show_overlay"];
        }

        // Performance settings
        if (j.contains("performance")) {
            auto& perf = j["performance"];
            if (perf.contains("use_hardware_acceleration")) config.performance.use_hardware_acceleration = perf["use_hardware_acceleration"];
            if (perf.contains("drop_frames_on_delay")) config.performance.drop_frames_on_delay = perf["drop_frames_on_delay"];
            if (perf.contains("max_latency_ms")) config.performance.max_latency_ms = perf["max_latency_ms"];
            if (perf.contains("queue_size")) config.performance.queue_size = perf["queue_size"];
            if (perf.contains("leaky_queue")) config.performance.leaky_queue = perf["leaky_queue"];
        }

        // Logging settings
        if (j.contains("logging")) {
            auto& log = j["logging"];
            if (log.contains("level")) config.logging.level = log["level"];
            if (log.contains("log_directory")) config.logging.log_directory = log["log_directory"];
        }

        return config;
    }
};

} // namespace thermal_capture

