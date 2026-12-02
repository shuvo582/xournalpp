/*
 * Xournal++
 *
 * Smart Shape v2 recognizer (GoodNotes-style): a rough line, rectangle or circle/ellipse is
 * replaced by a perfect geometric shape, with auto-selection done by the caller.
 *
 * @license GNU GPLv2 or later
 */

#pragma once

#include <memory>

class Stroke;
class Layer;
class Point;

class SmartShapeRecognizer {
public:
    /**
     * @brief Classify a rough stroke and return its perfect replacement.
     * @param stroke  the rough stroke (its style is copied to the result)
     * @param layer   the active layer, used to wrap the page content of a rectangle
     * @return the perfect shape, or nullptr when there is nothing sensible to build
     */
    static auto recognize(Stroke* stroke, Layer* layer) -> std::unique_ptr<Stroke>;
};
