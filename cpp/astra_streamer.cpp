#include "astra_streamer.hpp"

#include <chrono>
#include <stdexcept>

namespace astra_pro {

AstraProStreamer::AstraProStreamer(StreamConfig cfg) : cfg_(std::move(cfg)) {
    if (!cfg_.enable_rgb && !cfg_.enable_depth) {
        throw std::invalid_argument("At least one of enable_rgb or enable_depth must be true");
    }
}

AstraProStreamer::~AstraProStreamer() {
    stop();
}

void AstraProStreamer::start() {
    if (running_.load()) return;

    {
        std::lock_guard<std::mutex> lock(mu_);
        latest_rgb_.reset();
        latest_depth_.reset();
        seq_ = 0;
        last_read_seq_ = 0;
        last_error_.clear();
    }

    try {
        if (cfg_.enable_rgb) {
            rgb_cam_.open(cfg_.rgb_device, cfg_.width, cfg_.height, cfg_.fps);
        }
        if (cfg_.enable_depth) {
            depth_cam_.open(cfg_.depth_uri, cfg_.width, cfg_.height, cfg_.fps, cfg_.mirror_depth);
        }
    } catch (...) {
        rgb_cam_.close();
        depth_cam_.close();
        throw;
    }

    running_.store(true);
    if (cfg_.enable_rgb) {
        rgb_thread_ = std::thread(&AstraProStreamer::rgb_loop, this);
    }
    if (cfg_.enable_depth) {
        depth_thread_ = std::thread(&AstraProStreamer::depth_loop, this);
    }
}

void AstraProStreamer::stop() {
    if (!running_.exchange(false)) {
        rgb_cam_.close();
        depth_cam_.close();
        return;
    }

    cv_.notify_all();

    if (rgb_thread_.joinable()) rgb_thread_.join();
    if (depth_thread_.joinable()) depth_thread_.join();

    rgb_cam_.close();
    depth_cam_.close();
}

void AstraProStreamer::rgb_loop() {
    RgbFrame frame;
    while (running_.load()) {
        try {
            if (rgb_cam_.read(frame, 200)) {
                std::lock_guard<std::mutex> lock(mu_);
                latest_rgb_ = frame;
                ++seq_;
                cv_.notify_all();
            }
        } catch (const std::exception& e) {
            std::lock_guard<std::mutex> lock(mu_);
            last_error_ = std::string("RGB thread error: ") + e.what();
            cv_.notify_all();
            break;
        }
    }
}

void AstraProStreamer::depth_loop() {
    DepthFrame frame;
    while (running_.load()) {
        try {
            if (depth_cam_.read(frame, 200)) {
                std::lock_guard<std::mutex> lock(mu_);
                latest_depth_ = frame;
                ++seq_;
                cv_.notify_all();
            }
        } catch (const std::exception& e) {
            std::lock_guard<std::mutex> lock(mu_);
            last_error_ = std::string("Depth thread error: ") + e.what();
            cv_.notify_all();
            break;
        }
    }
}

std::optional<StreamFrame> AstraProStreamer::read(int timeout_ms) {
    std::unique_lock<std::mutex> lock(mu_);
    auto pred = [&]() {
        if (!running_.load()) return true;
        if (!last_error_.empty()) return true;
        if (seq_ <= last_read_seq_) return false;
        if (cfg_.enable_rgb && !latest_rgb_.has_value()) return false;
        if (cfg_.enable_depth && !latest_depth_.has_value()) return false;
        return true;
    };

    if (!cv_.wait_for(lock, std::chrono::milliseconds(timeout_ms), pred)) {
        return std::nullopt;
    }
    if (!last_error_.empty()) {
        throw std::runtime_error(last_error_);
    }
    if (!running_.load() && seq_ <= last_read_seq_) {
        return std::nullopt;
    }

    last_read_seq_ = seq_;
    StreamFrame out;
    out.rgb = latest_rgb_;
    out.depth = latest_depth_;
    out.frame_id = seq_;
    return out;
}

std::optional<StreamFrame> AstraProStreamer::latest() {
    std::lock_guard<std::mutex> lock(mu_);
    if (!last_error_.empty()) {
        throw std::runtime_error(last_error_);
    }
    if (seq_ == 0) return std::nullopt;
    StreamFrame out;
    out.rgb = latest_rgb_;
    out.depth = latest_depth_;
    out.frame_id = seq_;
    return out;
}

}  // namespace astra_pro
