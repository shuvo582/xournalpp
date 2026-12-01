/*
 * Xournal++
 *
 * A small persistent floating panel shown after a selection, with actions on the selection
 *
 * @author Xournal++ Team
 * https://github.com/xournalpp/xournalpp
 *
 * @license GNU GPLv2 or later
 */

#pragma once

#include <tuple>
#include <utility>
#include <vector>

#include <gdk/gdk.h>  // for GdkRectangle
#include <glib.h>     // for gboolean
#include <gtk/gtk.h>  // for GtkWidget, GtkOverlay

#include "util/Point.h"             // for Point
#include "util/raii/GObjectSPtr.h"  // for WidgetSPtr

class MainWindow;
class XojPageView;

/**
 * Anchored, non-grabbing overlay panel with a close button and a row of action buttons.
 * It is added to the main GtkOverlay, so it never grabs input and outside clicks reach the page.
 * It only hides when an action/close button is clicked, on Escape, or when the selection changes.
 */
class SelectionPopup {
public:
    using Action = void (XojPageView::*)();

    /**
     * @param mainWindow the main window, used to locate the overlay and the xournal widget
     * @param items list of buttons: {icon name, label, XojPageView member callback}
     */
    SelectionPopup(MainWindow* mainWindow, GtkOverlay* overlay,
                   std::vector<std::tuple<const char*, const char*, Action>> items);
    SelectionPopup(const SelectionPopup&) = delete;
    SelectionPopup& operator=(const SelectionPopup&) = delete;
    ~SelectionPopup();

public:
    /// Show the panel anchored at the provided point (widget-coordinates) for the given target page view.
    void show(XojPageView* target, int x, int y, bool showCurrentPageAction = true, bool showNewPageAction = true,
              bool showLibraryAction = true);

    /**
     * Show the panel just below the given rectangle (scrolled-window coordinates), horizontally centered on it,
     * flipping above when there is no room below, clamped to the visible area.
     */
    void showBelowRect(XojPageView* target, GdkRectangle rect);

    /// Hide the panel (the current selection is left untouched).
    void hide();

    /// Hide the panel only if it currently targets the given page view (e.g. when that view is destroyed).
    void hideIfTarget(const XojPageView* view);

    bool isVisible() const;

private:
    static bool getOverlayPosition(GtkOverlay* overlay, GtkWidget* widget, GdkRectangle* alloc, SelectionPopup* self);

private:
    MainWindow* mainWindow;
    GtkOverlay* overlay;

    xoj::util::raii::WidgetSPtr widget;

    XojPageView* target = nullptr;
    xoj::util::Point<int> position{};
    bool belowRect = false;
    GdkRectangle anchorRect{};

    /// Action buttons, in table order, for per-show visibility control.
    std::vector<std::pair<Action, GtkWidget*>> actionButtons;

    std::vector<std::pair<GObject*, gulong>> signals;
};
