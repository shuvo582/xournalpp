#include "PageView.h"

#include <algorithm>  // for max, find_if
#include <cinttypes>  // for int64_t
#include <cmath>      // for hypot
#include <cstdint>    // for int64_t
#include <cstdlib>    // for size_t
#include <iomanip>    // for operator<<, quoted
#include <memory>     // for unique_ptr, make_...
#include <optional>   // for optional
#include <sstream>    // for operator<<, basic...
#include <tuple>      // for tuple, tie
#include <utility>    // for move

#include <gdk/gdk.h>         // for GdkRectangle, Gdk...
#include <gdk/gdkkeysyms.h>  // for GDK_KEY_Escape
#include <glib-object.h>     // for G_CALLBACK, g_sig...
#include <glib.h>            // for gint, g_free, g_g...
#include <gtk/gtk.h>         // for GtkWidget, gtk_co...

#include "control/AudioController.h"                // for AudioController
#include "control/Control.h"                        // for Control
#include "control/LatexController.h"                // for LatexController
#include "control/PageBackgroundChangeController.h" // for PageBackgroundChangeController
#include "control/ScrollHandler.h"                  // for ScrollHandler
#include "control/SearchControl.h"                  // for SearchControl
#include "control/Tool.h"                           // for Tool
#include "control/ToolEnums.h"                      // for DRAWING_TYPE_SPLINE
#include "control/ToolHandler.h"                    // for ToolHandler
#include "control/jobs/XournalScheduler.h"          // for XournalScheduler
#include "control/layer/LayerController.h"          // for LayerControl
#include "control/settings/PageTemplateSettings.h"  // for PageTemplateSettings
#include "control/settings/Settings.h"              // for Settings
#include "control/tools/ArrowHandler.h"             // for ArrowHandler
#include "control/tools/ClipsManager.h"             // for ClipsManager
#include "control/tools/CoordinateSystemHandler.h"  // for CoordinateSystemH...
#include "control/tools/EditSelection.h"            // for EditSelection
#include "control/tools/EllipseHandler.h"           // for EllipseHandler
#include "control/tools/EraseHandler.h"             // for EraseHandler
#include "control/tools/ImageHandler.h"             // for ImageHandler
#include "control/tools/ImageSizeSelection.h"       // for ImageSizeSelection
#include "control/tools/InputHandler.h"             // for InputHandler
#include "control/tools/LaserPointerHandler.h"      // for LaserPointerHandler
#include "control/tools/LinkHandler.h"              // for LinkHandler
#include "control/tools/PdfElemSelection.h"         // for PdfElemSelection
#include "control/tools/RectangleHandler.h"         // for RectangleHandler
#include "control/tools/RulerHandler.h"             // for RulerHandler
#include "control/tools/Selector.h"                 // for RectangularSelector
#include "control/tools/SplineHandler.h"            // for SplineHandler
#include "control/tools/StrokeHandler.h"            // for StrokeHandler
#include "control/tools/TextEditor.h"               // for TextEditor, TextE...
#include "control/tools/VerticalToolHandler.h"      // for VerticalToolHandler
#include "gui/FloatingToolbox.h"                    // for FloatingToolbox
#include "gui/MainWindow.h"                         // for MainWindow
#include "gui/PdfFloatingToolbox.h"                 // for PdfFloatingToolbox
#include "gui/SearchBar.h"                          // for SearchBar
#include "gui/SelectionPopup.h"                     // for SelectionPopup
#include "gui/inputdevices/PositionInputData.h"     // for PositionInputData
#include "gui/scroll/ScrollHandling.h"              // for ScrollHandling
#include "model/Document.h"                         // for Document
#include "model/Element.h"                          // for Element, ELEMENT_...
#include "model/Image.h"                            // for Image
#include "model/Layer.h"                            // for Layer, Layer::Index
#include "model/LinkDestination.h"                  // for LinkDestination
#include "model/PageRef.h"                          // for PageRef
#include "model/Stroke.h"                           // for Stroke
#include "model/TexImage.h"                         // for TexImage
#include "model/Text.h"                             // for Text
#include "model/XojPage.h"                          // for XojPage
#include "pdf/base/XojPdfAction.h"                  // for XojPdfAction
#include "pdf/base/XojPdfDocument.h"                // for XojPdfDocument
#include "pdf/base/XojPdfPage.h"                    // for XojPdfRectangle, XojPdfPage
#include "undo/DeleteUndoAction.h"                  // for DeleteUndoAction
#include "undo/InsertUndoAction.h"                  // for InsertUndoAction
#include "undo/MoveUndoAction.h"                    // for MoveUndoAction
#include "undo/TextBoxUndoAction.h"                 // for TextBoxUndoAction
#include "undo/UndoRedoHandler.h"                   // for UndoRedoHandler
#include "util/Assert.h"                            // for xoj_assert
#include "util/Color.h"                             // for rgb_to_GdkRGBA
#include "util/Matrix.h"                            // for Matrix
#include "util/Range.h"                             // for Range
#include "util/Rectangle.h"                         // for Rectangle
#include "util/Util.h"                              // for npos
#include "util/XojMsgBox.h"                         // for XojMsgBox
#include "util/glib_casts.h"                        // for destroy_cb, closure_notify_cb
#include "util/gtk4_helper.h"                       // for gtk_box_append
#include "util/i18n.h"                              // for _F, FC, FS, _
#include "util/raii/CairoWrappers.h"                // for CairoSaveGuard, CairoSurfaceSPtr
#include "util/raii/CLibrariesSPtr.h"               // for adopt
#include "util/safe_casts.h"                        // for ceil_cast, floor_cast, round_cast
#include "util/serdesstream.h"                      // for serdes_stream
#include "view/DebugShowRepaintBounds.h"            // for IF_DEBUG_REPAINT
#include "view/overlays/OverlayView.h"              // for OverlayView, Tool...
#include "view/overlays/PdfElementSelectionView.h"  // for PdfElementSelecti...
#include "view/overlays/SearchResultView.h"         // for SearchResultView
#include "view/overlays/SelectorView.h"             // for SelectionView
#include "view/overlays/TextEditionView.h"          // for TextEditionView

#include "PageViewFindObjectHelper.h"  // for SelectObject, Pla...
#include "RepaintHandler.h"            // for RepaintHandler
#include "XournalView.h"               // for XournalView
#include "XournalppCursor.h"           // for XournalppCursor
#include "filesystem.h"                // for path

class OverlayBase;

using std::string;
using xoj::util::Rectangle;

namespace {
/// Hold duration (ms) before a stationary press on a tape reveals what it covers.
constexpr guint TAPE_PEEK_DELAY_MS = 400;
/// Max pointer travel (page units) before the hold is treated as a drag and the peek is cancelled.
constexpr double TAPE_PEEK_MOVE_TOLERANCE = 4.0;

/**
 * @brief Small overlay drawing the persistent "Capture PDF Region" rectangle.
 */
class CaptureRegionView: public xoj::view::OverlayView {
public:
    CaptureRegionView(XojPageView* parent, xoj::util::Rectangle<double> rect, Color color):
            OverlayView(parent), rect(rect), color(color) {}
    ~CaptureRegionView() override = default;

    void draw(cairo_t* cr) const override {
        xoj::util::CairoSaveGuard saveGuard(cr);
        cairo_set_line_width(cr, 1.0 / this->parent->getZoom());
        Util::cairo_set_source_rgbi(cr, this->color);
        cairo_rectangle(cr, this->rect.x, this->rect.y, this->rect.width, this->rect.height);
        cairo_stroke(cr);
    }

    bool isViewOf(const OverlayBase* overlay) const override { return false; }

private:
    xoj::util::Rectangle<double> rect;
    Color color;
};

/**
 * @brief Content of a captured region: elements in region-local coordinates (origin at the region's top-left corner).
 * The PDF region is rendered first as one Image element (behind), followed by the in-region vectors on top.
 */
struct CaptureContents {
    std::vector<ElementPtr> elements;
};

/**
 * Build the contents of a captured region, shared by "Add to new page" and "Add to library".
 * @return std::nullopt on a zero-size box, a PDF render failure, or when there is nothing to copy.
 */
static auto buildCaptureContents(Control* control, const PageRef& source, const xoj::util::Rectangle<double>& region,
                                 EditSelection* selection) -> std::optional<CaptureContents> {
    if (region.width <= 0 || region.height <= 0) {
        return std::nullopt;
    }
    const bool isPdf = source->getBackgroundType().isPdfPage();
    if (!isPdf && !selection) {
        return std::nullopt;
    }

    CaptureContents out;

    if (isPdf) {
        constexpr double renderDpi = 150.0;
        const double scale = renderDpi / 72.0;  // page units (pt) -> pixels
        const int pxW = std::max(1, round_cast<int>(region.width * scale));
        const int pxH = std::max(1, round_cast<int>(region.height * scale));

        Document* doc = control->getDocument();
        XojPdfPageSPtr pdfPage = source->getPdfPageNr() != npos ? doc->getPdfPage(source->getPdfPageNr()) : nullptr;
        if (!pdfPage) {
            return std::nullopt;
        }

        xoj::util::CairoSurfaceSPtr surface(cairo_image_surface_create(CAIRO_FORMAT_ARGB32, pxW, pxH),
                                            xoj::util::adopt);
        cairo_t* cr = cairo_create(surface.get());
        cairo_set_source_rgb(cr, 1., 1., 1.);
        cairo_paint(cr);
        cairo_scale(cr, scale, scale);
        cairo_translate(cr, -region.x, -region.y);
        pdfPage->render(cr);
        cairo_destroy(cr);

        const cairo_write_func_t writeFunc = [](void* bufferPtr, const unsigned char* data,
                                                unsigned int length) -> cairo_status_t {
            reinterpret_cast<std::string*>(bufferPtr)->append(reinterpret_cast<const char*>(data), length);
            return CAIRO_STATUS_SUCCESS;
        };
        std::string png;
        cairo_surface_write_to_png_stream(surface.get(), writeFunc, &png);

        auto image = std::make_unique<Image>();
        image->setImage(std::move(png));
        if (image->renderBuffer().has_value()) {
            // Render failure: do nothing.
            return std::nullopt;
        }
        // Region-local: the image occupies [0, region.width] x [0, region.height].
        image->setTransformation(xoj::util::Matrix::SCALING(1.0 / scale, 1.0 / scale));
        out.elements.push_back(std::move(image));
    }

    if (selection) {
        // Account for any pending translation, then shift to region-local coordinates.
        const auto currentBounds = selection->getRect();
        const auto originalBounds = selection->getOriginalBounds();
        const double dx = currentBounds.x - originalBounds.x - region.x;
        const double dy = currentBounds.y - originalBounds.y - region.y;
        for (const auto& position: selection->getInsertionOrder()) {
            if (!position.e) {
                continue;
            }
            ElementPtr clone = position.e->clone();
            clone->move(dx, dy);
            out.elements.push_back(std::move(clone));
        }
    }

    if (out.elements.empty()) {
        return std::nullopt;
    }
    return std::move(out);
}
};  // namespace

