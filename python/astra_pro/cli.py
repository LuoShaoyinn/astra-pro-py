from __future__ import annotations

import argparse
import time

from . import AstraPro, find_rgb_device, list_depth_devices


def main() -> None:
    parser = argparse.ArgumentParser(description="Check Orbbec Astra Pro RGB & Depth streams.")
    parser.add_argument("--frames", type=int, default=30, help="Number of frames to read (0 = list only).")
    parser.add_argument("--no-rgb", action="store_true", help="Disable RGB stream.")
    parser.add_argument("--no-depth", action="store_true", help="Disable Depth stream.")
    parser.add_argument("--width", type=int, default=640)
    parser.add_argument("--height", type=int, default=480)
    parser.add_argument("--fps", type=int, default=30)
    parser.add_argument("--torch", action="store_true", help="Return PyTorch tensors.")
    args = parser.parse_args()

    rgb_dev = find_rgb_device()
    depth_devs = list_depth_devices()
    print(f"RGB V4L2 device (2bc5:0501): {rgb_dev or 'NOT FOUND'}")
    print(f"OpenNI2 depth devices ({len(depth_devs)}):")
    for d in depth_devs:
        print(f"  - {d.name} ({d.vendor}) VID={d.usb_vendor_id:#06x} PID={d.usb_product_id:#06x} URI={d.uri}")

    if args.frames <= 0:
        return

    with AstraPro(
        enable_rgb=not args.no_rgb,
        enable_depth=not args.no_depth,
        width=args.width,
        height=args.height,
        fps=args.fps,
        output="torch" if args.torch else "numpy",
    ) as cam:
        t0 = time.monotonic()
        count = 0
        last_frame = None
        while count < args.frames:
            frame = cam.read(timeout_ms=2000)
            if frame is None:
                print("Timeout waiting for frame")
                break
            last_frame = frame
            count += 1
        dt = max(time.monotonic() - t0, 1e-6)
        print(f"Captured {count} frames in {dt:.2f}s ({count / dt:.1f} FPS)")
        if last_frame is not None:
            if last_frame.rgb is not None:
                print(f"  RGB:   shape={tuple(last_frame.rgb.shape)} dtype={last_frame.rgb.dtype}")
            if last_frame.depth is not None:
                d = last_frame.depth
                print(f"  Depth: shape={tuple(d.shape)} dtype={d.dtype} min={int(d.min())} max={int(d.max())} mm")


if __name__ == "__main__":
    main()
