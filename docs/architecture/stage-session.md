# Stage session

**Status:** intended design, except for the sections marked as implemented.

A stage session is the application's unit of work on one opened USD stage. It lives below the UI, so the application, tests and agents use the same one.

## Core invariants

- A session is the only owner of its stage and of the state people associate with it.
- Every accepted change gives the session a new **stage revision**. Observations and commands refer to it.
- Views read projected data. They hold no USD objects that could outlive a change to the stage.

## What a session owns

| State | Notes |
| --- | --- |
| Stage | Root layer, session layer, load rules and population mask |
| Selection | Identified by scene path, plus [point instances](#implemented-picking) or a [property](#implemented-inspector) where needed |
| Prim tree | Expanded prims, the search, the kinds of prims to show, and whether display names are used |
| Picking | What a click selects, and whether to tell about the prim under the pointer |
| Time | Current time code, playback range and playback state |
| Camera | The free camera, or the path of the scene camera in use |
| Stage revision | Increases when stage content or composition changes |

Window layout, theme and other preferences belong to the workspace, not the session.

## Implemented: one session

| Part | Code |
| --- | --- |
| Opens a stage, turns OpenUSD's errors into diagnostics, and records that the stage changed | [`OpenedStage`](../../libs/usd/opened_stage.hpp) |
| Holds the session: stage, selection, camera, time, playback and revision | [`Workbench`](../../libs/workbench/workbench.hpp) |

- **One session at a time.** Opening a stage replaces the session. Revisions keep increasing across sessions, so a revision alone tells which stage it belongs to.
- **Changes are settled** once in each frame, and before each command. A batch gives one revision. A selected prim that no longer exists is dropped with a diagnostic.
- **A failed open keeps the session.** Composition errors, such as a missing reference, do not fail an open; they are returned as warnings.
- **Everything runs on the main thread**, including opening and loading, which therefore block the window.
- Playback repeats the stage's own time range, or [one that a command set](#implemented-timeline). Its time moves with the clock, not by commands.

The test [`workbench`](../../tests/workbench/workbench_test.cpp) covers this without a window, GPU or Kumihimo. The native tests also check that a change on the stage reaches the screen.

Not implemented: progress and cancellation.

## Implemented: opening and reopening

| Part | Code |
| --- | --- |
| Reads layers again whose files changed | [`OpenedStage::open`](../../libs/usd/opened_stage.hpp) |
| Opens a stage, or the current one anew | [`Workbench`](../../libs/workbench/workbench.hpp) |
| Asks for a file | [`choose_file`](../../hosts/win32/file_dialog.hpp) |
| Gives the new stage to a new instance of the renderer, before the next frame | [`Viewport::open`](../../apps/kumi-usd/viewport.hpp) |

- **Opening always gives what is on disk.** OpenUSD shares layers that are still loaded, also between stages, so those whose files changed are read again. Edits that were not saved are dropped.
- **Reopening keeps the session's state:** the selection, the prim tree, the time, playback with its range, the camera, and [what is loaded](#implemented-loading), except for prims that no longer exist. usdview clears the selection and resets the view. Opening a stage, even the same one, starts anew and stopped; only the command line starts playback.
- **A root layer that is gone or broken fails the command,** and the current stage keeps its content. OpenUSD alone would open the content that is still loaded. For any other layer that cannot be read again, the former content is used, with a warning.
- **A change can be missed on Windows** if a file was read and then saved again within the same second, because OpenUSD 26.08 [compares modification times in whole seconds](https://github.com/PixarAnimationStudios/OpenUSD/blob/v26.08/pxr/base/arch/fileSystem.cpp) there. Saving the file once more helps.
- **Both stages are in memory** while the new one opens, so that a failure can keep the current one. usdview closes the current one first.
- The dialog lists the file types that OpenUSD and its plugins read, and starts beside the current stage. The window's title names the stage. What went wrong is shown above the status bar until the next command, and printed to the console in full.

The test [`workbench`](../../tests/workbench/workbench_test.cpp) covers the commands with files that change, disappear and break. The native tests use the menu and its shortcuts, and compare the pixels, with the dialog replaced by a given path.

## Implemented: loading

| Part | Code |
| --- | --- |
| Opens part of a stage, reads its layers again, and loads and unloads payloads | [`OpenedStage`](../../libs/usd/opened_stage.hpp) |
| Holds the commands, and which prims they accept | [`Workbench`](../../libs/workbench/workbench.hpp) |
| Marks prims whose payload is not loaded | [`PrimPanel`](../../libs/ui/prim_panel.hpp) |

- **A stage can open in part:** without its payloads, or with only the prims of a population mask, their ancestors and their descendants. As in usdview, only the command line offers this, with `--unloaded` and `--mask`. Stages opened later from the File menu follow `--unloaded` but not `--mask`, because its paths belong to one stage; in usdview they follow both. A prim in the mask that does not exist gives a warning.
- **Loading includes all payloads below the prim.** As in usdview, a prim can be loaded or unloaded if it is active and has a payload or is a model group. Of several prims, those that cannot are left out, and the menu's items are disabled if none can.
- **An unloaded prim says so in the prim tree,** which usdview does not show there. Unloading drops the selected prims in the payload, with a diagnostic.
- **Reopening keeps what is loaded,** and the mask. usdview returns to what the command line asked for.
- **Reloading keeps the stage** and the edits in its session layer, and otherwise the same state as reopening. Edits to other layers that were not saved are dropped. It also finds files that were missing before. usdview resets the timeline to the stage's; KumiUSD keeps the time and a playback range that a person set.
- **A layer that cannot be read again keeps its content,** with a warning. Unlike when reopening, this also holds for the root layer.
- **What is wrong is told once it matters:** loading reports only the problems that were not there before, such as a payload whose file is missing.
- **Loading costs as much as other changes of prims:** the bounds of the whole stage [are measured again](#implemented-following-stage-changes), on top of OpenUSD's own work. The time was not measured.

The tests [`workbench`](../../tests/workbench/workbench_test.cpp) and [`ui`](../../tests/ui/ui_test.cpp) cover this without a window or GPU. The native tests unload, load and reload through the menus and the keyboard, and compare the pixels.

## Implemented: prim tree

| Part | Code |
| --- | --- |
| Projects the prims to rows, without USD objects | [`read_prim_rows`](../../libs/workbench/prim_rows.hpp) |
| Holds the expanded prims and the search, and keeps the rows until something changes them | [`Workbench`](../../libs/workbench/workbench.hpp) |
| Shows the rows in a Kumihimo tree, and turns input into commands | [`PrimPanel`](../../libs/ui/prim_panel.hpp), laid out by [`prims.kumihimo`](../../apps/kumi-usd/views/prims.kumihimo) |

- **Browsing reads only the children of expanded prims,** and whether each of those has children. The rows are read again only after [a change that can affect them](#implemented-following-stage-changes).
- **The Show menu chooses the kinds of prims,** with the items and the defaults of usdview: inactive prims are shown, and undefined prims, abstract prims and prototypes are not. Prims in instances always are. What it hides is not selected any more. The choice lasts for stages that are opened later. A row says if its prim is of one of these kinds, where usdview uses colors.
- **Prims go by their display names** where they have one, as in usdview, until Use Display Name in the Show menu is turned off. This also lasts for stages that are opened later. The search then looks at the display names instead of the names of these prims. Commands and paths always have the names. usdview shows both in a tooltip, which KumiUSD does not.
- **The columns are usdview's:** the type, the visibility, the guides of cameras and the draw mode of models, by the rules of its `UsdviewqUtils::PrimInfo` in the pinned revision. V is visible and I invisible at the current time, by the prim's own opinion. If an ancestor hides the prim, its V is dimmed.
- **A press on V or I [changes it](#implemented-edits),** and does not select the prim. If the prim is selected, all selected prims become the same, where usdview flips each of them. In an instance the letters are only shown. usdview shows an inherited draw mode in italics, which KumiUSD does not.
- **A press on a draw mode opens a menu** with usdview's choices, default, cards, bounds and origin, and Clear in place of its X button. It applies to the same prims as a press on V or I.
- **The tree scrolls sideways** by a horizontal wheel or the scrollbar below it, and its header goes along. The width of the names is estimated from the longest one in the rows and its depth, so it changes as prims are expanded. Cells stay on one line, so all rows have one height.
- **A person resizes the columns** by the borders between the headers, here and in the tables of the properties, the inspector, the scene debugger and the debug flags. A width chosen for the names replaces the estimate, and the table grows with the other columns instead of taking room from the names. The widths last until the window closes. The pointer shows where a border can be dragged. By key, one Tab stop holds the borders of a table: Control with Left or Right goes to the next one, and Left and Right resize.
- **The columns are read from several threads,** because their values take most of the time. The first row is the root of the stage, which holds its metadata and layers. The search is below the tree, as in usdview.
- **A search visits the stage** on the main thread. It lists the shown kinds of prims whose name contains the text, ignoring the case of ASCII letters, with their ancestors, and stops after 1000 matches, which the panel says.
- **Expanding to a level collapses what is deeper,** as in usdview: level 1 shows the root's children, and the root has no level. During a search it applies to the matches, and the tree returns to how it was once the search ends.
- **Expanding to a level reads every prim down to it.** If the tree would get more than 1,000,000 rows, which a few nested instances can cause, the command is refused and the tree stays as it is.
- **Selecting a prim expands its ancestors,** so it is in the tree once a search ends.
- Kumihimo realizes only the rows near the visible ones. It rejects trees deeper than 256 levels, so the panel leaves out what lies deeper; the rows still have it.

The test [`workbench`](../../tests/workbench/workbench_test.cpp) covers the rows and commands, and [`ui`](../../tests/ui/ui_test.cpp) the panel, with pointer, wheel, key and text events in Kumihimo's runtime. Neither needs a window or GPU. The native tests check that the window passes these events on.

## Implemented: properties

| Part | Code |
| --- | --- |
| Reads the attributes and relationships of a prim to rows, without USD objects | [`read_property_rows`](../../libs/workbench/property_rows.hpp) |
| Keeps the rows of the selected prim until something changes them | [`Workbench`](../../libs/workbench/workbench.hpp) |
| Shows the rows in a Kumihimo table | [`PropertyPanel`](../../libs/ui/property_panel.hpp), laid out by [`properties.kumihimo`](../../apps/kumi-usd/views/properties.kumihimo) |

- **It lists what is authored on the prim or built into its schemas,** ordered by name as in usdview, and also as in usdview only while exactly one prim is selected. Unlike usdview, it leaves out primvars inherited from ancestors and values that usdview computes, such as the world bounding box.
- **Values are those at the current time.** When only the time changes, just the attributes that may vary over time are read again. While the stage plays, the application updates the panel at most ten times a second; usdview does not update it at all until playback stops.
- **Every value is one bounded line.** An array shows its type, its size and up to six elements, and only those are formatted. OpenUSD still resolves the whole array. Text is cut after 240 characters, and control characters and malformed UTF-8 are replaced.
- **One property can be selected,** by pointer or keyboard, which the [inspector](#implemented-inspector) then shows. Selecting prims ends that, and so does the end of the property, with a diagnostic.
- **What is missing is said:** an attribute without a value, one whose value is blocked, and a relationship without targets each say so. Connections are shown with the attribute.

The tests [`workbench`](../../tests/workbench/workbench_test.cpp) and [`ui`](../../tests/ui/ui_test.cpp) cover the rows and the panel without a window or GPU, and the native tests check that the window shows them.

## Implemented: inspector

| Part | Code |
| --- | --- |
| Reads the value of a property to rows, or its spline to knots and a curve | [`read_value_rows`](../../libs/workbench/value_rows.hpp) |
| Reads the metadata, layers and composition of an object to rows, without USD objects | [`composition_rows.hpp`](../../libs/workbench/composition_rows.hpp) |
| Holds the selected property and the slice, and keeps the rows until something changes them | [`Workbench`](../../libs/workbench/workbench.hpp) |
| Shows them in the tabs Value, Meta Data, Layer Stack and Composition, at the bottom right | [`InspectorPanel`](../../libs/ui/inspector_panel.hpp), laid out by [`inspector.kumihimo`](../../apps/kumi-usd/views/inspector.kumihimo) |

The tabs show the selected property, or else the selected prim, and nothing while several prims are selected.

- **Value** shows the selected property's value at the current time in full: a line for each element of an array, target of a relationship, row of a matrix or line of a text. At most 5,000 are listed, and the tab says what is left out. Meta Data is the tab shown at first, where usdview starts with Value.
- **A slice chooses the elements of an array,** such as `100:200` or `::-1`, by Python's rules as in usdview. It applies while it is typed, and lasts until another property is selected. Values cannot be copied yet.
- **A spline** shows its curve over the stage's time range with a mark at the current time, and below it the knots with their values, interpolation and tangents. usdview shows them only as a drawing. The curve is made of 401 samples, so what is narrower can be missing, and its size is fixed. Its values are not repeated as text.
- **Meta Data** lists the composed metadata, after the kind of object, the applied schemas and the path. The [variants](#implemented-variants) of a prim are above it, as in usdview.
- **Layer Stack** lists each layer's opinion from strong to weak, with its path, its value or number of time samples and, only if one differs from the stage's time, the layers' offset and scale. For the root of the stage it lists the layers of the stage instead. Unlike usdview, that list includes the session layer, and says which sublayers are muted or missing.
- **Composition** lists what OpenUSD's prim index holds: each arc with its layers and its path, indented below the one that brought it in, and whether the layer has an opinion. An opinion that does not count, as behind a relocation, is marked as unused. The session layer has a row only if it has an opinion. For a property, it shows its prim.
- **Only the open tab is read.** Every line is bounded, as in the [property list](#implemented-properties).

The test [`workbench`](../../tests/workbench/workbench_test.cpp) covers the rows, and [`ui`](../../tests/ui/ui_test.cpp) the tabs by pointer and keyboard, without a window or GPU. The native tests check that the window shows a prim's layers and selects a property by a click.

## Implemented: variants

| Part | Code |
| --- | --- |
| Reads the variant sets of the selected prim, with its properties | [`read_property_rows`](../../libs/workbench/property_rows.hpp) |
| Selects a variant in the session layer | [`OpenedStage::select_variant`](../../libs/usd/opened_stage.hpp), for the command of [`Workbench`](../../libs/workbench/workbench.hpp) |
| Shows a box to choose from for each set, above the metadata | [`InspectorPanel`](../../libs/ui/inspector_panel.hpp), laid out by [`inspector.kumihimo`](../../apps/kumi-usd/views/inspector.kumihimo) |

- **It shows what usdview shows:** every variant set of the prim with its variants and its selection, whether that is authored or a fallback, and also selections for sets that the prim does not have. A selection that no variant matches is shown as missing, where usdview shows an empty box.
- **Switching is an [edit](#implemented-edits).** The selection in the session layer goes before all others. A box then also offers to reset, which removes it, so that the files decide again. usdview does this with its empty entry.
- **What another variant does not have** is dropped from the selection, with a diagnostic. Problems that the variant brings, such as a missing reference, are reported as when [loading](#implemented-loading).
- **More than two sets scroll,** so that they leave room for the metadata. They are not shown while a property is selected.
- **It costs as much as other changes of prims:** the bounds of the whole stage [are measured again](#implemented-following-stage-changes), on top of OpenUSD's own work. The time was not measured.

The tests [`workbench`](../../tests/workbench/workbench_test.cpp) and [`ui`](../../tests/ui/ui_test.cpp) cover this without a window or GPU, by pointer and keyboard. The native tests switch a variant in the window and compare the pixels.

## Implemented: edits

- **People's edits go to the session layer,** whatever edit target the stage has. The files and their layers stay as they are, and nothing is saved. usdview also makes the session layer its edit target.
- **[Reloading](#implemented-loading) keeps edits, and [reopening](#implemented-opening-and-reopening) drops them,** as in usdview. There is no undo yet.
- **A prim in an instance cannot be edited,** because it shares its content with other instances; the command is refused and the control disabled. Edit the instance itself, or make it not instanceable in the file.

| Edit | Made by |
| --- | --- |
| [Variant](#implemented-variants) | The boxes above the metadata |
| Visibility of prims, at every time | A press in the [prim tree](#implemented-prim-tree), and the Edit menu for the selected prims. Remove Session Visibility there removes what the session says about them, so that the files decide again, and Reset All Session Visibility does so for all prims |
| Whether prims are active | Edit > Activate and Edit > Deactivate, for the selected prims. Only reopening removes what the session says about it |
| Draw mode of models | The menu in the prim tree. As in usdview, it applies the schema `GeomModelAPI`. Clear removes the mode but not the schema |
| Visibility of the guides of cameras | A press in the prim tree. As in usdview, it applies the schema `VisibilityAPI`. Only reopening takes it back |

- **A press in the tree changes only the prim itself,** so an invisible ancestor still hides it.
- **Make Visible also shows the ancestors that hide the prim.** Their other children become invisible instead, so that nothing else appears. This is the rule of `UsdGeomImageable::MakeVisible`, which usdview calls. That looks only at the default time; KumiUSD looks at the current one, so that it also shows a prim that an animated ancestor hides.
- **Vis Only first resets all session visibility,** as in usdview, hides all root prims and then makes the selected ones visible. This hides lights too. Edit > Reset All Session Visibility goes back to what the files say, not to what the session said before.

- **Deactivated prims are deselected,** with those below them, as in usdview. usdview clears the whole selection; KumiUSD keeps selected prims that could not be deactivated. The tree still shows an inactive prim, unless the Show menu hides that kind, so it can be selected and activated again.
- **Not every model shows its draw mode.** By [OpenUSD's rules](https://github.com/PixarAnimationStudios/OpenUSD/blob/v26.08/pxr/usd/usdGeom/modelAPI.h), a mode replaces components, and other models only if the files set `model:applyDrawMode` for them. So a mode chosen for an assembly replaces the components in it that have none of their own.

## Implemented: camera

| Part | Code |
| --- | --- |
| Holds and moves the free camera, and measures what prims draw | [`FreeCamera`](../../libs/workbench/camera.hpp) |
| Holds the camera in use: the free one, or the path of a camera prim | [`Workbench`](../../libs/workbench/workbench.hpp) |
| Turns the mouse and the keys F and J into commands | [`CameraInput`](../../libs/ui/camera_input.hpp) |
| Holds the field of view, the locked aspect ratio, the choice of clipping planes and what is drawn around the camera's part of the view, with the other settings of the view | [`DisplaySettings`](../../libs/workbench/display.hpp) |
| Draws the mask, the frame and the reticles | [`CameraFrame`](../../libs/ui/camera_frame.hpp) |
| The panel for the free camera | [`CameraPanel`](../../libs/ui/camera_panel.hpp), laid out by [`camera_panel.kumihimo`](../../apps/kumi-usd/views/camera_panel.kumihimo) |

- **The mouse works as in usdview.** With Alt, the left button orbits, the middle button or Control with the left one pans, and the right button zooms. The wheel zooms, and F frames the selection. A left press without Alt [picks](#implemented-picking).
- **Moving a camera prim's view does not edit the prim.** A free camera takes over from the same view, with the prim's lens, and turns around the point the prim focuses on. If the prim has no focus distance, usdview turns around the camera itself; KumiUSD uses the point beside the stage's center.
- **Framing fits a sphere** around the bounds at the current time into the view, and keeps the direction. If the selected prims draw nothing, the command is refused.
- **A reset returns to the view the stage opened with,** including its direction, and keeps the selection. usdview keeps the direction and clears the selection.
- **Camera > Toggle Framed View, or J, exchanges the view with the one before the last framing or reset,** as in usdview: through a camera prim, or the free camera with its lens. A locked aspect ratio still holds. The item is disabled while there is no such view, which is so after opening a stage and when its camera prim is gone.
- **Clipping planes follow the stage's bounds,** which are measured when a view first needs them, and again after a reset or [a change that can affect them](#implemented-following-stage-changes). Time alone does not measure them again, so there are margins for what moves. Close to the camera, what lies nearer than 1% of the distance to the point it looks at is clipped.
- **Camera > Adjust Free Camera opens a panel** over the view, which can still be used, and whose fields follow the camera. It opens at the left of the view, and a person moves it by its title within the window; it stays there until the window closes. Escape in it closes it and drops what is being typed. It sets the field of view, from 0.1 to 179 degrees, the near and far clipping planes, and the aspect ratio, from 0.01 to 100. Changes apply at once. If a camera prim is in use, a free camera takes over, as in usdview, and the prim is not edited. A reset and another stage keep these settings; nothing saves them.
- **A given clipping plane holds,** and if it would lie on the wrong side of the other one, that one gives way. Two given ones in the wrong order are refused. usdview instead moves a far plane that was given.
- **Camera > Auto Compute Clipping Planes is on at first,** unlike in usdview, whose fixed planes at 1 and 2,000,000 clip small stages. Turned off, KumiUSD uses the same fixed ones.
- **A locked aspect ratio** changes how wide the free camera's view is, not how high. As in usdview, locking it also shows a full mask if there is none, and a free camera that takes over from a camera prim locks to the prim's ratio, so that the view stays. Unlocking keeps the lens until the next reset.
- **The Camera menu can show a mask, a frame and reticles** around what the camera shows, with the names and first colors of usdview. They need a camera with a ratio of its own: a camera prim, or a free camera whose ratio is locked. The viewport always shows all that the camera does, and more on two sides unless the ratios agree. A full mask covers this, a partial one dims it.
- **They belong to the UI, not to the image,** so they are the same with every renderer, and a copied or saved image is without them and not cropped. usdview saves them with the image.
- **An orthographic camera has no field of view,** so the panel leaves it out and the command is refused. usdview shows the height of the view there instead.
- **The Camera menu chooses among the stage's cameras,** or makes the selected camera prim the active one. Like usdview it leaves out cameras in instances and lists 20 at most; it then says how many more there are. The prim tree reaches all of them. Finding them visits the whole stage, so it waits until the menu opens, and is repeated only after prims came or went. The Free Camera item keeps the view, as a movement does.
- A camera prim that no longer exists is replaced by a free camera, with a diagnostic.
- The UI gets each event first. A drag starts only on the scene, not on a control over it, and lasts until its button is released or the window loses the mouse.

The test [`workbench`](../../tests/workbench/workbench_test.cpp) covers the camera and its commands, and [`ui`](../../tests/ui/ui_test.cpp) the mouse and keys, without a window or GPU. The native tests check that the window passes on the buttons, Alt and the wheel, and that a pan moves the pixels by as much as the pointer. They also open the panel, and check by pixels that the renderer takes the far plane and the field of view, and that a mask ends where the camera's part of the view begins.

Not implemented: other colors for the mask and the reticles, which usdview has in the same menus.

## Implemented: picking

| Part | Code |
| --- | --- |
| Finds what the last image shows at a point, and highlights prims | [`SceneRenderer`](../../libs/hydra/scene_renderer.hpp) |
| Decides which prim a click selects, and describes the one under the pointer | [`pick` and `describe`](../../libs/workbench/picking.hpp) |
| Turns the mouse into commands | [`PickInput`](../../libs/ui/pick_input.hpp) |

- **A click selects as in usdview.** Shift adds, Control toggles, and a click on the background clears the selection. How the GPU is read is [decided](gpu-presentation.md#decision-picking-reads-the-gpu-on-demand) with the presentation.
- **The Select menu chooses what a click selects,** and the choice outlives the stage:

| Mode | Selects |
| --- | --- |
| Prims, the default | The prim that draws, or the outermost point instancer or native instance that it is in |
| Models | The nearest model around it. Without one, the prim that draws |
| Instances | As for prims, but of a point instancer only the instance |
| Prototypes | The prim that draws, also in a prototype, with the index of the instance |

- **Point instances are part of the selection.** The property list names them, and framing fits only them into the view, where usdview fits the whole instancer. They are dropped when the instancer is.
- **The selection is highlighted,** except while time passes. The root of the stage is not. With a renderer other than Storm, the highlight also waits until the camera rests. OpenUSD highlights all instances of an instancer, even if one is selected.
- **Shift+I shows what is under the pointer:** the prim and its type, its model, visibility, purpose, sidedness, points, material, instance, asset information and variants. It is read again when the pointer or the stage changes, not while a button is held.

Not implemented: the right button, and a choice of the highlight's color or of when to highlight.

The test [`workbench`](../../tests/workbench/workbench_test.cpp) covers the modes and descriptions, and [`ui`](../../tests/ui/ui_test.cpp) the mouse, without a window or GPU. The native tests click in the window on prims, point instances and native instances in every mode, and compare the highlighted pixels.

## Implemented: display

| Part | Code |
| --- | --- |
| Holds how the view shows any stage | [`DisplaySettings`](../../libs/workbench/display.hpp) |
| Measures the boxes around the selection | [`Workbench::selection_boxes`](../../libs/workbench/workbench.hpp) |
| Draws the stage with these settings | [`SceneRenderer`](../../libs/hydra/scene_renderer.hpp) |
| The menu bar over the viewport, and its keys | [`ViewMenu`](../../libs/ui/view_menu.hpp) |

The settings and their defaults are usdview's: the shading mode, complexity, purposes, lights, bounding boxes and background. They belong to the person, not the stage, so another stage keeps them. They are not saved when the application closes.

- **Purposes also decide what is measured.** Framing, clipping planes and boxes take in only what is drawn. Choosing other purposes does not move the camera.
- **Two boxes surround the selection:** one along the stage's axes, one along the prim's. They are hidden while time passes unless the menu says otherwise. They are measured again only after a change of the stage, the time, the selection or the purposes. Without a selection there are none, where usdview surrounds the whole stage.
- **Only Storm draws the boxes.** OpenUSD 26.08's [`HdxBoundingBoxTask`](https://github.com/PixarAnimationStudios/OpenUSD/blob/v26.08/pxr/imaging/hdx/boundingBoxTask.cpp) returns early unless the render pass state is Storm's, so Merlin shows none. usdview draws its boxes with the same task.
- **The camera's light and the dome light are left out** of the modes without shading, as in usdview: Wireframe, Points and Geom Only.
- **Renderers differ.** The same lights give other brightnesses in Storm and in Merlin, and Storm draws the lines of WireframeOnSurface much fainter than Merlin.

Not implemented: usdview's Hidden Surface Wireframe, which it draws with OpenGL itself, turning the stage's materials off, backface culling, and the colors of the highlight and of the default material.

The test [`workbench`](../../tests/workbench/workbench_test.cpp) covers the settings, cameras and boxes, and [`ui`](../../tests/ui/ui_test.cpp) the menus and keys, without a window or GPU. The native tests check the pixels of a small stage with a light, a mesh for each purpose and one that subdivision rounds: Wireframe, WireframeOnSurface, Points, Geom Only and Smooth Shaded, the lowest and highest complexity, and all lights, purposes and backgrounds.

## Implemented: heads-up display

| Part | Code |
| --- | --- |
| Holds which groups are shown, with the other settings of the view | [`HeadsUp`](../../libs/workbench/display.hpp) |
| Counts what is in the selected prims | [`count_subtrees`](../../libs/workbench/subtree_counts.hpp) |
| Writes the lines of each corner | [`heads_up`](../../libs/ui/heads_up.hpp) |

Display > Heads-Up Display turns each group on or off, and Ctrl+D all of them, as in usdview. The groups, their corners and what is on at first are also usdview's.

| Corner | Shows | At first |
| --- | --- | --- |
| Top right | The renderer, whether it is paused or stopped, its Hgi, the size of the image, and the AOV unless it is color. Always, while the display is on | On |
| Bottom right | The camera and the complexity | On |
| Bottom left | Performance: [the times of the frames](gpu-presentation.md#what-the-heads-up-display-measures) | On |
| Bottom left | GPU stats: GPU times and memory | Off |
| Top left | Subtree info: the number of prims by type, and of curve points, vertices and faces | Off |

- **The counts take in the selected prims and all below them,** each once, or without a selection the whole stage. As in usdview, they leave out inactive, unloaded, undefined and abstract prims and what instances share, and count only points that a face uses.
- **They are counted only while they are shown,** and again only after a change of the stage, of the selection or, if a mesh or curve is animated in its topology, of the time. While time passes they stay, and name the time that they belong to. Counting visits every prim and reads every mesh, on the main thread. How long that takes on a large stage was not measured.
- **Prims without a type are always counted.** usdview leaves them out when the stage's root is selected.
- **Clicks and the camera go through the display** to the scene. Saved and copied images are without it.

The tests [`workbench`](../../tests/workbench/workbench_test.cpp) and [`ui`](../../tests/ui/ui_test.cpp) cover the counts, the lines, the menu and the key without a window or GPU. The native tests check the measured figures, the corners and that the display costs ordinary frames nothing. They hide it where they compare pixels of the scene.

## Implemented: renderer controls

| Part | Code |
| --- | --- |
| Says what a renderer offers to commands | [`Renderer`](../../libs/workbench/renderer.hpp) |
| Does it with the renderer in use, switches to another, and keeps the settings of each | [`Viewport`](../../apps/kumi-usd/viewport.hpp) |
| The Renderer menu and its keys | [`ViewMenu`](../../libs/ui/view_menu.hpp) |
| The dialog for the settings | [`RendererDialog`](../../libs/ui/renderer_dialog.hpp), laid out by [`renderer_dialog.kumihimo`](../../apps/kumi-usd/views/renderer_dialog.kumihimo) |

- **The renderers are those that OpenUSD finds,** by the names that their plugins give, at the top of the menu as in usdview. The view draws with the chosen one from the next frame on. The stage, the selection, the time, the camera and the display settings stay.
- **Each renderer keeps its own settings** while another is in use, but comes back neither paused nor stopped. If it does not have the output that was shown, the view shows color. An open dialog with the settings of the former one closes.
- **A renderer that does not start changes nothing.** A message says so, and the console has OpenUSD's reason. usdview also disables its menu item; here it can be tried again.
- **The outputs are those that OpenUSD's engine lists** for the renderer, starting with color. OpenUSD colors the others, as in usdview: depth is a grey from the nearest to the farthest point in the image, and each ID has a color of its own. [Showing them](gpu-presentation.md#outputs-other-than-color) has a cost. Normals have their axes as colors: Storm lists those in eye space, `Neye`, and Merlin those in world space, `normal`. usdview also takes an AOV by a typed name; KumiUSD does not.
- **The bounding boxes, the background color and the highlight belong to color,** and OpenUSD leaves them out of the other outputs. With a renderer other than Storm there is then also nothing to pick from, so a click keeps the selection.
- **The settings are those that the renderer lists,** under its own names. The menu has those that are on or off, and the dialog all of them. If the renderer refuses a value, the others go back too, and the message says which one it was. Restore Defaults fills in what the settings had at first, which for Merlin's tone mapping is KumiUSD's own choice, off.
- **Storm's setting for the visibility of the dome light is left out,** because Display > Show Dome Light Textures controls it.
- **Another stage keeps the renderer, the output and the settings,** but starts neither paused nor stopped. None of this is saved when the application closes.
- **Pause and Stop need a renderer that draws in the background.** Neither Storm nor Merlin says that it can do either, so their items are disabled. A stopped renderer starts by itself when the view changes.

Not implemented: the commands that some renderers offer.

The tests [`workbench`](../../tests/workbench/workbench_test.cpp) and [`ui`](../../tests/ui/ui_test.cpp) cover the commands, the menu, the keys and the dialog with a stand-in for the renderer. The native tests check the pixels of depth, IDs and Merlin's normals, show every output that Storm and Merlin list, and change settings by the menu and the dialog. `native.renderer_controls` pauses and stops a [renderer made for the tests](../../tests/renderer/test_renderer.cpp). The other native tests switch to that one and back, and try one that does not start; the one with Storm also switches to Merlin.

## Implemented: Hydra scene debugger and debug flags

| Part | Code |
| --- | --- |
| Reads the scene indices that OpenUSD knows by name, and their inputs | [`SceneIndices`](../../libs/hydra/scene_indices.hpp) |
| The panel | [`ScenePanel`](../../libs/ui/scene_panel.hpp), laid out by [`scene.kumihimo`](../../apps/kumi-usd/views/scene.kumihimo) |
| Lists the debug flags | [`debug_flags`](../../libs/workbench/debug_flags.hpp) |
| The dialog | [`DebugFlagsDialog`](../../libs/ui/debug_flags_dialog.hpp), laid out by [`debug_flags.kumihimo`](../../apps/kumi-usd/views/debug_flags.kumihimo) |

Both are in the Window menu, as in usdview.

- **The scene debugger shows the scene as Hydra passes it on:** the prims of a scene index, the data sources of the selected prim, and the value of the selected data source with its type. It takes the place of the properties and the inspector while it is open, where usdview opens a window.
- **It starts at what the renderer reads.** OpenUSD 26.08 registers only [the last scene index of each render index](https://github.com/PixarAnimationStudios/OpenUSD/blob/v26.08/pxr/imaging/hd/sceneIndexAdapterSceneDelegate.cpp) by name. The list has these, and below each its inputs. An input that several share is listed once. A selected prim stays selected in another scene index, so that the two can be compared.
- **It only looks,** so what is selected or expanded in it belongs to the panel and is no command's. Reading a data source can make Hydra compute it.
- **It waits for the frame after a change of the stage,** as [observations](inspection.md#implemented-snapshots) do, because until then Hydra still refers to prims that may be gone.
- **It follows Hydra after each frame,** at most ten times a second while time passes. It is told that something changed, and then reads again what it shows. While it is closed, it reads nothing and Hydra tells it nothing. It keeps no scene index alive.
- **Values are those of the current frame,** without the other samples of a motion blur, as in usdview. Each table has at most 5,000 rows, and the panel says so if that was not everything.
- **The debug flags are those of all OpenUSD libraries that are loaded,** grouped by the part of the name before the first underscore. They belong to the process, not to the session: another stage keeps them, and nothing saves them. The `TF_DEBUG` environment variable sets them too.
- **What a flag prints goes to the standard output,** not to the window. `debug.flag` takes one exact name, not one of OpenUSD's patterns.

Not implemented: usdview's log of the notices that a scene index sends, and going from a prim in the debugger to that in the stage. Agents get the same by [observations](inspection.md#implemented-snapshots), and set the flags by the same command, but what a flag prints does not reach them.

The test [`ui`](../../tests/ui/ui_test.cpp) operates both, the debugger on a small scene index of its own, and [`workbench`](../../tests/workbench/workbench_test.cpp) covers the command. The native tests open both from the menu and see a matrix follow the time, in the scene that Storm and Merlin draw.

## Implemented: timeline

| Part | Code |
| --- | --- |
| Holds the time and the playback range, and steps through its frames | [`Workbench`](../../libs/workbench/workbench.hpp) |
| Shows the Play button, a slider and the fields Start, End and Frame, and turns input into commands | [`TimelinePanel`](../../libs/ui/timeline_panel.hpp), laid out by [`timeline.kumihimo`](../../apps/kumi-usd/views/timeline.kumihimo) |

- **Frames follow the stage's frame rate** from the start of the playback range, as in usdview, where they are `timeCodesPerSecond / framesPerSecond` apart. Steps wrap around. usdview can also change the step size; KumiUSD cannot yet.
- **Playback follows the clock** and also shows times between frames. usdview plays frame by frame, and falls behind when frames are slow.
- **The playback range starts as the stage's own** and follows it until a person sets another. That one is not written to the stage, lasts while the stage is reopened, and moves the time into it. Setting the stage's own range again returns to following it.
- **The Frame field takes a time between frames** within the range, where usdview goes to the nearest frame. Enter accepts a field's text, and so does leaving the field, as in usdview. Escape gives it up, and leaving also gives up a text that the field cannot take. The field shows two decimals; the time keeps all of them.
- **Left and Right step** unless a control other than the Play button has the focus. In usdview this depends on what the pointer is over.
- While the stage plays, the slider and the fields are updated as often as the property list, at most ten times a second. A field that is being typed into is left alone.

The tests [`workbench`](../../tests/workbench/workbench_test.cpp) and [`ui`](../../tests/ui/ui_test.cpp) cover the commands and the panel without a window or GPU. The native tests click, drag, type and press keys in the window, and compare the pixels at each time.

## Implemented: following stage changes

| Part | Code |
| --- | --- |
| Records the paths that OpenUSD's notices name | [`OpenedStage`](../../libs/usd/opened_stage.hpp) |
| Settles them, and drops only what they can affect | [`Workbench::settle`](../../libs/workbench/workbench.hpp) |
| Tells whether a property can matter to the bounds | [`may_change_bounds`](../../libs/workbench/camera.hpp) |
| Keeps the bounds of the stage in parts | [`StageBounds`](../../libs/workbench/stage_bounds.hpp) |

USD reports changes through notices. The session collects them, settles them at a defined point in the [frame sequence](overview.md#frame-sequence), and advances the revision once for the batch. Notice handlers only record what changed: they do not update the UI or edit the stage, which prevents re-entrant updates.

| Kept | Read again after |
| --- | --- |
| Rows of the prim tree | A resync of a root prim or of one whose parent has a row. During a search or while prototypes are shown, a resync of any prim. Also a change of any visibility, guide visibility or draw mode, while display names are used of any metadata of a prim, and if a shown visibility is animated, of the root. When only the time changes, just the animated ones are read. If the new rows are the same, the former ones stay, so that the panel has nothing to do |
| Properties of the selected prim | A resync of the prim or of an ancestor, and any change of the prim or its properties |
| Value of the selected property | As the properties of its prim, and a change of the root, because the curve of a spline covers the stage's time range |
| Metadata of the selected prim or property | As its properties, and for the root of the stage a change of the root |
| Layer stack and composition of the selection | Any change, because OpenUSD names only some prims when a layer is muted or an empty sublayer is added |
| Bounds of the stage | A resync of any prim, and a change of a property that can place, hide, pose or shape what draws. Then only [the parts that it can affect](#decision-bounds-in-parts) |

- **A resync** is OpenUSD's word for a possible change of structure. In 26.08, changing a prim's type, kind, active state, instancing, variants or value clips resyncs it, and setting a value or other metadata does not.
- **Instances:** a change inside a prototype names the prototype, not the instances' prims, so it counts as a change to everything a proxy could show. For the bounds it is a change of the prototype's instances.
- **When in doubt, it is read again.** For what draws, only material bindings and display colors are known not to matter to the bounds, because plugins can compute an extent from any other property.
- **Cost:** a change that affects nothing shown no longer depends on the size of the stage. One that changes prims [still does](../performance/baselines.md#2026-12-28-kumihimo-0115-and-merlin-0186), because all rows are read again if one of them can differ. The panel then makes only the rows that do, unless they are many or in another order.

The test [`workbench`](../../tests/workbench/workbench_test.cpp) makes 1,500 rounds of random edits to a stage with instances, variants, payloads and materials, and compares what the session kept with reading everything anew. Another 6,000 rounds do so for the bounds alone, with nested point instancers, nested instances, a skeleton animated from elsewhere, components, extents hints and purposes.

### Decision: bounds in parts

The bounds of the stage are kept in parts, and a change of prims measures only the parts that it can affect. A part is the first prim on the way down that is a component, an instance or boundable, or has an extents hint.

**Why.** Every change of prims measured the whole stage again, which took [about 1 s in a production scene](../performance/baselines.md#2026-12-28-bounds-after-a-change-of-prims).

**Why these parts.** Above them, OpenUSD 26.08 only [unites the bounds of children](https://github.com/PixarAnimationStudios/OpenUSD/blob/v26.08/pxr/usd/usdGeom/bboxCache.cpp), aligned with the stage's axes. So the parts give the same bounds as measuring the root. `UsdGeomBBoxCache` itself can only be cleared as a whole.

**Prims that depend on others elsewhere** are measured again with them, also through several steps: point instancers with their prototypes, what is bound to a skeleton or its animation, and boundable prims of plugins with whatever their relationships name.

**What it does not solve**

- A part is as slow as before. One element of that scene takes most of the time by itself.
- Everything is still measured when a stage is opened, when the shown purposes change, and at the first such change after the time has moved, so that all parts are of one time. With very many parts this takes longer than before.

After a change, selection and expanded rows are kept by path where the prim still exists. A selection that no longer resolves is cleared and reported, not silently moved to another prim.

## Projecting to the UI

Large stages must not require one UI row per prim. The prim tree and property lists are projected on demand: children are read when a row is expanded, and only rows near the viewport are realized. Each projection records the stage revision at which it was read. It stays valid over later revisions until [a change that can affect it](#implemented-following-stage-changes).

## Loading

Opening a stage, loading payloads and resolving assets can be slow. Loading should leave the UI responsive, report progress where USD makes it available, and be cancellable where that is safe. A failed open keeps the current session and reports structured diagnostics.

## Open questions

- Which operations can run off the main thread, given USD's threading rules and the Hydra render that reads the same stage.
- Whether one application window should later hold several sessions, and what they share.
- How to follow a change of prims without reading all rows of the tree again. With 100,000 rows, [27 ms](../performance/baselines.md#2026-12-28-kumihimo-0115-and-merlin-0186) pass before the frame, in which this is included.
