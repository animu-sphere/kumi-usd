# Images

[Third-party notices](../../THIRD_PARTY_NOTICES.md) credits what the images show. Take them again after a large change of the UI.

## `kumi-usd-chess-set.png`

The application's own window content, unedited, on 2026-12-28.

| | |
| --- | --- |
| KumiUSD | The commit that adds the image, with the [pinned dependencies](../reference/dependencies.md) |
| Renderer | `HdMerlinRendererPlugin` |
| Machine | NVIDIA RTX A5000 with driver 597.16, Windows 11 Pro 10.0.26300, 100% display scale |
| Window | 1920×1080 without its frame |
| Scene | The [Open Chess Set](../performance/workloads.md#published-scenes), under the layer below |
| Steps | Widen the prim tree and lower the horizontal divider, stop, choose Select > Select Models, click the white king, open Composition, go to frame 0 |

Save the layer as `OpenChessSet.usda`, put in the path of `chess_set.usda`, and copy `resources/Lights/san_giuseppe_bridge.hdr` from the OpenUSD SDK beside it. Start with `--camera /Camera`.

```usda
#usda 1.0
(
    endTimeCode = 48
    metersPerUnit = 1
    startTimeCode = 0
    subLayers = [@<path>/chess_set.usda@]
    timeCodesPerSecond = 24
    upAxis = "Y"
)

def Camera "Camera"
{
    float2 clippingRange = (0.02, 100)
    float focalLength = 40
    float horizontalAperture = 36
    float verticalAperture = 20.25
    double3 xformOp:translate:target = (0, 0.045, 0.02)
    float xformOp:rotateY = 32
    float xformOp:rotateX = -17
    double3 xformOp:translate:distance = (0, 0, 0.82)
    uniform token[] xformOpOrder = ["xformOp:translate:target", "xformOp:rotateY", "xformOp:rotateX", "xformOp:translate:distance"]
}

def DomeLight "Sky"
{
    asset inputs:texture:file = @./san_giuseppe_bridge.hdr@
    token inputs:texture:format = "latlong"
}
```

The status bar counts CPU transfers because [picking and the highlight read Merlin's images back](../architecture/gpu-presentation.md#decision-picking-reads-the-gpu-on-demand). Ordinary frames have none.

The Kitchen Set is not used here, because [its license](../performance/workloads.md#published-scenes) does not allow it.
