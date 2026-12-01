/*
 * Xournal++
 *
 * Clips sidebar page: saved selections ("library")
 *
 * @author Xournal++ Team
 * https://github.com/xournalpp/xournalpp
 *
 * @license GNU GPLv2 or later
 */

#pragma once

#include <string>  // for string

#include <gtk/gtk.h>  // for GtkWidget

#include "gui/IconNameHelper.h"               // for IconNameHelper
#include "gui/sidebar/AbstractSidebarPage.h"  // for AbstractSidebarPage

class Control;

class SidebarClipsPage: public AbstractSidebarPage {
public:
    SidebarClipsPage(Control* control);
    ~SidebarClipsPage() override;

public:
    void enableSidebar() override;
    void disableSidebar() override;

    void layout() override;

    std::string getName() override;
    std::string getIconName() override;
    bool hasData() override;
    GtkWidget* getWidget() override;

private:
    /// Rebuild the list of clips from disk.
    void reload();

    static void rowActivated(GtkListBox* box, GtkListBoxRow* row, SidebarClipsPage* self);
    static gboolean rowButtonPress(GtkWidget* widget, GdkEvent* event, SidebarClipsPage* self);
    static void deleteActivated(GtkMenuItem* item, SidebarClipsPage* self);
    static void deleteButtonClicked(GtkButton* button, SidebarClipsPage* self);

private:
    IconNameHelper iconNameHelper;

    GtkWidget* scrolledWindow = nullptr;
    GtkListBox* listBox = nullptr;

    /// The clip path of the row that last opened the context menu, used by delete.
    std::string contextMenuPath;
};
