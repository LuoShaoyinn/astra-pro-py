"""Pure C++ (pybind11) RGB-D streamer for Orbbec Astra Pro."""

from __future__ import annotations

import os
from pathlib import Path

# Point OpenNI2 to the bundled libOpenNI2.so + OpenNI2/Drivers directory
_PKG_DIR = str(Path(__file__).resolve().parent)
os.environ.setdefault("OPENNI2_REDIST", _PKG_DIR)

from . import _core  # noqa: E402
from .camera import AstraPro, Frame  # noqa: E402

find_rgb_device = _core.find_rgb_device
list_depth_devices = _core.list_depth_devices
DepthDeviceInfo = _core.DepthDeviceInfo

__all__ = [
    "AstraPro",
    "DepthDeviceInfo",
    "Frame",
    "find_rgb_device",
    "list_depth_devices",
]
