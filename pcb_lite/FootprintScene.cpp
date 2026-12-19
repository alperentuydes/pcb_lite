#include "FootprintScene.h"
#include "qpainter.h"
#include "qgraphicsscene.h"
#include "qgraphicssceneevent.h"
#include "qmenu.h"
#include "qgraphicsview.h"
#include "qscrollbar.h"
#include "qaction.h"
#include "qgraphicsitem.h"
#include <cmath>
#include "Layers.h"
#include "qdialog.h"
#include "qlayout.h"
#include "qlabel.h"
#include "qdebug.h"
#include <QButtonGroup>
#include "qpushbutton.h"

FootprintScene::FootprintScene(QObject* parent) : QGraphicsScene(parent)
{
}

QPoint panStartPoint;      // Sadece sað týk pan (ekran koordinatý) için
QPoint rightClickOrigin;   // Sað týk menüsü vs. sürükleme ayrýmý için
QColor selectedLayerColor;
QGraphicsItem* userSelectedRect = nullptr;
QPointF resizeAnchorPoint; // Dikdörtgen/Elips/Pad köþesi sürüklenirken sabit kalan karþý çapraz köþe

namespace
{
	constexpr qreal kFootprintGridSize = 10.0;

	// pcb_lite.cpp'nin data(0)="Pad", data(1)=isRound, data(2)=padNum/netName, data(3)=shapeType anahtarlarýyla çakýþmamasý için 10+
	enum PadDataKey
	{
		PadRectKey = 10,
		PadShapeKey = 11
	};

	QPainterPath buildPadPath(const QRectF& rect, PadShape shape)
	{
		QPainterPath path;
		if (rect.isEmpty())
			return path;

		switch (shape)
		{
		case PadShape::Round:
			path.addEllipse(rect);
			break;

		case PadShape::Rectangular:
			path.addRect(rect);
			break;

		case PadShape::RoundedRectangle:
		{
			qreal radius = std::min(rect.width(), rect.height()) * 0.25;
			path.addRoundedRect(rect, radius, radius);
			break;
		}

		case PadShape::Octagonal:
		{
			qreal cutX = rect.width() * 0.25;
			qreal cutY = rect.height() * 0.25;
			QPolygonF poly;
			poly << QPointF(rect.left() + cutX, rect.top())
				<< QPointF(rect.right() - cutX, rect.top())
				<< QPointF(rect.right(), rect.top() + cutY)
				<< QPointF(rect.right(), rect.bottom() - cutY)
				<< QPointF(rect.right() - cutX, rect.bottom())
				<< QPointF(rect.left() + cutX, rect.bottom())
				<< QPointF(rect.left(), rect.bottom() - cutY)
				<< QPointF(rect.left(), rect.top() + cutY);
			path.addPolygon(poly);
			path.closeSubpath();
			break;
		}
		}
		return path;
	}

	QPen getItemPen(QGraphicsItem* item)
	{
		if (auto* line = qgraphicsitem_cast<QGraphicsLineItem*>(item))
			return line->pen();
		if (auto* shape = dynamic_cast<QAbstractGraphicsShapeItem*>(item))
			return shape->pen();
		return QPen();
	}

	void setItemPen(QGraphicsItem* item, const QPen& pen)
	{
		if (auto* line = qgraphicsitem_cast<QGraphicsLineItem*>(item))
			line->setPen(pen);
		else if (auto* shape = dynamic_cast<QAbstractGraphicsShapeItem*>(item))
		{
			shape->setPen(pen);
			// Pad ise iç dolgu rengini de katman rengiyle güncelle
			if (qgraphicsitem_cast<QGraphicsPathItem*>(item) != nullptr)
				shape->setBrush(QBrush(pen.color()));
		}
	}
}

void FootprintScene::setAutoAlignment(bool enabled)
{
	autoAlignmentEnabled = enabled;
}

QPointF FootprintScene::snapToGrid(const QPointF& pos) const
{
	if (!autoAlignmentEnabled)
		return pos;

	qreal x = std::round(pos.x() / kFootprintGridSize) * kFootprintGridSize;
	qreal y = std::round(pos.y() / kFootprintGridSize) * kFootprintGridSize;
	return QPointF(x, y);
}

void FootprintScene::clearSelectionOverlays()
{
	userSelectedRect = nullptr;

	// Köþe tutamaç karelerini temizle
	if (firstSelectRect != nullptr)
	{
		removeItem(firstSelectRect);
		delete firstSelectRect;
		firstSelectRect = nullptr;
	}
	if (secondSelectRect != nullptr)
	{
		removeItem(secondSelectRect);
		delete secondSelectRect;
		secondSelectRect = nullptr;
	}
	if (thirdSelectRect != nullptr)
	{
		removeItem(thirdSelectRect);
		delete thirdSelectRect;
		thirdSelectRect = nullptr;
	}
	if (fourthSelectRect != nullptr)
	{
		removeItem(fourthSelectRect);
		delete fourthSelectRect;
		fourthSelectRect = nullptr;
	}

	// Dikdörtgen/Elips/Pad ölçü çizgi ve yazýlarýný temizle
	if (currentRectHeight != nullptr)
	{
		removeItem(currentRectHeight);
		delete currentRectHeight;
		currentRectHeight = nullptr;
	}
	if (currentRectWidth != nullptr)
	{
		removeItem(currentRectWidth);
		delete currentRectWidth;
		currentRectWidth = nullptr;
	}
	if (currentRectWidthText != nullptr)
	{
		removeItem(currentRectWidthText);
		delete currentRectWidthText;
		currentRectWidthText = nullptr;
	}
	if (currentRectHeightText != nullptr)
	{
		removeItem(currentRectHeightText);
		delete currentRectHeightText;
		currentRectHeightText = nullptr;
	}

	// Çizgi ölçü çizgi ve yazýlarýný temizle
	if (currentLineItemLengthLine != nullptr)
	{
		removeItem(currentLineItemLengthLine);
		delete currentLineItemLengthLine;
		currentLineItemLengthLine = nullptr;
	}
	if (currentLineItemLengthText != nullptr)
	{
		removeItem(currentLineItemLengthText);
		delete currentLineItemLengthText;
		currentLineItemLengthText = nullptr;
	}
	if (currentLineItemLengthDegreeText != nullptr)
	{
		removeItem(currentLineItemLengthDegreeText);
		delete currentLineItemLengthDegreeText;
		currentLineItemLengthDegreeText = nullptr;
	}
}

void FootprintScene::drawBackground(QPainter* painter, const QRectF& rect)
{
	qreal left = rect.left();
	qreal right = rect.right();
	qreal top = rect.top();
	qreal bottom = rect.bottom();

	qreal gridSize = kFootprintGridSize;
	painter->setPen(QPen(QColor(80, 80, 80), 1));

	qreal startX = std::floor(left / gridSize) * gridSize;
	for (qreal x = startX; x <= right; x += gridSize)
	{
		painter->drawLine(QPointF(x, top), QPointF(x, bottom));
	}

	qreal startY = std::floor(top / gridSize) * gridSize;
	for (qreal y = startY; y <= bottom; y += gridSize)
	{
		painter->drawLine(QPointF(left, y), QPointF(right, y));
	}
}

