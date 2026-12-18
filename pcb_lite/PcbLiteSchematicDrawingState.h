#pragma once

enum class PcbLiteSchematicDrawingTool
{
	None,
	Wire,
	PlaceComponent
};

class PcbLiteSchematicDrawingState
{
	PcbLiteSchematicDrawingTool drawingTool = PcbLiteSchematicDrawingTool::None;
};