XojPageView::XojPageView(XournalView* xournal, const PageRef& page):
        page(page),
        xournal(xournal),
        settings(xournal->getControl()->getSettings()),
        eraser(std::make_unique<EraseHandler>(xournal->getControl()->getUndoRedoHandler(),
                                              xournal->getControl()->getDocument(), this->page,
                                              xournal->getControl()->getToolHandler(), this)),
        oldtext(nullptr) {
    this->registerToHandler(this->page);
}

XojPageView::~XojPageView() {
    this->unregisterFromHandler();

    // Never leave a tape hidden if this view is destroyed mid-peek.
    this->cancelTapePeek(true);

    this->selectionPopupShow.cancel();
    if (XournalView* xournal = this->getXournal()) {
        if (Control* control = xournal->getControl(); control && control->getWindow()) {
            if (SelectionPopup* popup = control->getWindow()->getSelectionPopup(); popup) {
                popup->hideIfTarget(this);
            }
        }
    }

    this->xournal->getControl()->getScheduler()->removePage(this);

    this->overlayViews.clear();
    endText();
    deleteViewBuffer();  // Ensures the mutex is locked during the buffer's destruction
}

void XojPageView::addOverlayView(std::unique_ptr<xoj::view::OverlayView> overlay) {
    this->overlayViews.emplace_back(std::move(overlay));
}

void XojPageView::setIsVisible(bool visible) { this->visible = visible; }

void XojPageView::deleteViewBuffer() {
    std::lock_guard lock(this->drawingMutex);
    this->buffer.reset();
}

auto XojPageView::containsPoint(int x, int y, bool local) const -> bool {
    if (!local) {
        auto p = this->getPixelPosition();
        return p.x <= x && x <= p.x + this->getDisplayWidth() && p.y <= y && y <= p.y + this->getDisplayHeight();
    }


    return x >= 0 && y >= 0 && x <= this->getWidth() && y <= this->getHeight();
}

auto XojPageView::searchTextOnPage(const std::string& text, size_t index, size_t* occurrences,
                                   XojPdfRectangle* matchRect) -> bool {
    if (!this->search) {
        if (text.empty()) {
            return true;
        }

        auto pNr = this->page->getPdfPageNr();
        XojPdfPageSPtr pdf = nullptr;
        if (pNr != npos) {
            Document* doc = xournal->getControl()->getDocument();

            doc->lock_shared();
            pdf = doc->getPdfPage(pNr);
            doc->unlock_shared();
        }
        this->search = std::make_unique<SearchControl>(page, pdf);
        this->overlayViews.emplace_back(std::make_unique<xoj::view::SearchResultView>(
                this->search.get(), this, settings->getSelectionColor(), settings->getActiveSelectionColor()));
    }

    bool found = this->search->search(text, index, occurrences, matchRect);

    repaintPage();

    return found;
}

void XojPageView::endText() { this->textEditor.reset(); }

void XojPageView::endLink() { this->linkHandler.reset(); }

void XojPageView::startText(double x, double y) {
    this->xournal->endTextAllPages(this);
    this->xournal->getControl()->getSearchBar()->showSearchBar(false);

    if (this->textEditor != nullptr) {
        if (!this->textEditor->isEventInEditor(x, y)) {
            endText();
        } else {
            this->textEditor->mousePressed(x, y);
        }
    }

    if (this->textEditor == nullptr) {
        this->textEditor = std::make_unique<TextEditor>(xournal->getControl(), page, xournal->getWidget(), x, y);
        this->overlayViews.emplace_back(std::make_unique<xoj::view::TextEditionView>(this->textEditor.get(), this));
    }
}

void XojPageView::startLink() {
    this->xournal->endLinkAllPages(this);
    if (this->linkHandler == nullptr) {
        this->linkHandler = std::make_unique<LinkHandler>(xournal);
        this->overlayViews.emplace_back(this->linkHandler->createView(this));
    }
}

#ifndef NDEBUG
// used in xoj_assert()
[[maybe_unused]] static bool hasNoViewOf(const std::vector<std::unique_ptr<xoj::view::OverlayView>>& views,
                                         const OverlayBase* o) {
    return std::find_if(views.begin(), views.end(), [o](auto& v) { return v->isViewOf(o); }) == views.end();
}
#endif

static void eraseViewsOf(std::vector<std::unique_ptr<xoj::view::OverlayView>>& views, const OverlayBase* o) {
    views.erase(std::remove_if(views.begin(), views.end(), [o](auto& v) { return v->isViewOf(o); }), views.end());
    xoj_assert(hasNoViewOf(views, o));
}

void XojPageView::endSpline() {
    if (SplineHandler* h = dynamic_cast<SplineHandler*>(this->inputHandler.get()); h) {
        h->finalizeSpline();
        xoj_assert(hasNoViewOf(overlayViews, inputHandler.get()));
        this->inputHandler.reset();
    }
}

void XojPageView::deleteLaserPointerHandler() {
    xoj_assert(hasNoViewOf(overlayViews, laserPointer.get()));
    laserPointer.reset();
}

