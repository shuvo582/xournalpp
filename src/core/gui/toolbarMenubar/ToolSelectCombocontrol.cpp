#include "ToolSelectCombocontrol.h"

#include <utility>  // for move

#include <gtk/gtk.h>  // for GtkBox, gtk_check_button_new_with_label

#include "control/ToolEnums.h"
#include "control/actions/ActionDatabase.h"
#include "gui/IconNameHelper.h"
#include "util/gtk4_helper.h"  // for gtk_box_append
#include "util/i18n.h"

static std::vector<ComboToolButton::Entry> makeEntries(IconNameHelper& icons, bool hideAudio) {
    using Entry = ComboToolButton::Entry;
    std::vector<Entry> res = {Entry(_("Select Rectangle"), icons.iconName("select-rect"), TOOL_SELECT_RECT),
                              Entry(_("Select Region"), icons.iconName("select-lasso"), TOOL_SELECT_REGION),
                              Entry(_("Select Multi-Layer Rectangle"), icons.iconName("select-multilayer-rect"),
                                    TOOL_SELECT_MULTILAYER_RECT),
                              Entry(_("Select Multi-Layer Region"), icons.iconName("select-multilayer-lasso"),
                                    TOOL_SELECT_MULTILAYER_REGION),
                              Entry(_("Select Object"), icons.iconName("object-select"), TOOL_SELECT_OBJECT),
                              Entry(_("Play Object"), icons.iconName("object-play"), TOOL_PLAY_OBJECT)};
    if (hideAudio) {
        res.pop_back();
    }
    return res;
}

ToolSelectCombocontrol::ToolSelectCombocontrol(std::string id, IconNameHelper& icons, const ActionDatabase& db,
                                               bool hideAudio):
        ComboToolButton(std::move(id), Category::TOOLS, icons.iconName("combo-selection"), _("Selection dropdown menu"),
                        makeEntries(icons, hideAudio), db.getAction(Action::SELECT_TOOL)) {}

void ToolSelectCombocontrol::appendExtraEntries(GtkBox* box) const {
    // Boolean-stateful action: a check button stays in sync automatically.
    GtkWidget* check = gtk_check_button_new_with_label(_("Capture PDF Region"));
    gtk_widget_set_can_focus(check, false);
    gtk_actionable_set_action_name(GTK_ACTIONABLE(check),
                                   (std::string("win.") + Action_toString(Action::TOGGLE_PDF_REGION_CAPTURE)).c_str());
    gtk_box_append(box, check);
}
