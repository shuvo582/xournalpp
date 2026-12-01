#include "SidebarClipsPage.h"

#include <string>
#include <vector>

#include <glib-object.h>  // for G_CALLBACK
#include <gtk/gtk.h>      // for gtk...

#include "control/Control.h"               // for Control
#include "control/tools/ClipsManager.h"    // for ClipsManager, ClipInfo
#include "util/gtk4_helper.h"              // for gtk_list_box_append
#include "util/i18n.h"                     // for _
#include "util/safe_casts.h"               // for round_cast

#include "filesystem.h"  // for path

namespace {
const char* clipPathKey = "xopp-clip-path";
constexpr int CLIP_THUMBNAIL_WIDTH = 140;
}

SidebarClipsPage::SidebarClipsPage(Control* control):
        AbstractSidebarPage(control), iconNameHelper(control->getSettings()) {
    this->scrolledWindow = gtk_scrolled_window_new();
    g_object_ref(this->scrolledWindow);
    gtk_widget_set_vexpand(this->scrolledWindow, true);
    gtk_scrolled_window_set_policy(GTK_SCROLLED_WINDOW(this->scrolledWindow), GTK_POLICY_AUTOMATIC,
                                   GTK_POLICY_AUTOMATIC);

    this->listBox = GTK_LIST_BOX(gtk_list_box_new());
    gtk_list_box_set_selection_mode(this->listBox, GTK_SELECTION_SINGLE);
    gtk_scrolled_window_set_child(GTK_SCROLLED_WINDOW(this->scrolledWindow), GTK_WIDGET(this->listBox));
    gtk_widget_show_all(this->scrolledWindow);

    g_signal_connect(this->listBox, "row-activated", G_CALLBACK(rowActivated), this);
    g_signal_connect(this->listBox, "button-press-event", G_CALLBACK(rowButtonPress), this);

    // After a clip is saved/deleted, refresh this tab (only while it is visible).
    ClipsManager::setChangeCallback([this] {
        if (this->scrolledWindow && gtk_widget_get_visible(this->scrolledWindow)) {
            reload();
        }
    });

    reload();
}

SidebarClipsPage::~SidebarClipsPage() {
    ClipsManager::clearChangeCallback();
    g_object_unref(this->scrolledWindow);
}

void SidebarClipsPage::enableSidebar() { reload(); }

void SidebarClipsPage::disableSidebar() {}

void SidebarClipsPage::layout() {}

auto SidebarClipsPage::getName() -> std::string { return _("Clips"); }

auto SidebarClipsPage::getIconName() -> std::string { return this->iconNameHelper.iconName("edit-copy"); }

auto SidebarClipsPage::hasData() -> bool { return true; }

auto SidebarClipsPage::getWidget() -> GtkWidget* { return this->scrolledWindow; }

void SidebarClipsPage::reload() {
    // Clear existing rows (do not destroy during a foreach: detach first).
    GList* children = gtk_container_get_children(GTK_CONTAINER(this->listBox));
    for (GList* it = children; it != nullptr; it = it->next) {
        gtk_widget_destroy(GTK_WIDGET(it->data));
    }
    g_list_free(children);

    const std::vector<ClipInfo> clips = ClipsManager::listClips();
    for (const auto& clip: clips) {
        GtkWidget* row = gtk_list_box_row_new();
        g_object_set_data_full(G_OBJECT(row), clipPathKey, g_strdup(clip.path.string().c_str()), g_free);

        GtkWidget* box = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 6);
        gtk_widget_set_margin_start(box, 6);
        gtk_widget_set_margin_end(box, 6);
        gtk_widget_set_margin_top(box, 4);
        gtk_widget_set_margin_bottom(box, 4);

        // Thumbnail: rendered from the .xopp on first load, then reused from clip-N.png.
        GtkWidget* thumbnail = gtk_image_new();
        gtk_widget_set_size_request(thumbnail, CLIP_THUMBNAIL_WIDTH, -1);
        gtk_widget_set_valign(thumbnail, GTK_ALIGN_CENTER);
        if (ClipsManager::ensureClipPreview(clip.path)) {
            gtk_image_set_from_file(GTK_IMAGE(thumbnail), ClipsManager::previewPath(clip.path).string().c_str());
        } else {
            gtk_image_set_from_icon_name(GTK_IMAGE(thumbnail), "image-missing", GTK_ICON_SIZE_DIALOG);
        }
        gtk_box_append(GTK_BOX(box), thumbnail);

        GtkWidget* label = gtk_label_new(clip.name.c_str());
        gtk_widget_set_halign(label, GTK_ALIGN_START);
        gtk_widget_set_hexpand(label, true);
        gtk_box_append(GTK_BOX(box), label);

        GtkWidget* deleteButton = gtk_button_new_with_label("\u2715");
        gtk_widget_set_valign(deleteButton, GTK_ALIGN_CENTER);
        gtk_widget_set_tooltip_text(deleteButton, _("Delete"));
        gtk_widget_set_can_focus(deleteButton, false);
        g_object_set_data_full(G_OBJECT(deleteButton), clipPathKey, g_strdup(clip.path.string().c_str()), g_free);
        g_signal_connect(deleteButton, "clicked", G_CALLBACK(deleteButtonClicked), this);
        gtk_box_append(GTK_BOX(box), deleteButton);

        gtk_list_box_row_set_child(GTK_LIST_BOX_ROW(row), box);

        gtk_list_box_append(this->listBox, row);
        gtk_widget_show_all(row);
    }
}

