#include "ClipsManager.h"

#include <algorithm>  // for max, sort, clamp
#include <exception>  // for exception
#include <memory>     // for make_shared, unique_ptr
#include <string>
#include <system_error>  // for error_code
#include <utility>    // for move
#include <vector>

#include <cairo.h>  // for cairo_create, cairo_destroy

#include "control/Control.h"                        // for Control
#include "control/tools/EditSelection.h"            // for EditSelection
#include "control/xojfile/LoadHandler.h"            // for LoadHandler
#include "control/xojfile/SaveHandler.h"            // for SaveHandler
#include "gui/MainWindow.h"                         // for MainWindow
#include "gui/PageView.h"                           // for XojPageView
#include "gui/XournalView.h"                        // for XournalView
#include "model/Document.h"                         // for Document
#include "model/DocumentHandler.h"                  // for DocumentHandler
#include "model/Element.h"                          // for Element
#include "model/Layer.h"                            // for Layer
#include "model/PageRef.h"                          // for PageRef
#include "model/PageType.h"                         // for PageType, PageTypeFormat
#include "model/XojPage.h"                          // for XojPage
#include "undo/InsertUndoAction.h"                  // for InsertsUndoAction
#include "undo/UndoRedoHandler.h"                   // for UndoRedoHandler
#include "util/Color.h"                             // for Colors::white
#include "util/PathUtil.h"                          // for getConfigSubfolder
#include "util/Range.h"                             // for Range
#include "util/Rectangle.h"                         // for Rectangle
#include "util/raii/CairoWrappers.h"                // for CairoSurfaceSPtr
#include "util/safe_casts.h"                        // for ceil_cast
#include "view/DocumentView.h"                      // for DocumentView
#include "view/background/BackgroundFlags.h"        // for BackgroundFlags

namespace {
constexpr auto CLIPS_SUBFOLDER = "clips";
constexpr double CLIP_MARGIN = 20.0;

std::function<void()> changeCallback;

auto makeClipFilename(int number) -> std::string { return "clip-" + std::to_string(number) + ".xopp"; }

/// Parse "clip-<N>.xopp", returning -1 if the filename does not match.
auto clipNumberFromPath(const fs::path& p) -> int {
    const std::string stem = p.stem().string();
    const std::string prefix = "clip-";
    if (stem.size() <= prefix.size() || stem.compare(0, prefix.size(), prefix) != 0) {
        return -1;
    }
    try {
        std::size_t used = 0;
        const int n = std::stoi(stem.substr(prefix.size()), &used);
        return used == stem.size() - prefix.size() ? n : -1;
    } catch (const std::exception&) { return -1; }
}

auto computeBounds(const std::vector<ElementPtr>& elements) -> Range {
    Range range;
    for (const auto& e: elements) {
        range = range.unite(Range(e->getBoundingBox()));
    }
    return range;
}

/// Render a 128px thumbnail of the clip page so SaveHandler writes a <preview> into the .xopp.
void setClipPreview(Document& doc) {
    constexpr int previewSize = 128;
    if (doc.getPageCount() == 0) {
        return;
    }
    PageRef page = doc.getPage(0);

    double width = page->getWidth();
    double height = page->getHeight();
    const double zoom = (width < height) ? previewSize / height : previewSize / width;
    width *= zoom;
    height *= zoom;

    xoj::util::CairoSurfaceSPtr buffer(
            cairo_image_surface_create(CAIRO_FORMAT_ARGB32, ceil_cast<int>(width), ceil_cast<int>(height)),
            xoj::util::adopt);
    cairo_t* cr = cairo_create(buffer.get());
    cairo_scale(cr, zoom, zoom);

    xoj::view::BackgroundFlags flags = xoj::view::BACKGROUND_SHOW_ALL;
    flags.forceBackgroundColor = xoj::view::FORCE_AT_LEAST_BACKGROUND_COLOR;

    DocumentView view;
    view.drawPage(page, cr, true /* don't render erasable */, flags);
    cairo_destroy(cr);

    doc.setPreview(std::move(buffer));
}

/// Tight-fit the elements onto a small Plain/white page, then write clip-N.xopp (with a preview).
auto saveElementsImpl(std::vector<ElementPtr> elements) -> bool {
    if (elements.empty()) {
        return false;
    }

    const Range bounds = computeBounds(elements);
    const double width = std::max(bounds.getWidth() + 2 * CLIP_MARGIN, CLIP_MARGIN * 2);
    const double height = std::max(bounds.getHeight() + 2 * CLIP_MARGIN, CLIP_MARGIN * 2);
    const double shiftX = CLIP_MARGIN - bounds.minX;
    const double shiftY = CLIP_MARGIN - bounds.minY;

    auto page = std::make_shared<XojPage>(width, height);
    page->setBackgroundType(PageType(PageTypeFormat::Plain));
    page->setBackgroundColor(Colors::white);
    Layer* layer = page->getSelectedLayer();
    for (auto& e: elements) {
        e->move(shiftX, shiftY);
        layer->addElement(std::move(e));
    }

    DocumentHandler docHandler;
    Document doc(&docHandler);
    doc.addPage(page);
    setClipPreview(doc);

    // New clips get the next free number.
    int nextNumber = 1;
    for (const auto& clip: ClipsManager::listClips()) {
        nextNumber = std::max(nextNumber, clip.number + 1);
    }
    const fs::path target = Util::getConfigSubfolder(CLIPS_SUBFOLDER) / makeClipFilename(nextNumber);

    SaveHandler saver;
    saver.prepareSave(&doc, target);
    saver.saveTo(target);
    if (!saver.getErrorMessage().empty()) {
        return false;
    }

    if (changeCallback) {
        changeCallback();
    }
    return true;
}
};  // namespace

