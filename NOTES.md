# NOTES

## Smart Shape v2 (GoodNotes-style) + Auto-Select
Toggle: small "v2" check on the SAME ROW as the Stroke recognizer entry in the DRAW combo popover.
Runtime-only (default OFF, not saved). Works with the NORMAL pen/highlighter (no need to pick "Stroke recognizer"):
only a trailing stationary hold snaps; a quick stroke stays ordinary handwriting. When ON, legacy v1 is skipped.
- src/core/enums/Action.enum.h + generated/Action.NameMap.generated.h: `TOGGLE_SMART_SHAPE_V2` / "toggle-smart-shape-v2" (order matches enum; regenerate via `php generateConvert.php`).
- src/core/control/control/actions/ActionProperties.h: bool state, calls `Control::setSmartShapeV2Enabled`.
- src/core/control/Control.h/.cpp: `smartShapeV2Enabled` + getter/setter.
- src/core/gui/toolbarMenubar/DrawingTypeComboToolButton.h/.cpp: Entry gains `Action action`; `createPopoverEntry` special-cases `TOOL_DRAW_SHAPE_RECOGNIZER` and returns a row `[recognizer toggle][v2 check]` bound to `win.toggle-smart-shape-v2`. Works with the user's "Minimal Top Copy" toolbar (uses DRAW).
- src/core/control/shaperecognizer/SmartShapeRecognizer.h/.cpp (new): RDP simplify -> line (open, whole stroke within max(5, 6% len) of start->end; within 12deg of an axis snaps perfectly flat/upright, other angles kept), rectangle (closed, 4-6 real corners and polygon fills >72% of bbox), circle/ellipse (least-squares Kasa fit, RMSE/r<0.15; angular coverage >=0.82 closed or >=0.70 for a gapped loop; axis-aligned ellipse when aspect >1.25). If nothing matches the raw stroke is left untouched (no bbox fallback). Rectangle pads 10px around union of intersecting page elements (else stroke bbox). Style via `applyStyleFrom`.
- src/core/control/tools/StrokeHandler.h/.cpp: 500 ms hold timer (`GSourceURef`), armed on press when v2 + TOOL_PEN (normal pen, no need to pick "Stroke recognizer"); restarts on >4pt move so normal drawing never snaps; on fire runs SmartShapeRecognizer, replaces the live stroke, then `SelectionFactory::createFromElementOnActiveLayer` + `XournalView::setSelection` => shape immediately selected. Timer cancelled on release/cancel. v2 path bypasses v1.

## Selection panel + Clips sidebar + Capture
Files:
- src/core/gui/SelectionPopup.h/.cpp: persistent overlay panel; show() takes per-action visibility.
- src/core/gui/MainWindow.h/.cpp: owns SelectionPopup + items table.
- src/core/gui/PageView.h/.cpp: show/hide popup; addSelectionTo{CurrentPage,NewPage,Library}; CaptureRegion overlay; buildCaptureContents() helper; addCaptureRegionToNewPage.
- src/core/gui/XournalView.h/.cpp: clearCaptureRegions() on page change / scroll focus.
- src/core/control/Control.h/.cpp: setPdfRegionCaptureEnabled; toolChanged clears box.
- src/core/control/tools/ClipsManager.h/.cpp: listClips/saveSelection/saveElements/insertClip/deleteClip + change callback; .xopp + clip-N.png preview.
- src/core/gui/sidebar/clips/SidebarClipsPage.h/.cpp + Sidebar.cpp: Clips tab (thumbnail, insert, delete).
- src/core/control/PageBackgroundChangeController.h/.cpp: getPageTypeForNewPages + copyBackgroundFromOtherPage.
- ui/xournalpp.css: #selectionPopup.

Key: buildCaptureContents (region-local elements); addSelectionToLibrary (capture -> ClipsManager::saveElements); insertClip clones centered + one InsertsUndoAction then selects; addSelectionToCurrentPage duplicates and selects the new copy.