auto XojPageView::onButtonPressEvent(const PositionInputData& pos) -> bool {
    if (currentSequenceDeviceId) {
        // An input sequence is already under way from another device
        return false;
    }
    currentSequenceDeviceId = pos.deviceId;

    Control* control = xournal->getControl();

    if (!this->selected) {
        control->firePageSelected(this->page);
    }

    // Any new press on the page replaces/dismisses a previous capture box (a new drag recreates one on release).
    if (this->captureRegion) {
        this->clearCaptureRegion();
        this->hideSelectionPopup();
    }

    ToolHandler* h = control->getToolHandler();

    double x = pos.x;
    double y = pos.y;

    if (x < 0 || y < 0) {
        return false;
    }

    double zoom = xournal->getZoom();
    x /= zoom;
    y /= zoom;

    // Tape peek: a stationary long-press on a placed tape reveals it until release. Works with the pen, the hand
    // (scroll) tool and the selection tools; the highlighter is excluded. startTapePeek() no-ops when not on a tape.
    const ToolType toolType = h->getToolType();
    if (toolType == TOOL_PEN || toolType == TOOL_HAND || isSelectToolType(toolType)) {
        this->startTapePeek(x, y);
    }

    XournalppCursor* cursor = xournal->getCursor();
    cursor->setMouseDown(true);

    if (((h->getToolType() == TOOL_PEN || h->getToolType() == TOOL_HIGHLIGHTER) &&
         h->getDrawingType() != DRAWING_TYPE_SPLINE) ||
        (h->getToolType() == TOOL_ERASER && h->getEraserType() == ERASER_TYPE_WHITEOUT)) {

        if (this->inputHandler) {
            /**
             * Due to https://github.com/xournalpp/xournalpp/issues/4377
             * some devices under some configurations can start an action while another one has already started
             * This is a workaround to avoid mem leaks and segfaults
             * This `if` statement can probably be replaced by an `assert` once #4377 is fixed
             */
            g_warning("InputHandler already exists upon XojPageView::onButtonPressEvent. Deleting it (and its views)");
            eraseViewsOf(this->overlayViews, this->inputHandler.get());
            this->inputHandler.reset();
        }

        Control* control = this->xournal->getControl();
        switch (h->getDrawingType()) {
            case DRAWING_TYPE_LINE:
                this->inputHandler = std::make_unique<RulerHandler>(control, getPage());
                break;
            case DRAWING_TYPE_RECTANGLE:
                this->inputHandler = std::make_unique<RectangleHandler>(control, getPage());
                break;
            case DRAWING_TYPE_ELLIPSE:
                this->inputHandler = std::make_unique<EllipseHandler>(control, getPage());
                break;
            case DRAWING_TYPE_ARROW:
                this->inputHandler = std::make_unique<ArrowHandler>(control, getPage(), false);
                break;
            case DRAWING_TYPE_DOUBLE_ARROW:
                this->inputHandler = std::make_unique<ArrowHandler>(control, getPage(), true);
                break;
            case DRAWING_TYPE_COORDINATE_SYSTEM:
                this->inputHandler = std::make_unique<CoordinateSystemHandler>(control, getPage());
                break;
            default:
                this->inputHandler = std::make_unique<StrokeHandler>(control, getPage());
        }
        this->inputHandler->onButtonPressEvent(pos, zoom);
        this->overlayViews.emplace_back(this->inputHandler->createView(this));

    } else if ((h->getToolType() == TOOL_PEN || h->getToolType() == TOOL_HIGHLIGHTER) &&
               h->getDrawingType() == DRAWING_TYPE_SPLINE) {
        if (!this->inputHandler) {
            this->inputHandler = std::make_unique<SplineHandler>(this->xournal->getControl(), getPage());
            this->inputHandler->onButtonPressEvent(pos, zoom);
            this->overlayViews.emplace_back(this->inputHandler->createView(this));
        } else {
            this->inputHandler->onButtonPressEvent(pos, zoom);
        }
    } else if (h->getToolType() == TOOL_ERASER) {
        this->eraser->erase(x, y);
        this->inEraser = true;
    } else if (h->getToolType() == TOOL_LASER_POINTER_PEN || h->getToolType() == TOOL_LASER_POINTER_HIGHLIGHTER) {
        if (!this->laserPointer) {
            this->laserPointer = std::make_unique<LaserPointerHandler>(this, control, getPage());
            this->laserPointer->onButtonPressEvent(pos, zoom);
            this->overlayViews.emplace_back(this->laserPointer->createView(this));
        } else {
            this->laserPointer->onButtonPressEvent(pos, zoom);
        }
    } else if (h->getToolType() == TOOL_VERTICAL_SPACE) {
        if (this->verticalSpace) {
            control->getUndoRedoHandler()->addUndoAction(this->verticalSpace->finalize());
            this->verticalSpace.reset();
        }
        auto* zoomControl = this->getXournal()->getControl()->getZoomControl();
        this->verticalSpace = std::make_unique<VerticalToolHandler>(this->page, this->getXournal()->getControl(), y,
                                                                    pos.isControlDown());
        this->overlayViews.emplace_back(this->verticalSpace->createView(this, zoomControl, this->settings));
    } else if (h->getToolType() == TOOL_SELECT_RECT || h->getToolType() == TOOL_SELECT_REGION ||
               h->getToolType() == TOOL_SELECT_MULTILAYER_RECT || h->getToolType() == TOOL_SELECT_MULTILAYER_REGION ||
               h->getToolType() == TOOL_PLAY_OBJECT || h->getToolType() == TOOL_SELECT_OBJECT ||
               h->getToolType() == TOOL_SELECT_PDF_TEXT_LINEAR || h->getToolType() == TOOL_SELECT_PDF_TEXT_RECT) {
        if (h->getToolType() == TOOL_SELECT_RECT) {
            if (!selector) {
                // A new drag replaces any previous capture region.
                this->clearCaptureRegion();
                this->selector = std::make_unique<RectangularSelector>(x, y);
                this->overlayViews.emplace_back(std::make_unique<xoj::view::SelectorView>(
                        this->selector.get(), this, this->settings->getSelectionColor()));
            } else {
                xoj_assert_message(
                        settings->getInputSystemTPCButtonEnabled(),
                        "the selection has already been created by a stylus button press while the stylus was "
                        "hovering!");
            }
        } else if (h->getToolType() == TOOL_SELECT_REGION) {
            if (!selector) {
                this->selector = std::make_unique<LassoSelector>(x, y);
                this->overlayViews.emplace_back(std::make_unique<xoj::view::SelectorView>(
                        this->selector.get(), this, this->settings->getSelectionColor()));
            } else {
                xoj_assert_message(
                        settings->getInputSystemTPCButtonEnabled(),
                        "the selection has already been created by a stylus button press while the stylus was "
                        "hovering!");
            }
        } else if (h->getToolType() == TOOL_SELECT_MULTILAYER_RECT) {
            if (!selector) {
                this->selector = std::make_unique<RectangularSelector>(x, y, /*multiLayer*/ true);
                this->overlayViews.emplace_back(std::make_unique<xoj::view::SelectorView>(
                        this->selector.get(), this, this->settings->getSelectionColor()));
            } else {
                xoj_assert_message(
                        settings->getInputSystemTPCButtonEnabled(),
                        "the selection has already been created by a stylus button press while the stylus was "
                        "hovering!");
            }
        } else if (h->getToolType() == TOOL_SELECT_MULTILAYER_REGION) {
            if (!selector) {
                this->selector = std::make_unique<LassoSelector>(x, y, /*multiLayer*/ true);
                this->overlayViews.emplace_back(std::make_unique<xoj::view::SelectorView>(
                        this->selector.get(), this, this->settings->getSelectionColor()));
            } else {
                xoj_assert_message(
                        settings->getInputSystemTPCButtonEnabled(),
                        "the selection has already been created by a stylus button press while the stylus was "
                        "hovering!");
            }
        } else if (h->getToolType() == TOOL_SELECT_PDF_TEXT_LINEAR || h->getToolType() == TOOL_SELECT_PDF_TEXT_RECT) {
            // so if we selected something && the pdf selection toolbox is hidden && we hit within the selection
            // we could call the pdf floating toolbox again
            auto* pdfToolbox = control->getWindow()->getPdfToolbox();

            if (pdfToolbox->hasSelection()) {
                bool isPdfToolboxHidden = pdfToolbox->isHidden();
                bool keepOldSelection = isPdfToolboxHidden && pdfToolbox->getSelection()->contains(x, y);
                if (!keepOldSelection) {
                    pdfToolbox->userCancelSelection();
                    repaintPage();
                } else {
                    showPdfToolbox(pos);
                }
            }

            if (this->page->getPdfPageNr() != npos && !pdfToolbox->hasSelection()) {
                pdfToolbox->selectionStyle = PdfElemSelection::selectionStyleForToolType(h->getToolType());
                auto sel = pdfToolbox->newSelection(x, y);
                this->overlayViews.emplace_back(
                        std::make_unique<xoj::view::PdfElementSelectionView>(sel, this, settings->getSelectionColor()));
            }
        } else if (h->getToolType() == TOOL_SELECT_OBJECT) {
            SelectObject select(this);
            if (pos.isShiftDown() && xournal->getSelection()) {
                select.atAggregate(x, y);
            } else {
                select.at(x, y);
            }
        } else if (h->getToolType() == TOOL_PLAY_OBJECT) {
            PlayObject play(this);
            play.at(x, y);
            if (play.playbackStatus) {
                auto& status = *play.playbackStatus;
                if (!status.success) {
                    string message = FS(_F("Unable to play audio recording {1}") % status.filename.u8string());
                    XojMsgBox::showErrorToUser(this->xournal->getControl()->getGtkWindow(), message);
                }
            }
        }
    } else if (h->getToolType() == TOOL_TEXT) {
        startText(x, y);
    } else if (h->getToolType() == TOOL_LATEX) {
        /* The latex dialog will be opened only at the onButtonReleaseEvent. */
        this->inLatex = true;
    } else if (h->getToolType() == TOOL_IMAGE) {
        // start selecting the size for the image
        this->imageSizeSelection = std::make_unique<ImageSizeSelection>(x, y);
        this->overlayViews.emplace_back(std::make_unique<xoj::view::ImageSizeSelectionView>(
                this->imageSizeSelection.get(), this, settings->getSelectionColor()));
    }

    this->onButtonClickEvent(pos);

    return true;
}

auto XojPageView::onButtonClickEvent(const PositionInputData& pos) -> bool {
    Control* control = xournal->getControl();
    double x = pos.x;
    double y = pos.y;

    if (x < 0 || y < 0) {
        return false;
    }

    ToolHandler* h = control->getToolHandler();

    if (h->getToolType() == TOOL_FLOATING_TOOLBOX) {
        this->showFloatingToolbox(pos);
    }

    return true;
}

