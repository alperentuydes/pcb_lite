#pragma once

#include <QGraphicsScene>
#include <QGraphicsSceneContextMenuEvent> // 1. EKLENEN SATIR
#include "DrawingState.h"
#include <QGraphicsLineItem>
#include <QGraphicsRectItem>
#include <QGraphicsPolygonItem>
#include <QGraphicsEllipseItem>
#include <QGraphicsTextItem>
#include <QGraphicsPathItem>

class SchematicScene : public QGraphicsScene
{
private:
	QGraphicsPathItem* previewCurve = nullptr;
	int curveStep = 0; // 0: boþta, 1: bitiþ noktasý bekleniyor, 2: eðrilik (kontrol noktasý) bekleniyor
	QPointF curveStartPos;
	QPointF curveEndPos;

	DrawingState drawingState;
	QGraphicsLineItem* previewLine = nullptr;
	QGraphicsRectItem* previewRect = nullptr;
	QGraphicsPolygonItem* previewTriangle = nullptr;
	QGraphicsEllipseItem* previewEllipse = nullptr;
	QGraphicsRectItem* previewPin = nullptr;
	QGraphicsTextItem* activeTextItem = nullptr;

	QGraphicsRectItem* draggedPin = nullptr;
	QPointF draggedPinOriginalPos;

	bool autoAlignmentEnabled = true;
	QGraphicsRectItem* snapMarker = nullptr;

	// 2. EKLENEN DEÐÝÞKENLER (Panning için)
	bool m_isPanning = false;
	QPoint m_lastPanPos;

	void finishTextEditing();
	QPointF snapPoint(const QPointF& rawPos);
	void updateSnapMarker(const QPointF& snappedPos, bool show);

public:
	explicit SchematicScene(QObject* parent = nullptr);
	void SetDrawingTool(DrawingTool tool);
	void SetAutoAlignment(bool enabled);

protected:
	void drawBackground(QPainter* painter, const QRectF& rect) override;
	void mousePressEvent(QGraphicsSceneMouseEvent* event) override;
	void mouseMoveEvent(QGraphicsSceneMouseEvent* event) override;
	void mouseReleaseEvent(QGraphicsSceneMouseEvent* event) override;
	void mouseDoubleClickEvent(QGraphicsSceneMouseEvent* event) override;
	void wheelEvent(QGraphicsSceneWheelEvent* wheelEvent) override;
	void contextMenuEvent(QGraphicsSceneContextMenuEvent* event) override; // 3. EKLENEN SATIR
};