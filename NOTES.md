# NOTES

## Selection panel + Clips sidebar

Files touched:
- src/core/gui/SelectionPopup.h/.cpp (new earlier): persistent overlay panel; action buttons from a table.
- src/core/gui/MainWindow.h/.cpp: owns SelectionPopup + items table; "Add to library" row (document-save icon).
- src/core/gui/PageView.h/.cpp: showSelectionPopup/showSelectionPopupBelowSelection/hideSelectionPopup; addSelectionToCurrentPage/addSelectionToNewPage/addSelectionToLibrary; CaptureRegion overlay.
- src/core/control/tools/EditSelection.h/.cpp: duplicateSelection / duplicateSelectionOnPage(At).
- src/core/control/tools/ClipsManager.h/.cpp (new): listClips / saveSelection / insertClip / deleteClip + change callback.
- src/core/gui/sidebar/clips/SidebarClipsPage.h/.cpp (new): GtkListBox of clips; click inserts, right-click Delete.
- src/core/gui/sidebar/Sidebar.cpp: adds SidebarClipsPage tab.
- src/core/control/PageBackgroundChangeController.h/.cpp: getPageTypeForNewPages + public copyBackgroundFromOtherPage.
- ui/xournalpp.css: #selectionPopup styles.

Key functions:
- SelectionPopup::show/hide/getOverlayPosition: overlay child, non-grabbing; showBelowRect anchors below selection.
- XojPageView::showSelectionPopup: g_idle deferred; guarded by selection->getView()==this.
- XojPageView::addSelectionToLibrary: ClipsManager::saveSelection, then clearCaptureRegion + xournal->clearSelection + hideSelectionPopup.
- ClipsManager::saveSelection: clones selection (+pending move) onto a tight Plain/white XojPage, SaveHandler -> config/clips/clip-N.xopp; next free N; fires change callback.
- ClipsManager::insertClip: LoadHandler loads clip, clones elements, centers on visible part of current page (clamped, fallback page center), one InsertsUndoAction.
- ClipsManager::listClips/deleteClip: scan/remove config/clips/clip-N.xopp, sorted by N.
- SidebarClipsPage: reload() rebuilds rows; row-activated inserts; right-click GtkMenu Delete; refresh via ClipsManager change callback.

Done:
- Popup: Add to current page / Add to new page / Add to library (all clear selection + hide popup). Esc/selection change hides.
- New-page clip: background follows New Page dropdown, never copies PDF bg; keeps view on source; ascending order; one undo per clip.
- Capture PDF Region toggle: Select-Rectangle release can always show panel; PDF region rendered ~150 DPI as Image + cloned elements, one undo.
- Clips: saved as one .xopp per clip, named "Clip N"; insert is editable + single undo; Delete removes file and row.
- Layout/typing: changes defer via g_idle past release handling; panel clamped to scroll area.

Next:
- Verify on GTK3 build in CI (no local build). Tune panel/clips styling if needed.

## GitHub Actions
- build-linux-appimage.yml: dispatch + push master, reuses make-installer-linux.yml; ccache+apt cache; AppImage artifact.