auto XojPageView::onButtonDoublePressEvent(const PositionInputData& pos) -> bool {
    // This method assumes that it is called after onButtonPressEvent but before
    // onButtonReleaseEvent
    double zoom = this->xournal->getZoom();
    double x = pos.x / zoom;
    double y = pos.y / zoom;
    if (x < 0 || y < 0) {
        return false;
    }

    ToolHandler* toolHandler = this->xournal->getControl()->getToolHandler();
    ToolType toolType = toolHandler->getToolType();
    DrawingType drawingType = toolHandler->getDrawingType();

    EditSelection* selection = xournal->getSelection();
    bool hasNoModifiers = !pos.isShiftDown() && !pos.isControlDown();

    if (hasNoModifiers && selection != nullptr) {
        // Find a selected object under the cursor, if possible. The selection doesn't change the
        // element coordinates until it is finalized, so we need to use position relative to the
        // original coordinates of the selection.
        double origx = x - (selection->getXOnView() - selection->getOriginalXOnView());
        double origy = y - (selection->getYOnView() - selection->getOriginalYOnView());
        auto elems = selection->getElementsView();
        auto it = std::find_if(elems.begin(), elems.end(), [&](const Element* elem) {
            return elem->intersectsArea(origx - 5, origy - 5, 5, 5) && elem->distanceTo(x, y) < 5;
        });
        if (it != elems.end()) {
            // Enter editing mode on the selected object
            const Element* object = *it;
            ElementType elemType = object->getType();
            if (elemType == ELEMENT_TEXT) {
                this->xournal->clearSelection();
                toolHandler->selectTool(TOOL_TEXT);
                toolHandler->fireToolChanged();
                // Simulate a button press; there's too many things that we
                // could forget to do if we manually call startText
                this->onButtonPressEvent(pos);
            } else if (elemType == ELEMENT_TEXIMAGE) {
                // Open latex dialog... but only after the buttonReleaseEvent
                this->inLatexDoubleClick = true;
                // Make sure the buttonReleaseEvent corresponding to this device gets processed
                currentSequenceDeviceId = pos.deviceId;
            } else if (elemType == ELEMENT_LINK) {
                this->startEditingOnButtonRelease = true;
            }
        }
    } else if (toolType == TOOL_TEXT) {
        this->startText(x, y);
        this->textEditor->selectAtCursor(TextEditor::SelectType::WORD);
    } else if (toolType == TOOL_SELECT_PDF_TEXT_LINEAR || toolType == TOOL_SELECT_PDF_TEXT_RECT) {
        auto* pdfToolbox = this->xournal->getControl()->getWindow()->getPdfToolbox();
        if (auto* selection = pdfToolbox->getSelection()) {
            pdfToolbox->selectionStyle = XojPdfPageSelectionStyle::Word;
            selection->currentPos(x, y, pdfToolbox->selectionStyle);
        }
    } else if (drawingType == DRAWING_TYPE_SPLINE) {
        if (this->inputHandler) {
            this->inputHandler->onButtonDoublePressEvent(pos, zoom);
            xoj_assert(hasNoViewOf(overlayViews, inputHandler.get()));
            this->inputHandler.reset();
        }
    } else if (toolType == TOOL_LINK) {
        this->startEditingOnButtonRelease = true;
    }

    return true;
}

auto XojPageView::onButtonTriplePressEvent(const PositionInputData& pos) -> bool {
    // This method assumes that it is called after onButtonDoubleEvent but before
    // onButtonReleaseEvent
    double zoom = this->xournal->getZoom();
    double x = pos.x / zoom;
    double y = pos.y / zoom;
    if (x < 0 || y < 0) {
        return false;
    }

    ToolHandler* toolHandler = this->xournal->getControl()->getToolHandler();
    ToolType toolType = toolHandler->getToolType();

    if (toolType == TOOL_TEXT) {
        this->startText(x, y);
        this->textEditor->selectAtCursor(TextEditor::SelectType::PARAGRAPH);
    } else if (toolType == TOOL_SELECT_PDF_TEXT_LINEAR || toolType == TOOL_SELECT_PDF_TEXT_RECT) {
        auto* pdfToolbox = this->xournal->getControl()->getWindow()->getPdfToolbox();
        if (auto* selection = pdfToolbox->getSelection()) {
            pdfToolbox->selectionStyle = XojPdfPageSelectionStyle::Line;
            selection->currentPos(x, y, pdfToolbox->selectionStyle);
        }
    }
    return true;
}

auto XojPageView::onMotionNotifyEvent(const PositionInputData& pos) -> bool {
    if (currentSequenceDeviceId && currentSequenceDeviceId != pos.deviceId) {
        // This motion event is not from the device which started the sequence: reject it
        return false;
    }

    double zoom = xournal->getZoom();
    double x = pos.x / zoom;
    double y = pos.y / zoom;

    // A pending long-press peek is cancelled by moving away: it is no longer a stationary press (drag = draw).
    // Once revealed, movement is ignored so the peek stays until release.
    if (this->tapePeekTimer && std::hypot(x - this->tapePeekStart.x, y - this->tapePeekStart.y) >
                                      TAPE_PEEK_MOVE_TOLERANCE) {
        this->cancelTapePeek(true);
    }

    ToolHandler* h = xournal->getControl()->getToolHandler();
    auto* pdfToolbox = this->xournal->getControl()->getWindow()->getPdfToolbox();

    if (this->inputHandler && this->inputHandler->onMotionNotifyEvent(pos, zoom)) {
        // input handler used this event
    } else if (this->imageSizeSelection) {
        this->imageSizeSelection->updatePosition(x, y);
    } else if (this->selector) {
        this->selector->currentPos(x, y);
    } else if (auto* selection = pdfToolbox->getSelection(); selection && !selection->isFinalized()) {
        selection->currentPos(x, y, pdfToolbox->selectionStyle);
    } else if (this->verticalSpace) {
        this->verticalSpace->currentPos(x, y);
    } else if (this->textEditor) {
        XournalppCursor* cursor = getXournal()->getCursor();
        cursor->setInvisible(false);

        this->textEditor->mouseMoved(x, y);
    } else if (this->laserPointer && this->laserPointer->onMotionNotifyEvent(pos, zoom)) {
        // used this event
    } else if (h->getToolType() == TOOL_ERASER && h->getEraserType() != ERASER_TYPE_WHITEOUT && this->inEraser) {
        this->eraser->erase(x, y);
    } else if (h->getActiveTool()->getToolType() == TOOL_LINK) {
        startLink();
        this->linkHandler->highlight(this->getPage(), round_cast<int>(x), round_cast<int>(y), this);
    }

    return false;
}

void XojPageView::onSequenceCancelEvent(DeviceId deviceId) {
    if (currentSequenceDeviceId != deviceId) {
        // This motion event is not from the device which started the sequence: reject it
        return;
    }
    currentSequenceDeviceId.reset();

    // A cancelled long-press peek must restore the tape.
    this->cancelTapePeek(true);

    if (this->inputHandler) {
        this->inputHandler->onSequenceCancelEvent();

        if (auto* h = dynamic_cast<SplineHandler*>(this->inputHandler.get()); h) {
            // SplineHandler can survive a sequence cancellation
            if (!h->getStroke()) {
                xoj_assert(hasNoViewOf(overlayViews, inputHandler.get()));
                this->inputHandler.reset();
            }
        } else {
            xoj_assert(hasNoViewOf(overlayViews, inputHandler.get()));
            this->inputHandler.reset();
        }
    } else if (this->laserPointer) {
        this->laserPointer->onSequenceCancelEvent();
    }
}

auto XojPageView::findTapeAt(double x, double y) -> Stroke* {
    // A tape is a rectangle fill drawn with the pen: an opaque-filled PEN stroke whose bounding box contains the point.
    Layer* layer = this->page->getSelectedLayer();
    if (!layer) {
        return nullptr;
    }
    Stroke* found = nullptr;
    for (auto& ep: layer->getElements()) {
        if (ep->getType() != ELEMENT_STROKE) {
            continue;
        }
        auto* s = dynamic_cast<Stroke*>(ep.get());
        if (!s || s->getToolType() != StrokeTool::PEN || s->getFill() != 255) {
            continue;
        }
        if (s->hasBoundingBoxContaining(x, y)) {
            found = s;
        }
    }
    return found;
}

void XojPageView::startTapePeek(double x, double y) {
    this->cancelTapePeek(true);

    Stroke* tape = this->findTapeAt(x, y);
    if (!tape) {
        return;
    }
    this->peekedTape = tape;
    this->tapePeekStart = xoj::util::Point<double>{x, y};
    this->tapePeekTimer = g_timeout_add(
            TAPE_PEEK_DELAY_MS,
            +[](gpointer data) -> gboolean {
                auto* self = static_cast<XojPageView*>(data);
                return XojPageView::tapePeekTimeout(self);
            },
            this);
}

void XojPageView::cancelTapePeek(bool restore) {
    this->tapePeekTimer.cancel();
    if (restore) {
        this->setPeekedTapeRevealed(false);
    }
    this->peekedTape = nullptr;
}

void XojPageView::setPeekedTapeRevealed(bool revealed) {
    if (!this->peekedTape) {
        return;
    }
    if (this->peekedTape->isRevealed() == revealed) {
        return;
    }
    this->peekedTape->setRevealed(revealed);
    const auto& bb = this->peekedTape->getBoundingBox();
    this->rerenderRect(bb.x, bb.y, bb.width, bb.height);

    // If the tape is being held by a floating selection (Select Object), its cached rendering must be dropped too.
    if (EditSelection* selection = this->xournal->getSelection(); selection && selection->getView() == this) {
        selection->invalidateCachedView();
        this->xournal->repaintSelection(true);
    }
}

auto XojPageView::tapePeekTimeout(XojPageView* self) -> gboolean {
    self->tapePeekTimer.consume();  // this source is firing now

    // Holding over a tape with the pen started a shape on press: abort it so the peek commits nothing. The input
    // sequence is intentionally NOT reset (no currentSequenceDeviceId change), so the release still reaches us and
    // restores the tape.
    if (self->inputHandler) {
        self->inputHandler->onSequenceCancelEvent();
        if (auto* h = dynamic_cast<SplineHandler*>(self->inputHandler.get()); h) {
            if (!h->getStroke()) {
                xoj_assert(hasNoViewOf(self->overlayViews, self->inputHandler.get()));
                self->inputHandler.reset();
            }
        } else {
            xoj_assert(hasNoViewOf(self->overlayViews, self->inputHandler.get()));
            self->inputHandler.reset();
        }
    }

    self->setPeekedTapeRevealed(true);
    return G_SOURCE_REMOVE;
}

