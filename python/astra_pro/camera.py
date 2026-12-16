from __future__ import annotations

from dataclasses import dataclass
from typing import Any, Iterator, Literal

import numpy as np

from . import _core

OutputFormat = Literal["numpy", "torch"]


@dataclass(slots=True)
class Frame:
    """Single RGB-D frame pushed from the C++ capture threads."""

    rgb: Any | None  # np.ndarray uint8 (H, W, 3) or torch.Tensor
    depth: Any | None  # np.ndarray uint16 (H, W) in mm or torch.Tensor
    rgb_timestamp_ns: int
    depth_timestamp_ns: int
    frame_id: int


def _to_torch(arr: np.ndarray, device: str | None = None) -> Any:
    import torch

    try:
        tensor = torch.from_numpy(arr)
    except TypeError:
        # Older PyTorch builds without uint16 support
        tensor = torch.from_numpy(arr.astype(np.int32))
    if device is not None:
        tensor = tensor.to(device, non_blocking=True)
    return tensor


class AstraPro:
    """High-level RGB-D streamer for Orbbec Astra Pro (2bc5:0403 + 2bc5:0501).

    Capture runs in background C++ threads without holding the Python GIL.
    Frames are returned as NumPy arrays or zero-copy CPU PyTorch tensors.
    """

    def __init__(
        self,
        *,
        enable_rgb: bool = True,
        enable_depth: bool = True,
        rgb_device: str = "",
        depth_uri: str = "",
        width: int = 640,
        height: int = 480,
        fps: int = 30,
        mirror_depth: bool = False,
        output: OutputFormat = "numpy",
        torch_device: str | None = None,
    ) -> None:
        if output not in ("numpy", "torch"):
            raise ValueError(f"output must be 'numpy' or 'torch', got {output!r}")
        self._output = output
        self._torch_device = torch_device
        self._streamer = _core.AstraProStreamer(
            enable_rgb=enable_rgb,
            enable_depth=enable_depth,
            rgb_device=rgb_device,
            depth_uri=depth_uri,
            width=width,
            height=height,
            fps=fps,
            mirror_depth=mirror_depth,
        )

    def start(self) -> None:
        self._streamer.start()

    def stop(self) -> None:
        self._streamer.stop()

    @property
    def is_running(self) -> bool:
        return bool(self._streamer.is_running())

    def _wrap(self, raw: dict[str, Any] | None) -> Frame | None:
        if raw is None:
            return None
        rgb = raw["rgb"]
        depth = raw["depth"]
        if self._output == "torch":
            if rgb is not None:
                rgb = _to_torch(rgb, self._torch_device)
            if depth is not None:
                depth = _to_torch(depth, self._torch_device)
        return Frame(
            rgb=rgb,
            depth=depth,
            rgb_timestamp_ns=int(raw["rgb_timestamp_ns"]),
            depth_timestamp_ns=int(raw["depth_timestamp_ns"]),
            frame_id=int(raw["frame_id"]),
        )

    def read(self, timeout_ms: int = 1000) -> Frame | None:
        """Wait for the next new frame (blocks without holding the GIL)."""
        return self._wrap(self._streamer.read(timeout_ms))

    def latest(self) -> Frame | None:
        """Return the most recently captured frame without blocking."""
        return self._wrap(self._streamer.latest())

    def stream(self, timeout_ms: int = 1000) -> Iterator[Frame]:
        """Yield frames continuously while the streamer is running."""
        while self.is_running:
            frame = self.read(timeout_ms=timeout_ms)
            if frame is not None:
                yield frame

    def __enter__(self) -> AstraPro:
        self.start()
        return self

    def __exit__(self, exc_type: Any, exc: Any, tb: Any) -> None:
        self.stop()
