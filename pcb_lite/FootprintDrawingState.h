#pragma once

#include <QPointF>

enum class footprintDrawingTool
{
    None,
    Line,
    Rectangle,
    Move,
    Ellipse,
    Pad
};

enum class PadShape
{
    Round,
    Rectangular,
    Octagonal,
    RoundedRectangle
};

class FootprintDrawingState
{
public:
    footprintDrawingTool drawingTool = footprintDrawingTool::None;
    PadShape padShape = PadShape::Round;
    QPointF startPoint;
};