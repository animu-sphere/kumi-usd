# Stage session

**Status:** intended design. Nothing on this page is implemented yet.

A stage session is the application's unit of work on one opened USD stage. It lives below the UI, so the application, tests and agents use the same one.

## Core invariants

- A session is the only owner of its stage and of the state people associate with it.
- Every accepted change gives the session a new **stage revision**. Observations and commands refer to it.
- Views read projected data. They hold no USD objects that could outlive a change to the stage.

## What a session owns

| State | Notes |
| --- | --- |
| Stage | Root layer, session layer, load rules and population mask |
| Selection | Identified by scene path, plus instance or property where needed |
| Time | Current time code, playback range and playback state |
| Camera | The free camera, or the path of the scene camera in use |
| Stage revision | Increases when stage content or composition changes |

Window layout, theme and other preferences belong to the workspace, not the session.

## Following stage changes

USD reports changes through notices. The session collects them, settles them at a defined point in the [frame sequence](overview.md#frame-sequence), and advances the revision once for the batch. Notice handlers only record what changed: they do not update the UI or edit the stage, which prevents re-entrant updates.

After a change, selection and expanded rows are kept by path where the prim still exists. A selection that no longer resolves is cleared and reported, not silently moved to another prim.

## Projecting to the UI

Large stages must not require one UI row per prim. The prim tree and property lists are projected on demand: children are read when a row is expanded, and only rows near the viewport are realized. Each projection records the stage revision it was read from, so outdated results can be recognized and dropped.

## Loading

Opening a stage, loading payloads and resolving assets can be slow. Loading should leave the UI responsive, report progress where USD makes it available, and be cancellable where that is safe. A failed open keeps the current session and reports structured diagnostics.

## Open questions

- Which operations can run off the main thread, given USD's threading rules and the Hydra render that reads the same stage.
- Whether one application window holds several sessions, and what they share.
- How USD notices map to view model updates without re-reading whole subtrees.
