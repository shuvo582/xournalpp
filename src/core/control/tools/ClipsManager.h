/*
 * Xournal++
 *
 * Saved clips ("library"), stored as small .xopp files in the user config folder
 *
 * @author Xournal++ Team
 * https://github.com/xournalpp/xournalpp
 *
 * @license GNU GPLv2 or later
 */

#pragma once

#include <functional>
#include <string>
#include <vector>

#include "model/Element.h"  // for ElementPtr

#include "filesystem.h"  // for path

class Control;
class EditSelection;

struct ClipInfo {
    fs::path path;
    std::string name;
    int number = 0;
};

namespace ClipsManager {
/// List the saved clips, sorted by their number.
std::vector<ClipInfo> listClips();

/// Save the selected elements as a new clip (numbered "Clip N"). Returns false on failure/empty selection.
bool saveSelection(EditSelection* selection);

/// Save an arbitrary set of elements as a new clip (numbered "Clip N"). Returns false on failure/empty set.
bool saveElements(std::vector<ElementPtr> elements);

/// Insert the clip's elements centered on the currently visible part of the current page (single undo action).
/// The inserted elements become the active selection so they can be dragged right away.
bool insertClip(Control* control, const fs::path& clip);

/// The PNG thumbnail path stored next to the clip ("clip-N.xopp" -> "clip-N.png").
fs::path previewPath(const fs::path& clip);

/// Render the clip's thumbnail PNG if it does not exist yet. Returns true when the file exists afterwards.
bool ensureClipPreview(const fs::path& clip);

/// Remove the clip file and its thumbnail.
bool deleteClip(const fs::path& clip);

/// Register a callback invoked after clips are added or removed (used by the sidebar to refresh).
void setChangeCallback(std::function<void()> cb);
void clearChangeCallback();
};  // namespace ClipsManager
