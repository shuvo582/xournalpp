# NOTES

## Selection panel + Clips sidebar + Capture

Files touched:
- src/core/gui/SelectionPopup.h/.cpp: persistent overlay panel; action buttons from a table; show() takes per-action visibility (current/new page/library).
- src/core/gui/MainWindow.h/.cpp: owns SelectionPopup + items table (Add to current/new page/library).
- src/core/gui/PageView.h/.cpp: show/hide selection popup; addSelectionToCurrentPage/NewPage/Library; CaptureRegion overlay; buildCaptureContents() shared helper; any page press clears the capture box.
- src/core/gui/XournalView.h/.cpp: clearCaptureRegions() (all views) called from pageSelected (page change / scroll focus).
- src/core/control/Control.h/.cpp: setPdfRegionCaptureEnabled (off clears box); toolChanged clears box when leaving Select-Rect.
- src/core/control/tools/ClipsManager.h/.cpp: listClips / saveSelection / saveElements / insertClip / deleteClip + change callback; writes a 128px preview into the .xopp and a 140px-wide clip-N.png next to it (renderClipPng/ensureClipPreview/previewPath); deleteClip removes both.
- src/core/gui/sidebar/clips/SidebarClipsPage.h/.cpp: GtkListBox of clips; row = 140px thumbnail + name + "✕" delete button; click inserts and selects, right-click Delete too; reload renders missing PNGs.
- src/core/gui/sidebar/Sidebar.cpp: adds SidebarClipsPage tab.
- src/core/control/PageBackgroundChangeController.h/.cpp: getPageTypeForNewPages + public copyBackgroundFromOtherPage.
- ui/xournalpp.css: #selectionPopup styles.

Key functions:
- buildCaptureContents (PageView.cpp): region-local elements (image first, vectors on top); nullopt on zero-size/render failure.
- XojPageView::addCaptureRegionToNewPage: uses helper, shifts content to center on new page, one page-insert undo.
- XojPageView::addSelectionToLibrary: capture box -> helper + ClipsManager::saveElements; else saveSelection; then clear box + selection + hide.
- ClipsManager::saveElements: tight Plain/white page + preview, SaveHandler -> config/clips/clip-N.xopp; next free N; change callback.
- ClipsManager::insertClip: LoadHandler, clones all elements (image + strokes) centered on visible page part, adds one InsertsUndoAction, then selects the inserted clones (draggable).
- XojPageView::addSelectionToCurrentPage: EditSelection::duplicateSelection now returns clones; originals stay unselected, the new copy becomes the active selection.
- SidebarClipsPage: reload() rebuilds rows and renders missing clip-N.png; row-activated inserts; "✕" button (idle delete) and right-click GtkMenu Delete remove .xopp + .png.

Done:
- Popup: Add to current page (duplicates, keeps the new copy selected); new page / library clear selection + hide. Esc/selection change hides.
- Capture: panel shows Add-to-library next to Add-to-new-page on PDF source; both share buildCaptureContents; box cleared on ✕, Esc, any page press, page change/scroll focus, toggle off, tool change, and every panel action.
- Clips: one .xopp per clip "Clip N" with thumbnail; insert editable + single undo; Delete removes file and row.

Next:
- Verify on GTK3 build in CI (no local build). Tune styling if needed.

