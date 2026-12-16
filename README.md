# astra-pro-py

Pure C++ (`pybind11` + OpenNI2 + Linux V4L2) RGB-D streamer for the **Orbbec Astra Pro** (`2bc5:0403` depth + `2bc5:0501` UVC RGB), with **NumPy** and zero-copy **PyTorch** output and **no ROS dependency**.

## Features
- **Zero ROS / Zero OpenCV dependency:** RGB is captured directly via Linux V4L2 (`YUYV → RGB24`), and Depth is captured via Orbbec's official OpenNI2 SDK (`v2.3.0.86`, bundled for both `aarch64` / Jetson and `x86_64`).
- **Threaded C++ capture:** Background C++ threads capture RGB and Depth without holding the Python GIL.
- **NumPy & zero-copy PyTorch:** Returns `uint8 (H, W, 3)` RGB and `uint16 (H, W)` depth (in mm), optionally wrapped as zero-copy PyTorch tensors via `output="torch"`.
- **`git+` installable:** Built via `scikit-build-core` + `pybind11`.

## One-Time Host Setup (Linux / Jetson)
1. Ensure `uvcvideo` kernel module is loaded so `2bc5:0501` appears as `/dev/video*`.
2. Install Orbbec udev rules:
   ```bash
   bash scripts/install_udev.sh
   ```

## Installation
```bash
# With uv
uv add "astra-pro @ git+https://github.com/LuoShaoyinn/astra-pro-py.git"

# Or with pip
pip install "git+https://github.com/LuoShaoyinn/astra-pro-py.git"
```

## Usage
```python
from astra_pro import AstraPro

with AstraPro(width=640, height=480, fps=30, output="numpy") as cam:
    for frame in cam.stream():
        # frame.rgb:   uint8  (480, 640, 3)
        # frame.depth: uint16 (480, 640) in millimeters
        print(frame.frame_id, frame.rgb.shape, frame.depth.shape)
        break
```

For PyTorch tensors (zero-copy CPU, optional `.to("cuda")`):
```python
with AstraPro(output="torch", torch_device="cuda") as cam:
    frame = cam.read()
```

## Quick CLI Check
```bash
astra-pro-check --frames 30
astra-pro-check --frames 0  # list devices only
```