void SidebarClipsPage::rowActivated(GtkListBox*, GtkListBoxRow* row, SidebarClipsPage* self) {
    const auto* path = static_cast<const char*>(g_object_get_data(G_OBJECT(row), clipPathKey));
    if (path && self->control) {
        ClipsManager::insertClip(self->control, fs::path(path));
        gtk_list_box_unselect_row(self->listBox, row);
    }
}

auto SidebarClipsPage::rowButtonPress(GtkWidget* widget, GdkEvent* event, SidebarClipsPage* self) -> gboolean {
    if (event->type != GDK_BUTTON_PRESS) {
        return false;
    }
    auto* buttonEvent = reinterpret_cast<GdkEventButton*>(event);
    if (buttonEvent->button != 3) {
        return false;
    }

    GtkListBoxRow* row = gtk_list_box_get_row_at_y(GTK_LIST_BOX(widget), round_cast<int>(buttonEvent->y));
    if (!row) {
        return false;
    }

    const auto* path = static_cast<const char*>(g_object_get_data(G_OBJECT(row), clipPathKey));
    if (path) {
        self->contextMenuPath = path;
    } else {
        self->contextMenuPath.clear();
    }

    GtkWidget* menu = gtk_menu_new();
    GtkWidget* deleteItem = gtk_menu_item_new_with_label(_("Delete"));
    g_signal_connect(deleteItem, "activate", G_CALLBACK(deleteActivated), self);
    gtk_menu_shell_append(GTK_MENU_SHELL(menu), deleteItem);
    g_signal_connect(menu, "selection-done",
                     G_CALLBACK(+[](GtkMenu* m, gpointer) { gtk_widget_destroy(GTK_WIDGET(m)); }), nullptr);
    gtk_widget_show_all(menu);

    gtk_menu_popup_at_pointer(GTK_MENU(menu), event);
    return true;
}

void SidebarClipsPage::deleteActivated(GtkMenuItem*, SidebarClipsPage* self) {
    if (!self->contextMenuPath.empty()) {
        ClipsManager::deleteClip(fs::path(self->contextMenuPath));
        self->contextMenuPath.clear();
    }
}

void SidebarClipsPage::deleteButtonClicked(GtkButton* button, SidebarClipsPage*) {
    const auto* path = static_cast<const char*>(g_object_get_data(G_OBJECT(button), clipPathKey));
    if (!path) {
        return;
    }
    // Delete from an idle callback: deleteClip() refreshes the list (destroying this row) in its change callback.
    g_idle_add_full(
            G_PRIORITY_DEFAULT_IDLE,
            [](gpointer data) -> gboolean {
                ClipsManager::deleteClip(fs::path(static_cast<const char*>(data)));
                return G_SOURCE_REMOVE;
            },
            g_strdup(path), g_free);
}
