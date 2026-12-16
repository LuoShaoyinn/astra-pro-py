#pragma once

#include <cstdint>
#include <string>
#include <vector>

namespace astra_pro {

struct RgbFrame {
    std::vector<uint8_t> data;  // RGB24, size = width * height * 3
    int width = 0;
    int height = 0;
    int64_t timestamp_ns = 0;
};

/// Scan /sys/class/video4linux/video* for a V4L2 capture node matching USB VID:PID.
/// Returns "" if not found.
std::string find_v4l2_device_by_usb_id(const std::string& vendor_hex = "2bc5",
                                       const std::string& product_hex = "0501");

class V4L2RgbCamera {
public:
    V4L2RgbCamera() = default;
    ~V4L2RgbCamera();

    V4L2RgbCamera(const V4L2RgbCamera&) = delete;
    V4L2RgbCamera& operator=(const V4L2RgbCamera&) = delete;

    /// Open V4L2 device. If device_path is empty, auto-detects Astra Pro RGB (2bc5:0501).
    void open(const std::string& device_path = "",
              int width = 640,
              int height = 480,
              int fps = 30);

    void close();
    bool is_open() const { return fd_ >= 0; }

    /// Read one RGB24 frame. Returns false on timeout.
    bool read(RgbFrame& out, int timeout_ms = 1000);

    int width() const { return width_; }
    int height() const { return height_; }
    const std::string& device_path() const { return device_path_; }

private:
    struct Buffer {
        void* start = nullptr;
        size_t length = 0;
    };

    int fd_ = -1;
    bool streaming_ = false;
    int width_ = 0;
    int height_ = 0;
    uint32_t pixfmt_ = 0;
    std::string device_path_;
    std::vector<Buffer> buffers_;
};

}  // namespace astra_pro
