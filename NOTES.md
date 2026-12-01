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

## Tape Mode (Draw Shape dropdown)
Goal: "Tape Mode" checkbox inside the Draw Shape dropdown; when ON, Draw Rectangle makes an opaque filled vector rectangle.
Files touched:
- src/core/enums/Action.enum.h: added `TOGGLE_TAPE_MODE` (last, before ENUMERATOR_COUNT).
- src/core/enums/generated/Action.NameMap.generated.h: `"toggle-tape-mode"` (regenerate via `cd src/core/enums && php generateConvert.php`; NEVER hand-edit out of order).
- src/core/control/Control.h/.cpp: `tapeModeEnabled` bool (runtime-only, defaults false), `isTapeModeEnabled()`/`setTapeModeEnabled()` right after the PDF-capture pair.
- src/core/control/actions/ActionProperties.h: `ActionProperties<Action::TOGGLE_TAPE_MODE>` (state bool, initial false, callback mirrors TOGGLE_PDF_REGION_CAPTURE).
- src/core/gui/toolbarMenubar/DrawingTypeComboToolButton.cpp: in createItem(), after shape entries, `gtk_check_button_new_with_label(_("Tape Mode"))` bound to `win.toggle-tape-mode` (same pattern as ToolSelectCombocontrol::appendExtraEntries). Do NOT add to `entries`/Type enum; shape actions untouched.
- src/core/control/tools/BaseShapeHandler.cpp: onButtonPressEvent sets `stroke->setFill(255)` only when tape ON and drawing type == DRAWING_TYPE_RECTANGLE.
Why it works: Draw Rectangle -> PageView::onButtonPressEvent -> RectangleHandler (a BaseShapeHandler). Stroke is a normal vector element; setFill(255) = opaque, renders via StrokeView/ShapeToolView preview, persists in .xopp, is selectable/movable/deletable. Color = current tool color. Tape OFF or non-rectangle shapes unchanged.
Gotchas: state is runtime-only (not saved) per spec; no raster. The generated name map order MUST match Action.enum.h order.

## GitHub Actions
- build-linux-appimage.yml: dispatch + push master, reuses make-installer-linux.yml; ccache+apt cache; AppImage artifact.
