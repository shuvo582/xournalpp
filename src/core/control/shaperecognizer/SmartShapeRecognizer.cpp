#include "SmartShapeRecognizer.h"

#include <algorithm>  // for max, min
#include <cmath>      // for sqrt, hypot, acos, cos, sin, M_PI
#include <cstddef>    // for size_t, ptrdiff_t
#include <utility>    // for move
#include <vector>     // for vector

#include "model/Element.h"     // for Element
#include "model/Layer.h"       // for Layer
#include "model/Point.h"       // for Point
#include "model/Stroke.h"      // for Stroke
#include "util/Rectangle.h"    // for Rectangle

using xoj::util::Rectangle;

namespace {
constexpr double RECT_PADDING = 10.0;

auto dist2(const Point& a, const Point& b) -> double {
    const double dx = a.x - b.x;
    const double dy = a.y - b.y;
    return dx * dx + dy * dy;
}

auto bboxOf(const std::vector<Point>& pts) -> Rectangle<double> {
    double minX = pts.front().x, maxX = pts.front().x;
    double minY = pts.front().y, maxY = pts.front().y;
    for (const auto& p: pts) {
        minX = std::min(minX, p.x);
        maxX = std::max(maxX, p.x);
        minY = std::min(minY, p.y);
        maxY = std::max(maxY, p.y);
    }
    return Rectangle<double>(minX, minY, maxX - minX, maxY - minY);
}

/// Ramer-Douglas-Peucker simplification, standard recursive form.
void rdpRec(const std::vector<Point>& pts, size_t start, size_t end, double eps2, std::vector<bool>& keep) {
    if (end <= start + 1) {
        return;
    }
    const Point& a = pts[start];
    const Point& b = pts[end];
    const double dx = b.x - a.x;
    const double dy = b.y - a.y;
    const double len2 = dx * dx + dy * dy;

    double maxDist2 = -1.0;
    size_t index = start;
    for (size_t i = start + 1; i < end; i++) {
        const Point& p = pts[i];
        double d2;
        if (len2 == 0.0) {
            d2 = dist2(p, a);
        } else {
            const double t = ((p.x - a.x) * dx + (p.y - a.y) * dy) / len2;
            const double tc = std::max(0.0, std::min(1.0, t));
            const double px = a.x + tc * dx;
            const double py = a.y + tc * dy;
            d2 = (p.x - px) * (p.x - px) + (p.y - py) * (p.y - py);
        }
        if (d2 > maxDist2) {
            maxDist2 = d2;
            index = i;
        }
    }

    if (maxDist2 > eps2) {
        keep[index] = true;
        rdpRec(pts, start, index, eps2, keep);
        rdpRec(pts, index, end, eps2, keep);
    }
}

auto rdp(const std::vector<Point>& pts, double eps) -> std::vector<Point> {
    if (pts.size() < 3) {
        return pts;
    }
    std::vector<bool> keep(pts.size(), false);
    keep.front() = true;
    keep.back() = true;
    rdpRec(pts, 0, pts.size() - 1, eps * eps, keep);

    std::vector<Point> out;
    for (size_t i = 0; i < pts.size(); i++) {
        if (keep[i]) {
            out.push_back(pts[i]);
        }
    }
    return out;
}

/// Turning angle at vertex i of a (poly)line.
auto turningAngleAt(const std::vector<Point>& pts, size_t i) -> double {
    const size_t n = pts.size();
    const Point& prev = pts[(i + n - 1) % n];
    const Point& cur = pts[i];
    const Point& next = pts[(i + 1) % n];
    const double ax = cur.x - prev.x, ay = cur.y - prev.y;
    const double bx = next.x - cur.x, by = next.y - cur.y;
    const double na = std::hypot(ax, ay);
    const double nb = std::hypot(bx, by);
    if (na == 0.0 || nb == 0.0) {
        return 0.0;
    }
    double c = (ax * bx + ay * by) / (na * nb);
    c = std::max(-1.0, std::min(1.0, c));
    return std::acos(c);
}

/// Removes vertices that are nearly collinear with their neighbours (e.g. the start point of a closed
/// stroke that sits in the middle of a side).
void removeNearCollinear(std::vector<Point>& pts, double angleThreshold) {
    for (size_t i = 0; i < pts.size() && pts.size() > 3;) {
        if (turningAngleAt(pts, i) < angleThreshold) {
            pts.erase(pts.begin() + static_cast<std::ptrdiff_t>(i));
        } else {
            i++;
        }
    }
}

auto makeStroke(Stroke* source) -> std::unique_ptr<Stroke> {
    auto s = std::make_unique<Stroke>();
    s->applyStyleFrom(source);
    return s;
}

auto makeRectangleShape(Stroke* source, const Rectangle<double>& r) -> std::unique_ptr<Stroke> {
    auto s = makeStroke(source);
    s->addPoint(Point(r.x, r.y));
    s->addPoint(Point(r.x + r.width, r.y));
    s->addPoint(Point(r.x + r.width, r.y + r.height));
    s->addPoint(Point(r.x, r.y + r.height));
    s->addPoint(Point(r.x, r.y));
    return s;
}

/// Max distance of the stroke's points from the straight segment [a, b].
auto maxDeviationFromLine(const std::vector<Point>& pts, const Point& a, const Point& b) -> double {
    const double dx = b.x - a.x;
    const double dy = b.y - a.y;
    const double len2 = dx * dx + dy * dy;
    if (len2 == 0.0) {
        return 0.0;
    }
    double worst = 0.0;
    for (const auto& p: pts) {
        const double t = std::max(0.0, std::min(1.0, ((p.x - a.x) * dx + (p.y - a.y) * dy) / len2));
        const double px = a.x + t * dx;
        const double py = a.y + t * dy;
        worst = std::max(worst, std::hypot(p.x - px, p.y - py));
    }
    return worst;
}

/// Number of vertices of a closed polygon whose turning angle is a real corner (above angleThreshold). A rough
/// rectangle has four; a circle/ellipse that got simplified into a coarse loop does not.
auto countCorners(const std::vector<Point>& pts, double angleThreshold) -> size_t {
    const size_t n = pts.size();
    if (n < 3) {
        return 0;
    }
    size_t corners = 0;
    for (size_t i = 0; i < n; i++) {
        if (turningAngleAt(pts, i) >= angleThreshold) {
            corners++;
        }
    }
    return corners;
}

/// Shoelace area of a closed polygon.
auto polygonArea(const std::vector<Point>& pts) -> double {
    double sum = 0.0;
    const size_t n = pts.size();
    for (size_t i = 0; i < n; i++) {
        const Point& p = pts[i];
        const Point& q = pts[(i + 1) % n];
        sum += p.x * q.y - q.x * p.y;
    }
    return std::abs(sum) / 2.0;
}

/// True when the simplified closed polygon is a reasonably rectangular loop: four (up to six, for noisy edges)
/// real corners and a polygon that fills most of its bounding box (a circle/ellipse/squiggle does not).
auto looksLikeRectangle(const std::vector<Point>& simple, const Rectangle<double>& box) -> bool {
    if (box.width <= 0.0 || box.height <= 0.0) {
        return false;
    }
    const size_t corners = countCorners(simple, 0.6);  // ~34 degrees
    if (corners < 4 || corners > 6) {
        return false;
    }
    return polygonArea(simple) / (box.width * box.height) > 0.72;
}

/// Snaps near-horizontal/near-vertical lines to a perfectly flat/upright line. Real angles are kept.
auto makeLineShape(Stroke* source, const Point& aIn, const Point& bIn) -> std::unique_ptr<Stroke> {
    Point a = aIn;
    Point b = bIn;
    const double dx = b.x - a.x;
    const double dy = b.y - a.y;
    const double angle = std::atan2(std::abs(dy), std::abs(dx));  // [0, pi/2]
    // Lines drawn roughly along an axis become perfectly flat/upright; anything further off keeps its angle.
    constexpr double AXIS_TOLERANCE = 12.0 * M_PI / 180.0;

    if (angle < AXIS_TOLERANCE) {
        const double midY = 0.5 * (a.y + b.y);
        a.y = b.y = midY;
    } else if (angle > M_PI / 2.0 - AXIS_TOLERANCE) {
        const double midX = 0.5 * (a.x + b.x);
        a.x = b.x = midX;
    }

    auto s = makeStroke(source);
    s->addPoint(Point(a.x, a.y));
    s->addPoint(Point(b.x, b.y));
    return s;
}

auto makeEllipseShape(Stroke* source, double cx, double cy, double rx, double ry) -> std::unique_ptr<Stroke>;
auto fitCircle(const std::vector<Point>& pts, double& cx, double& cy, double& r) -> bool;

/// Fraction of the full turn covered by the points around (cx, cy): 1.0 for a closed loop, smaller for an open arc.
auto angularCoverage(const std::vector<Point>& pts, double cx, double cy) -> double {
    std::vector<double> angles;
    angles.reserve(pts.size());
    for (const auto& p: pts) {
        angles.push_back(std::atan2(p.y - cy, p.x - cx));
    }
    std::sort(angles.begin(), angles.end());
    double maxGap = 0.0;
    for (size_t i = 1; i < angles.size(); i++) {
        maxGap = std::max(maxGap, angles[i] - angles[i - 1]);
    }
    // Wrap-around gap between the last and the first angle.
    if (!angles.empty()) {
        maxGap = std::max(maxGap, angles.front() + 2.0 * M_PI - angles.back());
    }
    return 1.0 - maxGap / (2.0 * M_PI);
}

/// Least-squares circle/ellipse fit. minCoverage is the fraction of a full turn the points must span, so open
/// handwriting is not mistaken for an ellipse. rmseLimit is relative to the fitted radius.
auto makeFittedEllipse(Stroke* source, const std::vector<Point>& pts, const Rectangle<double>& box,
                       double rmseLimit, double minCoverage) -> std::unique_ptr<Stroke> {
    double cx = 0, cy = 0, r = 0;
    if (!fitCircle(pts, cx, cy, r) || r <= 0.0) {
        return nullptr;
    }
    double sumSq = 0.0;
    for (const auto& p: pts) {
        const double d = std::hypot(p.x - cx, p.y - cy) - r;
        sumSq += d * d;
    }
    const double rmse = std::sqrt(sumSq / static_cast<double>(pts.size()));
    if (rmse / r >= rmseLimit) {
        return nullptr;
    }
    if (angularCoverage(pts, cx, cy) < minCoverage) {
        return nullptr;
    }
    const double aspect = (std::min(box.width, box.height) > 1e-6) ?
                                  std::max(box.width, box.height) / std::min(box.width, box.height) :
                                  1.0;
    if (aspect > 1.25) {
        // Clearly oblong: preserve the ellipse proportions around the drawn box's centre.
        return makeEllipseShape(source, box.x + box.width / 2.0, box.y + box.height / 2.0, box.width / 2.0,
                                box.height / 2.0);
    }
    return makeEllipseShape(source, cx, cy, r, r);
}

auto makeEllipseShape(Stroke* source, double cx, double cy, double rx, double ry) -> std::unique_ptr<Stroke> {
    const double rmax = std::max(std::abs(rx), std::abs(ry));
    int npts = static_cast<int>(2.0 * rmax);
    npts = std::max(npts, 24);
    npts = std::min(npts, 360);

    auto s = makeStroke(source);
    for (int i = 0; i <= npts; i++) {
        const double t = (2.0 * M_PI * i) / npts;
        s->addPoint(Point(cx + rx * std::cos(t), cy + ry * std::sin(t)));
    }
    return s;
}

/**
 * Least-squares (Kasa) circle fit: minimizes sum (x^2+y^2 + D x + E y + F)^2.
 * @return false if the normal equations are degenerate.
 */
auto fitCircle(const std::vector<Point>& pts, double& cx, double& cy, double& r) -> bool {
    double sumX = 0, sumY = 0, sumXX = 0, sumYY = 0, sumXY = 0;
    double sumZ = 0, sumXZ = 0, sumYZ = 0;
    const double n = static_cast<double>(pts.size());
    for (const auto& p: pts) {
        const double z = p.x * p.x + p.y * p.y;
        sumX += p.x;
        sumY += p.y;
        sumXX += p.x * p.x;
        sumYY += p.y * p.y;
        sumXY += p.x * p.y;
        sumZ += z;
        sumXZ += p.x * z;
        sumYZ += p.y * z;
    }

    // Solve:
    // [sumXX sumXY sumX] [D]   [-sumXZ]
    // [sumXY sumYY sumY] [E] = [-sumYZ]
    // [sumX  sumY  n   ] [F]   [-sumZ ]
    const double a11 = sumXX, a12 = sumXY, a13 = sumX;
    const double a22 = sumYY, a23 = sumY, a33 = n;
    const double b1 = -sumXZ, b2 = -sumYZ, b3 = -sumZ;

    // Cramer's rule
    const double det = a11 * (a22 * a33 - a23 * a23) - a12 * (a12 * a33 - a23 * a13) +
                       a13 * (a12 * a23 - a22 * a13);
    if (std::abs(det) < 1e-12) {
        return false;
    }

    const double detD = b1 * (a22 * a33 - a23 * a23) - a12 * (b2 * a33 - a23 * b3) +
                        a13 * (b2 * a23 - a22 * b3);
    const double detE = a11 * (b2 * a33 - a23 * b3) - b1 * (a12 * a33 - a23 * a13) +
                        a13 * (a12 * b3 - b2 * a13);
    const double detF = a11 * (a22 * b3 - b2 * a23) - a12 * (a12 * b3 - b2 * a13) +
                        b1 * (a12 * a23 - a22 * a13);

    const double D = detD / det;
    const double E = detE / det;
    const double F = detF / det;

    cx = -D / 2.0;
    cy = -E / 2.0;
    const double r2 = cx * cx + cy * cy - F;
    if (r2 <= 0.0) {
        return false;
    }
    r = std::sqrt(r2);
    return true;
}

/// Tight bounds of the page content overlapping the drawn region, padded by RECT_PADDING.
auto contentBoundsForRect(Layer* layer, Stroke* stroke, const Rectangle<double>& drawn) -> Rectangle<double> {
    Rectangle<double> result = drawn;
    bool found = false;
    if (layer) {
        for (const Element* e: layer->getElementsView()) {
            if (!e || e == stroke) {
                continue;
            }
            const Rectangle<double>& b = e->getBoundingBox();
            if (b.width <= 0.0 && b.height <= 0.0) {
                continue;
            }
            if (drawn.intersects(b).has_value()) {
                if (!found) {
                    result = b;
                    found = true;
                } else {
                    result.unite(b);
                }
            }
        }
    }

    result = Rectangle<double>(result.x - RECT_PADDING, result.y - RECT_PADDING, result.width + 2 * RECT_PADDING,
                               result.height + 2 * RECT_PADDING);
    // Center over the content's bounds center (union bounds already centered there).
    return result;
}
};  // namespace

