#pragma once

#include <QPointF>

enum class DrawingTool
{
    None,
    Line,
    Square,
    Triangle,
    Ellipse,
    Curve, // EKLENDÝ
    Pin,
    Text,
    Delete
};

struct DrawingState
{
    DrawingTool activeTool = DrawingTool::None;
    bool isDrawing = false;
    QPointF drawingStartPosition;
};
