# NOTES

## Selection panel: "Add to current page" (persistent overlay)

Files touched:
- src/core/gui/SelectionPopup.h/.cpp (new): persistent non-grabbing overlay panel; dark rounded box, round ✕ close, row of icon+label buttons from an items table.
- src/core/gui/MainWindow.h/.cpp: owns SelectionPopup (declared before xournal so it outlives page views), getSelectionPopup(); items table lives here (one line per button).
- src/core/gui/PageView.h/.cpp: showSelectionPopup defers via g_idle (past the release-time reselect); hideSelectionPopup; Esc; friend SelectionPopup.
- src/core/gui/XournalView.cpp: clearSelection() hides the panel.
- src/core/control/tools/EditSelection.h/.cpp: duplicateSelection(dx,dy) (clone+move+one InsertsUndoAction); duplicateSelectionOnPage(page,layer) (clone centered on new page, no undo — caller owns it); mouseDown hides panel, mouseUp (non-NONE type) re-shows below selection.
- src/core/control/PageBackgroundChangeController.h/.cpp: copyBackgroundFromOtherPage now public (reused by new page); getPageTypeForNewPages() getter added (toolbar New Page selection).
- ui/xournalpp.css: #selectionPopup dark panel, .selection-popup-close (round ✕), .selection-popup-button styles.

Key functions:
- SelectionPopup::show/hide/getOverlayPosition (SelectionPopup.cpp): overlay child positioned via get-child-position, clamped to scroll area; not pass-through so only its own area takes clicks. showBelowRect anchors below anchorRect (scrolled-window coords), centered, flips above if no room.
- XojPageView::showSelectionPopup (PageView.cpp): g_idle_add_full deferred show, guarded by selection->getView()==this.
- XojPageView::showSelectionPopupBelowSelection (PageView.cpp): deferred show anchored to selection->getBoundingBoxInView() minus scroll pos, after move/resize.
- SelectionPopup item callback: runs (target->*action)() then hides; ✕ hides.
- XojPageView::addSelectionToCurrentPage: 20/zoom offset, EditSelection::duplicateSelection.
- XojPageView::addSelectionToNewPage (PageView.cpp): new XojPage same size; background from toolbar New Page selection (getPageTypeForNewPages): nullopt=copy current (PDF source→Plain/white), PDF/Image selection→Plain/white, else selected type + template color; duplicateSelectionOnPage (centered), Control::insertPage(insertPos, shouldScrollToPage=false) + firePageSelected(source) keeps view on source; ascending clips via weak lastNewPage/lastNewPageSource (insert after last if still after source, else source+1); page InsertDeletePageUndoAction covers page+elements.

Done:
- Panel stays open until a button/✕ click, Esc, or selection cleared/changed; not on focus/release.
- Real vector elements duplicated, single undo step; move/resize/delete unaffected; clicks outside pass to page.
- More actions = one line in the MainWindow items table.
- "Add to new page" row added (xopp-page-add theme icon): new page after current, one undo.
- Popup re-shows after move/resize (below selection, flipping/clamped); hidden during drag; uses selection's current position.
- "Add to new page" centers clones on the new page (20pt top/left margin if larger than page on an axis).
- "Add to new page" background follows the toolbar New Page dropdown; never copies a PDF background (PDF/Image selections and PDF "copy current" fall back to Plain/white).
- "Add to new page" keeps the view on the source page (no scroll/select of the new page) and lands repeated clips in ascending click order (weak refs, doc-recomputed). One undo step per clip.
- Both panel actions now clear the selection via XournalView::clearSelection (Esc/click-away path) so originals return to the page unchanged; panel hides.
- "Capture PDF Region" toggle (Action::TOGGLE_PDF_REGION_CAPTURE, runtime-only, default off) added as a check item in the selection dropdown (ComboToolButton::appendExtraEntries hook → ToolSelectCombocontrol). PageView keeps a captureRegion + CaptureRegionView overlay; on Select-Rectangle release with toggle ON the panel always shows at the release point (only "Add to new page" when nothing selected); box persists until action/Esc/new drag. Add-to-new-page renders the PDF region at ~150 DPI as one Image + clones in-rect elements on top, centered (20pt margin if oversize); non-PDF copies elements only (no-op if none).

Next:
- Verify on GTK build in CI (no local build). Tune panel styling if needed.

## GitHub Actions (previous)
- build-linux-appimage.yml: dispatch + push master, reuses make-installer-linux.yml; ccache+apt cache; AppImage artifact.
