#include "SelectionPopup.h"

#include <algorithm>  // for clamp, max
#include <memory>     // for allocator
#include <tuple>
#include <utility>    // for move, pair

#include <glib-object.h>     // for G_CALLBACK, g_signal_connect
#include <gtk/gtk.h>

#include "gui/PageView.h"      // for XojPageView
#include "util/glib_casts.h"   // for wrap_for_g_callback_v, closure_notify_cb
#include "util/gtk4_helper.h"  // for gtk_box_append
#include "util/i18n.h"         // for _

#include "MainWindow.h"  // for MainWindow
#include "XournalView.h"

using Action = SelectionPopup::Action;

SelectionPopup::SelectionPopup(MainWindow* mainWindow, GtkOverlay* overlay,
                               std::vector<std::tuple<const char*, const char*, Action>> items):
        mainWindow(mainWindow), overlay(overlay) {
    GtkWidget* panel = gtk_box_new(GTK_ORIENTATION_VERTICAL, 4);
    gtk_widget_set_name(panel, "selectionPopup");

    GtkWidget* closeButton = gtk_button_new();
    gtk_widget_set_can_focus(closeButton, false);  // do not steal keyboard focus from the page
    gtk_widget_set_halign(closeButton, GTK_ALIGN_START);
    gtk_widget_set_valign(closeButton, GTK_ALIGN_START);
    gtk_widget_add_css_class(closeButton, "selection-popup-close");
    gtk_widget_set_tooltip_text(closeButton, _("Close"));
    gtk_button_set_child(GTK_BUTTON(closeButton),
                         gtk_image_new_from_icon_name("window-close", GTK_ICON_SIZE_SMALL_TOOLBAR));
    g_signal_connect(closeButton, "clicked",
                     G_CALLBACK(+[](GtkButton*, gpointer data) {
                         auto* self = static_cast<SelectionPopup*>(data);
                         if (XojPageView* target = self->target) {
                             target->clearCaptureRegion();
                         }
                         self->hide();
                     }),
                     this);
    gtk_box_append(GTK_BOX(panel), closeButton);

    GtkWidget* row = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 6);
    gtk_box_append(GTK_BOX(panel), row);

    for (const auto& [icon, label, action]: items) {
        GtkWidget* button = gtk_button_new();
        gtk_widget_set_can_focus(button, false);  // do not steal keyboard focus from the page
        gtk_widget_add_css_class(button, "selection-popup-button");

        GtkWidget* content = gtk_box_new(GTK_ORIENTATION_VERTICAL, 2);
        GtkWidget* image = gtk_image_new_from_icon_name(icon, GTK_ICON_SIZE_LARGE_TOOLBAR);
        GtkWidget* text = gtk_label_new(_(label));
        gtk_box_append(GTK_BOX(content), image);
        gtk_box_append(GTK_BOX(content), text);
        gtk_button_set_child(GTK_BUTTON(button), content);

        using State = std::pair<SelectionPopup*, Action>;
        g_signal_connect_data(button, "clicked",
                              G_CALLBACK(+[](GtkButton*, gpointer data) {
                                  auto* state = static_cast<State*>(data);
                                  SelectionPopup* self = state->first;
                                  Action action = state->second;
                                  if (XojPageView* target = self->target) {
                                      (target->*action)();
                                  }
                                  self->hide();
                              }),
                              new State(this, action), xoj::util::closure_notify_cb<State>, (GConnectFlags)0);

        gtk_box_append(GTK_BOX(row), button);
        this->actionButtons.emplace_back(action, button);
    }

    this->widget.reset(panel, xoj::util::adopt);
    gtk_widget_hide(this->widget.get());

    gtk_overlay_add_overlay(overlay, this->widget.get());
    // The panel is an overlay child; only its own area takes input, so clicks outside go to the page.
    gtk_overlay_set_overlay_pass_through(overlay, this->widget.get(), false);

    this->signals.emplace_back(std::make_pair(
            G_OBJECT(overlay),
            g_signal_connect(overlay, "get-child-position", xoj::util::wrap_for_g_callback_v<getOverlayPosition>,
                             this)));
}

