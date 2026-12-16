#include "v4l2_rgb.hpp"

#include <algorithm>
#include <cerrno>
#include <chrono>
#include <cstring>
#include <dirent.h>
#include <fcntl.h>
#include <fstream>
#include <linux/videodev2.h>
#include <poll.h>
#include <sstream>
#include <stdexcept>
#include <sys/ioctl.h>
#include <sys/mman.h>
#include <unistd.h>

namespace astra_pro {

namespace {

int xioctl(int fd, unsigned long request, void* arg) {
    int r;
    do {
        r = ioctl(fd, request, arg);
    } while (r == -1 && errno == EINTR);
    return r;
}

std::string read_trimmed_file(const std::string& path) {
    std::ifstream ifs(path);
    if (!ifs.is_open()) return "";
    std::string val;
    std::getline(ifs, val);
    while (!val.empty() && (val.back() == '\n' || val.back() == '\r' || val.back() == ' ')) {
        val.pop_back();
    }
    return val;
}

std::string to_lower(std::string s) {
    std::transform(s.begin(), s.end(), s.begin(), [](unsigned char c) {
        return static_cast<char>(std::tolower(c));
    });
    return s;
}

int64_t steady_now_ns() {
    return std::chrono::duration_cast<std::chrono::nanoseconds>(
               std::chrono::steady_clock::now().time_since_epoch())
        .count();
}

inline uint8_t clamp_u8(int v) {
    return static_cast<uint8_t>(v < 0 ? 0 : (v > 255 ? 255 : v));
}

void yuyv_to_rgb24(const uint8_t* yuyv, uint8_t* rgb, int width, int height) {
    const int num_pixels = width * height;
    for (int i = 0, j = 0; i < num_pixels * 2; i += 4, j += 6) {
        const int y0 = yuyv[i + 0];
        const int u  = yuyv[i + 1] - 128;
        const int y1 = yuyv[i + 2];
        const int v  = yuyv[i + 3] - 128;

        const int r_off = (359 * v) >> 8;
        const int g_off = (-88 * u - 183 * v) >> 8;
        const int b_off = (454 * u) >> 8;

        rgb[j + 0] = clamp_u8(y0 + r_off);
        rgb[j + 1] = clamp_u8(y0 + g_off);
        rgb[j + 2] = clamp_u8(y0 + b_off);

        rgb[j + 3] = clamp_u8(y1 + r_off);
        rgb[j + 4] = clamp_u8(y1 + g_off);
        rgb[j + 5] = clamp_u8(y1 + b_off);
    }
}

bool is_capture_node(const std::string& dev_path) {
    int fd = ::open(dev_path.c_str(), O_RDWR | O_NONBLOCK);
    if (fd < 0) return false;
    v4l2_capability cap{};
    bool ok = false;
    if (xioctl(fd, VIDIOC_QUERYCAP, &cap) == 0) {
        uint32_t caps = (cap.capabilities & V4L2_CAP_DEVICE_CAPS)
                            ? cap.device_caps
                            : cap.capabilities;
        ok = (caps & V4L2_CAP_VIDEO_CAPTURE) != 0;
    }
    ::close(fd);
    return ok;
}

}  // namespace

std::string find_v4l2_device_by_usb_id(const std::string& vendor_hex,
                                       const std::string& product_hex) {
    const std::string target_vid = to_lower(vendor_hex);
    const std::string target_pid = to_lower(product_hex);

    DIR* dir = opendir("/sys/class/video4linux");
    if (!dir) return "";

    std::vector<std::string> names;
    while (struct dirent* ent = readdir(dir)) {
        std::string name(ent->d_name);
        if (name.rfind("video", 0) == 0) {
            names.push_back(name);
        }
    }
    closedir(dir);

    std::sort(names.begin(), names.end());

    for (const auto& name : names) {
        const std::string base = "/sys/class/video4linux/" + name + "/device";
        // USB device attributes may be 1 or 2 levels up from the video interface
        const std::vector<std::string> prefixes = {base + "/..", base + "/../.."};
        for (const auto& p : prefixes) {
            const std::string vid = to_lower(read_trimmed_file(p + "/idVendor"));
            const std::string pid = to_lower(read_trimmed_file(p + "/idProduct"));
            if (vid == target_vid && pid == target_pid) {
                const std::string dev = "/dev/" + name;
                if (is_capture_node(dev)) {
                    return dev;
                }
            }
        }
    }
    return "";
}

V4L2RgbCamera::~V4L2RgbCamera() {
    close();
}

void V4L2RgbCamera::open(const std::string& device_path, int width, int height, int fps) {
    close();

    device_path_ = device_path.empty() ? find_v4l2_device_by_usb_id() : device_path;
    if (device_path_.empty()) {
        throw std::runtime_error(
            "No V4L2 RGB device found for Orbbec Astra Pro (2bc5:0501). "
            "Check that uvcvideo is loaded and /dev/video* exists.");
    }

    fd_ = ::open(device_path_.c_str(), O_RDWR | O_NONBLOCK);
    if (fd_ < 0) {
        throw std::runtime_error("Failed to open V4L2 device " + device_path_ + ": " +
                                 std::strerror(errno));
    }

    try {
        v4l2_format fmt{};
        fmt.type = V4L2_BUF_TYPE_VIDEO_CAPTURE;
        fmt.fmt.pix.width = static_cast<uint32_t>(width);
        fmt.fmt.pix.height = static_cast<uint32_t>(height);
        fmt.fmt.pix.pixelformat = V4L2_PIX_FMT_YUYV;
        fmt.fmt.pix.field = V4L2_FIELD_NONE;

        if (xioctl(fd_, VIDIOC_S_FMT, &fmt) < 0) {
            throw std::runtime_error("VIDIOC_S_FMT failed on " + device_path_ + ": " +
                                     std::strerror(errno));
        }

        width_ = static_cast<int>(fmt.fmt.pix.width);
        height_ = static_cast<int>(fmt.fmt.pix.height);
        pixfmt_ = fmt.fmt.pix.pixelformat;

        if (pixfmt_ != V4L2_PIX_FMT_YUYV && pixfmt_ != V4L2_PIX_FMT_RGB24) {
            throw std::runtime_error("Unsupported V4L2 pixel format negotiated on " + device_path_);
        }

        v4l2_streamparm parm{};
        parm.type = V4L2_BUF_TYPE_VIDEO_CAPTURE;
        parm.parm.capture.timeperframe.numerator = 1;
        parm.parm.capture.timeperframe.denominator = static_cast<uint32_t>(fps);
        xioctl(fd_, VIDIOC_S_PARM, &parm);  // best-effort

        v4l2_requestbuffers req{};
        req.count = 4;
        req.type = V4L2_BUF_TYPE_VIDEO_CAPTURE;
        req.memory = V4L2_MEMORY_MMAP;
        if (xioctl(fd_, VIDIOC_REQBUFS, &req) < 0 || req.count < 2) {
            throw std::runtime_error("VIDIOC_REQBUFS failed on " + device_path_);
        }

        buffers_.resize(req.count);
        for (uint32_t i = 0; i < req.count; ++i) {
            v4l2_buffer buf{};
            buf.type = V4L2_BUF_TYPE_VIDEO_CAPTURE;
            buf.memory = V4L2_MEMORY_MMAP;
            buf.index = i;
            if (xioctl(fd_, VIDIOC_QUERYBUF, &buf) < 0) {
                throw std::runtime_error("VIDIOC_QUERYBUF failed");
            }
            void* ptr = mmap(nullptr, buf.length, PROT_READ | PROT_WRITE, MAP_SHARED, fd_, buf.m.offset);
            if (ptr == MAP_FAILED) {
                throw std::runtime_error("mmap failed for V4L2 buffer");
            }
            buffers_[i] = {ptr, buf.length};
            if (xioctl(fd_, VIDIOC_QBUF, &buf) < 0) {
                throw std::runtime_error("VIDIOC_QBUF failed");
            }
        }

        v4l2_buf_type type = V4L2_BUF_TYPE_VIDEO_CAPTURE;
        if (xioctl(fd_, VIDIOC_STREAMON, &type) < 0) {
            throw std::runtime_error("VIDIOC_STREAMON failed: " + std::string(std::strerror(errno)));
        }
        streaming_ = true;
    } catch (...) {
        close();
        throw;
    }
}

void V4L2RgbCamera::close() {
    if (fd_ >= 0) {
        if (streaming_) {
            v4l2_buf_type type = V4L2_BUF_TYPE_VIDEO_CAPTURE;
            xioctl(fd_, VIDIOC_STREAMOFF, &type);
            streaming_ = false;
        }
        for (auto& b : buffers_) {
            if (b.start && b.start != MAP_FAILED) {
                munmap(b.start, b.length);
            }
        }
        buffers_.clear();
        ::close(fd_);
        fd_ = -1;
    }
}

bool V4L2RgbCamera::read(RgbFrame& out, int timeout_ms) {
    if (fd_ < 0 || !streaming_) return false;

    pollfd pfd{};
    pfd.fd = fd_;
    pfd.events = POLLIN;
    int ret;
    do {
        ret = ::poll(&pfd, 1, timeout_ms);
    } while (ret < 0 && errno == EINTR);

    if (ret <= 0) return false;

    v4l2_buffer buf{};
    buf.type = V4L2_BUF_TYPE_VIDEO_CAPTURE;
    buf.memory = V4L2_MEMORY_MMAP;
    if (xioctl(fd_, VIDIOC_DQBUF, &buf) < 0) {
        if (errno == EAGAIN) return false;
        throw std::runtime_error("VIDIOC_DQBUF failed: " + std::string(std::strerror(errno)));
    }

    const int64_t ts = steady_now_ns();
    const size_t rgb_bytes = static_cast<size_t>(width_) * static_cast<size_t>(height_) * 3;
    out.data.resize(rgb_bytes);
    out.width = width_;
    out.height = height_;
    out.timestamp_ns = ts;

    const auto* src = static_cast<const uint8_t*>(buffers_[buf.index].start);
    if (pixfmt_ == V4L2_PIX_FMT_YUYV) {
        yuyv_to_rgb24(src, out.data.data(), width_, height_);
    } else if (pixfmt_ == V4L2_PIX_FMT_RGB24) {
        std::memcpy(out.data.data(), src, std::min(rgb_bytes, static_cast<size_t>(buf.bytesused)));
    }

    if (xioctl(fd_, VIDIOC_QBUF, &buf) < 0) {
        throw std::runtime_error("VIDIOC_QBUF failed: " + std::string(std::strerror(errno)));
    }
    return true;
}

}  // namespace astra_pro