auto SmartShapeRecognizer::recognize(Stroke* stroke, Layer* layer) -> std::unique_ptr<Stroke> {
    if (!stroke) {
        return nullptr;
    }
    const std::vector<Point>& pts = stroke->getPointVector();
    if (pts.size() < 2) {
        return nullptr;
    }

    const Rectangle<double> box = bboxOf(pts);
    const double diag = std::hypot(box.width, box.height);
    if (diag < 1e-6) {
        return nullptr;
    }

    const Point& first = pts.front();
    const Point& last = pts.back();
    const double closingDist = std::sqrt(dist2(first, last));
    // Hand-drawn loops rarely close exactly; allow a fairly generous gap so rectangles/circles still register.
    const bool closed = closingDist < std::max(12.0, 0.18 * diag);

    const double eps = std::max(2.0, 0.02 * diag);

    // Work on a copy without the redundant closing point, so corner counts are meaningful.
    std::vector<Point> openPts(pts.begin(), pts.end());
    if (closed && openPts.size() > 2) {
        openPts.pop_back();
    }

    std::vector<Point> simpleRaw = rdp(openPts, eps);

    if (!closed) {
        // Open stroke: a straight line only when the whole stroke stays close to start→end (so arcs and
        // ordinary strokes are not flattened). Near-horizontal/vertical lines are snapped flat/upright.
        const double length = std::sqrt(dist2(first, last));
        if (length > 10.0 && maxDeviationFromLine(pts, first, last) < std::max(5.0, 0.06 * length)) {
            return makeLineShape(stroke, first, last);
        }
        // A circle drawn with a small gap: accept only if it spans most of a full turn. Snap only happens on a
        // deliberate hold, so this is a little permissive.
        if (auto ellipse = makeFittedEllipse(stroke, pts, box, 0.15, 0.70)) {
            return ellipse;
        }
        // Not a recognizable open shape: leave the handwriting alone.
        return nullptr;
    }

    // The first/last points of a closed stroke often meet in the middle of a side: drop such false corners
    // for the rectangle test.
    std::vector<Point> simple = simpleRaw;
    removeNearCollinear(simple, 0.35);  // ~20 degrees

    // Closed stroke: rectangle when the simplified polygon has ~4 corners that hug the bounding box (hand-drawn
    // rectangles often simplify to 5-6 points, so allow that and test the fit).
    if (looksLikeRectangle(simple, box)) {
        return makeRectangleShape(stroke, contentBoundsForRect(layer, stroke, box));
    }

    // Closed stroke: circle/ellipse when a least-squares circle fits the points closely.
    if (auto ellipse = makeFittedEllipse(stroke, openPts, box, 0.15, 0.82)) {
        return ellipse;
    }

    // Nothing matched: leave the stroke untouched.
    return nullptr;
}