void XojPageView::onTapEvent(const PositionInputData& pos) {
    if (this->inputHandler) {
        /*
         * We only want tap events to trigger special actions if no tool is currently under use
         * (e.g. a spline is currently under edition)
         * Feed the event to the InputHandler as a click
         */
        const double zoom = getZoom();
        this->inputHandler->onButtonPressEvent(pos, zoom);
        this->inputHandler->onButtonReleaseEvent(pos, zoom);
        if (!this->inputHandler->getStroke()) {
            // The InputHandler finalized its edition
            xoj_assert(hasNoViewOf(overlayViews, inputHandler.get()));
            this->inputHandler.reset();
        }
        return;
    }

    auto* settings = xournal->getControl()->getSettings();
    bool doAction = settings->getDoActionOnStrokeFiltered();
    if (settings->getTrySelectOnStrokeFiltered()) {
        double zoom = xournal->getZoom();
        SelectObject select(this);
        if (pos.isShiftDown()) {
            if (select.atAggregate(pos.x / zoom, pos.y / zoom)) {
                doAction = false;  // selection made.. no action.
            }
        } else {
            if (select.at(pos.x / zoom, pos.y / zoom)) {
                doAction = false;  // selection made.. no action.
            }
        }
    }

    if (doAction)  // pop up a menu
    {
        this->showFloatingToolbox(pos);
    }
}

auto XojPageView::showPdfToolbox(const PositionInputData& pos) -> void {
    // Convert to the widget-coordinate system
    auto p = xoj::util::Point{pos.x, pos.y} - this->xournal->getScrollHandling()->getPosition();
    auto q = xoj::util::Point{round_cast<int>(p.x), round_cast<int>(p.y)} + this->getPixelPosition();

    this->getXournal()->getControl()->getWindow()->getPdfToolbox()->show(q.x, q.y);
}

void XojPageView::showSelectionPopup(const PositionInputData& pos) {
    // Defer until after the button release handling (which may re-select and thus clear the selection):
    // showing now would be immediately hidden again. The main-window panel is non-grabbing and persistent.
    auto p = getPixelPosition();
    auto q = this->getXournal()->getScrollHandling()->getPosition();
    struct ShowData {
        XojPageView* view;
        int x;
        int y;
    };
    auto* data = new ShowData{this, floor_cast<int>(p.x - q.x + pos.x), floor_cast<int>(p.y - q.y + pos.y)};

    this->selectionPopupShow = g_idle_add_full(
            G_PRIORITY_DEFAULT_IDLE,
            [](gpointer d) -> gboolean {
                auto* data = static_cast<ShowData*>(d);
                XojPageView* view = data->view;
                view->selectionPopupShow.consume();  // the source is being removed now
                XournalView* xournal = view->getXournal();
                // Only show if this page view still owns the active selection
                EditSelection* selection = xournal->getSelection();
                Control* control = xournal->getControl();
                if (selection && selection->getView() == view && control && control->getWindow()) {
                    if (SelectionPopup* popup = control->getWindow()->getSelectionPopup(); popup) {
                        popup->show(view, data->x, data->y);
                    }
                }
                return G_SOURCE_REMOVE;
            },
            data, xoj::util::destroy_cb<ShowData>);
}

void XojPageView::showSelectionPopupBelowSelection() {
    // Defer until after the release handling (which re-sets the selection and would hide a panel shown now). The
    // main-window panel is non-grabbing and persistent.
    this->selectionPopupShow = g_idle_add_full(
            G_PRIORITY_DEFAULT_IDLE,
            [](gpointer d) -> gboolean {
                auto* view = static_cast<XojPageView*>(d);
                view->selectionPopupShow.consume();  // the source is being removed now
                XournalView* xournal = view->getXournal();
                EditSelection* selection = xournal->getSelection();
                Control* control = xournal->getControl();
                if (selection && selection->getView() == view && control && control->getWindow()) {
                    if (SelectionPopup* popup = control->getWindow()->getSelectionPopup(); popup) {
                        const auto sel = selection->getBoundingBoxInView();
                        const auto scroll = xournal->getScrollHandling()->getPosition();
                        GdkRectangle rect{floor_cast<int>(sel.x - scroll.x), floor_cast<int>(sel.y - scroll.y),
                                          ceil_cast<int>(sel.width), ceil_cast<int>(sel.height)};
                        popup->showBelowRect(view, rect);
                    }
                }
                return G_SOURCE_REMOVE;
            },
            this, nullptr);
}

void XojPageView::hideSelectionPopup() {
    this->selectionPopupShow.cancel();
    if (Control* control = this->getXournal()->getControl(); control && control->getWindow()) {
        if (SelectionPopup* popup = control->getWindow()->getSelectionPopup(); popup) {
            popup->hide();
        }
    }
}

void XojPageView::addSelectionToCurrentPage() {
    std::vector<const Element*> clones;
    PageRef page;
    Layer* layer = nullptr;
    if (EditSelection* selection = this->xournal->getSelection()) {
        const double offset = 20.0 / this->xournal->getZoom();
        page = selection->getSourcePage();
        layer = selection->getSourceLayer();
        clones = selection->duplicateSelection(offset, offset);
    }
    this->clearCaptureRegion();
    // Clear the selection through the Esc/click-away path so the original elements return to the page unchanged.
    this->xournal->clearSelection();

    // Make the new copies the active selection (works on the returned clones), leaving the originals unselected.
    Document* doc = this->xournal->getControl()->getDocument();
    if (page && layer && !clones.empty()) {
        const size_t pageNo = doc->indexOf(page);
        if (pageNo != npos) {
            if (XojPageView* view = this->xournal->getViewFor(pageNo); view) {
                InsertionOrderRef refs;
                refs.reserve(clones.size());
                for (const Element* e: clones) {
                    const auto pos = layer->indexOf(e);
                    if (pos != Element::InvalidIndex) {
                        refs.emplace_back(e, pos);
                    }
                }
                std::sort(refs.begin(), refs.end());
                if (!refs.empty()) {
                    auto newSelection = SelectionFactory::createFromElementsOnActiveLayer(
                            this->xournal->getControl(), page, view, refs);
                    this->xournal->setSelection(newSelection.release());
                }
            }
        }
    }
    hideSelectionPopup();
}

void XojPageView::addSelectionToLibrary() {
    if (this->captureRegion) {
        Control* control = this->xournal->getControl();
        EditSelection* selection = this->xournal->getSelection();
        if (control) {
            auto contents = buildCaptureContents(control, this->getPage(), *this->captureRegion, selection);
            if (contents) {
                ClipsManager::saveElements(std::move(contents->elements));
            }
        }
    } else if (EditSelection* selection = this->xournal->getSelection()) {
        ClipsManager::saveSelection(selection);
    }
    this->clearCaptureRegion();
    // Clear the selection through the Esc/click-away path so the original elements return to the page unchanged.
    this->xournal->clearSelection();
    hideSelectionPopup();
}

void XojPageView::addSelectionToNewPage() {
    if (this->captureRegion) {
        this->addCaptureRegionToNewPage();
        this->clearCaptureRegion();
        this->xournal->clearSelection();
        hideSelectionPopup();
        return;
    }

    Control* control = this->xournal->getControl();
    EditSelection* selection = this->xournal->getSelection();
    if (control && selection) {
        PageRef source = this->getPage();
        if (source) {
            Document* doc = control->getDocument();
            size_t sourceNo = doc->indexOf(source);
            if (sourceNo == npos) {
                sourceNo = control->getCurrentPageNo();
            }

            // Ascending clip order: if the last page this action created (from this same source) is still in the
            // document and located after the source page, insert the new one right after it. Otherwise insert right
            // after the source. Positions are always recomputed from the document, never from stored numbers.
            size_t insertPos = sourceNo + 1;
            PageRef lastCreated = this->lastNewPage.lock();
            PageRef lastSource = this->lastNewPageSource.lock();
            if (lastCreated && lastSource == source) {
                const size_t lastIdx = doc->indexOf(lastCreated);
                if (lastIdx != npos && lastIdx > sourceNo) {
                    insertPos = lastIdx + 1;
                }
            }

            // Insert a new page (same size) right after the source page (shifting the following pages right). Its
            // background follows the toolbar's New Page selection; this feature never copies a PDF background.
            // Cloning into it before inserting lets the page insertion's undo action cover both.
            auto newPage = std::make_shared<XojPage>(source->getWidth(), source->getHeight());
            const auto& selected = control->getPageBackgroundChangeController()->getPageTypeForNewPages();
            if (!selected) {
                // "Copy current background": copy as usual, but for a PDF source use a blank page instead
                if (source->getBackgroundType().isPdfPage()) {
                    newPage->setBackgroundType(PageType(PageTypeFormat::Plain));
                    newPage->setBackgroundColor(Colors::white);
                } else {
                    PageBackgroundChangeController::copyBackgroundFromOtherPage(newPage, source);
                }
            } else if (selected->isPdfPage() || selected->isImagePage()) {
                // The selected type would give a PDF/image background: use a blank page instead
                newPage->setBackgroundType(PageType(PageTypeFormat::Plain));
                newPage->setBackgroundColor(Colors::white);
            } else {
                // Use the highlighted page type with the template background color
                newPage->setBackgroundType(selected.value());
                newPage->setBackgroundColor(
                        control->getSettings()->getPageTemplateSettings().getBackgroundColor());
            }
            selection->duplicateSelectionOnPage(newPage, newPage->getSelectedLayer());
            // Do not scroll to / select the new page: keep the view (scroll and active selection/tool) on the source.
            control->insertPage(newPage, insertPos, /*shouldScrollToPage=*/false);
            control->firePageSelected(source);

            this->lastNewPage = newPage;
            this->lastNewPageSource = source;
        }
    }
    this->clearCaptureRegion();
    this->xournal->clearSelection();
    hideSelectionPopup();
}

