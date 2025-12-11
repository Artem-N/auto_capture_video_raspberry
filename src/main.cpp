#include <iostream>
#include <csignal>
#include <atomic>
#include <thread>
#include <chrono>

#include "config.hpp"
#include "video_capture.hpp"
#include "logger.hpp"

std::atomic<bool> g_running{true};
thermal_capture::VideoCapture* g_capture = nullptr;

void signalHandler(int signal) {
    if (signal == SIGINT || signal == SIGTERM) {
        LOG_INFO("Received shutdown signal");
        g_running.store(false);
        if (g_capture) {
            g_capture->stop();
        }
    }
}

void printUsage(const char* program) {
    std::cout << "Thermal Camera Video Capture for Raspberry Pi 5\n"
              << "================================================\n\n"
              << "Usage: " << program << " [options]\n\n"
              << "Options:\n"
              << "  -c, --config <path>    Path to config file (default: config/capture_config.json)\n"
              << "  -d, --device <dev>     Video device (overrides config)\n"
              << "  -o, --output <dir>     Output directory (overrides config)\n"
              << "  -h, --help             Show this help message\n"
              << "  -v, --version          Show version\n"
              << "\nExample:\n"
              << "  " << program << " -c /etc/thermal_capture/config.json\n"
              << "  " << program << " -d /dev/video0 -o /tmp/recordings\n"
              << std::endl;
}

int main(int argc, char* argv[]) {
    std::string config_path = "config/capture_config.json";
    std::string device_override;
    std::string output_override;
    
    // Parse command line arguments
    for (int i = 1; i < argc; ++i) {
        std::string arg = argv[i];
        
        if (arg == "-h" || arg == "--help") {
            printUsage(argv[0]);
            return 0;
        }
        else if (arg == "-v" || arg == "--version") {
            std::cout << "thermal_capture version 1.0.0\n";
            return 0;
        }
        else if ((arg == "-c" || arg == "--config") && i + 1 < argc) {
            config_path = argv[++i];
        }
        else if ((arg == "-d" || arg == "--device") && i + 1 < argc) {
            device_override = argv[++i];
        }
        else if ((arg == "-o" || arg == "--output") && i + 1 < argc) {
            output_override = argv[++i];
        }
        else {
            std::cerr << "Unknown option: " << arg << "\n";
            printUsage(argv[0]);
            return 1;
        }
    }
    
    // Load configuration
    thermal_capture::AppConfig config;
    try {
        config = thermal_capture::AppConfig::load(config_path);
    } catch (const std::exception& e) {
        std::cerr << "Error loading config: " << e.what() << "\n";
        std::cerr << "Using default configuration...\n";
    }
    
    // Apply command line overrides
    if (!device_override.empty()) {
        config.video.device = device_override;
    }
    if (!output_override.empty()) {
        config.output.directory = output_override;
    }
    
    // Initialize logger
    thermal_capture::Logger::instance().init(config.logging.log_directory, config.logging.level);
    
    LOG_INFO("===========================================");
    LOG_INFO("  Thermal Camera Capture - Raspberry Pi 5  ");
    LOG_INFO("===========================================");
    LOG_INFO("Config file: " + config_path);
    LOG_INFO("Video device: " + config.video.device);
    LOG_INFO("Resolution: " + std::to_string(config.video.width) + "x" + 
             std::to_string(config.video.height) + "@" + 
             std::to_string(config.video.framerate) + "fps");
    LOG_INFO("Output directory: " + config.output.directory);
    LOG_INFO("Encoder: " + config.output.encoder + 
             (config.performance.use_hardware_acceleration ? " (HW)" : " (SW)"));
    
    // Setup signal handlers
    std::signal(SIGINT, signalHandler);
    std::signal(SIGTERM, signalHandler);
    
    // Create and initialize capture
    thermal_capture::VideoCapture capture(config);
    g_capture = &capture;
    
    if (!capture.initialize()) {
        LOG_ERROR("Failed to initialize video capture");
        return 1;
    }
    
    if (!capture.start()) {
        LOG_ERROR("Failed to start video capture");
        return 1;
    }
    
    LOG_INFO("Capture running. Press Ctrl+C to stop.");
    LOG_INFO("Free disk space: " + std::to_string(capture.getFreeDiskSpaceMB()) + " MB");
    
    // Main status loop
    int stats_interval_sec = 5;
    int disk_check_interval_sec = 30;  // Check disk space every 30 seconds
    auto last_stats_time = std::chrono::steady_clock::now();
    auto last_disk_check_time = last_stats_time;
    
    while (g_running.load() && capture.isRunning()) {
        std::this_thread::sleep_for(std::chrono::milliseconds(100));
        
        auto now = std::chrono::steady_clock::now();
        
        // Print periodic stats
        auto stats_elapsed = std::chrono::duration_cast<std::chrono::seconds>(now - last_stats_time);
        if (stats_elapsed.count() >= stats_interval_sec) {
            LOG_INFO("Stats: " + capture.getLatencyTracker().getStatsString());
            last_stats_time = now;
        }
        
        // Check disk space periodically
        auto disk_elapsed = std::chrono::duration_cast<std::chrono::seconds>(now - last_disk_check_time);
        if (disk_elapsed.count() >= disk_check_interval_sec) {
            uint64_t free_mb = capture.getFreeDiskSpaceMB();
            LOG_INFO("Free disk space: " + std::to_string(free_mb) + " MB");
            
            if (!capture.hasSufficientDiskSpace()) {
                LOG_ERROR("Stopping due to low disk space!");
                g_running.store(false);
                break;
            }
            last_disk_check_time = now;
        }
    }
    
    capture.stop();
    g_capture = nullptr;
    
    LOG_INFO("Application terminated");
    return 0;
}

