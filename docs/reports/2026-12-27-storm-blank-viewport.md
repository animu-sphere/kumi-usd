# Storm sometimes shows an empty viewport

**Status:** open, cause unknown, investigation postponed. Written on 2026-12-27.

With Storm, the viewport sometimes shows only its background, although the stage is open, its prims are active and the UI is right. More frames do not bring the scene back. A user could meet this when opening a stage, so it is not only a problem of the tests.

## Configuration

The configuration is that of the [support matrix](../reference/support-matrix.md#window-with-a-usd-scene): OpenUSD 26.08 from the pinned package, HgiVulkan with validation on, an RTX A5000 with driver 597.16, and Windows 11. HgiVulkan does not report unified memory there. All runs used the fixture `tests/fixtures/flat_shapes.usda`, or a stage that references it and adds a variant which deactivates `/World/Ground`.

## What was seen

The test `native.storm_scene_window` failed in `check_variants`, with one of these messages:

- `a reset shows what the files say`
- `without its ground, the stage shows what lies behind`

Diagnostics added for the investigation, and removed since, showed at the failures:

- The session was right: the variant had the chosen value and `/World/Ground` was active or inactive accordingly.
- Every sampled pixel had the background color. Without the ground alone, the orange mesh behind it would show, so more than the ground was missing. Where the smaller moving mesh was sampled too, it was missing as well.
- The image stayed empty over the next frames and after half a second. `IsConverged()` was true.
- Storm still reported indirect draw buffers in its render statistics, so it had draw items.
- The validation layer reported nothing in the failing runs but the [error known in HgiVulkan](../architecture/gpu-presentation.md#implemented-a-usd-scene-in-a-window), which every run has.

What brought the scene back differed between the two failures that were followed up:

| | First | Second |
| --- | --- | --- |
| Empty since | The first switch of the variant after opening | The first frames after opening |
| Storm's culling on the GPU | On | Off (`HD_ENABLE_GPU_FRUSTUM_CULLING=0`) |
| Editing an attribute of another prim | Still empty | Still empty |
| Switching the variant to `hidden` | Still empty | Still empty |
| Resetting the variant | Scene back | Still empty |
| New renderer for the same stage | Not informative, already back | Scene back |

## How often

| Runs | Failures |
| --- | --- |
| Storm test, one after the other, no user input | 0 of 12 and 0 of 23 |
| Storm test, six started at the same time | 0 of 18 |
| Storm test, five loops with staggered starts | 2 of 25 |
| Storm test on 2026-12-28 with Kumihimo 0.11.5, one after the other | 1 of 19, with the second of the messages above |
| Storm test on 2026-12-28, four at a time | 1 of 8 with Kumihimo 0.11.4, 0 of 8 with 0.11.5 |
| Storm test on 2026-12-28, three builds and the Merlin test started together, 18 times | 12 of 18 before the move to Kumihimo 0.11.5, 5 of 18 with only the new version, 6 of 18 with the changes that followed |
| Storm test on 2026-12-28 with the heads-up display added, one after the other | 0 of 4 |
| The same beside the other three tests | 2 of 3 |
| Storm, Merlin and `ui` tests together, before and after the heads-up display in turn | 0 of 10 before, 2 of 10 after |
| Two Storm tests and one Merlin test of each of these two builds, all six together, 12 times | 1 of 24 before, 1 of 24 after |
| One renderer, variant hidden and reset 300 times, four processes | 0 of 2,400 switches |
| Two stages opened in turn, then the variant switched; up to 150 rounds, eight processes in two batches | 2 processes, in rounds 6 and 37. The other six were stopped by a time limit, their rounds not recorded |
| Only the renderer opened again for the same stage, seven processes | 0 of 443 |

Four more failures came outside these counts: two with Kumihimo 0.11.5, while the other tests ran, one in an earlier single run of the test, and one in the unchanged part of the test after an added loop of 240 rounds had passed.

The failures seem to need a stage opened shortly before. Load from other processes that render makes them much more frequent, so the last row is the best way known to provoke them. Under it, some runs failed earlier, in `check_display`, with other messages, such as `Ctrl+B hides the bounding boxes`, and two without a message of the test. Whether these have the same cause was not examined.

## What it is probably not

- **User input.** Mouse wheel messages can make the native tests fail too, in another way, so the tests now ignore the mouse and keyboard. The empty viewport also occurred with no input.
- **Culling on the GPU.** It occurred with culling off.
- **The changes of the pull request that adds this report.** They do not touch the renderer, the viewport or the presenter. The defect was not looked for on earlier revisions, so when it began is unknown.

## A hypothesis that did not hold

`HdStStagingBuffer::Flush` (`pxr/imaging/hdSt/stagingBuffer.cpp`, tag `v26.08`) moves on to its next buffer only with unified memory. On other GPUs each commit writes to the same host-visible buffer, so a commit could overwrite data that the GPU has yet to copy for the one before.

To provoke this, about 0.4 s of GPU work was submitted just before two updates of the scene. None of 186 rounds with this load failed. The first of the two frames returned only after about 150 ms spent in Storm, and the GPU was idle right after the second. This fits `HdStResourceRegistry::_Commit`, which submits its blit work with `HgiSubmitWaitTypeWaitUntilCompleted` before the copy phase. The hypothesis is therefore unlikely, but a path that does not wait there was not ruled out.

## Not checked

- Whether a single missing mesh has the same cause. On 2026-12-29 `packaging/check.py`, which starts eight windows at about the same time, once got an image from the development build without `/World/Object`, but with the rest of the fixture and its shading. The next run was right.
- Whether the heads-up display makes the failures more frequent. The rows above disagree. It is hidden in the part of the test that fails, and the build before it fails too.
- Merlin was run less often. Its test failed in 2 of the 18 rounds of the last row, but the messages were not kept. It then passed 54 of 54 under similar load, so the cause of the two is unknown. One of 22 further runs on 2026-12-28 failed because of [validation errors in the highlight](../architecture/gpu-presentation.md#decision-picking-reads-the-gpu-on-demand), which is another defect.
- Other GPUs, drivers and OpenUSD versions, OpenGL, and usdview with the same stage.
- Whether validation or its timing matters.
- A capture of a failing frame, which would show whether the vertices, the transforms, the camera or the draw arguments are wrong.

## Next steps

1. Write a small loop that opens two stages in turn, draws two frames and switches the variant, and that stops at the first empty image. Record the number of rounds, and run it with and without load.
2. Capture the failing frame, for example with RenderDoc, and compare its buffers with those of a good one. The failure persists, so there is time to capture it.
3. Run the loop with one thread (`PXR_WORK_THREAD_LIMIT=1`), to tell a race on the CPU from one on the GPU.
4. Run it without KumiUSD's presenter and copy, with Storm alone. If it still fails, report it to OpenUSD; if not, look at how KumiUSD shares the queue with Hgi.