void FootprintScene::mousePressEvent(QGraphicsSceneMouseEvent* event)
{
	// 1. Hangi araç seçili olursa olsun Sað Týk basýldýðýnda pan baþlangýcýný kaydet
	if (event->button() == Qt::RightButton)
	{
		panStartPoint = event->screenPos();
		rightClickOrigin = event->screenPos();
		event->accept();
		return;
	}

	if (event->button() == Qt::LeftButton && footprintDrawingState.drawingTool == footprintDrawingTool::None)
	{
		auto* item = itemAt(event->scenePos(), QTransform());

		// Týklanan yer zaten köþe karelerinden biriyse temizleme yapma, karþý çapraz köþeyi sabitle
		if (item != nullptr && (item == firstSelectRect || item == secondSelectRect || item == thirdSelectRect || item == fourthSelectRect))
		{
			userSelectedRect = item;

			if (auto* parentRect = qgraphicsitem_cast<QGraphicsRectItem*>(userSelectedRect->parentItem()))
			{
				QRectF r = parentRect->rect();
				if (userSelectedRect == firstSelectRect)
					resizeAnchorPoint = r.bottomRight();
				else if (userSelectedRect == secondSelectRect)
					resizeAnchorPoint = r.bottomLeft();
				else if (userSelectedRect == thirdSelectRect)
					resizeAnchorPoint = r.topRight();
				else if (userSelectedRect == fourthSelectRect)
					resizeAnchorPoint = r.topLeft();
			}
			else if (auto* parentEllipse = qgraphicsitem_cast<QGraphicsEllipseItem*>(userSelectedRect->parentItem()))
			{
				QRectF r = parentEllipse->rect();
				if (userSelectedRect == firstSelectRect)
					resizeAnchorPoint = r.bottomRight();
				else if (userSelectedRect == secondSelectRect)
					resizeAnchorPoint = r.bottomLeft();
				else if (userSelectedRect == thirdSelectRect)
					resizeAnchorPoint = r.topRight();
				else if (userSelectedRect == fourthSelectRect)
					resizeAnchorPoint = r.topLeft();
			}
			else if (auto* parentPad = qgraphicsitem_cast<QGraphicsPathItem*>(userSelectedRect->parentItem()))
			{
				QRectF r = parentPad->data(PadRectKey).toRectF();
				if (userSelectedRect == firstSelectRect)
					resizeAnchorPoint = r.bottomRight();
				else if (userSelectedRect == secondSelectRect)
					resizeAnchorPoint = r.bottomLeft();
				else if (userSelectedRect == thirdSelectRect)
					resizeAnchorPoint = r.topRight();
				else if (userSelectedRect == fourthSelectRect)
					resizeAnchorPoint = r.topLeft();
			}

			QGraphicsScene::mousePressEvent(event);
			return;
		}

		// Boþ alana veya baþka bir cisme týklandýðýnda eski tutamaç ve ölçü bilgilerini temizle
		clearSelectionOverlays();

		if (item != nullptr)
		{
			QBrush handleBrush(QColor(25, 45, 62));

			if (item->type() == QGraphicsLineItem::Type)
			{
				QGraphicsLineItem* lineItem = qgraphicsitem_cast<QGraphicsLineItem*>(item);

				firstSelectRect = new QGraphicsRectItem((lineItem->line().x1() - 2.5), (lineItem->line().y1() - 2.5), 5, 5, item);
				firstSelectRect->setPen(QPen(Qt::white, 1, Qt::SolidLine));
				firstSelectRect->setBrush(handleBrush);
				firstSelectRect->setCursor(Qt::SizeFDiagCursor);

				secondSelectRect = new QGraphicsRectItem((lineItem->line().x2() - 2.5), (lineItem->line().y2() - 2.5), 5, 5, item);
				secondSelectRect->setPen(QPen(Qt::white, 1, Qt::SolidLine));
				secondSelectRect->setBrush(handleBrush);
				secondSelectRect->setCursor(Qt::SizeFDiagCursor);

				// Týklanan çizginin uzunluk ve açý ölçülerini göster
				QPointF p1Scene = lineItem->mapToScene(lineItem->line().p1());
				QPointF p2Scene = lineItem->mapToScene(lineItem->line().p2());
				QLineF sceneLine(p1Scene, p2Scene);

				QPen penLength(Qt::white, 1, Qt::DashLine);
				currentLineItemLengthLine = new QGraphicsLineItem(p1Scene.x(), p1Scene.y() - 5.0, p2Scene.x(), p2Scene.y() - 5.0);
				currentLineItemLengthLine->setPen(penLength);
				currentLineItemLengthLine->setAcceptedMouseButtons(Qt::NoButton);

				QFont textFont("Consolas", 8, QFont::Bold);
				if (auto* view = qobject_cast<QGraphicsView*>(event->widget()->parentWidget()))
				{
					qreal zoomFactor = view->transform().m11();
					if (zoomFactor > 0.0)
						textFont.setPointSizeF(std::max(0.5, 8.0 / zoomFactor));
				}

				currentLineItemLengthText = new QGraphicsTextItem();
				currentLineItemLengthText->setDefaultTextColor(Qt::white);
				currentLineItemLengthText->setFont(textFont);
				currentLineItemLengthText->setPlainText(QString::number(sceneLine.length(), 'f', 2));
				currentLineItemLengthText->setPos((p1Scene.x() + p2Scene.x()) / 2.0, (p1Scene.y() + p2Scene.y()) / 2.0);
				currentLineItemLengthText->setAcceptedMouseButtons(Qt::NoButton);

				currentLineItemLengthDegreeText = new QGraphicsTextItem();
				currentLineItemLengthDegreeText->setDefaultTextColor(Qt::white);
				currentLineItemLengthDegreeText->setFont(textFont);
				currentLineItemLengthDegreeText->setPlainText(QString::number(sceneLine.angle(), 'f', 1) + " deg");
				currentLineItemLengthDegreeText->setPos(p1Scene.x() - 2.0, p1Scene.y() - 2.0);
				currentLineItemLengthDegreeText->setAcceptedMouseButtons(Qt::NoButton);

				addItem(currentLineItemLengthLine);
				addItem(currentLineItemLengthText);
				addItem(currentLineItemLengthDegreeText);
			}
			else if (item->type() == QGraphicsRectItem::Type)
			{
				QGraphicsRectItem* rectItem = qgraphicsitem_cast<QGraphicsRectItem*>(item);
				QRectF rectangleF = rectItem->rect();

				firstSelectRect = new QGraphicsRectItem((rectangleF.topLeft().x() - 2.5), (rectangleF.topLeft().y() - 2.5), 5, 5, item);
				firstSelectRect->setPen(QPen(Qt::white, 1, Qt::SolidLine));
				firstSelectRect->setBrush(handleBrush);
				firstSelectRect->setCursor(Qt::SizeFDiagCursor);

				secondSelectRect = new QGraphicsRectItem((rectangleF.topRight().x() - 2.5), (rectangleF.topRight().y() - 2.5), 5, 5, item);
				secondSelectRect->setPen(QPen(Qt::white, 1, Qt::SolidLine));
				secondSelectRect->setBrush(handleBrush);
				secondSelectRect->setCursor(Qt::SizeBDiagCursor);

				thirdSelectRect = new QGraphicsRectItem((rectangleF.bottomLeft().x() - 2.5), (rectangleF.bottomLeft().y() - 2.5), 5, 5, item);
				thirdSelectRect->setPen(QPen(Qt::white, 1, Qt::SolidLine));
				thirdSelectRect->setBrush(handleBrush);
				thirdSelectRect->setCursor(Qt::SizeBDiagCursor);

				fourthSelectRect = new QGraphicsRectItem((rectangleF.bottomRight().x() - 2.5), (rectangleF.bottomRight().y() - 2.5), 5, 5, item);
				fourthSelectRect->setPen(QPen(Qt::white, 1, Qt::SolidLine));
				fourthSelectRect->setBrush(handleBrush);
				fourthSelectRect->setCursor(Qt::SizeFDiagCursor);

				QRectF sceneRect = rectItem->mapRectToScene(rectangleF);
				QPen rectangleDashPen(Qt::white, 1, Qt::DashLine);

				currentRectWidth = new QGraphicsLineItem(sceneRect.left(), sceneRect.top() - 5.0, sceneRect.right(), sceneRect.top() - 5.0);
				currentRectWidth->setPen(rectangleDashPen);
				currentRectWidth->setAcceptedMouseButtons(Qt::NoButton);

				currentRectHeight = new QGraphicsLineItem(sceneRect.left() - 5.0, sceneRect.top(), sceneRect.left() - 5.0, sceneRect.bottom());
				currentRectHeight->setPen(rectangleDashPen);
				currentRectHeight->setAcceptedMouseButtons(Qt::NoButton);

				currentRectWidthText = new QGraphicsTextItem();
				currentRectWidthText->setDefaultTextColor(Qt::white);
				currentRectWidthText->setPlainText(QString::number(rectangleF.width(), 'f', 2));
				currentRectWidthText->setPos((sceneRect.left() + sceneRect.right()) / 2.0 - currentRectWidthText->boundingRect().width() / 2.0, sceneRect.top() - 5.0 - currentRectWidthText->boundingRect().height());
				currentRectWidthText->setAcceptedMouseButtons(Qt::NoButton);

				currentRectHeightText = new QGraphicsTextItem();
				currentRectHeightText->setDefaultTextColor(Qt::white);
				currentRectHeightText->setPlainText(QString::number(rectangleF.height(), 'f', 2));
				currentRectHeightText->setPos(sceneRect.left() - 5.0 - currentRectHeightText->boundingRect().width(), (sceneRect.top() + sceneRect.bottom()) / 2.0 - currentRectHeightText->boundingRect().height() / 2.0);
				currentRectHeightText->setAcceptedMouseButtons(Qt::NoButton);

				addItem(currentRectWidth);
				addItem(currentRectHeight);
				addItem(currentRectWidthText);
				addItem(currentRectHeightText);
			}
			else if (item->type() == QGraphicsEllipseItem::Type)
			{
				QGraphicsEllipseItem* ellipseItem = qgraphicsitem_cast<QGraphicsEllipseItem*>(item);
				QRectF ellipseRect = ellipseItem->rect();

				firstSelectRect = new QGraphicsRectItem((ellipseRect.topLeft().x() - 2.5), (ellipseRect.topLeft().y() - 2.5), 5, 5, item);
				firstSelectRect->setPen(QPen(Qt::white, 1, Qt::SolidLine));
				firstSelectRect->setBrush(handleBrush);
				firstSelectRect->setCursor(Qt::SizeFDiagCursor);

				secondSelectRect = new QGraphicsRectItem((ellipseRect.topRight().x() - 2.5), (ellipseRect.topRight().y() - 2.5), 5, 5, item);
				secondSelectRect->setPen(QPen(Qt::white, 1, Qt::SolidLine));
				secondSelectRect->setBrush(handleBrush);
				secondSelectRect->setCursor(Qt::SizeBDiagCursor);

				thirdSelectRect = new QGraphicsRectItem((ellipseRect.bottomLeft().x() - 2.5), (ellipseRect.bottomLeft().y() - 2.5), 5, 5, item);
				thirdSelectRect->setPen(QPen(Qt::white, 1, Qt::SolidLine));
				thirdSelectRect->setBrush(handleBrush);
				thirdSelectRect->setCursor(Qt::SizeBDiagCursor);

				fourthSelectRect = new QGraphicsRectItem((ellipseRect.bottomRight().x() - 2.5), (ellipseRect.bottomRight().y() - 2.5), 5, 5, item);
				fourthSelectRect->setPen(QPen(Qt::white, 1, Qt::SolidLine));
				fourthSelectRect->setBrush(handleBrush);
				fourthSelectRect->setCursor(Qt::SizeFDiagCursor);

				QRectF sceneRect = ellipseItem->mapRectToScene(ellipseRect);
				QPen rectangleDashPen(Qt::white, 1, Qt::DashLine);

				currentRectWidth = new QGraphicsLineItem(sceneRect.left(), sceneRect.top() - 5.0, sceneRect.right(), sceneRect.top() - 5.0);
				currentRectWidth->setPen(rectangleDashPen);
				currentRectWidth->setAcceptedMouseButtons(Qt::NoButton);

				currentRectHeight = new QGraphicsLineItem(sceneRect.left() - 5.0, sceneRect.top(), sceneRect.left() - 5.0, sceneRect.bottom());
				currentRectHeight->setPen(rectangleDashPen);
				currentRectHeight->setAcceptedMouseButtons(Qt::NoButton);

				currentRectWidthText = new QGraphicsTextItem();
				currentRectWidthText->setDefaultTextColor(Qt::white);
				currentRectWidthText->setPlainText(QString::number(ellipseRect.width(), 'f', 2));
				currentRectWidthText->setPos((sceneRect.left() + sceneRect.right()) / 2.0 - currentRectWidthText->boundingRect().width() / 2.0, sceneRect.top() - 5.0 - currentRectWidthText->boundingRect().height());
				currentRectWidthText->setAcceptedMouseButtons(Qt::NoButton);

				currentRectHeightText = new QGraphicsTextItem();
				currentRectHeightText->setDefaultTextColor(Qt::white);
				currentRectHeightText->setPlainText(QString::number(ellipseRect.height(), 'f', 2));
				currentRectHeightText->setPos(sceneRect.left() - 5.0 - currentRectHeightText->boundingRect().width(), (sceneRect.top() + sceneRect.bottom()) / 2.0 - currentRectHeightText->boundingRect().height() / 2.0);
				currentRectHeightText->setAcceptedMouseButtons(Qt::NoButton);

				addItem(currentRectWidth);
				addItem(currentRectHeight);
				addItem(currentRectWidthText);
				addItem(currentRectHeightText);
			}
			else if (item->type() == QGraphicsPathItem::Type)
			{
				QGraphicsPathItem* padItem = qgraphicsitem_cast<QGraphicsPathItem*>(item);
				QRectF padRect = padItem->data(PadRectKey).toRectF();
				if (padRect.isEmpty())
					padRect = padItem->boundingRect();

				firstSelectRect = new QGraphicsRectItem((padRect.topLeft().x() - 2.5), (padRect.topLeft().y() - 2.5), 5, 5, item);
				firstSelectRect->setPen(QPen(Qt::white, 1, Qt::SolidLine));
				firstSelectRect->setBrush(handleBrush);
				firstSelectRect->setCursor(Qt::SizeFDiagCursor);

				secondSelectRect = new QGraphicsRectItem((padRect.topRight().x() - 2.5), (padRect.topRight().y() - 2.5), 5, 5, item);
				secondSelectRect->setPen(QPen(Qt::white, 1, Qt::SolidLine));
				secondSelectRect->setBrush(handleBrush);
				secondSelectRect->setCursor(Qt::SizeBDiagCursor);

				thirdSelectRect = new QGraphicsRectItem((padRect.bottomLeft().x() - 2.5), (padRect.bottomLeft().y() - 2.5), 5, 5, item);
				thirdSelectRect->setPen(QPen(Qt::white, 1, Qt::SolidLine));
				thirdSelectRect->setBrush(handleBrush);
				thirdSelectRect->setCursor(Qt::SizeBDiagCursor);

				fourthSelectRect = new QGraphicsRectItem((padRect.bottomRight().x() - 2.5), (padRect.bottomRight().y() - 2.5), 5, 5, item);
				fourthSelectRect->setPen(QPen(Qt::white, 1, Qt::SolidLine));
				fourthSelectRect->setBrush(handleBrush);
				fourthSelectRect->setCursor(Qt::SizeFDiagCursor);

				QRectF sceneRect = padItem->mapRectToScene(padRect);
				QPen rectangleDashPen(Qt::white, 1, Qt::DashLine);

				currentRectWidth = new QGraphicsLineItem(sceneRect.left(), sceneRect.top() - 5.0, sceneRect.right(), sceneRect.top() - 5.0);
				currentRectWidth->setPen(rectangleDashPen);
				currentRectWidth->setAcceptedMouseButtons(Qt::NoButton);

				currentRectHeight = new QGraphicsLineItem(sceneRect.left() - 5.0, sceneRect.top(), sceneRect.left() - 5.0, sceneRect.bottom());
				currentRectHeight->setPen(rectangleDashPen);
				currentRectHeight->setAcceptedMouseButtons(Qt::NoButton);

				currentRectWidthText = new QGraphicsTextItem();
				currentRectWidthText->setDefaultTextColor(Qt::white);
				currentRectWidthText->setPlainText(QString::number(padRect.width(), 'f', 2));
				currentRectWidthText->setPos((sceneRect.left() + sceneRect.right()) / 2.0 - currentRectWidthText->boundingRect().width() / 2.0, sceneRect.top() - 5.0 - currentRectWidthText->boundingRect().height());
				currentRectWidthText->setAcceptedMouseButtons(Qt::NoButton);

				currentRectHeightText = new QGraphicsTextItem();
				currentRectHeightText->setDefaultTextColor(Qt::white);
				currentRectHeightText->setPlainText(QString::number(padRect.height(), 'f', 2));
				currentRectHeightText->setPos(sceneRect.left() - 5.0 - currentRectHeightText->boundingRect().width(), (sceneRect.top() + sceneRect.bottom()) / 2.0 - currentRectHeightText->boundingRect().height() / 2.0);
				currentRectHeightText->setAcceptedMouseButtons(Qt::NoButton);

				addItem(currentRectWidth);
				addItem(currentRectHeight);
				addItem(currentRectWidthText);
				addItem(currentRectHeightText);
			}
		}
	}

	// 2. Sol týk ile çizim baþlatma (Auto Alignment aktifse ýzgaraya hizalanýr)
	if (event->button() == Qt::LeftButton && footprintDrawingState.drawingTool == footprintDrawingTool::Line)
	{
		footprintDrawingState.startPoint = snapToGrid(event->scenePos());
		currentLineItem = nullptr;
		currentLineItemLengthLine = nullptr;
		currentLineItemLengthText = nullptr;
		currentLineItemLengthDegreeText = nullptr;
		event->accept();
		return;
	}

	if (event->button() == Qt::LeftButton && footprintDrawingState.drawingTool == footprintDrawingTool::Rectangle)
	{
		footprintDrawingState.startPoint = snapToGrid(event->scenePos());
		currentRectItem = nullptr;
		event->accept();
		return;
	}

	if (event->button() == Qt::LeftButton && footprintDrawingState.drawingTool == footprintDrawingTool::Ellipse)
	{
		footprintDrawingState.startPoint = snapToGrid(event->scenePos());
		currentEllipseItem = nullptr;
		event->accept();
		return;
	}

	if (event->button() == Qt::LeftButton && footprintDrawingState.drawingTool == footprintDrawingTool::Pad)
	{
		footprintDrawingState.startPoint = snapToGrid(event->scenePos());
		currentPadItem = nullptr;
		event->accept();
		return;
	}

	QGraphicsScene::mousePressEvent(event);
}

