#pragma once

#include <qgraphicsscene.h>
#include <FootprintDrawingState.h>
#include "Layers.h"

class FootprintScene : public QGraphicsScene
{
public:
	FootprintDrawingState footprintDrawingState;
	bool autoAlignmentEnabled = true;

	QGraphicsLineItem* currentLineItem = nullptr;
	QGraphicsLineItem* currentLineItemLengthLine = nullptr;
	QGraphicsTextItem* currentLineItemLengthText = nullptr;
	QGraphicsTextItem* currentLineItemLengthDegreeText = nullptr;

	QGraphicsRectItem* currentRectItem = nullptr;
	QGraphicsLineItem* currentRectWidth = nullptr;
	QGraphicsTextItem* currentRectWidthText = nullptr;
	QGraphicsLineItem* currentRectHeight = nullptr;
	QGraphicsTextItem* currentRectHeightText = nullptr;

	QGraphicsRectItem* firstSelectRect = nullptr;
	QGraphicsRectItem* secondSelectRect = nullptr;
	QGraphicsRectItem* thirdSelectRect = nullptr;
	QGraphicsRectItem* fourthSelectRect = nullptr;

	QGraphicsEllipseItem* currentEllipseItem = nullptr;
	QGraphicsPathItem* currentPadItem = nullptr;

	// Constructor tanýmlayýcýsý
	explicit FootprintScene(QObject* parent = nullptr);
	void setFootprintDrawingTool(footprintDrawingTool tool);
	void setActiveLayer(const LayerInfo& info);
	void changeItemLayer(const LayerInfo& info);
	void setPadShape(PadShape shape);
	void setAutoAlignment(bool enabled);
	QPointF snapToGrid(const QPointF& pos) const;
	void clearSelectionOverlays();

protected:
	void drawBackground(QPainter* painter, const QRectF& rect) override;
	void mousePressEvent(QGraphicsSceneMouseEvent* event) override;
	void mouseMoveEvent(QGraphicsSceneMouseEvent* event) override;
	void mouseReleaseEvent(QGraphicsSceneMouseEvent* event) override;
	void wheelEvent(QGraphicsSceneWheelEvent* event) override;
};