void XojPageView::deleteView(xoj::view::OverlayView* view) {
    auto it = std::find_if(this->overlayViews.begin(), this->overlayViews.end(),
                           [view](const auto& v) { return view == v.get(); });
    if (it != this->overlayViews.end()) {
        this->overlayViews.erase(it);
    }
}

void XojPageView::addCaptureRegion(const xoj::util::Rectangle<double>& rect) {
    this->clearCaptureRegion();

    this->captureRegion = rect;
    auto view = std::make_unique<CaptureRegionView>(this, rect, this->settings->getSelectionColor());
    this->captureRegionView = view.get();
    this->overlayViews.emplace_back(std::move(view));
    this->repaintPage();
}

void XojPageView::clearCaptureRegion() {
    if (!this->captureRegion) {
        return;
    }
    this->captureRegion.reset();
    if (this->captureRegionView) {
        this->deleteView(this->captureRegionView);
        this->captureRegionView = nullptr;
    }
    this->repaintPage();
}

void XojPageView::showCapturePopup(const PositionInputData& pos, bool hasElements) {
    auto p = getPixelPosition();
    auto q = this->getXournal()->getScrollHandling()->getPosition();
    struct ShowData {
        XojPageView* view;
        int x;
        int y;
        bool hasElements;
    };
    auto* data = new ShowData{this, floor_cast<int>(p.x - q.x + pos.x), floor_cast<int>(p.y - q.y + pos.y),
                              hasElements};

    this->selectionPopupShow = g_idle_add_full(
            G_PRIORITY_DEFAULT_IDLE,
            [](gpointer d) -> gboolean {
                auto* data = static_cast<ShowData*>(d);
                XojPageView* view = data->view;
                view->selectionPopupShow.consume();  // the source is being removed now
                XournalView* xournal = view->getXournal();
                Control* control = xournal->getControl();
                if (view->captureRegion && control && control->getWindow()) {
                    if (SelectionPopup* popup = control->getWindow()->getSelectionPopup(); popup) {
                        popup->show(view, data->x, data->y, /*showCurrentPageAction=*/data->hasElements,
                                    /*showNewPageAction=*/true,
                                    /*showLibraryAction=*/view->getPage()->getBackgroundType().isPdfPage());
                    }
                }
                return G_SOURCE_REMOVE;
            },
            data, xoj::util::destroy_cb<ShowData>);
}

void XojPageView::addCaptureRegionToNewPage() {
    Control* control = this->xournal->getControl();
    if (!control || !this->captureRegion) {
        return;
    }
    PageRef source = this->getPage();
    const xoj::util::Rectangle<double> region = *this->captureRegion;
    EditSelection* selection = this->xournal->getSelection();

    Document* doc = control->getDocument();
    size_t sourceNo = doc->indexOf(source);
    if (sourceNo == npos) {
        sourceNo = control->getCurrentPageNo();
    }

    const bool isPdf = source->getBackgroundType().isPdfPage();
    if (!isPdf && !selection) {
        // Nothing to copy: do not create a page.
        return;
    }

    const double pageW = source->getWidth();
    const double pageH = source->getHeight();
    constexpr double margin = 20.0;

    // Shift so the captured region is centered on the new page (20pt top/left margin when it is too large).
    double dx;
    double dy;
    if (region.width > pageW) {
        dx = margin - region.x;
    } else {
        dx = pageW / 2.0 - (region.x + region.width / 2.0);
    }
    if (region.height > pageH) {
        dy = margin - region.y;
    } else {
        dy = pageH / 2.0 - (region.y + region.height / 2.0);
    }

    // Build the region contents (image + vectors) in region-local coordinates. Zero-size or render failure: do nothing.
    auto contents = buildCaptureContents(control, source, region, selection);
    if (!contents) {
        return;
    }

    // Ascending clip order, positions recomputed from the document.
    size_t insertPos = sourceNo + 1;
    PageRef lastCreated = this->lastNewPage.lock();
    PageRef lastSource = this->lastNewPageSource.lock();
    if (lastCreated && lastSource == source) {
        const size_t lastIdx = doc->indexOf(lastCreated);
        if (lastIdx != npos && lastIdx > sourceNo) {
            insertPos = lastIdx + 1;
        }
    }

    auto newPage = std::make_shared<XojPage>(pageW, pageH);
    const auto& selected = control->getPageBackgroundChangeController()->getPageTypeForNewPages();
    if (!selected) {
        if (isPdf) {
            newPage->setBackgroundType(PageType(PageTypeFormat::Plain));
            newPage->setBackgroundColor(Colors::white);
        } else {
            PageBackgroundChangeController::copyBackgroundFromOtherPage(newPage, source);
        }
    } else if (selected->isPdfPage() || selected->isImagePage()) {
        newPage->setBackgroundType(PageType(PageTypeFormat::Plain));
        newPage->setBackgroundColor(Colors::white);
    } else {
        newPage->setBackgroundType(selected.value());
        newPage->setBackgroundColor(control->getSettings()->getPageTemplateSettings().getBackgroundColor());
    }

    Layer* newLayer = newPage->getSelectedLayer();

    // Place the region-local contents so the captured region centers on the new page.
    const double shiftX = region.x + dx;
    const double shiftY = region.y + dy;
    doc->lock();
    for (auto& e: contents->elements) {
        e->move(shiftX, shiftY);
        newLayer->addElement(std::move(e));
    }
    doc->unlock();

    // Do not scroll to / select the new page: keep the view on the source.
    control->insertPage(newPage, insertPos, /*shouldScrollToPage=*/false);
    control->firePageSelected(source);

    this->lastNewPage = newPage;
    this->lastNewPageSource = source;
}

auto XojPageView::onButtonReleaseEvent(const PositionInputData& pos) -> bool {
    double zoom = xournal->getZoom();
    auto x = round_cast<int>(pos.x / zoom);
    auto y = round_cast<int>(pos.y / zoom);

    if (this->startEditingOnButtonRelease) {
        this->startEditingOnButtonRelease = false;
        if (this->xournal->getSelection()) {
            this->xournal->clearSelection();
            ToolHandler* h = this->xournal->getControl()->getToolHandler();
            h->selectTool(TOOL_LINK);
            h->fireToolChanged();
        }
        startLink();
        this->linkHandler->startEditing(this->getPage(), x, y);
    }

    if (currentSequenceDeviceId != pos.deviceId) {
        // This event is not from the device which started the sequence: reject it
        return false;
    }
    currentSequenceDeviceId.reset();

    // Releasing ends any tape peek (restores the tape to solid) before the rest of the release handling.
    this->cancelTapePeek(true);

    Control* control = xournal->getControl();

    if (this->inputHandler) {
        double zoom = xournal->getZoom();
        this->inputHandler->onButtonReleaseEvent(pos, zoom);

        ToolHandler* h = control->getToolHandler();
        bool isDrawingTypeSpline = h->getDrawingType() == DRAWING_TYPE_SPLINE;
        if (!isDrawingTypeSpline || !this->inputHandler->getStroke()) {  // The Spline Tool finalizes drawing manually
            xoj_assert(hasNoViewOf(overlayViews, inputHandler.get()));
            this->inputHandler.reset();
        }
    } else if (auto tt = control->getToolHandler()->getToolType();
               this->laserPointer && (tt == TOOL_LASER_POINTER_PEN || tt == TOOL_LASER_POINTER_HIGHLIGHTER)) {
        this->laserPointer->onButtonReleaseEvent(pos, xournal->getZoom());
    } else if (control->getToolHandler()->getToolType() == TOOL_LINK) {
        startLink();
        this->linkHandler->select(this->getPage(), x, y, pos.isControlDown(), this);
    }

    if (this->inEraser) {
        this->inEraser = false;
        Document* doc = this->xournal->getControl()->getDocument();
        doc->lock();
        this->eraser->finalize();
        doc->unlock();
    }
    if (this->inLatex) {
        this->inLatex = false;
        const double zoom = xournal->getZoom();
        LatexController::insertLatex(this->page, control, pos.x / zoom, pos.y / zoom);
    }
    if (this->inLatexDoubleClick) {
        this->inLatexDoubleClick = false;
        this->xournal->clearSelection();
        const double zoom = xournal->getZoom();
        ToolHandler* toolHandler = this->xournal->getControl()->getToolHandler();
        toolHandler->selectTool(TOOL_LATEX);
        toolHandler->fireToolChanged();
        LatexController::insertLatex(this->page, this->xournal->getControl(), pos.x / zoom, pos.y / zoom);
    }

    if (this->verticalSpace) {
        control->getUndoRedoHandler()->addUndoAction(this->verticalSpace->finalize());
        this->verticalSpace.reset();
    }

    auto* pdfToolbox = control->getWindow()->getPdfToolbox();
    if (auto* selection = pdfToolbox->getSelection()) {
        if (!selection->isFinalized() && selection->finalizeSelectionAndRepaint(pdfToolbox->selectionStyle)) {
            // Selection was created, so reposition the toolbox and display.
            showPdfToolbox(pos);
        }
    }

    ToolType toolType = control->getToolHandler()->getActiveTool()->getToolType();
    if (xoj::tool::isPdfSelectionTool(toolType)) {
        const double zoom = xournal->getZoom();
        // Attempt PDF selection
        auto& pdfDoc = this->xournal->getDocument()->getPdfDocument();
        if (this->getPage()->getPdfPageNr() != npos) {
            auto page = pdfDoc.getPage(this->getPage()->getPdfPageNr());

            const double pageX = pos.x / zoom;
            const double pageY = pos.y / zoom;

            displayLinkPopover(page, pageX, pageY);
        }
    }

    if (this->selector) {
        const bool aggregate = pos.isShiftDown() && xournal->getSelection();
        const bool captureMode =
                control->isPdfRegionCaptureEnabled() && control->getToolHandler()->getToolType() == TOOL_SELECT_RECT;

        // In capture mode, remember the drawn rectangle (page coordinates) before finalize deletes the selector view.
        xoj::util::Rectangle<double> captureRect{};
        bool capture = false;
        if (captureMode) {
            const double zoom = xournal->getZoom();
            if (!this->selector->userTapped(zoom)) {
                const auto& pts = this->selector->getBoundary();
                if (!pts.empty()) {
                    Range rg;
                    for (const auto& p: pts) {
                        rg.addPoint(p.x, p.y);
                    }
                    captureRect = Rectangle<double>(rg);
                    capture = true;
                }
            }
        }

        size_t layerOfFinalizedSel = this->selector->finalize(this->page, aggregate, control->getDocument());

        bool hasElements = false;
        if (layerOfFinalizedSel) {
            xournal->setSelection([&]() {
                if (aggregate) {
                    // Aggregate selection
                    auto sel = selector->releaseElements();
                    return SelectionFactory::addElementsFromActiveLayer(control, xournal->getSelection(), sel);
                } else {
                    // if selection->multiLayer == true, the selected objects might be on another layer
                    xournal->getControl()->getLayerController()->switchToLay(layerOfFinalizedSel);
                    return SelectionFactory::createFromElementsOnActiveLayer(control, page, this,
                                                                             selector->releaseElements());
                }
            }()
                                          .release());
            hasElements = true;

            if (!capture && !aggregate && control->getToolHandler()->getToolType() == TOOL_SELECT_RECT) {
                showSelectionPopup(pos);
            }
        } else if (const double zoom = xournal->getZoom(); selector->userTapped(zoom)) {
            if (aggregate) {
                SelectObject(this).atAggregate(pos.x / zoom, pos.y / zoom);
            } else {
                SelectObject(this).at(pos.x / zoom, pos.y / zoom, this->selector->isMultiLayerSelection());
            }
        }
        this->selector.reset();

        if (capture) {
            this->addCaptureRegion(captureRect);
            this->showCapturePopup(pos, hasElements);
        }
    } else if (this->textEditor) {
        this->textEditor->mouseReleased();
    }

    if (this->imageSizeSelection) {
        // size for image has been selected, now the image can be added
        auto spaceForImage = this->imageSizeSelection->getSelectedSpace();
        ImageHandler imgHandler(control);
        imgHandler.insertImageWithSize(this->page, spaceForImage);

        imageSizeSelection->finalize();
        this->imageSizeSelection.reset();
    }

    return false;
}

