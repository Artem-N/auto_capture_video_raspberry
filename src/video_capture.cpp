#include "video_capture.hpp"
#include <gst/app/gstappsink.h>
#include <filesystem>
#include <chrono>
#include <ctime>
#include <iomanip>
#include <sstream>

namespace thermal_capture {

VideoCapture::VideoCapture(const AppConfig& config)
    : config_(config)
    , latency_tracker_(config.latency.measure_interval_frames,
                       config.latency.log_to_file,
                       config.latency.log_directory)
{
}

VideoCapture::~VideoCapture() {
    stop();
}

bool VideoCapture::createOutputDirectory() {
    if (!config_.output.create_directory_if_missing) {
        return std::filesystem::exists(config_.output.directory);
    }
    
    try {
        if (!std::filesystem::exists(config_.output.directory)) {
            std::filesystem::create_directories(config_.output.directory);
            LOG_INFO("Created output directory: " + config_.output.directory);
        }
        return true;
    } catch (const std::exception& e) {
        LOG_ERROR("Failed to create output directory: " + std::string(e.what()));
        return false;
    }
}

uint64_t VideoCapture::getFreeDiskSpaceMB() {
    try {
        auto space_info = std::filesystem::space(config_.output.directory);
        return space_info.available / (1024 * 1024);  // Convert to MB
    } catch (const std::exception& e) {
        LOG_WARN("Failed to check disk space: " + std::string(e.what()));
        return UINT64_MAX;  // Assume plenty of space if check fails
    }
}

bool VideoCapture::hasSufficientDiskSpace() {
    uint64_t free_mb = getFreeDiskSpaceMB();
    uint64_t min_required = static_cast<uint64_t>(config_.output.min_free_space_mb);
    
    if (free_mb < min_required) {
        LOG_ERROR("Low disk space! Free: " + std::to_string(free_mb) + 
                  "MB, Required: " + std::to_string(min_required) + "MB");
        return false;
    }
    return true;
}

std::string VideoCapture::generateOutputFilename() {
    auto now = std::chrono::system_clock::now();
    auto time_t = std::chrono::system_clock::to_time_t(now);
    
    std::ostringstream oss;
    oss << config_.output.directory << "/"
        << config_.output.filename_prefix << "_"
        << std::put_time(std::localtime(&time_t), "%Y%m%d_%H%M%S")
        << "_" << file_index_++
        << "." << config_.output.format;
    
    return oss.str();
}

std::string VideoCapture::getEncoderElement() {
    const auto& enc = config_.output.encoder;
    const auto& perf = config_.performance;
    
    std::ostringstream oss;
    
    // Check if hardware encoder is available (Raspberry Pi 5 doesn't have v4l2h264enc)
    bool hw_available = false;
    if (perf.use_hardware_acceleration) {
        GstElementFactory* factory = gst_element_factory_find("v4l2h264enc");
        if (factory) {
            hw_available = true;
            gst_object_unref(factory);
            LOG_INFO("Hardware H.264 encoder available");
        } else {
            LOG_WARN("Hardware encoder not available, using software encoding");
        }
    }
    
    if (hw_available && perf.use_hardware_acceleration) {
        // Raspberry Pi 4 and earlier hardware encoder (V4L2)
        if (enc == "h264" || enc == "x264") {
            oss << "v4l2h264enc extra-controls=\"controls,video_bitrate=" 
                << config_.output.bitrate 
                << ",h264_i_frame_period=30"
                << ",video_bitrate_mode=1"
                << "\" ! "
                << "video/x-h264,profile=baseline ! h264parse";
        } else if (enc == "h265" || enc == "x265") {
            GstElementFactory* h265_factory = gst_element_factory_find("v4l2h265enc");
            if (h265_factory) {
                gst_object_unref(h265_factory);
                oss << "v4l2h265enc extra-controls=\"controls,video_bitrate=" 
                    << config_.output.bitrate << "\" ! "
                    << "video/x-h265 ! h265parse";
            } else {
                // Fallback to software
                oss << "x265enc tune=zerolatency speed-preset=ultrafast "
                    << "bitrate=" << (config_.output.bitrate / 1000)
                    << " ! h265parse";
            }
        } else {
            oss << "x264enc tune=zerolatency speed-preset=ultrafast "
                << "key-int-max=30 bframes=0 threads=4 "
                << "bitrate=" << (config_.output.bitrate / 1000)
                << " ! h264parse";
        }
    } else {
        // Software encoding with maximum threading for Raspberry Pi 5
        if (enc == "h264" || enc == "x264") {
            // openh264enc is lighter than x264enc, try it first
            GstElementFactory* openh264 = gst_element_factory_find("openh264enc");
            if (openh264) {
                gst_object_unref(openh264);
                LOG_INFO("Using OpenH264 encoder");
                oss << "openh264enc complexity=low bitrate=" << config_.output.bitrate
                    << " gop-size=30 ! h264parse";
            } else {
                LOG_INFO("Using x264 software encoder");
                oss << "x264enc tune=zerolatency speed-preset=ultrafast "
                    << "key-int-max=30 bframes=0 "
                    << "sliced-threads=true threads=4 "
                    << "bitrate=" << (config_.output.bitrate / 1000)
                    << " ! h264parse";
            }
        } else if (enc == "h265" || enc == "x265") {
            oss << "x265enc tune=zerolatency speed-preset=ultrafast "
                << "key-int-max=30 "
                << "bitrate=" << (config_.output.bitrate / 1000)
                << " ! h265parse";
        } else if (enc == "mjpeg") {
            // MJPEG is inherently low-latency (no inter-frame compression)
            // Best choice for Raspberry Pi 5 without HW encoder
            LOG_INFO("Using MJPEG encoder (lowest latency)");
            oss << "jpegenc quality=85 idct-method=ifast";
        } else {
            oss << "x264enc tune=zerolatency speed-preset=ultrafast "
                << "key-int-max=30 bframes=0 threads=4 "
                << "bitrate=" << (config_.output.bitrate / 1000)
                << " ! h264parse";
        }
    }
    
    return oss.str();
}

std::string VideoCapture::getMuxerElement() {
    const auto& fmt = config_.output.format;
    
    if (fmt == "mkv") {
        // streamable=true and min-index-interval for low-latency streaming
        return "matroskamux streamable=true min-index-interval=100000000";
    } else if (fmt == "mp4") {
        // fragment-duration for streaming-friendly output
        return "mp4mux fragment-duration=500";
    } else if (fmt == "avi") {
        return "avimux";
    } else if (fmt == "ts") {
        // MPEG-TS is inherently streaming-friendly
        return "mpegtsmux";
    }
    
    return "matroskamux streamable=true";
}

std::string VideoCapture::getMuxerName() {
    const auto& fmt = config_.output.format;
    
    if (fmt == "mkv") {
        return "matroskamux";
    } else if (fmt == "mp4") {
        return "mp4mux";
    } else if (fmt == "avi") {
        return "avimux";
    } else if (fmt == "ts") {
        return "mpegtsmux";
    }
    
    return "matroskamux";
}

std::string VideoCapture::buildPipelineString() {
    std::ostringstream pipeline;
    
    // Source element - V4L2 for analog capture card with low-latency settings
    pipeline << "v4l2src device=" << config_.video.device
             << " do-timestamp=true";  // Enable timestamping for latency measurement
    
    pipeline << " ! ";
    
    // Input caps - try to use specified format, but be flexible
    // If format is "auto", let GStreamer negotiate
    if (config_.video.format != "auto" && config_.video.format != "AUTO") {
        pipeline << "video/x-raw"
                 << ",width=" << config_.video.width
                 << ",height=" << config_.video.height;
        
        // Only specify framerate if > 0
        if (config_.video.framerate > 0) {
            pipeline << ",framerate=" << config_.video.framerate << "/1";
        }
        
        pipeline << " ! ";
    }
    
    // videoscale and videorate for format conversion if needed
    pipeline << "videoscale ! videorate ! ";
    
    // Target resolution
    pipeline << "video/x-raw"
             << ",width=" << config_.video.width
             << ",height=" << config_.video.height
             << ",framerate=" << config_.video.framerate << "/1"
             << " ! ";
    
    // Minimal queue after source - just enough for async handoff
    // Small buffer prevents latency buildup while allowing pipeline to flow
    pipeline << "queue"
             << " max-size-buffers=2"      // Minimal buffering
             << " max-size-time=0"
             << " max-size-bytes=0"
             << " leaky=downstream"        // Always drop old frames if slow
             << " ! ";
    
    // Video conversion with multi-threading for parallel processing
    // n-threads=0 means auto-detect CPU cores
    pipeline << "videoconvert n-threads=0 ! ";
    
    // Tee to split stream - one for recording, one for latency measurement
    pipeline << "tee name=t ! ";
    
    // Recording branch with minimal queue
    pipeline << "queue max-size-buffers=1 max-size-time=0 max-size-bytes=0 leaky=downstream ! ";
    pipeline << getEncoderElement() << " ! ";
    
    // Queue after encoder to decouple from muxer/disk I/O
    pipeline << "queue max-size-buffers=30 max-size-time=0 max-size-bytes=0 ! ";
    
    // Use splitmuxsink for automatic file splitting by duration
    // max-size-time is in nanoseconds
    uint64_t max_duration_ns = static_cast<uint64_t>(config_.output.max_file_duration_seconds) * 1000000000ULL;
    
    // Generate session timestamp for unique file naming
    auto now = std::chrono::system_clock::now();
    auto time_t = std::chrono::system_clock::to_time_t(now);
    std::ostringstream session_ts;
    session_ts << std::put_time(std::localtime(&time_t), "%Y%m%d_%H%M%S");
    
    // Location pattern: prefix_YYYYMMDD_HHMMSS_0001.mkv, prefix_YYYYMMDD_HHMMSS_0002.mkv, ...
    pipeline << "splitmuxsink name=splitsink "
             << "location=\"" << config_.output.directory << "/" 
             << config_.output.filename_prefix << "_" << session_ts.str() << "_%04d." << config_.output.format << "\" "
             << "max-size-time=" << max_duration_ns << " "
             << "max-size-bytes=0 "  // No size limit, only time
             << "muxer-factory=" << getMuxerName() << " "
             << "async-finalize=true";
    
    // Latency measurement branch via appsink - minimal buffering
    pipeline << " t. ! queue max-size-buffers=1 leaky=downstream ! "
             << "appsink name=latency_sink emit-signals=true sync=false "
             << "max-buffers=1 drop=true wait-on-eos=false";
    
    std::string pipeline_str = pipeline.str();
    LOG_DEBUG("Pipeline: " + pipeline_str);
    
    return pipeline_str;
}

bool VideoCapture::initialize() {
    LOG_INFO("Initializing video capture...");
    
    if (!createOutputDirectory()) {
        return false;
    }
    
    // Initialize GStreamer
    GError* error = nullptr;
    if (!gst_init_check(nullptr, nullptr, &error)) {
        LOG_ERROR("Failed to initialize GStreamer: " + 
                  std::string(error ? error->message : "unknown error"));
        if (error) g_error_free(error);
        return false;
    }
    
    // Build and parse pipeline
    std::string pipeline_str = buildPipelineString();
    
    error = nullptr;
    pipeline_ = gst_parse_launch(pipeline_str.c_str(), &error);
    
    if (error) {
        LOG_ERROR("Pipeline parse error: " + std::string(error->message));
        g_error_free(error);
        return false;
    }
    
    if (!pipeline_) {
        LOG_ERROR("Failed to create pipeline");
        return false;
    }
    
    // Get appsink for latency measurement
    appsink_ = gst_bin_get_by_name(GST_BIN(pipeline_), "latency_sink");
    if (appsink_) {
        g_signal_connect(appsink_, "new-sample", G_CALLBACK(onNewSample), this);
    }
    
    // Setup bus watch
    GstBus* bus = gst_pipeline_get_bus(GST_PIPELINE(pipeline_));
    gst_bus_add_watch(bus, onBusMessage, this);
    gst_object_unref(bus);
    
    LOG_INFO("Video capture initialized successfully");
    return true;
}

GstFlowReturn VideoCapture::onNewSample(GstElement* sink, gpointer user_data) {
    auto* capture = static_cast<VideoCapture*>(user_data);
    
    // Use proper GStreamer API to pull sample from appsink
    GstSample* sample = gst_app_sink_pull_sample(GST_APP_SINK(sink));
    
    if (sample) {
        GstBuffer* buffer = gst_sample_get_buffer(sample);
        
        if (buffer) {
            // Get capture timestamp from buffer PTS (set by v4l2src with do-timestamp=true)
            GstClockTime pts = GST_BUFFER_PTS(buffer);
            
            if (GST_CLOCK_TIME_IS_VALID(pts)) {
                // Get pipeline clock for current time
                GstClock* clock = gst_pipeline_get_clock(GST_PIPELINE(capture->pipeline_));
                if (clock) {
                    GstClockTime now = gst_clock_get_time(clock);
                    GstClockTime base_time = gst_element_get_base_time(capture->pipeline_);
                    
                    // Calculate actual latency: current_time - (base_time + pts)
                    GstClockTime capture_time_abs = base_time + pts;
                    if (now >= capture_time_abs) {
                        uint64_t latency_ns = now - capture_time_abs;
                        capture->latency_tracker_.recordLatencyNs(latency_ns);
                    }
                    
                    gst_object_unref(clock);
                }
            } else {
                // Fallback: use wall clock if PTS not available
                auto now = LatencyTracker::Clock::now();
                capture->latency_tracker_.markFrameWritten(now);
            }
        }
        
        if (capture->frame_callback_) {
            capture->frame_callback_(sample, LatencyTracker::Clock::now());
        }
        
        gst_sample_unref(sample);
    }
    
    return GST_FLOW_OK;
}

gboolean VideoCapture::onBusMessage(GstBus* bus, GstMessage* msg, gpointer user_data) {
    auto* capture = static_cast<VideoCapture*>(user_data);
    (void)bus;  // unused
    
    switch (GST_MESSAGE_TYPE(msg)) {
        case GST_MESSAGE_ERROR: {
            GError* err = nullptr;
            gchar* debug = nullptr;
            gst_message_parse_error(msg, &err, &debug);
            
            LOG_ERROR("GStreamer error: " + std::string(err->message));
            if (debug) {
                LOG_DEBUG("Debug info: " + std::string(debug));
                g_free(debug);
            }
            g_error_free(err);
            
            // Don't call stop() here - it causes deadlock
            // Just quit main loop, main thread will handle cleanup
            capture->running_.store(false);
            if (capture->main_loop_) {
                g_main_loop_quit(capture->main_loop_);
            }
            break;
        }
        
        case GST_MESSAGE_WARNING: {
            GError* err = nullptr;
            gchar* debug = nullptr;
            gst_message_parse_warning(msg, &err, &debug);
            
            LOG_WARN("GStreamer warning: " + std::string(err->message));
            if (debug) g_free(debug);
            g_error_free(err);
            break;
        }
        
        case GST_MESSAGE_EOS:
            LOG_INFO("End of stream");
            // Don't call stop() here - just quit main loop
            capture->running_.store(false);
            if (capture->main_loop_) {
                g_main_loop_quit(capture->main_loop_);
            }
            break;
            
        case GST_MESSAGE_STATE_CHANGED:
            if (GST_MESSAGE_SRC(msg) == GST_OBJECT(capture->pipeline_)) {
                GstState old_state, new_state, pending_state;
                gst_message_parse_state_changed(msg, &old_state, &new_state, &pending_state);
                LOG_DEBUG("Pipeline state changed: " + 
                         std::string(gst_element_state_get_name(old_state)) + " -> " +
                         std::string(gst_element_state_get_name(new_state)));
            }
            break;
            
        case GST_MESSAGE_LATENCY:
            LOG_DEBUG("Recalculating latency");
            gst_bin_recalculate_latency(GST_BIN(capture->pipeline_));
            break;
            
        case GST_MESSAGE_QOS: {
            // Quality of Service - indicates dropped frames
            guint64 dropped = 0;
            gst_message_parse_qos_stats(msg, nullptr, nullptr, &dropped);
            if (dropped > 0) {
                capture->latency_tracker_.markFrameDropped();
            }
            break;
        }
        
        default:
            break;
    }
    
    return TRUE;
}

void VideoCapture::mainLoop() {
    main_loop_ = g_main_loop_new(nullptr, FALSE);
    g_main_loop_run(main_loop_);
    g_main_loop_unref(main_loop_);
    main_loop_ = nullptr;
}

bool VideoCapture::start() {
    if (running_.load()) {
        LOG_WARN("Capture already running");
        return true;
    }
    
    if (!pipeline_) {
        LOG_ERROR("Pipeline not initialized");
        return false;
    }
    
    LOG_INFO("Starting video capture...");
    
    file_start_time_ = std::chrono::steady_clock::now();
    
    // Configure low-latency mode
    // Set pipeline latency to minimize buffering (in nanoseconds)
    // Target: ~33ms for 30fps, ~16ms for 60fps
    guint64 target_latency_ns = (1000000000ULL / config_.video.framerate) * 2;
    g_object_set(pipeline_, "latency", target_latency_ns, nullptr);
    
    // Start pipeline - first go to PAUSED to preroll
    GstStateChangeReturn ret = gst_element_set_state(pipeline_, GST_STATE_PAUSED);
    if (ret == GST_STATE_CHANGE_FAILURE) {
        LOG_ERROR("Failed to pause pipeline");
        return false;
    }
    
    // Wait for preroll to complete
    ret = gst_element_get_state(pipeline_, nullptr, nullptr, 5 * GST_SECOND);
    if (ret == GST_STATE_CHANGE_FAILURE) {
        LOG_ERROR("Pipeline preroll failed");
        return false;
    }
    
    // Now go to PLAYING
    ret = gst_element_set_state(pipeline_, GST_STATE_PLAYING);
    if (ret == GST_STATE_CHANGE_FAILURE) {
        LOG_ERROR("Failed to start pipeline");
        return false;
    }
    
    running_.store(true);
    
    // Start main loop in separate thread
    main_thread_ = std::thread(&VideoCapture::mainLoop, this);
    
    LOG_INFO("Video capture started with target latency: " + 
             std::to_string(target_latency_ns / 1000000) + "ms");
    return true;
}

void VideoCapture::stop() {
    if (!running_.load()) {
        return;
    }
    
    LOG_INFO("Stopping video capture...");
    
    running_.store(false);
    
    // Stop main loop
    if (main_loop_) {
        g_main_loop_quit(main_loop_);
    }
    
    // Wait for main thread
    if (main_thread_.joinable()) {
        main_thread_.join();
    }
    
    // Release appsink reference (obtained from gst_bin_get_by_name)
    if (appsink_) {
        gst_object_unref(appsink_);
        appsink_ = nullptr;
    }
    
    // Stop pipeline
    if (pipeline_) {
        gst_element_set_state(pipeline_, GST_STATE_NULL);
        gst_object_unref(pipeline_);
        pipeline_ = nullptr;
    }
    
    // Log final stats
    LOG_INFO("Final statistics: " + latency_tracker_.getStatsString());
    
    LOG_INFO("Video capture stopped");
}

} // namespace thermal_capture

