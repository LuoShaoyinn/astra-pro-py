#include "astra_streamer.hpp"

#include <pybind11/numpy.h>
#include <pybind11/pybind11.h>
#include <pybind11/stl.h>

#include <cstring>

namespace py = pybind11;

namespace {

py::object frame_to_py_dict(const astra_pro::StreamFrame& f) {
    py::dict d;
    d["frame_id"] = f.frame_id;

    if (f.rgb.has_value()) {
        const auto& r = *f.rgb;
        py::array_t<uint8_t> arr({r.height, r.width, 3});
        std::memcpy(arr.mutable_data(), r.data.data(), r.data.size());
        d["rgb"] = std::move(arr);
        d["rgb_timestamp_ns"] = r.timestamp_ns;
    } else {
        d["rgb"] = py::none();
        d["rgb_timestamp_ns"] = 0;
    }

    if (f.depth.has_value()) {
        const auto& dp = *f.depth;
        py::array_t<uint16_t> arr({dp.height, dp.width});
        std::memcpy(arr.mutable_data(), dp.data.data(), dp.data.size() * sizeof(uint16_t));
        d["depth"] = std::move(arr);
        d["depth_timestamp_ns"] = dp.timestamp_ns;
    } else {
        d["depth"] = py::none();
        d["depth_timestamp_ns"] = 0;
    }

    return d;
}

}  // namespace

PYBIND11_MODULE(_core, m) {
    m.doc() = "C++ (OpenNI2 + V4L2) backend for Orbbec Astra Pro";

    py::class_<astra_pro::DepthDeviceInfo>(m, "DepthDeviceInfo")
        .def_readonly("uri", &astra_pro::DepthDeviceInfo::uri)
        .def_readonly("vendor", &astra_pro::DepthDeviceInfo::vendor)
        .def_readonly("name", &astra_pro::DepthDeviceInfo::name)
        .def_readonly("usb_vendor_id", &astra_pro::DepthDeviceInfo::usb_vendor_id)
        .def_readonly("usb_product_id", &astra_pro::DepthDeviceInfo::usb_product_id)
        .def("__repr__", [](const astra_pro::DepthDeviceInfo& info) {
            return "<DepthDeviceInfo name='" + info.name + "' uri='" + info.uri + "'>";
        });

    m.def("find_rgb_device",
          &astra_pro::find_v4l2_device_by_usb_id,
          py::arg("vendor_hex") = "2bc5",
          py::arg("product_hex") = "0501",
          "Find V4L2 /dev/video* device path matching USB VID:PID.");

    m.def("list_depth_devices",
          &astra_pro::list_openni_devices,
          "Enumerate connected OpenNI2 depth devices.");

    py::class_<astra_pro::AstraProStreamer>(m, "AstraProStreamer")
        .def(py::init([](bool enable_rgb,
                         bool enable_depth,
                         const std::string& rgb_device,
                         const std::string& depth_uri,
                         int width,
                         int height,
                         int fps,
                         bool mirror_depth) {
                 astra_pro::StreamConfig cfg;
                 cfg.enable_rgb = enable_rgb;
                 cfg.enable_depth = enable_depth;
                 cfg.rgb_device = rgb_device;
                 cfg.depth_uri = depth_uri;
                 cfg.width = width;
                 cfg.height = height;
                 cfg.fps = fps;
                 cfg.mirror_depth = mirror_depth;
                 return std::make_unique<astra_pro::AstraProStreamer>(cfg);
             }),
             py::arg("enable_rgb") = true,
             py::arg("enable_depth") = true,
             py::arg("rgb_device") = "",
             py::arg("depth_uri") = "",
             py::arg("width") = 640,
             py::arg("height") = 480,
             py::arg("fps") = 30,
             py::arg("mirror_depth") = false)
        .def("start", [](astra_pro::AstraProStreamer& self) {
            py::gil_scoped_release release;
            self.start();
        })
        .def("stop", [](astra_pro::AstraProStreamer& self) {
            py::gil_scoped_release release;
            self.stop();
        })
        .def("is_running", &astra_pro::AstraProStreamer::is_running)
        .def("read",
             [](astra_pro::AstraProStreamer& self, int timeout_ms) -> py::object {
                 std::optional<astra_pro::StreamFrame> f;
                 {
                     py::gil_scoped_release release;
                     f = self.read(timeout_ms);
                 }
                 if (!f.has_value()) return py::none();
                 return frame_to_py_dict(*f);
             },
             py::arg("timeout_ms") = 1000)
        .def("latest", [](astra_pro::AstraProStreamer& self) -> py::object {
            auto f = self.latest();
            if (!f.has_value()) return py::none();
            return frame_to_py_dict(*f);
        });
}