auto XojPageView::onKeyPressEvent(const KeyEvent& event) -> bool {
    if (event.keyval == GDK_KEY_Escape) {
        if (Control* control = this->getXournal()->getControl(); control && control->getWindow()) {
            if (SelectionPopup* popup = control->getWindow()->getSelectionPopup();
                popup && popup->isVisible()) {
                this->clearCaptureRegion();
                hideSelectionPopup();
                return true;
            }
        }
        if (this->captureRegion) {
            this->clearCaptureRegion();
            return true;
        }
    }

    if (this->textEditor) {
        if (this->textEditor->onKeyPressEvent(event)) {
            return true;
        }
    } else if (this->inputHandler) {
        if (this->inputHandler->onKeyPressEvent(event)) {
            return true;
        }
    } else if (this->verticalSpace) {
        if (this->verticalSpace->onKeyPressEvent(event)) {
            return true;
        }
    }

    // Esc leaves text edition
    if (event.keyval == GDK_KEY_Escape) {
        if (this->textEditor) {
            endText();
            return true;
        }

        return false;
    }

    return false;
}

auto XojPageView::onKeyReleaseEvent(const KeyEvent& event) -> bool {
    if (this->textEditor && this->textEditor->onKeyReleaseEvent(event)) {
        return true;
    }

    if (this->inputHandler && this->inputHandler->onKeyReleaseEvent(event)) {
        DrawingType drawingType = this->xournal->getControl()->getToolHandler()->getDrawingType();
        if (drawingType == DRAWING_TYPE_SPLINE) {  // Spline drawing has been finalized
            if (this->inputHandler) {
                xoj_assert(hasNoViewOf(overlayViews, inputHandler.get()));
                this->inputHandler.reset();
            }
        }

        return true;
    }

    if (this->verticalSpace && this->verticalSpace->onKeyReleaseEvent(event)) {
        return true;
    }

    return false;
}

void XojPageView::rerenderPage(bool sizeChanged) {
    this->rerenderComplete = true;
    this->sizeChanged = sizeChanged;
    this->xournal->getControl()->getScheduler()->addRerenderPage(this);
}

void XojPageView::repaintPage() const { xournal->getRepaintHandler()->repaintPage(this); }

void XojPageView::repaintArea(double x1, double y1, double x2, double y2) const {
    double zoom = xournal->getZoom();
    xournal->getRepaintHandler()->repaintPageArea(this, floor_cast<int>(x1 * zoom), floor_cast<int>(y1 * zoom),
                                                  ceil_cast<int>(x2 * zoom), ceil_cast<int>(y2 * zoom));
}

void XojPageView::flagDirtyRegion(const Range& rg) const { repaintArea(rg.minX, rg.minY, rg.maxX, rg.maxY); }

void XojPageView::drawAndDeleteToolView(xoj::view::ToolView* v, const Range& rg) {
    if (v->isViewOf(this->inputHandler.get()) || v->isViewOf(this->verticalSpace.get()) ||
        v->isViewOf(this->textEditor.get())) {
        // Draw the inputHandler's view onto the page buffer.
        std::lock_guard lock(this->drawingMutex);
        if (auto cr = buffer.get(); cr) {
            v->drawWithoutDrawingAids(cr);
        } else {
            rerenderPage();
        }
    }
    this->deleteOverlayView(v, rg);
}

void XojPageView::deleteOverlayView(xoj::view::OverlayView* v, const Range& rg) {
    this->deleteView(v);
    if (!rg.empty()) {
        xoj_assert(rg.isValid());
        this->flagDirtyRegion(rg);
    }
}

double XojPageView::getZoom() const { return xournal->getZoom(); }

ZoomControl* XojPageView::getZoomControl() const { return this->getXournal()->getControl()->getZoomControl(); }

Range XojPageView::getVisiblePart() const {
    std::unique_ptr<xoj::util::Rectangle<double>> rect(xournal->getVisibleRect(this));
    if (rect) {
        return Range(*rect);
    }
    return Range();  // empty range
}

double XojPageView::getWidth() const { return page->getWidth(); }

double XojPageView::getHeight() const { return page->getHeight(); }

cairo_operator_t XojPageView::getHighlighterOperator() const { return page->getHighlighterOperator(); }

auto XojPageView::toWidgetCoordinates(const xoj::util::Point<double>& q) const -> xoj::util::Point<double> {
    double zoom = this->getZoom();
    auto p = this->getPixelPosition();
    auto scrollDelta = this->getXournal()->getScrollHandling()->getPosition();
    return {q.x * zoom + p.x - scrollDelta.x, q.y * zoom + p.y - scrollDelta.y};
}
auto XojPageView::toWidgetCoordinates(const xoj::util::Rectangle<double>& r) const -> xoj::util::Rectangle<double> {
    double zoom = this->getZoom();
    auto p = this->getPixelPosition();
    auto scrollDelta = this->getXournal()->getScrollHandling()->getPosition();
    return {r.x * zoom + p.x - scrollDelta.x, r.y * zoom + p.y - scrollDelta.y, r.width * zoom, r.height * zoom};
}

void XojPageView::rerenderRect(double x, double y, double width, double height) {
    if (this->rerenderComplete) {
        return;
    }

    auto rect = Rectangle<double>{x, y, width, height};

    this->repaintRectMutex.lock();

    for (auto&& r: this->rerenderRects) {
        // its faster to redraw only one rect than repaint twice the same area
        // so loop through the rectangles to be redrawn, if new rectangle
        // intersects any of them, replace it by the union with the new one
        if (r.intersects(rect)) {
            r.unite(rect);
            this->repaintRectMutex.unlock();
            return;
        }
    }

    this->rerenderRects.push_back(rect);
    this->repaintRectMutex.unlock();

    this->xournal->getControl()->getScheduler()->addRerenderPage(this);
}

void XojPageView::setSelected(bool selected) {
    this->selected = selected;

    if (selected) {
        this->xournal->requestFocus();
        this->xournal->getRepaintHandler()->repaintPageBorder(this);
    } else {
        this->endSpline();
    }
}

auto XojPageView::cut() -> bool {
    if (this->textEditor) {
        this->textEditor->cutToClipboard();
        return true;
    }
    return false;
}

auto XojPageView::copy() -> bool {
    if (this->textEditor) {
        this->textEditor->copyToClipboard();
        return true;
    }
    return false;
}