## Tape Mode (Draw Shape dropdown) - cover/peek
UX: A "Tape Mode" checkbox in the Draw Shape dropdown (default OFF, runtime only). When ON, Draw Rectangle draws a solid
opaque rectangle in the CURRENT tool color. While dragging you only see the rectangle OUTLINE (so you can see the area
being covered); on release it becomes a solid fill. Press-and-hold ~400ms (still) on a placed tape reveals what it hides
(peek): the tape becomes a thin DASHED OUTLINE in its own colour, content visible inside; releasing restores the solid
tape. Peek works with pen, hand/scroll and select tools (not highlighter); with the pen, a drag before the timer draws
normally, a hold peeks and commits nothing. Tape is a normal vector Stroke: selectable/movable/deletable, saved in
.xopp, no raster. Deleting: (a) Edit > "Remove all tapes" removes every tape on the current page (one undo);
(b) Eraser "erase tape only" mode deletes tapes whole and never touches notes; (c) the delete-stroke eraser also removes
a whole tape.
Files/functions (all minimal edits on top of the existing tape commit):
- src/core/enums/Action.enum.h: `TOGGLE_TAPE_MODE`, `REMOVE_ALL_TAPES` (both before ENUMERATOR_COUNT).
- src/core/enums/generated/Action.NameMap.generated.h: `"toggle-tape-mode"`, `"remove-all-tapes"` (regenerate: `cd src/core/enums && php generateConvert.php`; order MUST match the enum).
- src/core/control/Control.h/.cpp: `tapeModeEnabled` (runtime-only, false), `isTapeModeEnabled()/setTapeModeEnabled()`.
- src/core/control/actions/ActionProperties.h: `ActionProperties<Action::TOGGLE_TAPE_MODE>` (bool state, initial false, mirrors TOGGLE_PDF_REGION_CAPTURE).
- src/core/gui/toolbarMenubar/DrawingTypeComboToolButton.cpp (createItem): appends `gtk_check_button_new_with_label(_("Tape Mode"))` bound to `win.toggle-tape-mode` (same pattern as ToolSelectCombocontrol::appendExtraEntries). Not added to `entries`/Type enum.
- src/core/control/tools/BaseShapeHandler.cpp: press -> if tape+rectangle `stroke->setFill(-1)` (outline preview); release -> same condition `stroke->setFill(255)` before addElement/undo (solid, current color). Stroke color already set by InputHandler::createStroke.
- src/core/model/Stroke.h/.cpp: transient `bool revealed` + `isRevealed()/setRevealed()`. NOT serialized, NOT copied by cloneStroke() (never saved/duplicated).
- src/core/view/StrokeView.cpp (draw): when `s->isRevealed()`, draw only a thin dashed OUTLINE (tape colour, 0.9 alpha) via StrokeViewHelper::pathToCairo then return (content shows through).
- DELETE (new): `Control::removeAllTapes()` (Control.cpp) removes every opaque PEN-filled stroke on the current page via DeleteUndoAction (one undo); Action `REMOVE_ALL_TAPES` (ActionProperties callback) + menu item "Remove all tapes" in ui/mainmenubar.xml Edit section. Eraser: new `ERASER_TYPE_ERASE_TAPE_ONLY` in ToolEnums.h (+ eraserTypeNames) wired in ToolMenuHandler eraser popover, ButtonConfigGui + settingsButtonConfig.glade (index 4), ToolHandler save/load "eraseTapeOnly"; EraseHandler::eraseStroke deletes tapes whole (bbox hit-test, not outline) and ignores non-tape strokes.
- src/core/gui/PageView.h/.cpp: peek logic. `findTapeAt(x,y)` = topmost PEN stroke with getFill()==255 whose bbox contains the point (bbox test is fine since tapes are axis-aligned rectangles). On press with TOOL_PEN / TOOL_HAND / `isSelectToolType` -> startTapePeek (records start, arms `TAPE_PEEK_DELAY_MS`=400 `g_timeout_add`, members `tapePeekTimer` + `peekedTape`). Timeout -> setRevealed(true)+rerenderRect(bbox); if a pen shape is in progress it is aborted (inputHandler->onSequenceCancelEvent + reset, WITHOUT touching currentSequenceDeviceId) so a hold commits nothing. Motion beyond `TAPE_PEEK_MOVE_TOLERANCE`=4pt cancels ONLY while the timer is pending (after reveal, movement is ignored). Release/onSequenceCancelEvent/destructor -> cancelTapePeek(true) (restores). Helpers: startTapePeek/cancelTapePeek/setPeekedTapeRevealed/tapePeekTimeout.
- src/core/control/tools/EditSelection.h/.cpp + EditSelectionContents.h/.cpp: `invalidateCachedView()` (public wrapper over deleteViewBuffer) so a floating Select-Object tape redraws hidden/visible on peek. Called from setPeekedTapeRevealed when the tape is the active selection (+ xournal->repaintSelection(true)).
Why: Draw Rectangle -> PageView::onButtonPressEvent -> RectangleHandler(BaseShapeHandler). Preview = ShapeToolView drawing stroke->getFill(); peek hides via StrokeView; rerenderRect schedules a real re-render. Peek only lives during one press (release always clears), so no dangling pointer on delete/undo.
Known limitations (accepted): (1) a long-press peek that ends in release with a select tool can also select the tape (tap still registered); (2) a tape that is ALREADY selected is grabbed by the selection-move path before reaching the page, so deselect first to re-peek; (3) hand/scroll tool motion goes to scrolling (never reaches onMotionNotifyEvent), so scrolling while holding ~400ms over a tape may reveal mid-scroll — release restores. Revert hand-tool peek here if it interferes with scrolling.
Gotchas: tape state runtime-only; no raster; generated name map order matters; getSelectedLayer() is the hit-test layer (peek ignores other layers/tapes).

## GitHub Actions
- build-linux-appimage.yml: dispatch + push master, reuses make-installer-linux.yml; ccache+apt cache; AppImage artifact.
