#pragma once

#include <QtGlobal>

class QWidget;

namespace CSD::Internal {

// macOS only. Rounds the window's content view corners (radius 0 = square)
// and makes the window non-opaque so the corners and shadow follow the shape.
void setWindowCornerRadius(QWidget *widget, qreal radius);

// macOS only. Re-applies the corner clipping if the macOS style teardown lost
// it; the CSD style calls this after each style draw.
void reassertWindowCornerRadius(QWidget *widget);

} // namespace CSD::Internal