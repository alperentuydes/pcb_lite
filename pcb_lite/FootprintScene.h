#pragma once

#include <qgraphicsscene.h>
#include <FootprintDrawingState.h>
#include <QColor>
#include <functional>
#include <QPoint>
#include <QPointF>
#include "Layers.h"

class FootprintScene : public QGraphicsScene
{
public:
	FootprintDrawingState footprintDrawingState;
	bool autoAlignmentEnabled = true;
	// true: seçili öðelerde boyutlandýrma tutamaçlarý gösterilmez (ana PCB footprint ekraný)
	bool resizeLocked = false;
	// Bileþen taþýndýðýnda/boyutlandýrýldýðýnda/döndürüldüðünde çaðrýlýr (ratsnest yenilemesi için)
	std::function<void()> onComponentsMoved;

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
	// true: yeni pad'ler delikli (THT) olarak çizilir
	bool padThroughHole = false;

	// Sahne bazlý etkileþim durumlarý (çoklu sahne çakýþmasýný önler)
	QPoint panStartPoint;
	QPoint rightClickOrigin;
	bool rightClickDragged = false;
	QColor selectedLayerColor = QColor("#d9534f");
	QGraphicsItem* userSelectedRect = nullptr;
	QPointF resizeAnchorPoint;

	explicit FootprintScene(QObject* parent = nullptr);
	void setFootprintDrawingTool(footprintDrawingTool tool);
	void setActiveLayer(const LayerInfo& info);
	void changeItemLayer(const LayerInfo& info);
	void setPadShape(PadShape shape);
	void setPadThroughHole(bool enabled);
	void setAutoAlignment(bool enabled);
	void setResizeLocked(bool locked);
	QPointF snapToGrid(const QPointF& pos) const;
	void clearSelectionOverlays();

protected:
	void drawBackground(QPainter* painter, const QRectF& rect) override;
	void mousePressEvent(QGraphicsSceneMouseEvent* event) override;
	void mouseMoveEvent(QGraphicsSceneMouseEvent* event) override;
	void mouseReleaseEvent(QGraphicsSceneMouseEvent* event) override;
	void wheelEvent(QGraphicsSceneWheelEvent* event) override;
};