SelectionPopup::~SelectionPopup() {
    for (auto& s: this->signals) {
        g_signal_handler_disconnect(s.first, s.second);
    }
    gtk_overlay_remove_overlay(this->overlay, this->widget.get());
}

void SelectionPopup::show(XojPageView* target, int x, int y, bool showCurrentPageAction, bool showNewPageAction,
                          bool showLibraryAction) {
    this->target = target;
    this->position = xoj::util::Point<int>{x, y};
    this->belowRect = false;

    // Hide first so the overlay re-queries get-child-position and moves the panel to the new anchor.
    gtk_widget_hide(this->widget.get());
    gtk_widget_show_all(this->widget.get());

    // Set per-button visibility after show_all (which would otherwise show everything).
    for (const auto& [action, button]: this->actionButtons) {
        bool visible = true;
        if (action == &XojPageView::addSelectionToCurrentPage) {
            visible = showCurrentPageAction;
        } else if (action == &XojPageView::addSelectionToLibrary) {
            visible = showLibraryAction;
        } else if (action == &XojPageView::addSelectionToNewPage) {
            visible = showNewPageAction;
        }
        gtk_widget_set_visible(button, visible);
    }
    gtk_widget_queue_resize(GTK_WIDGET(this->overlay));
}

void SelectionPopup::showBelowRect(XojPageView* target, GdkRectangle rect) {
    this->target = target;
    this->belowRect = true;
    this->anchorRect = rect;

    // Hide first so the overlay re-queries get-child-position and moves the panel to the new anchor.
    gtk_widget_hide(this->widget.get());
    gtk_widget_show_all(this->widget.get());
    for (const auto& [action, button]: this->actionButtons) {
        gtk_widget_set_visible(button, true);
    }
    gtk_widget_queue_resize(GTK_WIDGET(this->overlay));
}

void SelectionPopup::hide() {
    if (!this->widget) {
        return;
    }
    gtk_widget_hide(this->widget.get());
    this->target = nullptr;
    this->belowRect = false;
}

void SelectionPopup::hideIfTarget(const XojPageView* view) {
    if (this->target == view) {
        this->hide();
    }
}

bool SelectionPopup::isVisible() const { return this->widget && gtk_widget_get_visible(this->widget.get()); }

auto SelectionPopup::getOverlayPosition(GtkOverlay* overlay, GtkWidget* widget, GdkRectangle* alloc,
                                        SelectionPopup* self) -> bool {
    if (self->widget.get() != widget) {
        return false;
    }

    GtkRequisition natural;
    gtk_widget_get_preferred_size(widget, nullptr, &natural);
    alloc->width = natural.width;
    alloc->height = natural.height;

    // Keep the panel inside the visible scroll area
    GtkWidget* scrolledWindow = nullptr;
    if (XournalView* xournal = self->mainWindow->getXournal()) {
        scrolledWindow = gtk_widget_get_ancestor(xournal->getWidget(), GTK_TYPE_SCROLLED_WINDOW);
    }

    constexpr int gap = 8;
    int x;
    int y;

    if (self->belowRect) {
        // Anchor below the selection, horizontally centered; flip above if there is no room below.
        const GdkRectangle& r = self->anchorRect;
        x = r.x + r.width / 2 - alloc->width / 2;
        y = r.y + r.height + gap;
        if (scrolledWindow) {
            const int swHeight = gtk_widget_get_allocated_height(scrolledWindow);
            if (y + alloc->height + gap > swHeight) {
                y = r.y - gap - alloc->height;
            }
        }
    } else {
        x = self->position.x + gap;
        y = self->position.y + gap;
    }

    if (scrolledWindow) {
        const int swWidth = gtk_widget_get_allocated_width(scrolledWindow);
        const int swHeight = gtk_widget_get_allocated_height(scrolledWindow);
        x = std::clamp(x, gap, std::max(gap, swWidth - alloc->width - gap));
        y = std::clamp(y, gap, std::max(gap, swHeight - alloc->height - gap));
    }

    alloc->x = x;
    alloc->y = y;

    if (scrolledWindow) {
        gtk_widget_translate_coordinates(scrolledWindow, GTK_WIDGET(overlay), alloc->x, alloc->y, &alloc->x,
                                         &alloc->y);
    }

    return true;
}