void FootprintScene::mouseMoveEvent(QGraphicsSceneMouseEvent* event)
{
	// 1. Sað týk pan
	if (event->buttons() & Qt::RightButton)
	{
		if (auto* view = qobject_cast<QGraphicsView*>(event->widget()->parentWidget()))
		{
			QPoint delta = event->screenPos() - panStartPoint;
			panStartPoint = event->screenPos();
			event->widget()->setCursor(Qt::ClosedHandCursor);

			view->horizontalScrollBar()->setValue(view->horizontalScrollBar()->value() - delta.x());
			view->verticalScrollBar()->setValue(view->verticalScrollBar()->value() - delta.y());
		}
	}

	// 2. Line çizimi
	if ((event->buttons() & Qt::LeftButton) && footprintDrawingState.drawingTool == footprintDrawingTool::Line)
	{
		QPointF currentPos = snapToGrid(event->scenePos());

		if (!currentLineItem)
		{
			if (QLineF(footprintDrawingState.startPoint, currentPos).length() >= 5.0)
			{
				QPen pen(selectedLayerColor, 2, Qt::SolidLine);
				currentLineItem = new QGraphicsLineItem(footprintDrawingState.startPoint.x(), footprintDrawingState.startPoint.y(), currentPos.x(), currentPos.y());
				currentLineItem->setPen(pen);
				currentLineItem->setFlag(QGraphicsLineItem::ItemIsMovable);
				currentLineItem->setFlag(QGraphicsLineItem::ItemIsSelectable);
				addItem(currentLineItem);

				QPen penLength(Qt::white, 1, Qt::DashLine);
				currentLineItemLengthLine = new QGraphicsLineItem(footprintDrawingState.startPoint.x(), footprintDrawingState.startPoint.y() - 2, currentPos.x(), currentPos.y() - 2);
				currentLineItemLengthLine->setPen(penLength);
				addItem(currentLineItemLengthLine);

				currentLineItemLengthText = new QGraphicsTextItem();
				addItem(currentLineItemLengthText);

				currentLineItemLengthDegreeText = new QGraphicsTextItem();
				addItem(currentLineItemLengthDegreeText);
			}
		}
		else
		{
			currentLineItem->setLine(footprintDrawingState.startPoint.x(), footprintDrawingState.startPoint.y(), currentPos.x(), currentPos.y());
			currentLineItem->setFlag(QGraphicsLineItem::ItemIsMovable);
			currentLineItem->setFlag(QGraphicsLineItem::ItemIsSelectable);

			currentLineItemLengthLine->setLine(footprintDrawingState.startPoint.x(), footprintDrawingState.startPoint.y() - 5, currentPos.x(), currentPos.y() - 5);

			QFont textFont("Consolas", 8, QFont::Bold);
			if (auto* view = qobject_cast<QGraphicsView*>(event->widget()->parentWidget()))
			{
				qreal zoomFactor = view->transform().m11();
				if (zoomFactor > 0.0)
					textFont.setPointSizeF(std::max(0.5, 8.0 / zoomFactor));
			}

			currentLineItemLengthText->setPos((currentPos.x() + footprintDrawingState.startPoint.x()) / 2, (currentPos.y() + footprintDrawingState.startPoint.y()) / 2);
			currentLineItemLengthText->setDefaultTextColor(Qt::white);
			currentLineItemLengthText->setPlainText(QString::number(currentLineItem->line().length(), 'f', 2));
			currentLineItemLengthText->setFont(textFont);

			currentLineItemLengthDegreeText->setFont(textFont);
			currentLineItemLengthDegreeText->setPos(footprintDrawingState.startPoint.x() - 2, footprintDrawingState.startPoint.y() - 2);
			currentLineItemLengthDegreeText->setDefaultTextColor(Qt::white);
			currentLineItemLengthDegreeText->setPlainText(QString::number(currentLineItem->line().angle(), 'f', 1) + " deg");
		}

		event->accept();
		return;
	}

	// 3. Rectangle çizimi
	if ((event->buttons() & Qt::LeftButton) && footprintDrawingState.drawingTool == footprintDrawingTool::Rectangle)
	{
		QPointF start = footprintDrawingState.startPoint;
		QPointF current = snapToGrid(event->scenePos());

		if (currentRectItem == nullptr)
		{
			if (std::abs(start.x() - current.x()) >= 10.0 && std::abs(start.y() - current.y()) >= 10.0)
			{
				QPen rectPen(selectedLayerColor, 2, Qt::SolidLine);
				QPen rectangleDashPen(Qt::white, 1, Qt::DashLine);

				currentRectItem = new QGraphicsRectItem();
				currentRectItem->setPen(rectPen);
				currentRectItem->setFlag(QGraphicsRectItem::ItemIsSelectable);
				currentRectItem->setFlag(QGraphicsRectItem::ItemIsMovable);

				currentRectWidth = new QGraphicsLineItem();
				currentRectWidth->setPen(rectangleDashPen);

				currentRectHeight = new QGraphicsLineItem();
				currentRectHeight->setPen(rectangleDashPen);

				QRectF rectangle = QRectF(start, current).normalized();

				currentRectWidthText = new QGraphicsTextItem();
				currentRectWidthText->setDefaultTextColor(Qt::white);
				currentRectWidthText->setPlainText(QString::number(rectangle.width(), 'f', 2));
				currentRectWidthText->setPos((rectangle.left() + rectangle.right()) / 2.0 - currentRectWidthText->boundingRect().width() / 2.0, rectangle.top() - 5.0 - currentRectWidthText->boundingRect().height());

				currentRectHeightText = new QGraphicsTextItem();
				currentRectHeightText->setDefaultTextColor(Qt::white);
				currentRectHeightText->setPlainText(QString::number(rectangle.height(), 'f', 2));
				currentRectHeightText->setPos(rectangle.left() - 5.0 - currentRectHeightText->boundingRect().width(), (rectangle.top() + rectangle.bottom()) / 2.0 - currentRectHeightText->boundingRect().height() / 2.0);

				addItem(currentRectItem);
				addItem(currentRectWidth);
				addItem(currentRectHeight);
				addItem(currentRectHeightText);
				addItem(currentRectWidthText);
			}
		}

		if (currentRectItem != nullptr)
		{
			QRectF rectangle = QRectF(start, current).normalized();
			currentRectItem->setRect(rectangle);

			currentRectWidth->setLine(rectangle.left(), rectangle.top() - 5.0, rectangle.right(), rectangle.top() - 5.0);
			currentRectHeight->setLine(rectangle.left() - 5.0, rectangle.top(), rectangle.left() - 5.0, rectangle.bottom());

			currentRectWidthText->setPlainText(QString::number(rectangle.width(), 'f', 2));
			currentRectWidthText->setPos((rectangle.left() + rectangle.right()) / 2.0 - currentRectWidthText->boundingRect().width() / 2.0, rectangle.top() - 5.0 - currentRectWidthText->boundingRect().height());

			currentRectHeightText->setPlainText(QString::number(rectangle.height(), 'f', 2));
			currentRectHeightText->setPos(rectangle.left() - 5.0 - currentRectHeightText->boundingRect().width(), (rectangle.top() + rectangle.bottom()) / 2.0 - currentRectHeightText->boundingRect().height() / 2.0);
		}
	}

	// 4. Ellipse çizimi
	if ((event->buttons() & Qt::LeftButton) && footprintDrawingState.drawingTool == footprintDrawingTool::Ellipse)
	{
		QPointF start = footprintDrawingState.startPoint;
		QPointF current = snapToGrid(event->scenePos());

		if (currentEllipseItem == nullptr)
		{
			if (std::abs(start.x() - current.x()) >= 10.0 && std::abs(start.y() - current.y()) >= 10.0)
			{
				QPen ellipsePen(selectedLayerColor, 2, Qt::SolidLine);
				QPen ellipseDashPen(Qt::white, 1, Qt::DashLine);

				currentEllipseItem = new QGraphicsEllipseItem();
				currentEllipseItem->setPen(ellipsePen);
				currentEllipseItem->setFlag(QGraphicsEllipseItem::ItemIsSelectable);
				currentEllipseItem->setFlag(QGraphicsEllipseItem::ItemIsMovable);

				currentRectWidth = new QGraphicsLineItem();
				currentRectWidth->setPen(ellipseDashPen);

				currentRectHeight = new QGraphicsLineItem();
				currentRectHeight->setPen(ellipseDashPen);

				QRectF ellipseRect = QRectF(start, current).normalized();

				currentRectWidthText = new QGraphicsTextItem();
				currentRectWidthText->setDefaultTextColor(Qt::white);
				currentRectWidthText->setPlainText(QString::number(ellipseRect.width(), 'f', 2));
				currentRectWidthText->setPos((ellipseRect.left() + ellipseRect.right()) / 2.0 - currentRectWidthText->boundingRect().width() / 2.0, ellipseRect.top() - 5.0 - currentRectWidthText->boundingRect().height());

				currentRectHeightText = new QGraphicsTextItem();
				currentRectHeightText->setDefaultTextColor(Qt::white);
				currentRectHeightText->setPlainText(QString::number(ellipseRect.height(), 'f', 2));
				currentRectHeightText->setPos(ellipseRect.left() - 5.0 - currentRectHeightText->boundingRect().width(), (ellipseRect.top() + ellipseRect.bottom()) / 2.0 - currentRectHeightText->boundingRect().height() / 2.0);

				addItem(currentEllipseItem);
				addItem(currentRectWidth);
				addItem(currentRectHeight);
				addItem(currentRectHeightText);
				addItem(currentRectWidthText);
			}
		}

		if (currentEllipseItem != nullptr)
		{
			QRectF ellipseRect = QRectF(start, current).normalized();
			currentEllipseItem->setRect(ellipseRect);

			currentRectWidth->setLine(ellipseRect.left(), ellipseRect.top() - 5.0, ellipseRect.right(), ellipseRect.top() - 5.0);
			currentRectHeight->setLine(ellipseRect.left() - 5.0, ellipseRect.top(), ellipseRect.left() - 5.0, ellipseRect.bottom());

			currentRectWidthText->setPlainText(QString::number(ellipseRect.width(), 'f', 2));
			currentRectWidthText->setPos((ellipseRect.left() + ellipseRect.right()) / 2.0 - currentRectWidthText->boundingRect().width() / 2.0, ellipseRect.top() - 5.0 - currentRectWidthText->boundingRect().height());

			currentRectHeightText->setPlainText(QString::number(ellipseRect.height(), 'f', 2));
			currentRectHeightText->setPos(ellipseRect.left() - 5.0 - currentRectHeightText->boundingRect().width(), (ellipseRect.top() + ellipseRect.bottom()) / 2.0 - currentRectHeightText->boundingRect().height() / 2.0);
		}
	}

	// 5. Pad çizimi (Round / Rectangular / Octagonal / RoundedRectangle)
	if ((event->buttons() & Qt::LeftButton) && footprintDrawingState.drawingTool == footprintDrawingTool::Pad)
	{
		QPointF start = footprintDrawingState.startPoint;
		QPointF current = snapToGrid(event->scenePos());

		if (currentPadItem == nullptr)
		{
			if (std::abs(start.x() - current.x()) >= 6.0 && std::abs(start.y() - current.y()) >= 6.0)
			{
				QPen padPen(selectedLayerColor, 1, Qt::SolidLine);
				QBrush padBrush(selectedLayerColor);
				QPen padDashPen(Qt::white, 1, Qt::DashLine);

				currentPadItem = new QGraphicsPathItem();
				currentPadItem->setPen(padPen);
				currentPadItem->setBrush(padBrush);
				currentPadItem->setFlag(QGraphicsPathItem::ItemIsSelectable);
				currentPadItem->setFlag(QGraphicsPathItem::ItemIsMovable);
				currentPadItem->setData(PadShapeKey, static_cast<int>(footprintDrawingState.padShape));
				currentPadItem->setData(0, "Pad");
				currentPadItem->setData(1, footprintDrawingState.padShape == PadShape::Round);
				switch (footprintDrawingState.padShape)
				{
				case PadShape::Round:
					currentPadItem->setData(3, "round");
					break;
				case PadShape::Octagonal:
					currentPadItem->setData(3, "octagon");
					break;
				case PadShape::RoundedRectangle:
					currentPadItem->setData(3, "roundedRect");
					break;
				case PadShape::Rectangular:
				default:
					currentPadItem->setData(3, "rect");
					break;
				}

				currentRectWidth = new QGraphicsLineItem();
				currentRectWidth->setPen(padDashPen);

				currentRectHeight = new QGraphicsLineItem();
				currentRectHeight->setPen(padDashPen);

				QRectF padRect = QRectF(start, current).normalized();

				currentRectWidthText = new QGraphicsTextItem();
				currentRectWidthText->setDefaultTextColor(Qt::white);
				currentRectWidthText->setPlainText(QString::number(padRect.width(), 'f', 2));
				currentRectWidthText->setPos((padRect.left() + padRect.right()) / 2.0 - currentRectWidthText->boundingRect().width() / 2.0, padRect.top() - 5.0 - currentRectWidthText->boundingRect().height());

				currentRectHeightText = new QGraphicsTextItem();
				currentRectHeightText->setDefaultTextColor(Qt::white);
				currentRectHeightText->setPlainText(QString::number(padRect.height(), 'f', 2));
				currentRectHeightText->setPos(padRect.left() - 5.0 - currentRectHeightText->boundingRect().width(), (padRect.top() + padRect.bottom()) / 2.0 - currentRectHeightText->boundingRect().height() / 2.0);

				addItem(currentPadItem);
				addItem(currentRectWidth);
				addItem(currentRectHeight);
				addItem(currentRectHeightText);
				addItem(currentRectWidthText);
			}
		}

		if (currentPadItem != nullptr)
		{
			QRectF padRect = QRectF(start, current).normalized();
			PadShape shape = static_cast<PadShape>(currentPadItem->data(PadShapeKey).toInt());
			currentPadItem->setData(PadRectKey, padRect);
			currentPadItem->setPath(buildPadPath(padRect, shape));

			currentRectWidth->setLine(padRect.left(), padRect.top() - 5.0, padRect.right(), padRect.top() - 5.0);
			currentRectHeight->setLine(padRect.left() - 5.0, padRect.top(), padRect.left() - 5.0, padRect.bottom());

			currentRectWidthText->setPlainText(QString::number(padRect.width(), 'f', 2));
			currentRectWidthText->setPos((padRect.left() + padRect.right()) / 2.0 - currentRectWidthText->boundingRect().width() / 2.0, padRect.top() - 5.0 - currentRectWidthText->boundingRect().height());

			currentRectHeightText->setPlainText(QString::number(padRect.height(), 'f', 2));
			currentRectHeightText->setPos(padRect.left() - 5.0 - currentRectHeightText->boundingRect().width(), (padRect.top() + padRect.bottom()) / 2.0 - currentRectHeightText->boundingRect().height() / 2.0);
		}
	}

	// 6. Tutamaç karelerinden yeniden boyutlandýrma (Auto Alignment ile ýzgaraya hizalanýr)
	if ((event->buttons() & Qt::LeftButton) && userSelectedRect != nullptr)
	{
		if (QGraphicsLineItem* selectedParentItem = qgraphicsitem_cast<QGraphicsLineItem*>(userSelectedRect->parentItem()))
		{
			QLineF line = selectedParentItem->line();
			QPointF snappedScenePos = snapToGrid(event->scenePos());
			QPointF localPos = selectedParentItem->mapFromScene(snappedScenePos);

			if (userSelectedRect == firstSelectRect)
			{
				line.setP1(localPos);
				firstSelectRect->setRect(localPos.x() - 2.5, localPos.y() - 2.5, 5, 5);
			}
			else if (userSelectedRect == secondSelectRect)
			{
				line.setP2(localPos);
				secondSelectRect->setRect(localPos.x() - 2.5, localPos.y() - 2.5, 5, 5);
			}

			selectedParentItem->setLine(line);

			QPointF p1Scene = selectedParentItem->mapToScene(line.p1());
			QPointF p2Scene = selectedParentItem->mapToScene(line.p2());
			QLineF sceneLine(p1Scene, p2Scene);

			if (currentLineItemLengthLine != nullptr)
				currentLineItemLengthLine->setLine(p1Scene.x(), p1Scene.y() - 5.0, p2Scene.x(), p2Scene.y() - 5.0);

			if (currentLineItemLengthText != nullptr)
			{
				currentLineItemLengthText->setPlainText(QString::number(sceneLine.length(), 'f', 2));
				currentLineItemLengthText->setPos((p1Scene.x() + p2Scene.x()) / 2.0, (p1Scene.y() + p2Scene.y()) / 2.0);
			}

			if (currentLineItemLengthDegreeText != nullptr)
			{
				currentLineItemLengthDegreeText->setPlainText(QString::number(sceneLine.angle(), 'f', 1) + " deg");
				currentLineItemLengthDegreeText->setPos(p1Scene.x() - 2.0, p1Scene.y() - 2.0);
			}
		}
		else if (QGraphicsRectItem* selectedParentItem = qgraphicsitem_cast<QGraphicsRectItem*>(userSelectedRect->parentItem()))
		{
			QPointF snappedScenePos = snapToGrid(event->scenePos());
			QPointF localPos = selectedParentItem->mapFromScene(snappedScenePos);
			QRectF rect = QRectF(resizeAnchorPoint, localPos).normalized();
			selectedParentItem->setRect(rect);

			firstSelectRect->setRect(rect.topLeft().x() - 2.5, rect.topLeft().y() - 2.5, 5, 5);
			secondSelectRect->setRect(rect.topRight().x() - 2.5, rect.topRight().y() - 2.5, 5, 5);
			thirdSelectRect->setRect(rect.bottomLeft().x() - 2.5, rect.bottomLeft().y() - 2.5, 5, 5);
			fourthSelectRect->setRect(rect.bottomRight().x() - 2.5, rect.bottomRight().y() - 2.5, 5, 5);

			QRectF sceneRect = selectedParentItem->mapRectToScene(rect);
			if (currentRectWidth != nullptr)
				currentRectWidth->setLine(sceneRect.left(), sceneRect.top() - 5.0, sceneRect.right(), sceneRect.top() - 5.0);
			if (currentRectHeight != nullptr)
				currentRectHeight->setLine(sceneRect.left() - 5.0, sceneRect.top(), sceneRect.left() - 5.0, sceneRect.bottom());
			if (currentRectWidthText != nullptr)
			{
				currentRectWidthText->setPlainText(QString::number(rect.width(), 'f', 2));
				currentRectWidthText->setPos((sceneRect.left() + sceneRect.right()) / 2.0 - currentRectWidthText->boundingRect().width() / 2.0, sceneRect.top() - 5.0 - currentRectWidthText->boundingRect().height());
			}
			if (currentRectHeightText != nullptr)
			{
				currentRectHeightText->setPlainText(QString::number(rect.height(), 'f', 2));
				currentRectHeightText->setPos(sceneRect.left() - 5.0 - currentRectHeightText->boundingRect().width(), (sceneRect.top() + sceneRect.bottom()) / 2.0 - currentRectHeightText->boundingRect().height() / 2.0);
			}
		}
		else if (QGraphicsEllipseItem* selectedParentItem = qgraphicsitem_cast<QGraphicsEllipseItem*>(userSelectedRect->parentItem()))
		{
			QPointF snappedScenePos = snapToGrid(event->scenePos());
			QPointF localPos = selectedParentItem->mapFromScene(snappedScenePos);
			QRectF rect = QRectF(resizeAnchorPoint, localPos).normalized();
			selectedParentItem->setRect(rect);

			firstSelectRect->setRect(rect.topLeft().x() - 2.5, rect.topLeft().y() - 2.5, 5, 5);
			secondSelectRect->setRect(rect.topRight().x() - 2.5, rect.topRight().y() - 2.5, 5, 5);
			thirdSelectRect->setRect(rect.bottomLeft().x() - 2.5, rect.bottomLeft().y() - 2.5, 5, 5);
			fourthSelectRect->setRect(rect.bottomRight().x() - 2.5, rect.bottomRight().y() - 2.5, 5, 5);

			QRectF sceneRect = selectedParentItem->mapRectToScene(rect);
			if (currentRectWidth != nullptr)
				currentRectWidth->setLine(sceneRect.left(), sceneRect.top() - 5.0, sceneRect.right(), sceneRect.top() - 5.0);
			if (currentRectHeight != nullptr)
				currentRectHeight->setLine(sceneRect.left() - 5.0, sceneRect.top(), sceneRect.left() - 5.0, sceneRect.bottom());
			if (currentRectWidthText != nullptr)
			{
				currentRectWidthText->setPlainText(QString::number(rect.width(), 'f', 2));
				currentRectWidthText->setPos((sceneRect.left() + sceneRect.right()) / 2.0 - currentRectWidthText->boundingRect().width() / 2.0, sceneRect.top() - 5.0 - currentRectWidthText->boundingRect().height());
			}
			if (currentRectHeightText != nullptr)
			{
				currentRectHeightText->setPlainText(QString::number(rect.height(), 'f', 2));
				currentRectHeightText->setPos(sceneRect.left() - 5.0 - currentRectHeightText->boundingRect().width(), (sceneRect.top() + sceneRect.bottom()) / 2.0 - currentRectHeightText->boundingRect().height() / 2.0);
			}
		}
		else if (QGraphicsPathItem* selectedParentItem = qgraphicsitem_cast<QGraphicsPathItem*>(userSelectedRect->parentItem()))
		{
			QPointF snappedScenePos = snapToGrid(event->scenePos());
			QPointF localPos = selectedParentItem->mapFromScene(snappedScenePos);
			QRectF rect = QRectF(resizeAnchorPoint, localPos).normalized();
			PadShape shape = static_cast<PadShape>(selectedParentItem->data(PadShapeKey).toInt());
			selectedParentItem->setData(PadRectKey, rect);
			selectedParentItem->setPath(buildPadPath(rect, shape));

			firstSelectRect->setRect(rect.topLeft().x() - 2.5, rect.topLeft().y() - 2.5, 5, 5);
			secondSelectRect->setRect(rect.topRight().x() - 2.5, rect.topRight().y() - 2.5, 5, 5);
			thirdSelectRect->setRect(rect.bottomLeft().x() - 2.5, rect.bottomLeft().y() - 2.5, 5, 5);
			fourthSelectRect->setRect(rect.bottomRight().x() - 2.5, rect.bottomRight().y() - 2.5, 5, 5);

			QRectF sceneRect = selectedParentItem->mapRectToScene(rect);
			if (currentRectWidth != nullptr)
				currentRectWidth->setLine(sceneRect.left(), sceneRect.top() - 5.0, sceneRect.right(), sceneRect.top() - 5.0);
			if (currentRectHeight != nullptr)
				currentRectHeight->setLine(sceneRect.left() - 5.0, sceneRect.top(), sceneRect.left() - 5.0, sceneRect.bottom());
			if (currentRectWidthText != nullptr)
			{
				currentRectWidthText->setPlainText(QString::number(rect.width(), 'f', 2));
				currentRectWidthText->setPos((sceneRect.left() + sceneRect.right()) / 2.0 - currentRectWidthText->boundingRect().width() / 2.0, sceneRect.top() - 5.0 - currentRectWidthText->boundingRect().height());
			}
			if (currentRectHeightText != nullptr)
			{
				currentRectHeightText->setPlainText(QString::number(rect.height(), 'f', 2));
				currentRectHeightText->setPos(sceneRect.left() - 5.0 - currentRectHeightText->boundingRect().width(), (sceneRect.top() + sceneRect.bottom()) / 2.0 - currentRectHeightText->boundingRect().height() / 2.0);
			}
		}

		event->accept();
		return;
	}

	// 7. Seçili cisim gövdesinden sürüklenerek taþýnýyorsa ýzgaraya hizala ve ölçü çizgilerini güncelle
	if ((event->buttons() & Qt::LeftButton) && footprintDrawingState.drawingTool == footprintDrawingTool::None && userSelectedRect == nullptr)
	{
		QGraphicsScene::mouseMoveEvent(event);

		if (firstSelectRect != nullptr)
		{
			if (QGraphicsItem* movedParent = firstSelectRect->parentItem())
			{
				if (autoAlignmentEnabled)
				{
					movedParent->setPos(snapToGrid(movedParent->pos()));
				}
			}

			if (auto* rectItem = qgraphicsitem_cast<QGraphicsRectItem*>(firstSelectRect->parentItem()))
			{
				QRectF rect = rectItem->rect();
				QRectF sceneRect = rectItem->mapRectToScene(rect);

				if (currentRectWidth != nullptr)
					currentRectWidth->setLine(sceneRect.left(), sceneRect.top() - 5.0, sceneRect.right(), sceneRect.top() - 5.0);
				if (currentRectHeight != nullptr)
					currentRectHeight->setLine(sceneRect.left() - 5.0, sceneRect.top(), sceneRect.left() - 5.0, sceneRect.bottom());
				if (currentRectWidthText != nullptr)
					currentRectWidthText->setPos((sceneRect.left() + sceneRect.right()) / 2.0 - currentRectWidthText->boundingRect().width() / 2.0, sceneRect.top() - 5.0 - currentRectWidthText->boundingRect().height());
				if (currentRectHeightText != nullptr)
					currentRectHeightText->setPos(sceneRect.left() - 5.0 - currentRectHeightText->boundingRect().width(), (sceneRect.top() + sceneRect.bottom()) / 2.0 - currentRectHeightText->boundingRect().height() / 2.0);
			}
			else if (auto* ellipseItem = qgraphicsitem_cast<QGraphicsEllipseItem*>(firstSelectRect->parentItem()))
			{
				QRectF rect = ellipseItem->rect();
				QRectF sceneRect = ellipseItem->mapRectToScene(rect);

				if (currentRectWidth != nullptr)
					currentRectWidth->setLine(sceneRect.left(), sceneRect.top() - 5.0, sceneRect.right(), sceneRect.top() - 5.0);
				if (currentRectHeight != nullptr)
					currentRectHeight->setLine(sceneRect.left() - 5.0, sceneRect.top(), sceneRect.left() - 5.0, sceneRect.bottom());
				if (currentRectWidthText != nullptr)
					currentRectWidthText->setPos((sceneRect.left() + sceneRect.right()) / 2.0 - currentRectWidthText->boundingRect().width() / 2.0, sceneRect.top() - 5.0 - currentRectWidthText->boundingRect().height());
				if (currentRectHeightText != nullptr)
					currentRectHeightText->setPos(sceneRect.left() - 5.0 - currentRectHeightText->boundingRect().width(), (sceneRect.top() + sceneRect.bottom()) / 2.0 - currentRectHeightText->boundingRect().height() / 2.0);
			}
			else if (auto* padItem = qgraphicsitem_cast<QGraphicsPathItem*>(firstSelectRect->parentItem()))
			{
				QRectF rect = padItem->data(PadRectKey).toRectF();
				QRectF sceneRect = padItem->mapRectToScene(rect);

				if (currentRectWidth != nullptr)
					currentRectWidth->setLine(sceneRect.left(), sceneRect.top() - 5.0, sceneRect.right(), sceneRect.top() - 5.0);
				if (currentRectHeight != nullptr)
					currentRectHeight->setLine(sceneRect.left() - 5.0, sceneRect.top(), sceneRect.left() - 5.0, sceneRect.bottom());
				if (currentRectWidthText != nullptr)
					currentRectWidthText->setPos((sceneRect.left() + sceneRect.right()) / 2.0 - currentRectWidthText->boundingRect().width() / 2.0, sceneRect.top() - 5.0 - currentRectWidthText->boundingRect().height());
				if (currentRectHeightText != nullptr)
					currentRectHeightText->setPos(sceneRect.left() - 5.0 - currentRectHeightText->boundingRect().width(), (sceneRect.top() + sceneRect.bottom()) / 2.0 - currentRectHeightText->boundingRect().height() / 2.0);
			}
			else if (auto* lineItem = qgraphicsitem_cast<QGraphicsLineItem*>(firstSelectRect->parentItem()))
			{
				QPointF p1Scene = lineItem->mapToScene(lineItem->line().p1());
				QPointF p2Scene = lineItem->mapToScene(lineItem->line().p2());

				if (currentLineItemLengthLine != nullptr)
					currentLineItemLengthLine->setLine(p1Scene.x(), p1Scene.y() - 5.0, p2Scene.x(), p2Scene.y() - 5.0);
				if (currentLineItemLengthText != nullptr)
					currentLineItemLengthText->setPos((p1Scene.x() + p2Scene.x()) / 2.0, (p1Scene.y() + p2Scene.y()) / 2.0);
				if (currentLineItemLengthDegreeText != nullptr)
					currentLineItemLengthDegreeText->setPos(p1Scene.x() - 2.0, p1Scene.y() - 2.0);
			}
		}
		return;
	}

	QGraphicsScene::mouseMoveEvent(event);
}

