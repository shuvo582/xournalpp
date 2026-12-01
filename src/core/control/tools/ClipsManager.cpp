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
#include "util/StringUtils.h"                       // for char_cast
#include "util/Rectangle.h"                         // for Rectangle
#include "util/raii/CairoWrappers.h"                // for CairoSurfaceSPtr
#include "util/safe_casts.h"                        // for ceil_cast
#include "view/DocumentView.h"                      // for DocumentView
#include "view/background/BackgroundFlags.h"        // for BackgroundFlags

namespace {
constexpr auto CLIPS_SUBFOLDER = "clips";
constexpr double CLIP_MARGIN = 20.0;
constexpr int CLIP_PREVIEW_WIDTH = 140;

std::function<void()> changeCallback;

auto makeClipFilename(int number) -> std::string { return "clip-" + std::to_string(number) + ".xopp"; }

auto makePreviewFilename(const fs::path& clip) -> fs::path {
    return clip.parent_path() / (clip.stem().string() + ".png");
}

/// Render the page to a PNG thumbnail CLIP_PREVIEW_WIDTH wide using the regular document view rendering.
auto renderClipPng(const PageRef& page, const fs::path& target) -> bool {
    const double pageWidth = page->getWidth();
    const double pageHeight = page->getHeight();
    if (pageWidth <= 0 || pageHeight <= 0) {
        return false;
    }

    const double zoom = CLIP_PREVIEW_WIDTH / pageWidth;
    const int pxW = CLIP_PREVIEW_WIDTH;
    const int pxH = std::max(1, round_cast<int>(pageHeight * zoom));

    xoj::util::CairoSurfaceSPtr buffer(cairo_image_surface_create(CAIRO_FORMAT_ARGB32, pxW, pxH),
                                       xoj::util::adopt);
    cairo_t* cr = cairo_create(buffer.get());
    cairo_scale(cr, zoom, zoom);

    xoj::view::BackgroundFlags flags = xoj::view::BACKGROUND_SHOW_ALL;
    flags.forceBackgroundColor = xoj::view::FORCE_AT_LEAST_BACKGROUND_COLOR;

    DocumentView view;
    view.drawPage(page, cr, true /* don't render erasable */, flags);
    cairo_destroy(cr);

    return cairo_surface_write_to_png(buffer.get(), char_cast(target.u8string().c_str())) == CAIRO_STATUS_SUCCESS;
}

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

    renderClipPng(page, makePreviewFilename(target));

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

    XojPageView* view = nullptr;
    if (XournalView* xournal = control->getWindow()->getXournal(); xournal) {
        view = xournal->getViewFor(control->getCurrentPageNo());
    }
    if (!view) {
        return false;
    }

    // Insert on the page, then make the inserted elements the active selection (as paste does) so they can be
    // dragged right away. The insertion stays one undoable action.
    Layer* layer = page->getSelectedLayer();
    std::vector<const Element*> inserted;
    inserted.reserve(clones.size());
    Range range;
    Document* doc = control->getDocument();
    doc->lock();
    for (auto& clone: clones) {
        clone->move(dx, dy);
        range = range.unite(Range(clone->getBoundingBox()));
        inserted.push_back(clone.get());
        layer->addElement(std::move(clone));
    }
    doc->unlock();

    page->fireRangeChanged(range);
    // Keep `inserted` for the selection below: the undo action stores its own copy.
    control->getUndoRedoHandler()->addUndoAction(std::make_unique<InsertsUndoAction>(page, layer, inserted));

    InsertionOrderRef refs;
    refs.reserve(inserted.size());
    for (const Element* e: inserted) {
        const auto pos = layer->indexOf(e);
        if (pos != Element::InvalidIndex) {
            refs.emplace_back(e, pos);
        }
    }
    std::sort(refs.begin(), refs.end());
    if (!refs.empty()) {
        auto selection = SelectionFactory::createFromElementsOnActiveLayer(control, page, view, refs);
        control->getWindow()->getXournal()->setSelection(selection.release());
    }
    return true;
}

auto ClipsManager::previewPath(const fs::path& clip) -> fs::path { return makePreviewFilename(clip); }

auto ClipsManager::ensureClipPreview(const fs::path& clip) -> bool {
    const fs::path preview = makePreviewFilename(clip);
    std::error_code ec;
    if (fs::exists(preview, ec) && !ec) {
        return true;
    }

    try {
        LoadHandler loader;
        std::unique_ptr<Document> clipDoc = loader.loadDocument(clip);
        if (!clipDoc || clipDoc->getPageCount() == 0) {
            return false;
        }
        return renderClipPng(clipDoc->getPage(0), preview);
    } catch (const std::exception&) { return false; }
}

auto ClipsManager::deleteClip(const fs::path& clip) -> bool {
    std::error_code ec;
    fs::remove(clip, ec);
    if (ec) {
        return false;
    }
    std::error_code previewEc;
    fs::remove(makePreviewFilename(clip), previewEc);
    if (changeCallback) {
        changeCallback();
    }
    return true;
}

void ClipsManager::setChangeCallback(std::function<void()> cb) { changeCallback = std::move(cb); }

void ClipsManager::clearChangeCallback() { changeCallback = nullptr; }
