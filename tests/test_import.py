import pytest

import astra_pro


def test_exports_and_device_queries():
    # Should succeed even when no Astra Pro is physically attached
    rgb = astra_pro.find_rgb_device()
    assert isinstance(rgb, str)

    depth_devs = astra_pro.list_depth_devices()
    assert isinstance(depth_devs, list)


def test_invalid_config_raises():
    with pytest.raises(ValueError):
        astra_pro.AstraPro(enable_rgb=False, enable_depth=False)

    with pytest.raises(ValueError):
        astra_pro.AstraPro(output="invalid")  # type: ignore[arg-type]