auto XojPageView::paste() -> bool {
    if (this->textEditor) {
        this->textEditor->pasteFromClipboard();
        return true;
    }
    return false;
}

auto XojPageView::actionDelete() -> bool {
    if (this->textEditor) {
        this->textEditor->deleteFromCursor(GTK_DELETE_CHARS, 1);
        return true;
    }
    return false;
}

void XojPageView::drawLoadingPage(cairo_t* cr) {
    static const string txtLoading = _("Loading...");

    cairo_set_source_rgb(cr, 1, 1, 1);
    cairo_rectangle(cr, 0, 0, page->getWidth(), page->getHeight());
    cairo_fill(cr);

    cairo_set_source_rgb(cr, 0.5, 0.5, 0.5);
    cairo_select_font_face(cr, "Sans", CAIRO_FONT_SLANT_NORMAL, CAIRO_FONT_WEIGHT_BOLD);
    cairo_set_font_size(cr, 32.0);
    cairo_text_extents_t ex;
    cairo_text_extents(cr, txtLoading.c_str(), &ex);
    cairo_move_to(cr, (page->getWidth() - ex.width) / 2 - ex.x_bearing,
                  (page->getHeight() - ex.height) / 2 - ex.y_bearing);
    cairo_text_path(cr, txtLoading.c_str());

    rerenderPage();
}

bool XojPageView::displayLinkPopover(std::shared_ptr<XojPdfPage> page, double pageX, double pageY) {
    // Search for selected link
    const auto links = page->getLinks();

    for (auto&& [rect, action]: links) {
        std::shared_ptr<const LinkDestination> dest = action->getDestination();

        if (!(rect.x1 <= pageX && pageX <= rect.x2 && rect.y1 <= pageY && pageY <= rect.y2)) {
            continue;
        }

        GtkWidget* box = gtk_box_new(GTK_ORIENTATION_VERTICAL, 5);
        GtkWidget* popover = makePopover(rect, box);

        if (auto uriOpt = dest->getURI()) {
            const std::string& uri = uriOpt.value();
            char* uriLabel = g_markup_escape_text(uri.c_str(), -1);

            auto labelMarkup = serdes_stream<std::stringstream>();
            labelMarkup << "<a href=" << std::quoted(uri) << ">" << uriLabel << "</a>";

            std::string linkMarkup = labelMarkup.str();

            g_free(uriLabel);

            GtkWidget* label = gtk_label_new(nullptr);
            gtk_label_set_markup(GTK_LABEL(label), linkMarkup.c_str());
            gtk_box_append(GTK_BOX(box), label);
        } else {
            size_t pdfPage = dest->getPdfPage();

            Document* doc = xournal->getControl()->getDocument();
            doc->lock_shared();
            const size_t pageId = doc->findPdfPage(pdfPage);
            doc->unlock_shared();

            GtkWidget* button{};
            if (pageId != npos) {
                const auto pageNo = static_cast<int64_t>(pageId + 1);
                button = gtk_button_new_with_label(FC(_F("Scroll to page {1}") % pageNo));
            } else {
                button = gtk_button_new_with_label(FC(_F("Add missing page")));
            }
            gtk_box_append(GTK_BOX(box), button);

            using State = std::tuple<XojPageView*, std::shared_ptr<const LinkDestination>, GtkWidget*>;
            g_signal_connect_data(GTK_BUTTON(button), "clicked", G_CALLBACK(+[](GtkButton* bt, gpointer state) {
                                      XojPageView* self;
                                      std::shared_ptr<const LinkDestination> dest;
                                      GtkWidget* popover;
                                      std::tie(self, dest, popover) = *static_cast<State*>(state);

                                      self->getXournal()->getControl()->getScrollHandler()->scrollToLinkDest(*dest);
                                      gtk_popover_popdown(GTK_POPOVER(popover));
                                  }),
                                  new State(this, dest, popover), xoj::util::closure_notify_cb<State>,
                                  (GConnectFlags)0);
        }

        gtk_widget_show_all(popover);
        gtk_popover_popup(GTK_POPOVER(popover));
        return true;
    }

    return false;
}

GtkWidget* XojPageView::makePopover(const XojPdfRectangle& rect, GtkWidget* child) {
    double zoom = xournal->getZoom();

    GtkWidget* popover = gtk_popover_new(this->getXournal()->getWidget());
    gtk_popover_set_child(GTK_POPOVER(popover), child);

    auto p = getPixelPosition();
    auto q = this->getXournal()->getScrollHandling()->getPosition();
    auto x = floor_cast<int>(p.x - q.x + rect.x1 * zoom);
    auto y = floor_cast<int>(p.y - q.y + rect.y1 * zoom);
    auto w = ceil_cast<int>((rect.x2 - rect.x1) * zoom);
    auto h = ceil_cast<int>((rect.y2 - rect.y1) * zoom);

    GdkRectangle canvasRect{x, y, w, h};
    gtk_popover_set_pointing_to(GTK_POPOVER(popover), &canvasRect);
    gtk_popover_set_constrain_to(GTK_POPOVER(popover), GTK_POPOVER_CONSTRAINT_WINDOW);

    return popover;
}

auto XojPageView::paintPage(cairo_t* cr, GdkRectangle* rect) -> bool {

    double zoom = xournal->getZoom();
    xoj::util::CairoSaveGuard saveGuard(cr);
    cairo_scale(cr, zoom, zoom);

    {
        std::lock_guard lock(this->drawingMutex);  // Lock the mutex first
        xoj::util::CairoSaveGuard saveGuard(cr);   // see comment at the end of the scope
        if (!this->hasBuffer()) {
            drawLoadingPage(cr);
            return true;
        }

        if (this->buffer.getZoom() != zoom) {
            rerenderPage();
            cairo_pattern_set_filter(cairo_get_source(cr), CAIRO_FILTER_FAST);
        }
        this->buffer.paintTo(cr);
    }  // Restore the state of cr and then release the mutex
       // restoring the state of cr ensures this->buffer.surface is not longer referenced as the source in cr.

    /**
     * All the overlay painters below follow the assumption:
     *  * The given cairo context is in page coordinates: no further scaling/offset is ever required.
     *
     * To anyone adding another painter here: please keep this assumption true
     */
    for (const auto& v: this->overlayViews) {
        v->draw(cr);
    }

    return true;
}

/**
 * GETTER / SETTER
 */

auto XojPageView::isSelected() const -> bool { return selected; }

auto XojPageView::hasBuffer() const -> bool { return this->buffer.isInitialized(); }

auto XojPageView::getSelectionColor() -> GdkRGBA { return Util::rgb_to_GdkRGBA(settings->getSelectionColor()); }

auto XojPageView::getTextEditor() -> TextEditor* { return textEditor.get(); }

auto XojPageView::getPixelPosition() const -> xoj::util::Point<int> {
    return this->xournal->getLayout()->getPixelCoordinatesOfEntry(this->gridCoordinates);
}

auto XojPageView::getPage() const -> const PageRef { return page; }

auto XojPageView::getXournal() const -> XournalView* { return this->xournal; }

auto XojPageView::getDisplayWidth() const -> int {
    return round_cast<int>(this->page->getWidth() * this->xournal->getZoom());
}

auto XojPageView::getDisplayHeight() const -> int {
    return round_cast<int>(this->page->getHeight() * this->xournal->getZoom());
}

auto XojPageView::getDisplayWidthDouble() const -> double { return this->page->getWidth() * this->xournal->getZoom(); }

auto XojPageView::getDisplayHeightDouble() const -> double {
    return this->page->getHeight() * this->xournal->getZoom();
}

void XojPageView::rectChanged(Rectangle<double>& rect) { rerenderRect(rect.x, rect.y, rect.width, rect.height); }

void XojPageView::rangeChanged(Range& range) { rerenderRange(range); }

void XojPageView::pageChanged() { rerenderPage(); }

void XojPageView::elementChanged(const Element* elem) {
    /*
     * The input handlers issue an elementChanged event when creating an element.
     * There is however no need to redraw the element in this case: the element was already painted to the buffer via a
     * call to drawAndDeleteToolView
     * There are a couple of exceptions:
     *  * if the added element is not on the top-most layer, a rerendering is required to draw it under the upper layers
     *  * if the added element overflows out of the visible part of the page, the ToolView may not have drawn to the
     *    page buffer the part outside the visible area. Rerendering as well
     */
    const bool noRerender = inputHandler && elem == inputHandler->getStroke() &&
                            page->getSelectedLayerId() == page->getLayerCount() &&
                            getVisiblePart().contains(elem->getBoundingBox());
    if (!noRerender) {
        rerenderElement(elem);
    }
}

void XojPageView::elementsChanged(const std::vector<const Element*>& elements, const Range& range) {
    if (!range.empty()) {
        rerenderRange(range);
    }
}

void XojPageView::showFloatingToolbox(const PositionInputData& pos) {
    // Convert to the widget-coordinate system
    auto p = xoj::util::Point{pos.x, pos.y} - this->xournal->getScrollHandling()->getPosition();
    auto q = xoj::util::Point{round_cast<int>(p.x), round_cast<int>(p.y)} + this->getPixelPosition();

    this->getXournal()->getControl()->getWindow()->getFloatingToolbox()->show(q.x, q.y);
}

void XojPageView::setGridCoordinates(xoj::util::Point<int> coords) { this->gridCoordinates = coords; }
auto XojPageView::getGridCoordinates() const -> xoj::util::Point<int> { return this->gridCoordinates; }
