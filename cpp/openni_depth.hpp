#pragma once

#include <cstdint>
#include <memory>
#include <string>
#include <vector>

namespace astra_pro {

struct DepthFrame {
    std::vector<uint16_t> data;  // Depth in millimeters, size = width * height
    int width = 0;
    int height = 0;
    int64_t timestamp_ns = 0;
};

struct DepthDeviceInfo {
    std::string uri;
    std::string vendor;
    std::string name;
    uint16_t usb_vendor_id = 0;
    uint16_t usb_product_id = 0;
};

std::vector<DepthDeviceInfo> list_openni_devices();

class OpenNIDepthCamera {
public:
    OpenNIDepthCamera();
    ~OpenNIDepthCamera();

    OpenNIDepthCamera(const OpenNIDepthCamera&) = delete;
    OpenNIDepthCamera& operator=(const OpenNIDepthCamera&) = delete;

    void open(const std::string& uri = "",
              int width = 640,
              int height = 480,
              int fps = 30,
              bool mirror = false);

    void close();
    bool is_open() const;

    /// Read one depth frame (uint16 millimeters). Returns false on timeout.
    bool read(DepthFrame& out, int timeout_ms = 1000);

    int width() const { return width_; }
    int height() const { return height_; }

private:
    struct Impl;
    std::unique_ptr<Impl> impl_;
    int width_ = 0;
    int height_ = 0;
};

}  // namespace astra_pro
