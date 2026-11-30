# NOTES

## Selection panel: "Add to current page" (persistent overlay)

Files touched:
- src/core/gui/SelectionPopup.h/.cpp (new): persistent non-grabbing overlay panel; dark rounded box, round ✕ close, row of icon+label buttons from an items table.
- src/core/gui/MainWindow.h/.cpp: owns SelectionPopup (declared before xournal so it outlives page views), getSelectionPopup(); items table lives here (one line per button).
- src/core/gui/PageView.h/.cpp: showSelectionPopup defers via g_idle (past the release-time reselect); hideSelectionPopup; Esc; friend SelectionPopup.
- src/core/gui/XournalView.cpp: clearSelection() hides the panel.
- src/core/control/tools/EditSelection.h/.cpp: duplicateSelection(dx,dy) (clone+move+one InsertsUndoAction) — unchanged from prior commit.
- ui/xournalpp.css: #selectionPopup dark panel, .selection-popup-close (round ✕), .selection-popup-button styles.

Cause of flash: PenInputHandler re-sets the selection right after onButtonReleaseEvent (setSelection -> clearSelection), which hid the popover immediately. Fixed by deferring show to an idle and using a non-grabbing overlay panel.

Key functions:
- SelectionPopup::show/hide/getOverlayPosition (SelectionPopup.cpp): overlay child positioned via get-child-position, clamped to scroll area; not pass-through so only its own area takes clicks.
- XojPageView::showSelectionPopup (PageView.cpp): g_idle_add_full deferred show, guarded by selection->getView()==this.
- SelectionPopup item callback: runs (target->*action)() then hides; ✕ hides.
- XojPageView::addSelectionToCurrentPage: 20/zoom offset, EditSelection::duplicateSelection.

Done:
- Panel stays open until a button/✕ click, Esc, or selection cleared/changed; not on focus/release.
- Real vector elements duplicated, single undo step; move/resize/delete unaffected; clicks outside pass to page.
- More actions = one line in the MainWindow items table.

Next:
- Add "Add to new page"/"Add to library" rows (new SelectionPopup::Action methods).
- Verify on GTK build in CI (no local build). Tune panel styling if needed.

## GitHub Actions (previous)
- build-linux-appimage.yml: dispatch + push master, reuses make-installer-linux.yml; ccache+apt cache; AppImage artifact.