## Tape Mode (Draw Shape dropdown) - cover/peek
Runtime-only checkbox; Draw Rectangle fills opaque current color (outline while dragging). Hold ~400ms on a tape to peek (dashed outline, content visible); release restores. Works pen/hand/select. Tape = normal PEN stroke (fill 255), saved in .xopp. Edit > "Remove all tapes"; eraser "erase tape only".
- Action.enum.h / NameMap: TOGGLE_TAPE_MODE, REMOVE_ALL_TAPES.
- Control.h/.cpp: tapeModeEnabled + is/set; removeAllTapes().
- ActionProperties.h: TOGGLE_TAPE_MODE (bool), REMOVE_ALL_TAPES.
- DrawingTypeComboToolButton.cpp: "Tape Mode" check.
- BaseShapeHandler.cpp: outline on press, fill 255 on release.
- Stroke.h/.cpp: transient `revealed` + is/set (not serialized/cloned).
- StrokeView.cpp: revealed -> thin dashed outline only.
- PageView.h/.cpp: findTapeAt/startTapePeek/cancelTapePeek/setPeekedTapeRevealed/tapePeekTimeout (400ms, 4pt tolerance).
- EditSelection.h/.cpp: invalidateCachedView() for floating selected tape.
Known limits: tap after peek may select tape; already-selected tape is grabbed by move path; hand-tool scroll can reveal mid-scroll then restore.

## GitHub Actions
- build-linux-appimage.yml: dispatch + push master, reuses make-installer-linux.yml; ccache+apt cache; AppImage artifact.

## Defaults: Minimal Top Copy, page template, last file, Features tab
- resources-templates/toolbar.ini.in: stock `[Minimal Top Copy]` (LASER_POINTER after HIGHLIGHTER).
- Settings.cpp `DEFAULT_TOOLBAR = "Minimal Top Copy"`; loadDefault autoloadMostRecent=true;
  pageTemplate = copyLastPageSize+Settings, 1360x630, isodotted, #fee7c4.
- Laser already in-tree (LaserPointerHandler/View, ToolEnums 23/24, ToolMenuHandler LASER_POINTER) - layout only.
- Settings.h/.cpp: persisted `featureSmartShapeV2Enabled`, `featureTapeModeEnabled`, `featureReturnToPenAfterShape`
  (load/save keys = member names; defaults off/off/on).
- Control.cpp ctor seeds tape/v2 from Settings; `setTapeModeEnabled`/`setSmartShapeV2Enabled` persist;
  `returnToPenAfterDrawingShape()` = skip if v2/tape/disabled, else select TOOL_PEN + reset drawing type.
- ActionProperties.h TOGGLE_TAPE_MODE/TOGGLE_SMART_SHAPE_V2 initialState read Control (survives restart).
- BaseShapeHandler.cpp onButtonReleaseEvent end calls `control->returnToPenAfterDrawingShape()` (rect/ellipse/arrow/line/coord; Spline untouched).
- ui/settings.glade: "Features" tab (pos 13) cbFeatureSmartShapeV2/cbFeatureTapeMode/cbFeatureReturnToPen;
  SettingsDialog load/save wires them (save fires action state changes).

## Fixes
- settings.glade duplicate id: Features viewport uses `sidFeatureViewport` (was clashing `sid201`; duplicate ids make
  gtk_builder_new_from_file abort -> SIGTRAP on Preferences). Validate with Gtk.Builder add_from_file before push.
- ToolbarModel::parseGroup (`gui/toolbarMenubar/model/ToolbarModel.cpp`): `if (existsId(group)) return;` so a custom
  toolbar.ini reusing a built-in id (e.g. `[Minimal Top Copy]`) is skipped; predefined wins, no duplicate/both-selected.
- AppImage theme: `linux-setup/build_appimage.sh` patches downloaded `linuxdeploy-plugin-gtk.sh` so the color-scheme
  unknown-case falls back to dark (# xpp-dark-fallback) instead of light; light probe untested -> old AppImage forced
  Adwaita:light so toolbar looked light vs the official .deb's system Adwaita-dark. prefer-light and APPIMAGE_GTK_THEME
  still honoured; idempotent grep guard.

## Rules
- Never build locally; build only in GitHub Actions. Minimal literal edits, GTK3, no new deps.
