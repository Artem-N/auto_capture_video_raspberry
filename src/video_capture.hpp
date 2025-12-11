#pragma once

#include <gst/gst.h>
#include <string>
#include <memory>
#include <atomic>
#include <thread>
#include <functional>

#include "config.hpp"
#include "latency_tracker.hpp"
#include "logger.hpp"

namespace thermal_capture {

class VideoCapture {
public:
    using FrameCallback = std::function<void(GstSample*, LatencyTracker::TimePoint)>;

    VideoCapture(const AppConfig& config);
    ~VideoCapture();

    bool initialize();
    bool start();
    void stop();
    bool isRunning() const { return running_.load(); }
    
    LatencyTracker& getLatencyTracker() { return latency_tracker_; }
    
    // Disk space management
    uint64_t getFreeDiskSpaceMB();
    bool hasSufficientDiskSpace();
    
    void setNewSampleCallback(FrameCallback callback) { 
        frame_callback_ = callback; 
    }

private:
    std::string buildPipelineString();
    std::string getEncoderElement();
    std::string getMuxerElement();
    std::string getMuxerName();
    std::string generateOutputFilename();
    
    static GstFlowReturn onNewSample(GstElement* sink, gpointer user_data);
    static gboolean onBusMessage(GstBus* bus, GstMessage* msg, gpointer user_data);
    
    void mainLoop();
    bool createOutputDirectory();

    AppConfig config_;
    LatencyTracker latency_tracker_;
    
    GstElement* pipeline_ = nullptr;
    GstElement* appsink_ = nullptr;
    GMainLoop* main_loop_ = nullptr;
    
    std::atomic<bool> running_{false};
    std::thread main_thread_;
    
    FrameCallback frame_callback_;
    
    uint64_t file_index_ = 0;
    std::chrono::steady_clock::time_point file_start_time_;
};

} // namespace thermal_capture

