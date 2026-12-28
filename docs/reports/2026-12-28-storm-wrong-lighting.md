# Storm sometimes lights a scene wrongly after the camera has jumped

**Status:** open, cause unknown. Written on 2026-12-28.

With Storm, the pieces of the Open Chess Set are sometimes black with red highlights instead of their colors. The shapes, the camera, the highlight and the bounding box are right. A user could meet this when framing a prim or resetting the view.

## Configuration

OpenUSD 26.08 from the pinned package, HgiVulkan without validation, an RTX A5000 with driver 597.16, and Windows 11. The scene is the [Open Chess Set](../performance/workloads.md#published-scenes), which has no lights, so that only the light at the camera shines. It was found by the [test of people and agents](../architecture/automation.md#a-person-and-an-agent-on-the-same-scene), which compares two windows after each step.

## What was seen

| Run | Wrong since | In the window of |
| --- | --- | --- |
| 1 and 2 | `camera.frame` | The agent |
| 3 | `camera.reset` | The person |

- **Everything before that step was right,** in both windows, and the session was right after it too.
- **It stays.** In the third run the image was still wrong after the next step, which changed only the background. The first two runs ended at the wrong image.
- **It is always the same wrong image.** Those of the first two runs did not differ in any pixel.
- `IsConverged()` was true, and OpenUSD reported no errors.

## How often

The test passes through 34 steps in two windows, of which 8 move the camera.

| Runs | Failures |
| --- | --- |
| Chess Set with Storm, without validation, beside one to three other windows that render | 3 of 26 |
| Chess Set with Storm, with validation, beside another window | 0 of 2 |
| Kitchen Set with Storm, beside another window | 0 of 6 |
| Chess Set with Merlin, beside another window | 0 of 7 |

It was not run alone, so whether other load is needed is unknown.

## What this may mean

The light at the camera moves with it, so Storm gets new values for the light in just these steps, and not when only the background changes. Wrong values in the buffer of the lights would explain what was seen. The [empty viewport](2026-12-27-storm-blank-viewport.md) also begins with a change, stays, and occurs beside other programs that render, so both may have one cause. Neither is confirmed: no buffer was looked at.

## Not checked

- Whether the next movement of the camera brings the colors back.
- Whether validation or its timing matters. Two runs are too few to tell.
- Other GPUs, drivers and OpenUSD versions, OpenGL, and usdview.

## Next steps

1. Frame the king and reset the view in a loop, compare each image with the first of its kind, and stop at the first wrong one. This needs no agent, and is a quicker way to provoke a failure than the empty viewport has.
2. Capture the wrong frame, for example with RenderDoc, and compare the buffer of the lights with that of a good one.
