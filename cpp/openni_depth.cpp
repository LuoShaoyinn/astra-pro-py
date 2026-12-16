#include "openni_depth.hpp"

#include <OpenNI.h>

#include <chrono>
#include <cstring>
#include <mutex>
#include <stdexcept>

namespace astra_pro {

namespace {

std::mutex g_oni_mutex;
int g_oni_refcount = 0;

void oni_acquire() {
    std::lock_guard<std::mutex> lock(g_oni_mutex);
    if (g_oni_refcount == 0) {
        openni::Status rc = openni::OpenNI::initialize();
        if (rc != openni::STATUS_OK) {
            throw std::runtime_error(
                std::string("OpenNI::initialize() failed: ") + openni::OpenNI::getExtendedError());
        }
    }
    ++g_oni_refcount;
}

void oni_release() {
    std::lock_guard<std::mutex> lock(g_oni_mutex);
    if (g_oni_refcount > 0) {
        --g_oni_refcount;
        if (g_oni_refcount == 0) {
            openni::OpenNI::shutdown();
        }
    }
}

int64_t steady_now_ns() {
    return std::chrono::duration_cast<std::chrono::nanoseconds>(
               std::chrono::steady_clock::now().time_since_epoch())
        .count();
}

}  // namespace

std::vector<DepthDeviceInfo> list_openni_devices() {
    oni_acquire();
    std::vector<DepthDeviceInfo> result;
    try {
        openni::Array<openni::DeviceInfo> devices;
        openni::OpenNI::enumerateDevices(&devices);
        result.reserve(devices.getSize());
        for (int i = 0; i < devices.getSize(); ++i) {
            const auto& d = devices[i];
            DepthDeviceInfo info;
            info.uri = d.getUri() ? d.getUri() : "";
            info.vendor = d.getVendor() ? d.getVendor() : "";
            info.name = d.getName() ? d.getName() : "";
            info.usb_vendor_id = d.getUsbVendorId();
            info.usb_product_id = d.getUsbProductId();
            result.push_back(std::move(info));
        }
    } catch (...) {
        oni_release();
        throw;
    }
    oni_release();
    return result;
}

struct OpenNIDepthCamera::Impl {
    openni::Device device;
    openni::VideoStream depth;
    bool initialized = false;
    bool open = false;
};

OpenNIDepthCamera::OpenNIDepthCamera() : impl_(std::make_unique<Impl>()) {}

OpenNIDepthCamera::~OpenNIDepthCamera() {
    close();
}

bool OpenNIDepthCamera::is_open() const {
    return impl_ && impl_->open;
}

void OpenNIDepthCamera::open(const std::string& uri, int width, int height, int fps, bool mirror) {
    close();

    oni_acquire();
    impl_->initialized = true;

    try {
        const char* dev_uri = uri.empty() ? openni::ANY_DEVICE : uri.c_str();
        openni::Status rc = impl_->device.open(dev_uri);
        if (rc != openni::STATUS_OK) {
            throw std::runtime_error(
                std::string("OpenNI Device::open() failed: ") + openni::OpenNI::getExtendedError());
        }

        rc = impl_->depth.create(impl_->device, openni::SENSOR_DEPTH);
        if (rc != openni::STATUS_OK) {
            throw std::runtime_error(
                std::string("OpenNI VideoStream::create(SENSOR_DEPTH) failed: ") +
                openni::OpenNI::getExtendedError());
        }

        openni::VideoMode mode = impl_->depth.getVideoMode();
        mode.setResolution(width, height);
        mode.setFps(fps);
        mode.setPixelFormat(openni::PIXEL_FORMAT_DEPTH_1_MM);
        rc = impl_->depth.setVideoMode(mode);
        if (rc != openni::STATUS_OK) {
            // Fall back to default mode if requested resolution/fps is unsupported
            mode = impl_->depth.getVideoMode();
        }
        width_ = mode.getResolutionX();
        height_ = mode.getResolutionY();

        impl_->depth.setMirroringEnabled(mirror);

        rc = impl_->depth.start();
        if (rc != openni::STATUS_OK) {
            throw std::runtime_error(
                std::string("OpenNI VideoStream::start() failed: ") +
                openni::OpenNI::getExtendedError());
        }
        impl_->open = true;
    } catch (...) {
        close();
        throw;
    }
}

void OpenNIDepthCamera::close() {
    if (!impl_) return;
    if (impl_->depth.isValid()) {
        impl_->depth.stop();
        impl_->depth.destroy();
    }
    if (impl_->device.isValid()) {
        impl_->device.close();
    }
    impl_->open = false;
    if (impl_->initialized) {
        impl_->initialized = false;
        oni_release();
    }
}

bool OpenNIDepthCamera::read(DepthFrame& out, int timeout_ms) {
    if (!impl_ || !impl_->open) return false;

    openni::VideoStream* streams[] = {&impl_->depth};
    int ready_idx = -1;
    openni::Status rc = openni::OpenNI::waitForAnyStream(streams, 1, &ready_idx, timeout_ms);
    if (rc == openni::STATUS_TIME_OUT) {
        return false;
    }
    if (rc != openni::STATUS_OK) {
        throw std::runtime_error(
            std::string("OpenNI waitForAnyStream() failed: ") + openni::OpenNI::getExtendedError());
    }

    openni::VideoFrameRef frame;
    rc = impl_->depth.readFrame(&frame);
    if (rc != openni::STATUS_OK || !frame.isValid()) {
        return false;
    }

    const int64_t ts = steady_now_ns();
    const int w = frame.getWidth();
    const int h = frame.getHeight();
    const size_t count = static_cast<size_t>(w) * static_cast<size_t>(h);

    out.width = w;
    out.height = h;
    out.timestamp_ns = ts;
    out.data.resize(count);
    std::memcpy(out.data.data(), frame.getData(), count * sizeof(uint16_t));
    return true;
}

}  // namespace astra_pro
