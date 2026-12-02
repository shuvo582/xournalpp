# NOTES

## Smart Shape v2 (GoodNotes-style) + Auto-Select
Toggle: small "v2" check on the SAME ROW as the Stroke recognizer entry in the DRAW combo popover.
Runtime-only (default OFF, not saved). When ON, legacy v1 recognizer is skipped; when OFF, v1 behaves as before.
- src/core/enums/Action.enum.h + generated/Action.NameMap.generated.h: `TOGGLE_SMART_SHAPE_V2` / "toggle-smart-shape-v2" (order matches enum; regenerate via `php generateConvert.php`).
- src/core/control/control/actions/ActionProperties.h: bool state, calls `Control::setSmartShapeV2Enabled`.
- src/core/control/Control.h/.cpp: `smartShapeV2Enabled` + getter/setter.
- src/core/gui/toolbarMenubar/DrawingTypeComboToolButton.h/.cpp: Entry gains `Action action`; `createPopoverEntry` special-cases `TOOL_DRAW_SHAPE_RECOGNIZER` and returns a row `[recognizer toggle][v2 check]` bound to `win.toggle-smart-shape-v2`. Works with the user's "Minimal Top Copy" toolbar (uses DRAW).
- src/core/control/shaperecognizer/SmartShapeRecognizer.h/.cpp (new): RDP simplify -> line (open, 2 pts), rectangle (closed, 4 corners after dropping collinear), circle/ellipse (closed, smooth -> least-squares Kasa circle fit; axis-aligned ellipse when aspect >1.25), else bounding-box fallback. Rectangle pads 10px around union of intersecting page elements (falls back to stroke bbox). Style copied via `applyStyleFrom`.
- src/core/control/tools/StrokeHandler.h/.cpp: 500 ms hold timer (`GSourceURef`), armed on press when v2+SHAPE_RECOGNIZER; restarts on >4pt move; on fire runs SmartShapeRecognizer, replaces the live stroke, then `SelectionFactory::createFromElementOnActiveLayer` + `XournalView::setSelection` => shape immediately selected. Timer cancelled on release/cancel. v2 path bypasses v1.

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

## Rules
- Never build locally; build only in GitHub Actions. Minimal literal edits, GTK3, no new deps.