void FootprintScene::mouseReleaseEvent(QGraphicsSceneMouseEvent* event)
{
	if (event->button() == Qt::LeftButton && userSelectedRect != nullptr)
	{
		userSelectedRect = nullptr;
		event->accept();
		return;
	}

	// Yalnýzca yeni çizgi çizim modundayken geçici çizim ölçülerini kaldýr
	if (footprintDrawingState.drawingTool == footprintDrawingTool::Line)
	{
		if (currentLineItemLengthLine != nullptr)
		{
			removeItem(currentLineItemLengthLine);
			delete currentLineItemLengthLine;
			currentLineItemLengthLine = nullptr;
		}
		if (currentLineItemLengthText != nullptr)
		{
			removeItem(currentLineItemLengthText);
			delete currentLineItemLengthText;
			currentLineItemLengthText = nullptr;
		}
		if (currentLineItemLengthDegreeText != nullptr)
		{
			removeItem(currentLineItemLengthDegreeText);
			delete currentLineItemLengthDegreeText;
			currentLineItemLengthDegreeText = nullptr;
		}
	}

	// Yalnýzca yeni dikdörtgen, elips veya pad çizim modundayken geçici çizim ölçülerini kaldýr
	if (footprintDrawingState.drawingTool == footprintDrawingTool::Rectangle ||
		footprintDrawingState.drawingTool == footprintDrawingTool::Ellipse ||
		footprintDrawingState.drawingTool == footprintDrawingTool::Pad)
	{
		if (currentRectHeight != nullptr)
		{
			removeItem(currentRectHeight);
			delete currentRectHeight;
			currentRectHeight = nullptr;
		}
		if (currentRectWidth != nullptr)
		{
			removeItem(currentRectWidth);
			delete currentRectWidth;
			currentRectWidth = nullptr;
		}
		if (currentRectWidthText != nullptr)
		{
			removeItem(currentRectWidthText);
			delete currentRectWidthText;
			currentRectWidthText = nullptr;
		}
		if (currentRectHeightText != nullptr)
		{
			removeItem(currentRectHeightText);
			delete currentRectHeightText;
			currentRectHeightText = nullptr;
		}
	}

	if (event->button() == Qt::RightButton)
	{
		if ((event->screenPos() - rightClickOrigin).manhattanLength() < 4)
		{
			QGraphicsItem* item = itemAt(event->scenePos(), QTransform());

			QMenu rightClickMenu;
			QAction* removeAction = rightClickMenu.addAction("Remove");
			QAction* changeItemLayerAction = rightClickMenu.addAction("Change Item Layer");

			if (item != nullptr)
			{
				connect(removeAction, &QAction::triggered, this, [this, item]() {
					if (currentLineItem == item)
						currentLineItem = nullptr;
					if (currentRectItem == item)
						currentRectItem = nullptr;
					if (currentEllipseItem == item)
						currentEllipseItem = nullptr;
					if (currentPadItem == item)
						currentPadItem = nullptr;

					if (firstSelectRect != nullptr && firstSelectRect->parentItem() == item)
					{
						firstSelectRect = nullptr;

						if (currentRectHeight != nullptr) { removeItem(currentRectHeight); delete currentRectHeight; currentRectHeight = nullptr; }
						if (currentRectWidth != nullptr) { removeItem(currentRectWidth); delete currentRectWidth; currentRectWidth = nullptr; }
						if (currentRectWidthText != nullptr) { removeItem(currentRectWidthText); delete currentRectWidthText; currentRectWidthText = nullptr; }
						if (currentRectHeightText != nullptr) { removeItem(currentRectHeightText); delete currentRectHeightText; currentRectHeightText = nullptr; }

						if (currentLineItemLengthLine != nullptr) { removeItem(currentLineItemLengthLine); delete currentLineItemLengthLine; currentLineItemLengthLine = nullptr; }
						if (currentLineItemLengthText != nullptr) { removeItem(currentLineItemLengthText); delete currentLineItemLengthText; currentLineItemLengthText = nullptr; }
						if (currentLineItemLengthDegreeText != nullptr) { removeItem(currentLineItemLengthDegreeText); delete currentLineItemLengthDegreeText; currentLineItemLengthDegreeText = nullptr; }
					}
					if (secondSelectRect != nullptr && secondSelectRect->parentItem() == item)
						secondSelectRect = nullptr;
					if (thirdSelectRect != nullptr && thirdSelectRect->parentItem() == item)
						thirdSelectRect = nullptr;
					if (fourthSelectRect != nullptr && fourthSelectRect->parentItem() == item)
						fourthSelectRect = nullptr;

					removeItem(item);
					delete item;
					});

				connect(changeItemLayerAction, &QAction::triggered, this, [this, item]() {
					QDialog* dialog = new QDialog(nullptr, Qt::Window);
					dialog->setWindowTitle("Change Layer");

					QVBoxLayout* mainLayout = new QVBoxLayout(dialog);

					QHBoxLayout* headerHorizontalLayout = new QHBoxLayout();
					QLabel* headerLabel = new QLabel("Choose Layer");
					headerHorizontalLayout->addWidget(headerLabel);

					QHBoxLayout* contentHorizontalLayout = new QHBoxLayout();
					contentHorizontalLayout->setSpacing(15);

					QButtonGroup* buttonGroup = new QButtonGroup(dialog);
					buttonGroup->setExclusive(true);

					QColor currentItemColor = getItemPen(item).color();

					for (const LayerInfo& layer : getDefaultLayers())
					{
						QVBoxLayout* buttonBox = new QVBoxLayout();
						buttonBox->setSpacing(5);

						QPushButton* button = new QPushButton();
						button->setText(QString::number(layer.id));
						button->setCheckable(true);
						button->setCursor(Qt::PointingHandCursor);
						button->setFixedSize(35, 35);
						button->setStyleSheet(QString("QPushButton { background-color: %1; color: white; font-weight: bold; border: 1px solid #333; border-radius: 3px; } QPushButton:checked { border: 2px solid #ffffff; }").arg(layer.color.name()));
						button->setProperty("layerColor", layer.color);

						QLabel* buttonLayerName = new QLabel();
						buttonLayerName->setText(layer.displayName);
						buttonLayerName->setAlignment(Qt::AlignCenter);

						buttonBox->addWidget(button, 0, Qt::AlignHCenter);
						buttonBox->addWidget(buttonLayerName, 0, Qt::AlignHCenter);

						contentHorizontalLayout->addLayout(buttonBox);
						buttonGroup->addButton(button, static_cast<int>(layer.id));

						if (currentItemColor == layer.color)
						{
							button->setChecked(true);
						}
					}

					QHBoxLayout* buttonRow = new QHBoxLayout();
					QPushButton* changeLayerButton = new QPushButton("Save Change");
					changeLayerButton->setFixedSize(125, 25);
					buttonRow->addWidget(changeLayerButton);
					buttonRow->setAlignment(Qt::AlignRight);

					connect(
						changeLayerButton,
						&QPushButton::clicked,
						dialog,
						[dialog, item, buttonGroup]()
						{
							if (QAbstractButton* selectedBtn = buttonGroup->checkedButton())
							{
								QColor selectedColor = selectedBtn->property("layerColor").value<QColor>();

								QPen pen = getItemPen(item);
								pen.setColor(selectedColor);
								setItemPen(item, pen);
							}
							dialog->close();
						}
					);

					mainLayout->addLayout(headerHorizontalLayout);
					mainLayout->addLayout(contentHorizontalLayout);
					mainLayout->addLayout(buttonRow);
					mainLayout->addStretch();
					dialog->setAttribute(Qt::WA_DeleteOnClose);
					dialog->exec();
					});
			}
			else
			{
				removeAction->setEnabled(false);
				changeItemLayerAction->setEnabled(false);
			}

			rightClickMenu.exec(event->screenPos());
		}

		if (footprintDrawingState.drawingTool != footprintDrawingTool::None)
			event->widget()->setCursor(Qt::CrossCursor);
		else
			event->widget()->setCursor(Qt::ArrowCursor);

		event->accept();
		return;
	}

	if (event->button() == Qt::LeftButton && footprintDrawingState.drawingTool == footprintDrawingTool::Line)
	{
		currentLineItem = nullptr;
		event->accept();
		return;
	}

	if (event->button() == Qt::LeftButton && footprintDrawingState.drawingTool == footprintDrawingTool::Rectangle)
	{
		currentRectItem = nullptr;
		event->accept();
		return;
	}

	if (event->button() == Qt::LeftButton && footprintDrawingState.drawingTool == footprintDrawingTool::Ellipse)
	{
		currentEllipseItem = nullptr;
		event->accept();
		return;
	}

	if (event->button() == Qt::LeftButton && footprintDrawingState.drawingTool == footprintDrawingTool::Pad)
	{
		currentPadItem = nullptr;
		event->accept();
		return;
	}

	QGraphicsScene::mouseReleaseEvent(event);
}

void FootprintScene::wheelEvent(QGraphicsSceneWheelEvent* event)
{
	if (auto* view = qobject_cast<QGraphicsView*>(event->widget()->parentWidget()))
	{
		const double scaleFactor = 1.15;
		view->setTransformationAnchor(QGraphicsView::AnchorUnderMouse);

		if (event->delta() > 0)
			view->scale(scaleFactor, scaleFactor);
		else if (event->delta() < 0)
			view->scale(1.0 / scaleFactor, 1.0 / scaleFactor);

		event->accept();
		return;
	}
}

void FootprintScene::setFootprintDrawingTool(footprintDrawingTool tool)
{
	clearSelectionOverlays();
	footprintDrawingState.drawingTool = tool;
}

void FootprintScene::setActiveLayer(const LayerInfo& layer)
{
	selectedLayerColor = layer.color;
}

void FootprintScene::changeItemLayer(const LayerInfo& info)
{
}

void FootprintScene::setPadShape(PadShape shape)
{
	footprintDrawingState.padShape = shape;
}