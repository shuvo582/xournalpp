# NOTES

## Selection popup: "Add to current page"

Files touched:
- src/core/gui/PageView.h: added showSelectionPopup/hideSelectionPopup/addSelectionToCurrentPage, selectionPopup member, friend XournalView.
- src/core/gui/PageView.cpp: show popup after TOOL_SELECT_RECT release; hide on page press, Esc, selection clear; duplicate action.
- src/core/control/tools/EditSelection.h/.cpp: added duplicateSelection(dx,dy) (vector clone + move + one InsertsUndoAction).
- src/core/gui/XournalView.cpp: clearSelection() hides popups on all page views.

Key functions:
- XojPageView::showSelectionPopup (PageView.cpp): builds GtkPopover, item table (one line per action).
- XojPageView::addSelectionToCurrentPage (PageView.cpp): 20px offset = 20/zoom, calls EditSelection::duplicateSelection.
- EditSelection::duplicateSelection (EditSelection.cpp): clones getInsertionOrder(), moves, layer->addElement, fireRangeChanged, InsertsUndoAction.
- XojPageView::hideSelectionPopup (PageView.cpp): popdown; popover is created once per page and destroyed with the page.

Done:
- Popup appears at rect-select release point with "Add to current page"; non-modal so move/resize/delete unaffected.
- Duplicate is real vector elements offset ~20px, single undo step; original selection preserved.
- Closes on click-away (page press / selection clear) and Esc.

Next:
- Add more popup items via the `items[]` table in showSelectionPopup (one line each).
- Verify on GTK build in CI (no local build).

Fix (CI 46479612502): removed gtk_popover_set_has_arrow (GTK4-only, absent in GTK3 build); popover keeps default arrow.

## GitHub Actions (previous)
- build-linux-appimage.yml: dispatch + push master, reuses make-installer-linux.yml; ccache+apt cache; AppImage artifact.
