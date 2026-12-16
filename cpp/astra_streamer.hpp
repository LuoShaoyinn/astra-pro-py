#pragma once

#include "openni_depth.hpp"
#include "v4l2_rgb.hpp"

#include <atomic>
#include <condition_variable>
#include <cstdint>
#include <mutex>
#include <optional>
#include <string>
#include <thread>

namespace astra_pro {

struct StreamConfig {
    bool enable_rgb = true;
    bool enable_depth = true;
    std::string rgb_device = "";
    std::string depth_uri = "";
    int width = 640;
    int height = 480;
    int fps = 30;
    bool mirror_depth = false;
};

struct StreamFrame {
    std::optional<RgbFrame> rgb;
    std::optional<DepthFrame> depth;
    uint64_t frame_id = 0;
};

class AstraProStreamer {
public:
    explicit AstraProStreamer(StreamConfig cfg = {});
    ~AstraProStreamer();

    AstraProStreamer(const AstraProStreamer&) = delete;
    AstraProStreamer& operator=(const AstraProStreamer&) = delete;

    void start();
    void stop();
    bool is_running() const { return running_.load(); }

    /// Wait for the next new frame (up to timeout_ms). Returns nullopt on timeout or stop.
    std::optional<StreamFrame> read(int timeout_ms = 1000);

    /// Return the most recently captured frame without blocking.
    std::optional<StreamFrame> latest();

    const StreamConfig& config() const { return cfg_; }

private:
    void rgb_loop();
    void depth_loop();

    StreamConfig cfg_;
    V4L2RgbCamera rgb_cam_;
    OpenNIDepthCamera depth_cam_;

    std::atomic<bool> running_{false};
    std::thread rgb_thread_;
    std::thread depth_thread_;

    std::mutex mu_;
    std::condition_variable cv_;
    std::optional<RgbFrame> latest_rgb_;
    std::optional<DepthFrame> latest_depth_;
    uint64_t seq_ = 0;
    uint64_t last_read_seq_ = 0;
    std::string last_error_;
};

}  // namespace astra_pro
