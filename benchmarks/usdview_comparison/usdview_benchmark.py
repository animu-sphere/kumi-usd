"""Measures usdview as `kumi-usd --benchmark` measures KumiUSD. Runs inside OpenUSD's testusdview, as its test script.

Settings come from the environment: KUMIUSD_BENCHMARK_OUTPUT, _VIEWPORT (<width>x<height>), _FRAMES and _VSYNC (0 or 1).
"""

import json
import os
import time

from pxr import Usd
from pxr.Usdviewq.qt import QtCore, QtGui, QtWidgets

WARMUP = 60
TIMEOUT = 20  # Seconds for one frame.


def setting(name):
    return os.environ["KUMIUSD_BENCHMARK_" + name]


if setting("VSYNC") == "0":
    # testusdview runs this before it creates the application, so every window gets it.
    surface = QtGui.QSurfaceFormat.defaultFormat()
    surface.setSwapInterval(0)
    QtGui.QSurfaceFormat.setDefaultFormat(surface)


def testUsdviewInputFunction(controller):
    view, model = controller._stageView, controller._dataModel
    settings = model.viewSettings
    settings.showHUD = False
    settings.showBBoxes = False
    view.DrawAxis = lambda *_: None  # KumiUSD draws no world axes.
    engine = view._getRenderer()
    for item in engine.GetRendererSettingsList():
        if item.key == "merlin:toneMapping":
            engine.SetRendererSetting(item.key, "none")

    width, height = map(int, setting("VIEWPORT").split("x"))
    view.SetPhysicalWindowSize(width, height)
    for _ in range(20):
        QtWidgets.QApplication.processEvents()
        time.sleep(0.01)

    shown = [0]
    view.frameSwapped.connect(lambda: shown.__setitem__(0, shown[0] + 1))
    paints, renders = [], []

    def timed(function, samples):
        def call(*arguments, **keywords):
            started = time.perf_counter()
            try:
                return function(*arguments, **keywords)
            finally:
                samples.append((time.perf_counter() - started) * 1000)
        return call

    view._paintGLWithRenderer = timed(view._paintGLWithRenderer, paints)
    view.renderSinglePass = timed(view.renderSinglePass, renders)

    def draw(code):
        """Draws one frame as usdview's playback does, and returns when Qt has swapped the window."""
        before, started = shown[0], time.perf_counter()
        model.currentFrame = Usd.TimeCode(code)
        view.updateForPlayback()
        while shown[0] == before:
            QtWidgets.QApplication.processEvents()
            if time.perf_counter() - started > TIMEOUT:
                raise RuntimeError("usdview did not show a frame; is its window visible?")

    start = int(model.stage.GetStartTimeCode())
    codes = max(1, int(model.stage.GetEndTimeCode()) - start)
    frames = int(setting("FRAMES"))
    model.playing = True
    interval = []
    statistics = {}
    last = time.perf_counter()
    for i in range(WARMUP + frames):
        if i == WARMUP:
            statistics = dict(engine.GetRenderStats())
            del paints[:], renders[:]
        draw(start + i % codes)
        now = time.perf_counter()
        if i >= WARMUP:
            interval.append((now - last) * 1000)
        last = now
    after = dict(engine.GetRenderStats())

    result = {"host": "usdview", "hgi": view.GetRendererHgiDisplayName(), "vsync": setting("VSYNC") == "1",
              "warmup": WARMUP, "paints": len(paints)}
    if "hgi_transfer_mode" in after:
        result["mode"] = after["hgi_transfer_mode"]
        for name, key in {"gpu_copies": "hgi_gpu_copy_count", "gpu_copy_bytes": "hgi_gpu_copy_bytes",
                          "cpu_uploads": "hgi_cpu_upload_count", "cpu_downloads": "hgi_cpu_download_count",
                          "cpu_readbacks": "cpu_readback_aov_count", "cpu_readback_bytes": "readback_bytes"}.items():
            result[name] = after[key] - statistics[key]
    result.update(frame_ms=interval, paint_ms=list(paints), render_call_ms=list(renders))

    for _ in range(30):
        draw(start)
    image = view.grabFrameBuffer()
    # Qt takes the image as premultiplied, and would divide the colors by the alpha that Merlin gives transparent prims.
    if not image.reinterpretAsFormat(QtGui.QImage.Format_RGB32):
        raise RuntimeError(f"Cannot leave out the alpha of {image.format()}")
    result["viewport"] = [image.width(), image.height()]
    output = setting("OUTPUT")
    image.convertToFormat(QtGui.QImage.Format_RGB888).save(os.path.splitext(output)[0] + ".ppm", "PPM")
    with open(output, "w", encoding="utf-8") as file:
        json.dump(result, file)
    model.playing = False