auto ClipsManager::listClips() -> std::vector<ClipInfo> {
    std::vector<ClipInfo> clips;
    const fs::path folder = Util::getConfigSubfolder(CLIPS_SUBFOLDER);

    std::error_code ec;
    for (fs::directory_iterator it(folder, ec), end; !ec && it != end; it.increment(ec)) {
        if (!it->is_regular_file(ec)) {
            continue;
        }
        const fs::path path = it->path();
        if (path.extension() != ".xopp") {
            continue;
        }
        const int number = clipNumberFromPath(path);
        if (number < 0) {
            continue;
        }
        clips.push_back(ClipInfo{path, "Clip " + std::to_string(number), number});
    }

    std::sort(clips.begin(), clips.end(), [](const ClipInfo& a, const ClipInfo& b) { return a.number < b.number; });
    return clips;
}

auto ClipsManager::saveSelection(EditSelection* selection) -> bool {
    if (!selection) {
        return false;
    }

    // Account for any pending translation (e.g. keyboard moves), like EditSelection::duplicateSelection does.
    const auto currentBounds = selection->getRect();
    const auto originalBounds = selection->getOriginalBounds();
    const double dx = currentBounds.x - originalBounds.x;
    const double dy = currentBounds.y - originalBounds.y;

    std::vector<ElementPtr> clones;
    for (const auto& position: selection->getInsertionOrder()) {
        if (!position.e) {
            continue;
        }
        ElementPtr clone = position.e->clone();
        clone->move(dx, dy);
        clones.push_back(std::move(clone));
    }
    return saveElementsImpl(std::move(clones));
}

auto ClipsManager::saveElements(std::vector<ElementPtr> elements) -> bool {
    return saveElementsImpl(std::move(elements));
}

auto ClipsManager::insertClip(Control* control, const fs::path& clip) -> bool {
    if (!control || !control->getWindow()) {
        return false;
    }
    PageRef page = control->getCurrentPage();
    if (!page) {
        return false;
    }

    std::vector<ElementPtr> clones;
    try {
        LoadHandler loader;
        std::unique_ptr<Document> clipDoc = loader.loadDocument(clip);
        if (!clipDoc || clipDoc->getPageCount() == 0) {
            return false;
        }
        PageRef clipPage = clipDoc->getPage(0);
        for (const Layer* layer: clipPage->getLayersView()) {
            for (const Element* e: layer->getElementsView()) {
                clones.push_back(e->clone());
            }
        }
    } catch (const std::exception&) { return false; }

    if (clones.empty()) {
        return false;
    }

    // Center of the currently visible part of the page, clamped to the page (falls back to the page center).
    double centerX = page->getWidth() / 2.0;
    double centerY = page->getHeight() / 2.0;
    if (XournalView* xournal = control->getWindow()->getXournal(); xournal) {
        if (XojPageView* view = xournal->getViewFor(control->getCurrentPageNo()); view) {
            std::unique_ptr<xoj::util::Rectangle<double>> visible(xournal->getVisibleRect(view));
            if (visible) {
                const double left = std::max(visible->x, 0.0);
                const double top = std::max(visible->y, 0.0);
                const double right = std::min(visible->x + visible->width, page->getWidth());
                const double bottom = std::min(visible->y + visible->height, page->getHeight());
                if (right > left && bottom > top) {
                    centerX = (left + right) / 2.0;
                    centerY = (top + bottom) / 2.0;
                }
            }
        }
    }

    const Range bounds = computeBounds(clones);
    double dx = centerX - (bounds.minX + bounds.getWidth() / 2.0);
    double dy = centerY - (bounds.minY + bounds.getHeight() / 2.0);

    // Clamp the clip to stay inside the page when it fits, so it never lands off-page.
    if (bounds.getWidth() <= page->getWidth()) {
        dx = std::clamp(dx, -bounds.minX, page->getWidth() - bounds.maxX);
    }
    if (bounds.getHeight() <= page->getHeight()) {
        dy = std::clamp(dy, -bounds.minY, page->getHeight() - bounds.maxY);
    }

    Layer* layer = page->getSelectedLayer();
    Document* doc = control->getDocument();

    std::vector<const Element*> inserted;
    inserted.reserve(clones.size());
    Range range;
    doc->lock();
    for (auto& clone: clones) {
        clone->move(dx, dy);
        range = range.unite(Range(clone->getBoundingBox()));
        inserted.push_back(clone.get());
        layer->addElement(std::move(clone));
    }
    doc->unlock();

    page->fireRangeChanged(range);
    control->getUndoRedoHandler()->addUndoAction(std::make_unique<InsertsUndoAction>(page, layer, std::move(inserted)));
    return true;
}

auto ClipsManager::deleteClip(const fs::path& clip) -> bool {
    std::error_code ec;
    fs::remove(clip, ec);
    if (ec) {
        return false;
    }
    if (changeCallback) {
        changeCallback();
    }
    return true;
}

void ClipsManager::setChangeCallback(std::function<void()> cb) { changeCallback = std::move(cb); }

void ClipsManager::clearChangeCallback() { changeCallback = nullptr; }
