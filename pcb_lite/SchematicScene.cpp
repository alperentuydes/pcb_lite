#include "SchematicScene.h"
#include <QPainter>
#include <QPainterPath>
#include <QGraphicsSceneMouseEvent>
#include "DrawingState.h"
#include <QDebug>
#include <QDialog>
#include <QFormLayout>
#include <QHBoxLayout>
#include <QDoubleSpinBox>
#include <QPushButton>
#include <QColorDialog>
#include <QGraphicsLineItem>
#include <QGraphicsRectItem>
#include <QGraphicsPolygonItem>
#include <QGraphicsEllipseItem>
#include <QGraphicsPathItem>
#include <QGraphicsTextItem>
#include <QFontComboBox>
#include <QPlainTextEdit>
#include <QTextDocument>
#include <QTextOption>
#include <QTextCursor>
#include <QTextCharFormat>
#include <QToolButton>
#include <QComboBox>
#include <QLineEdit>
#include <QCheckBox>
#include <QMessageBox>
#include <QStringList>
#include <QPen>
#include <QCursor>
#include <cmath>
#include <qgraphicsview.h>
#include <qscrollbar.h>

// Yardýmcý kontrol: Pin baþka bir Pin ve snapMarker hariç gerçek bir elemana deðiyor mu?
static bool isPinTouchingElement(QGraphicsItem* pin, QGraphicsItem* snapMarkerItem = nullptr)
{
	if (pin == nullptr)
		return false;

	QList<QGraphicsItem*> items = pin->collidingItems(Qt::IntersectsItemShape);
	for (QGraphicsItem* other : items)
	{
		if (other == snapMarkerItem)
			continue;

		if (other->data(0).toString() != "Pin")
			return true;
	}
	return false;
}

// Yardýmcý kontrol: snapMarker ve önizleme nesnelerini yoksayarak alttaki gerçek elemaný döndürür
static QGraphicsItem* getRealItemAt(QGraphicsScene* scene, const QPointF& pos, QGraphicsItem* snapMarkerItem, QGraphicsItem* previewPinItem)
{
	const QList<QGraphicsItem*> hitItems = scene->items(pos);
	for (QGraphicsItem* item : hitItems)
	{
		if (item == snapMarkerItem || item == previewPinItem)
			continue;

		return item;
	}
	return nullptr;
}

SchematicScene::SchematicScene(QObject* parent)
	: QGraphicsScene(parent)
{
}

void SchematicScene::SetAutoAlignment(bool enabled)
{
	autoAlignmentEnabled = enabled;
	if (!enabled && snapMarker != nullptr)
	{
		snapMarker->setVisible(false);
	}
}

void SchematicScene::updateSnapMarker(const QPointF& snappedPos, bool show)
{
	if (!show || !autoAlignmentEnabled)
	{
		if (snapMarker != nullptr)
			snapMarker->setVisible(false);
		return;
	}

	if (snapMarker == nullptr)
	{
		snapMarker = addRect(QRectF(-4, -4, 8, 8), QPen(QColor("#ffbd59"), 1.5));
		snapMarker->setZValue(2000);
		snapMarker->setAcceptedMouseButtons(Qt::NoButton);
		snapMarker->setFlag(QGraphicsItem::ItemIgnoresTransformations);
	}

	snapMarker->setPos(snappedPos);
	snapMarker->setVisible(true);
}

QPointF SchematicScene::snapPoint(const QPointF& rawPos)
{
	if (!autoAlignmentEnabled)
	{
		updateSnapMarker(rawPos, false);
		return rawPos;
	}

	const qreal snapRadius = 12.0;
	const qreal gridSize = 10.0;

	QPointF bestPoint = rawPos;
	qreal minDistance = snapRadius;
	bool foundObjectSnap = false;

	QRectF searchArea(rawPos.x() - snapRadius, rawPos.y() - snapRadius, snapRadius * 2.0, snapRadius * 2.0);
	QList<QGraphicsItem*> nearbyItems = items(searchArea);

	auto checkCandidate = [&](const QPointF& candidate)
		{
			qreal dist = QLineF(rawPos, candidate).length();
			if (dist < minDistance)
			{
				minDistance = dist;
				bestPoint = candidate;
				foundObjectSnap = true;
			}
		};

	for (QGraphicsItem* item : nearbyItems)
	{
		if (item == previewLine || item == previewRect ||
			item == previewTriangle || item == previewEllipse ||
			item == previewCurve || item == previewPin ||
			item == snapMarker || item == draggedPin)
		{
			continue;
		}

		if (auto* line = qgraphicsitem_cast<QGraphicsLineItem*>(item))
		{
			QLineF l = line->line();
			checkCandidate(line->mapToScene(l.p1()));        // Uç nokta 1
			checkCandidate(line->mapToScene(l.p2()));        // Uç nokta 2
			checkCandidate(line->mapToScene(l.center()));    // Orta nokta
		}
		else if (auto* rect = qgraphicsitem_cast<QGraphicsRectItem*>(item))
		{
			if (rect->data(0).toString() == "Pin")
			{
				checkCandidate(rect->scenePos());            // Pin merkezi
			}
			else
			{
				QRectF r = rect->rect();
				checkCandidate(rect->mapToScene(r.topLeft()));
				checkCandidate(rect->mapToScene(r.topRight()));
				checkCandidate(rect->mapToScene(r.bottomLeft()));
				checkCandidate(rect->mapToScene(r.bottomRight()));
				checkCandidate(rect->mapToScene(r.center()));
				checkCandidate(rect->mapToScene(QPointF(r.center().x(), r.top())));
				checkCandidate(rect->mapToScene(QPointF(r.center().x(), r.bottom())));
				checkCandidate(rect->mapToScene(QPointF(r.left(), r.center().y())));
				checkCandidate(rect->mapToScene(QPointF(r.right(), r.center().y())));
			}
		}
		else if (auto* poly = qgraphicsitem_cast<QGraphicsPolygonItem*>(item))
		{
			const QPolygonF p = poly->polygon();
			for (int i = 0; i < p.size(); ++i)
			{
				QPointF p1 = poly->mapToScene(p[i]);
				QPointF p2 = poly->mapToScene(p[(i + 1) % p.size()]);
				checkCandidate(p1);                          // Köþe noktasý
				checkCandidate((p1 + p2) / 2.0);             // Kenar orta noktasý
			}
		}
		else if (auto* ellipse = qgraphicsitem_cast<QGraphicsEllipseItem*>(item))
		{
			QRectF r = ellipse->rect();
			checkCandidate(ellipse->mapToScene(r.center())); // Merkez
			checkCandidate(ellipse->mapToScene(QPointF(r.center().x(), r.top())));
			checkCandidate(ellipse->mapToScene(QPointF(r.center().x(), r.bottom())));
			checkCandidate(ellipse->mapToScene(QPointF(r.left(), r.center().y())));
			checkCandidate(ellipse->mapToScene(QPointF(r.right(), r.center().y())));
		}
		else if (auto* pathItem = qgraphicsitem_cast<QGraphicsPathItem*>(item))
		{
			QPainterPath p = pathItem->path();
			if (p.elementCount() > 0)
			{
				checkCandidate(pathItem->mapToScene(p.pointAtPercent(0.0))); // Eðri baþlangýç
				checkCandidate(pathItem->mapToScene(p.pointAtPercent(0.5))); // Eðri orta/tepe
				checkCandidate(pathItem->mapToScene(p.pointAtPercent(1.0))); // Eðri bitiþ
			}
		}
	}

	if (foundObjectSnap)
	{
		updateSnapMarker(bestPoint, true);
		return bestPoint;
	}

	// Yakýnda nesne noktasý yoksa 10 birimlik arka plan ýzgarasýna kilitle
	updateSnapMarker(rawPos, false);
	qreal snappedX = std::round(rawPos.x() / gridSize) * gridSize;
	qreal snappedY = std::round(rawPos.y() / gridSize) * gridSize;
	return QPointF(snappedX, snappedY);
}

void SchematicScene::finishTextEditing()
{
	if (activeTextItem == nullptr)
		return;

	QGraphicsTextItem* item = activeTextItem;
	activeTextItem = nullptr;

	// Eðer kullanýcý hiçbir þey yazmadan çýktýysa boþ nesneyi temizle
	if (item->toPlainText().trimmed().isEmpty())
	{
		removeItem(item);
		delete item;
		return;
	}

	// Yazma modunu kapat, taþýnabilir ve seçilebilir hale getir
	item->setTextInteractionFlags(Qt::NoTextInteraction);

	QTextCursor cursor = item->textCursor();
	cursor.clearSelection();
	item->setTextCursor(cursor);
	item->clearFocus();

	item->setFlags(QGraphicsItem::ItemIsSelectable | QGraphicsItem::ItemIsMovable);
}

void SchematicScene::drawBackground(QPainter* painter, const QRectF& rect)
{
	qreal left = rect.left();
	qreal right = rect.right();

	qreal top = rect.top();
	qreal bottom = rect.bottom();

	qreal gridSize = 10;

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

void SchematicScene::mousePressEvent(QGraphicsSceneMouseEvent* event)
{
	if (event->button() == Qt::RightButton && !views().isEmpty()) {
		m_isPanning = true;
		m_lastPanPos = event->screenPos();
		views().first()->setCursor(Qt::ClosedHandCursor);
		event->accept();
		return; // Çizim kodlarýnýn çalýþmasýný engeller
	}

	if (event->button() == Qt::LeftButton)
	{
		// Aktif bir metin yazýlýyorsa ve kullanýcý dýþarýya týkladýysa yazmayý bitir
		if (activeTextItem != nullptr)
		{
			QGraphicsItem* clickedItem = getRealItemAt(this, event->scenePos(), snapMarker, previewPin);
			if (clickedItem != activeTextItem)
			{
				finishTextEditing();
			}
			else
			{
				// Ayný metin kutusunun içine týklandýysa imleci hareket ettirmesi için Qt'ye býrak
				QGraphicsScene::mousePressEvent(event);
				return;
			}
		}

		// Seçim modundayken bir Pin sürüklenmeye baþlanýrsa eski konumunu kaydet
		if (drawingState.activeTool == DrawingTool::None)
		{
			QGraphicsItem* clickedItem = getRealItemAt(this, event->scenePos(), snapMarker, previewPin);
			if (auto* rectItem = qgraphicsitem_cast<QGraphicsRectItem*>(clickedItem))
			{
				if (rectItem->data(0).toString() == "Pin")
				{
					draggedPin = rectItem;
					draggedPinOriginalPos = rectItem->pos();
				}
			}
		}

		if (drawingState.activeTool == DrawingTool::Line ||
			drawingState.activeTool == DrawingTool::Square ||
			drawingState.activeTool == DrawingTool::Triangle ||
			drawingState.activeTool == DrawingTool::Ellipse)
		{
			drawingState.drawingStartPosition = snapPoint(event->scenePos());
			drawingState.isDrawing = true;

			event->accept();
			return;
		}

		if (drawingState.activeTool == DrawingTool::Curve)
		{
			QPointF snapped = snapPoint(event->scenePos());

			if (curveStep == 0)
			{
				curveStartPos = snapped;
				curveEndPos = snapped;
				curveStep = 1;

				QPainterPath path(curveStartPos);
				path.lineTo(curveEndPos);
				previewCurve = addPath(path, QPen(Qt::red, 2));
			}
			else if (curveStep == 1)
			{
				curveEndPos = snapped;
				curveStep = 2;
			}
			else if (curveStep == 2)
			{
				if (previewCurve != nullptr)
				{
					QPainterPath finalPath(curveStartPos);
					finalPath.quadTo(snapped, curveEndPos);
					previewCurve->setPath(finalPath);
					previewCurve->setFlags(previewCurve->flags() | QGraphicsItem::ItemIsSelectable | QGraphicsItem::ItemIsMovable);

					previewCurve->setData(0, curveStartPos);
					previewCurve->setData(1, snapped);
					previewCurve->setData(2, curveEndPos);

					previewCurve = nullptr;
				}
				curveStep = 0;
			}

			event->accept();
			return;
		}

		if (drawingState.activeTool == DrawingTool::Text)
		{
			QGraphicsTextItem* textItem = addText("");
			textItem->setPos(snapPoint(event->scenePos()));
			textItem->setDefaultTextColor(Qt::white);

			QFont font = textItem->font();
			font.setPointSizeF(12.0);
			textItem->setFont(font);

			textItem->setCursor(Qt::IBeamCursor);
			textItem->setTextInteractionFlags(Qt::TextEditorInteraction);
			textItem->setFocus(Qt::MouseFocusReason);

			activeTextItem = textItem;

			event->accept();
			return;
		}

		if (drawingState.activeTool == DrawingTool::Delete)
		{
			QGraphicsItem* item = getRealItemAt(this, event->scenePos(), snapMarker, previewPin);
			if (item != nullptr && item != previewCurve)
			{
				if (item == activeTextItem)
					activeTextItem = nullptr;

				if (item == draggedPin)
					draggedPin = nullptr;

				QGraphicsScene::removeItem(item);
				delete item;
			}

			event->accept();
			return;
		}

		if (drawingState.activeTool == DrawingTool::Pin)
		{
			if (previewPin == nullptr)
			{
				previewPin = addRect(QRectF(-5, -5, 10, 10), QPen(Qt::red, 2));
				previewPin->setZValue(1000);
			}

			previewPin->setPos(snapPoint(event->scenePos()));

			if (isPinTouchingElement(previewPin, snapMarker))
			{
				previewPin->setPen(QPen(Qt::red, 2));
				previewPin->setFlags(previewPin->flags() | QGraphicsItem::ItemIsSelectable | QGraphicsItem::ItemIsMovable);
				previewPin->setData(0, "Pin");

				previewPin = nullptr; // Bir sonraki týklama için yeni önizleme oluþsun
			}

			event->accept();
			return;
		}
	}

	QGraphicsScene::mousePressEvent(event);
}

void SchematicScene::mouseMoveEvent(QGraphicsSceneMouseEvent* event)
{
	if ((drawingState.activeTool == DrawingTool::None && draggedPin == nullptr) ||
		drawingState.activeTool == DrawingTool::Delete)
	{
		updateSnapMarker(QPointF(), false);
	}

	const QPointF currentPos = (drawingState.activeTool == DrawingTool::None && draggedPin == nullptr)
		? event->scenePos()
		: snapPoint(event->scenePos());

	if (drawingState.isDrawing)
	{
		if (drawingState.activeTool == DrawingTool::Line)
		{
			QLineF line(drawingState.drawingStartPosition, currentPos);

			if (previewLine == nullptr)
			{
				QPen pen(Qt::red, 2);
				previewLine = addLine(line, pen);
			}
			else
			{
				previewLine->setLine(line);
			}

			event->accept();
			return;
		}

		if (drawingState.activeTool == DrawingTool::Square)
		{
			qreal startX = drawingState.drawingStartPosition.x();
			qreal startY = drawingState.drawingStartPosition.y();

			QRectF square(startX, startY, currentPos.x() - startX, currentPos.y() - startY);
			square = square.normalized();

			if (previewRect == nullptr)
			{
				QPen pen(Qt::red, 2);
				previewRect = addRect(square, pen);
			}
			else
			{
				previewRect->setRect(square);
			}

			event->accept();
			return;
		}

		if (drawingState.activeTool == DrawingTool::Triangle)
		{
			QPointF startPoint = drawingState.drawingStartPosition;
			QPointF endPoint = currentPos;

			QPointF topPoint((startPoint.x() + endPoint.x()) / 2.0, startPoint.y());
			QPointF bottomLeftPoint(startPoint.x(), endPoint.y());
			QPointF bottomRightPoint(endPoint.x(), endPoint.y());

			QPolygonF triangle({ topPoint, bottomLeftPoint, bottomRightPoint });

			if (previewTriangle == nullptr)
			{
				QPen pen(Qt::red, 2, Qt::SolidLine);
				previewTriangle = addPolygon(triangle, pen);
			}
			else
			{
				previewTriangle->setPolygon(triangle);
			}

			event->accept();
			return;
		}

		if (drawingState.activeTool == DrawingTool::Ellipse)
		{
			qreal startX = drawingState.drawingStartPosition.x();
			qreal startY = drawingState.drawingStartPosition.y();
			qreal dx = currentPos.x() - startX;
			qreal dy = currentPos.y() - startY;

			// Shift basýlýysa tam daire çiz
			if (event->modifiers() & Qt::ShiftModifier)
			{
				qreal side = qMax(std::abs(dx), std::abs(dy));
				dx = (dx < 0) ? -side : side;
				dy = (dy < 0) ? -side : side;
			}

			QRectF ellipseRect = QRectF(startX, startY, dx, dy).normalized();

			if (previewEllipse == nullptr)
			{
				QPen pen(Qt::red, 2);
				previewEllipse = addEllipse(ellipseRect, pen);
			}
			else
			{
				previewEllipse->setRect(ellipseRect);
			}

			event->accept();
			return;
		}
	}

	if (drawingState.activeTool == DrawingTool::Curve && previewCurve != nullptr)
	{
		if (curveStep == 1)
		{
			QPainterPath path(curveStartPos);
			path.lineTo(currentPos);
			previewCurve->setPath(path);
		}
		else if (curveStep == 2)
		{
			QPainterPath path(curveStartPos);
			path.quadTo(currentPos, curveEndPos);
			previewCurve->setPath(path);
		}

		event->accept();
		return;
	}

	if (drawingState.activeTool == DrawingTool::Pin)
	{
		if (previewPin == nullptr)
		{
			QRectF pinRectangle(-5, -5, 10, 10);
			previewPin = addRect(pinRectangle);
			previewPin->setZValue(1000);
		}

		previewPin->setPos(currentPos);

		if (isPinTouchingElement(previewPin, snapMarker))
		{
			previewPin->setPen(QPen(Qt::red, 2));
		}
		else
		{
			previewPin->setPen(QPen(Qt::darkRed, 2));
		}

		event->accept();
		return;
	}

	if (m_isPanning && !views().isEmpty()) {
		QGraphicsView* view = views().first();
		QPoint panPos = event->screenPos();
		QPoint delta = panPos - m_lastPanPos;
		m_lastPanPos = panPos;

		view->horizontalScrollBar()->setValue(view->horizontalScrollBar()->value() - delta.x());
		view->verticalScrollBar()->setValue(view->verticalScrollBar()->value() - delta.y());
		event->accept();
		return;
	}

	QGraphicsScene::mouseMoveEvent(event);
}

void SchematicScene::mouseReleaseEvent(QGraphicsSceneMouseEvent* event)
{
	if (event->button() == Qt::RightButton && m_isPanning) {
		m_isPanning = false;
		if (!views().isEmpty()) {
			views().first()->unsetCursor();
		}
		event->accept();
		return;
	}

	if (event->button() == Qt::LeftButton && draggedPin != nullptr)
	{
		QGraphicsScene::mouseReleaseEvent(event);

		if (autoAlignmentEnabled)
		{
			draggedPin->setPos(snapPoint(draggedPin->pos()));
		}

		// Býrakýlan yeni konumda hiçbir elemana deðmiyorsa eski konumuna geri döndür
		if (!isPinTouchingElement(draggedPin, snapMarker))
		{
			draggedPin->setPos(draggedPinOriginalPos);
		}

		updateSnapMarker(QPointF(), false);
		draggedPin = nullptr;
		return;
	}

	if (event->button() == Qt::LeftButton && drawingState.isDrawing)
	{
		const QPointF endPos = snapPoint(event->scenePos());

		if (previewLine != nullptr)
		{
			previewLine->setLine(QLineF(drawingState.drawingStartPosition, endPos));
			previewLine->setFlag(QGraphicsItem::ItemIsSelectable);
			previewLine->setFlag(QGraphicsItem::ItemIsMovable);
		}

		if (previewRect != nullptr)
		{
			previewRect->setRect(QRectF(drawingState.drawingStartPosition, endPos).normalized());
			previewRect->setFlags(previewRect->flags() | QGraphicsItem::ItemIsSelectable | QGraphicsItem::ItemIsMovable);
		}

		if (previewTriangle != nullptr)
		{
			QPointF startPos = drawingState.drawingStartPosition;

			previewTriangle->setPolygon(QPolygonF({
				QPointF((startPos.x() + endPos.x()) / 2.0, startPos.y()),
				QPointF(startPos.x(), endPos.y()),
				endPos
				}));
			previewTriangle->setFlags(previewTriangle->flags() | QGraphicsItem::ItemIsSelectable | QGraphicsItem::ItemIsMovable);
		}

		if (previewEllipse != nullptr)
		{
			qreal startX = drawingState.drawingStartPosition.x();
			qreal startY = drawingState.drawingStartPosition.y();
			qreal dx = endPos.x() - startX;
			qreal dy = endPos.y() - startY;

			if (event->modifiers() & Qt::ShiftModifier)
			{
				qreal side = qMax(std::abs(dx), std::abs(dy));
				dx = (dx < 0) ? -side : side;
				dy = (dy < 0) ? -side : side;
			}

			previewEllipse->setRect(QRectF(startX, startY, dx, dy).normalized());
			previewEllipse->setFlags(previewEllipse->flags() | QGraphicsItem::ItemIsSelectable | QGraphicsItem::ItemIsMovable);
		}

		drawingState.isDrawing = false;
		previewLine = nullptr;
		previewRect = nullptr;
		previewTriangle = nullptr;
		previewEllipse = nullptr;

		event->accept();
		return;
	}

	QGraphicsScene::mouseReleaseEvent(event);
}

void SchematicScene::mouseDoubleClickEvent(QGraphicsSceneMouseEvent* event)
{
	QGraphicsItem* item = getRealItemAt(this, event->scenePos(), snapMarker, previewPin);

	if (drawingState.activeTool == DrawingTool::None)
	{
		if (auto* line = qgraphicsitem_cast<QGraphicsLineItem*>(item))
		{
			const QLineF originalLine = line->line();
			const QPen originalPen = line->pen();

			QDialog dialog;
			dialog.setWindowTitle("Line Properties");

			QFormLayout* formLayout = new QFormLayout(&dialog);

			QDoubleSpinBox* rotationInput = new QDoubleSpinBox();
			rotationInput->setRange(0, 360);
			rotationInput->setDecimals(2);
			rotationInput->setValue(originalLine.angle());

			QDoubleSpinBox* lengthInput = new QDoubleSpinBox();
			lengthInput->setRange(0, 10000);
			lengthInput->setDecimals(2);
			lengthInput->setValue(originalLine.length());

			QDoubleSpinBox* widthInput = new QDoubleSpinBox();
			widthInput->setRange(0.1, 100);
			widthInput->setDecimals(2);
			widthInput->setValue(originalPen.widthF());

			QComboBox* penStyleInput = new QComboBox();
			penStyleInput->addItem("Solid Line", int(Qt::SolidLine));
			penStyleInput->addItem("Dash Line", int(Qt::DashLine));
			penStyleInput->addItem("Dot Line", int(Qt::DotLine));
			penStyleInput->addItem("Dash Dot Line", int(Qt::DashDotLine));
			penStyleInput->addItem("Dash Dot Dot Line", int(Qt::DashDotDotLine));
			penStyleInput->addItem("Custom Dash Line", int(Qt::CustomDashLine));
			penStyleInput->setCurrentIndex(penStyleInput->findData(int(originalPen.style())));

			QComboBox* joinStyleInput = new QComboBox();
			joinStyleInput->addItem("Bevel Join", int(Qt::BevelJoin));
			joinStyleInput->addItem("Miter Join", int(Qt::MiterJoin));
			joinStyleInput->addItem("Round Join", int(Qt::RoundJoin));
			joinStyleInput->setCurrentIndex(joinStyleInput->findData(int(originalPen.joinStyle())));

			QColor selectedColor = originalPen.color();
			QToolButton* colorPicker = new QToolButton();
			colorPicker->setFixedSize(50, 25);

			auto updateColor = [&]()
				{
					colorPicker->setStyleSheet(QString("background-color: %1; border: 1px solid gray;").arg(selectedColor.name()));
				};
			updateColor();

			QDoubleSpinBox* dashOffsetInput = new QDoubleSpinBox();
			dashOffsetInput->setRange(-1000, 1000);
			dashOffsetInput->setDecimals(2);
			dashOffsetInput->setValue(originalPen.dashOffset());

			QLineEdit* dashPatternInput = new QLineEdit();
			dashPatternInput->setPlaceholderText("4, 2, 1, 2");

			QStringList patternValues;
			if (originalPen.style() == Qt::CustomDashLine)
			{
				for (qreal value : originalPen.dashPattern())
					patternValues << QString::number(value);
			}
			dashPatternInput->setText(patternValues.isEmpty() ? "4, 2" : patternValues.join(", "));

			auto selectedPenStyle = [&]() -> Qt::PenStyle
				{
					return static_cast<Qt::PenStyle>(penStyleInput->currentData().toInt());
				};

			auto updateDashInputs = [&]()
				{
					Qt::PenStyle style = selectedPenStyle();
					dashOffsetInput->setEnabled(style != Qt::SolidLine);
					dashPatternInput->setEnabled(style == Qt::CustomDashLine);
				};

			auto parseDashPattern = [&](QList<qreal>& output) -> bool
				{
					output.clear();
					QStringList values = dashPatternInput->text().split(',', Qt::KeepEmptyParts);

					if (values.size() < 2 || values.size() % 2 != 0)
						return false;

					for (const QString& value : values)
					{
						bool valid = false;
						qreal number = value.trimmed().toDouble(&valid);

						if (!valid || !std::isfinite(number) || number <= 0)
							return false;

						output.append(number);
					}
					return true;
				};

			auto applyPreview = [&]()
				{
					QLineF geometry = originalLine;
					geometry.setLength(lengthInput->value());
					geometry.setAngle(rotationInput->value());
					line->setLine(geometry);

					QPen pen = originalPen;
					pen.setColor(selectedColor);
					pen.setWidthF(widthInput->value());
					pen.setJoinStyle(static_cast<Qt::PenJoinStyle>(joinStyleInput->currentData().toInt()));

					Qt::PenStyle style = selectedPenStyle();
					if (style == Qt::CustomDashLine)
					{
						QList<qreal> customPattern;
						if (!parseDashPattern(customPattern))
						{
							QPen currentPen = line->pen();
							currentPen.setColor(selectedColor);
							currentPen.setWidthF(widthInput->value());
							currentPen.setJoinStyle(pen.joinStyle());
							line->setPen(currentPen);
							return;
						}

						pen.setDashPattern(customPattern);
						pen.setDashOffset(dashOffsetInput->value());
					}
					else
					{
						pen.setStyle(style);
						if (style != Qt::SolidLine && dashOffsetInput->value() != 0)
						{
							pen.setDashOffset(dashOffsetInput->value());
						}
					}

					line->setPen(pen);
				};

			formLayout->addRow("Rotation", rotationInput);
			formLayout->addRow("Length", lengthInput);
			formLayout->addRow("Pen Style", penStyleInput);
			formLayout->addRow("Join Style", joinStyleInput);
			formLayout->addRow("Color", colorPicker);
			formLayout->addRow("Width", widthInput);
			formLayout->addRow("Dash Offset", dashOffsetInput);
			formLayout->addRow("Dash Pattern", dashPatternInput);

			connect(rotationInput, &QDoubleSpinBox::valueChanged, &dialog, [&](double) { applyPreview(); });
			connect(lengthInput, &QDoubleSpinBox::valueChanged, &dialog, [&](double) { applyPreview(); });
			connect(widthInput, &QDoubleSpinBox::valueChanged, &dialog, [&](double) { applyPreview(); });
			connect(dashOffsetInput, &QDoubleSpinBox::valueChanged, &dialog, [&](double) { applyPreview(); });
			connect(joinStyleInput, &QComboBox::currentIndexChanged, &dialog, [&](int) { applyPreview(); });
			connect(dashPatternInput, &QLineEdit::textChanged, &dialog, [&](const QString&) { applyPreview(); });

			connect(penStyleInput, &QComboBox::currentIndexChanged, &dialog, [&](int)
				{
					updateDashInputs();
					applyPreview();
				});

			connect(colorPicker, &QToolButton::clicked, &dialog, [&]()
				{
					QColor previousColor = selectedColor;
					QColorDialog colorDialog(selectedColor, &dialog);
					colorDialog.setWindowTitle("Select Line Color");

					connect(&colorDialog, &QColorDialog::currentColorChanged, &colorDialog, [&](const QColor& color)
						{
							if (color.isValid())
							{
								selectedColor = color;
								updateColor();
								applyPreview();
							}
						});

					if (colorDialog.exec() != QDialog::Accepted)
					{
						selectedColor = previousColor;
						updateColor();
						applyPreview();
					}
				});

			updateDashInputs();

			QPushButton* okButton = new QPushButton("OK");
			QPushButton* cancelButton = new QPushButton("Cancel");
			formLayout->addRow(cancelButton, okButton);

			connect(okButton, &QPushButton::clicked, &dialog, [&]()
				{
					if (selectedPenStyle() == Qt::CustomDashLine)
					{
						QList<qreal> pattern;
						if (!parseDashPattern(pattern))
						{
							QMessageBox::warning(
								&dialog,
								"Invalid Pattern",
								"Enter positive dash and gap pairs (e.g. 4, 2, 1, 2)."
							);
							return;
						}
					}

					applyPreview();
					dialog.accept();
				});

			connect(cancelButton, &QPushButton::clicked, &dialog, &QDialog::reject);

			if (dialog.exec() != QDialog::Accepted)
			{
				line->setLine(originalLine);
				line->setPen(originalPen);
			}

			event->accept();
			return;
		}

		if (auto* curveItem = qgraphicsitem_cast<QGraphicsPathItem*>(item))
		{
			const QPainterPath originalPath = curveItem->path();
			const QPen originalPen = curveItem->pen();
			const qreal originalRotation = curveItem->rotation();
			const QPointF originalOrigin = curveItem->transformOriginPoint();

			curveItem->setTransformOriginPoint(originalPath.boundingRect().center());

			QDialog dialog;
			dialog.setWindowTitle("Curve Properties");

			QFormLayout* formLayout = new QFormLayout(&dialog);

			QDoubleSpinBox* widthInput = new QDoubleSpinBox();
			widthInput->setRange(0.1, 100);
			widthInput->setDecimals(2);
			widthInput->setValue(originalPen.widthF());

			QColor selectedColor = originalPen.color();
			QToolButton* colorPicker = new QToolButton();
			colorPicker->setFixedSize(50, 25);

			auto updateColorBtn = [&]()
				{
					colorPicker->setStyleSheet(QString("background-color: %1; border: 1px solid gray;").arg(selectedColor.name()));
				};
			updateColorBtn();

			QComboBox* penStyleInput = new QComboBox();
			penStyleInput->addItem("Solid Line", int(Qt::SolidLine));
			penStyleInput->addItem("Dash Line", int(Qt::DashLine));
			penStyleInput->addItem("Dot Line", int(Qt::DotLine));
			penStyleInput->addItem("Dash Dot Line", int(Qt::DashDotLine));
			penStyleInput->addItem("Dash Dot Dot Line", int(Qt::DashDotDotLine));
			penStyleInput->addItem("Custom Dash Line", int(Qt::CustomDashLine));
			penStyleInput->setCurrentIndex(penStyleInput->findData(int(originalPen.style())));

			QDoubleSpinBox* dashOffsetInput = new QDoubleSpinBox();
			dashOffsetInput->setRange(-1000, 1000);
			dashOffsetInput->setDecimals(2);
			dashOffsetInput->setValue(originalPen.dashOffset());

			QLineEdit* dashPatternInput = new QLineEdit();
			dashPatternInput->setPlaceholderText("4, 2, 1, 2");
			QStringList patternValues;
			if (originalPen.style() == Qt::CustomDashLine)
			{
				for (qreal value : originalPen.dashPattern())
					patternValues << QString::number(value);
			}
			dashPatternInput->setText(patternValues.isEmpty() ? "4, 2" : patternValues.join(", "));

			QDoubleSpinBox* rotationInput = new QDoubleSpinBox();
			rotationInput->setRange(-360, 360);
			rotationInput->setDecimals(2);
			rotationInput->setValue(originalRotation);

			auto selectedPenStyle = [&]() -> Qt::PenStyle
				{
					return static_cast<Qt::PenStyle>(penStyleInput->currentData().toInt());
				};

			auto updateDashInputs = [&]()
				{
					Qt::PenStyle style = selectedPenStyle();
					dashOffsetInput->setEnabled(style != Qt::SolidLine);
					dashPatternInput->setEnabled(style == Qt::CustomDashLine);
				};

			auto parseDashPattern = [&](QList<qreal>& output) -> bool
				{
					output.clear();
					QStringList values = dashPatternInput->text().split(',', Qt::KeepEmptyParts);

					if (values.size() < 2 || values.size() % 2 != 0)
						return false;

					for (const QString& value : values)
					{
						bool valid = false;
						qreal number = value.trimmed().toDouble(&valid);

						if (!valid || !std::isfinite(number) || number <= 0)
							return false;

						output.append(number);
					}
					return true;
				};

			auto applyPreview = [&]()
				{
					curveItem->setRotation(rotationInput->value());

					QPen pen = originalPen;
					pen.setColor(selectedColor);
					pen.setWidthF(widthInput->value());

					Qt::PenStyle style = selectedPenStyle();
					if (style == Qt::CustomDashLine)
					{
						QList<qreal> customPattern;
						if (!parseDashPattern(customPattern))
						{
							QPen currentPen = curveItem->pen();
							currentPen.setColor(selectedColor);
							currentPen.setWidthF(widthInput->value());
							curveItem->setPen(currentPen);
							return;
						}

						pen.setDashPattern(customPattern);
						pen.setDashOffset(dashOffsetInput->value());
					}
					else
					{
						pen.setStyle(style);
						if (style != Qt::SolidLine && dashOffsetInput->value() != 0)
						{
							pen.setDashOffset(dashOffsetInput->value());
						}
					}

					curveItem->setPen(pen);
				};

			formLayout->addRow("Stroke Width", widthInput);
			formLayout->addRow("Stroke Color", colorPicker);
			formLayout->addRow("Stroke Type", penStyleInput);
			formLayout->addRow("Dashed Offset", dashOffsetInput);
			formLayout->addRow("Dash Pattern", dashPatternInput);
			formLayout->addRow("Rotation", rotationInput);

			connect(widthInput, &QDoubleSpinBox::valueChanged, &dialog, [&](double) { applyPreview(); });
			connect(dashOffsetInput, &QDoubleSpinBox::valueChanged, &dialog, [&](double) { applyPreview(); });
			connect(dashPatternInput, &QLineEdit::textChanged, &dialog, [&](const QString&) { applyPreview(); });
			connect(rotationInput, &QDoubleSpinBox::valueChanged, &dialog, [&](double) { applyPreview(); });

			connect(penStyleInput, &QComboBox::currentIndexChanged, &dialog, [&](int)
				{
					updateDashInputs();
					applyPreview();
				});

			connect(colorPicker, &QToolButton::clicked, &dialog, [&]()
				{
					QColor previousColor = selectedColor;
					QColorDialog colorDialog(selectedColor, &dialog);
					colorDialog.setWindowTitle("Select Curve Color");

					connect(&colorDialog, &QColorDialog::currentColorChanged, &colorDialog, [&](const QColor& color)
						{
							if (color.isValid())
							{
								selectedColor = color;
								updateColorBtn();
								applyPreview();
							}
						});

					if (colorDialog.exec() != QDialog::Accepted)
					{
						selectedColor = previousColor;
						updateColorBtn();
						applyPreview();
					}
				});

			updateDashInputs();

			QPushButton* okButton = new QPushButton("OK");
			QPushButton* cancelButton = new QPushButton("Cancel");
			formLayout->addRow(cancelButton, okButton);

			connect(okButton, &QPushButton::clicked, &dialog, [&]()
				{
					if (selectedPenStyle() == Qt::CustomDashLine)
					{
						QList<qreal> pattern;
						if (!parseDashPattern(pattern))
						{
							QMessageBox::warning(
								&dialog,
								"Invalid Pattern",
								"Enter positive dash and gap pairs (e.g. 4, 2, 1, 2)."
							);
							return;
						}
					}

					applyPreview();
					dialog.accept();
				});

			connect(cancelButton, &QPushButton::clicked, &dialog, &QDialog::reject);

			if (dialog.exec() != QDialog::Accepted)
			{
				curveItem->setPen(originalPen);
				curveItem->setTransformOriginPoint(originalOrigin);
				curveItem->setRotation(originalRotation);
			}

			event->accept();
			return;
		}

		if (auto* rectangle = qgraphicsitem_cast<QGraphicsRectItem*>(item))
		{
			// Eðer týklanan dikdörtgen bir Pin ise sadece renk ve dolgu penceresini aç
			if (rectangle->data(0).toString() == "Pin")
			{
				const QPen originalPen = rectangle->pen();
				const QBrush originalBrush = rectangle->brush();

				QDialog dialog;
				dialog.setWindowTitle("Pin Properties");

				QFormLayout* formLayout = new QFormLayout(&dialog);

				QColor selectedColor = originalPen.color();
				QToolButton* colorPicker = new QToolButton();
				colorPicker->setFixedSize(50, 25);

				auto updateColorBtn = [&]()
					{
						colorPicker->setStyleSheet(QString("background-color: %1; border: 1px solid gray;").arg(selectedColor.name()));
					};
				updateColorBtn();

				bool isFilled = (originalBrush.style() != Qt::NoBrush && originalBrush.color().alpha() > 0);
				QCheckBox* fillCheck = new QCheckBox("Fill Pin");
				fillCheck->setChecked(isFilled);

				auto applyPreview = [&]()
					{
						QPen pen = originalPen;
						pen.setColor(selectedColor);
						rectangle->setPen(pen);

						if (fillCheck->isChecked())
							rectangle->setBrush(QBrush(selectedColor));
						else
							rectangle->setBrush(Qt::NoBrush);
					};

				formLayout->addRow("Color", colorPicker);
				formLayout->addRow("Fill", fillCheck);

				connect(fillCheck, &QCheckBox::toggled, &dialog, [&](bool) { applyPreview(); });

				connect(colorPicker, &QToolButton::clicked, &dialog, [&]()
					{
						QColor previousColor = selectedColor;
						QColorDialog colorDialog(selectedColor, &dialog);
						colorDialog.setWindowTitle("Select Pin Color");

						connect(&colorDialog, &QColorDialog::currentColorChanged, &colorDialog, [&](const QColor& color)
							{
								if (color.isValid())
								{
									selectedColor = color;
									updateColorBtn();
									applyPreview();
								}
							});

						if (colorDialog.exec() != QDialog::Accepted)
						{
							selectedColor = previousColor;
							updateColorBtn();
							applyPreview();
						}
					});

				QPushButton* okButton = new QPushButton("OK");
				QPushButton* cancelButton = new QPushButton("Cancel");
				formLayout->addRow(cancelButton, okButton);

				connect(okButton, &QPushButton::clicked, &dialog, &QDialog::accept);
				connect(cancelButton, &QPushButton::clicked, &dialog, &QDialog::reject);

				if (dialog.exec() != QDialog::Accepted)
				{
					rectangle->setPen(originalPen);
					rectangle->setBrush(originalBrush);
				}

				event->accept();
				return;
			}

			// --- Normal Rectangle Properties ---
			const QRectF originalRect = rectangle->rect();
			const QPen originalPen = rectangle->pen();
			const QBrush originalBrush = rectangle->brush();
			const qreal originalRotation = rectangle->rotation();
			const QPointF originalOrigin = rectangle->transformOriginPoint();

			rectangle->setTransformOriginPoint(originalRect.center());

			QDialog dialog;
			dialog.setWindowTitle("Rectangle Properties");

			QFormLayout* formLayout = new QFormLayout(&dialog);

			QComboBox* joinStyleInput = new QComboBox();
			joinStyleInput->addItem("Bevel Join", int(Qt::BevelJoin));
			joinStyleInput->addItem("Miter Join", int(Qt::MiterJoin));
			joinStyleInput->addItem("Round Join", int(Qt::RoundJoin));
			joinStyleInput->setCurrentIndex(joinStyleInput->findData(int(originalPen.joinStyle())));

			QDoubleSpinBox* strokeWidthInput = new QDoubleSpinBox();
			strokeWidthInput->setRange(0.1, 100);
			strokeWidthInput->setDecimals(2);
			strokeWidthInput->setValue(originalPen.widthF());

			QColor selectedStrokeColor = originalPen.color();
			QToolButton* strokeColorPicker = new QToolButton();
			strokeColorPicker->setFixedSize(50, 25);

			auto updateStrokeColorBtn = [&]()
				{
					strokeColorPicker->setStyleSheet(QString("background-color: %1; border: 1px solid gray;").arg(selectedStrokeColor.name()));
				};
			updateStrokeColorBtn();

			QComboBox* strokeTypeInput = new QComboBox();
			strokeTypeInput->addItem("Solid Line", int(Qt::SolidLine));
			strokeTypeInput->addItem("Dash Line", int(Qt::DashLine));
			strokeTypeInput->addItem("Dot Line", int(Qt::DotLine));
			strokeTypeInput->addItem("Dash Dot Line", int(Qt::DashDotLine));
			strokeTypeInput->addItem("Dash Dot Dot Line", int(Qt::DashDotDotLine));
			strokeTypeInput->addItem("Custom Dash Line", int(Qt::CustomDashLine));
			strokeTypeInput->setCurrentIndex(strokeTypeInput->findData(int(originalPen.style())));

			QDoubleSpinBox* dashOffsetInput = new QDoubleSpinBox();
			dashOffsetInput->setRange(-1000, 1000);
			dashOffsetInput->setDecimals(2);
			dashOffsetInput->setValue(originalPen.dashOffset());

			QLineEdit* dashPatternInput = new QLineEdit();
			dashPatternInput->setPlaceholderText("4, 2, 1, 2");
			QStringList patternValues;
			if (originalPen.style() == Qt::CustomDashLine)
			{
				for (qreal value : originalPen.dashPattern())
					patternValues << QString::number(value);
			}
			dashPatternInput->setText(patternValues.isEmpty() ? "4, 2" : patternValues.join(", "));

			bool hasFill = (originalBrush.style() != Qt::NoBrush && originalBrush.color().alpha() > 0);
			QColor selectedBgColor = hasFill ? originalBrush.color() : QColor(Qt::white);
			selectedBgColor.setAlpha(255);

			QCheckBox* fillEnabledCheck = new QCheckBox("Enable Fill");
			fillEnabledCheck->setChecked(hasFill);

			QToolButton* bgColorPicker = new QToolButton();
			bgColorPicker->setFixedSize(50, 25);
			bgColorPicker->setEnabled(hasFill);

			auto updateBgColorBtn = [&]()
				{
					if (!fillEnabledCheck->isChecked())
					{
						bgColorPicker->setText("None");
						bgColorPicker->setStyleSheet("background-color: transparent; border: 1px dashed gray; color: gray;");
					}
					else
					{
						bgColorPicker->setText("");
						bgColorPicker->setStyleSheet(QString("background-color: %1; border: 1px solid gray;").arg(selectedBgColor.name()));
					}
				};
			updateBgColorBtn();

			QDoubleSpinBox* rotationInput = new QDoubleSpinBox();
			rotationInput->setRange(-360, 360);
			rotationInput->setDecimals(2);
			rotationInput->setValue(originalRotation);

			QDoubleSpinBox* widthInput = new QDoubleSpinBox();
			widthInput->setRange(1, 10000);
			widthInput->setDecimals(2);
			widthInput->setValue(originalRect.width());

			QDoubleSpinBox* heightInput = new QDoubleSpinBox();
			heightInput->setRange(1, 10000);
			heightInput->setDecimals(2);
			heightInput->setValue(originalRect.height());

			auto selectedPenStyle = [&]() -> Qt::PenStyle
				{
					return static_cast<Qt::PenStyle>(strokeTypeInput->currentData().toInt());
				};

			auto updateDashInputs = [&]()
				{
					Qt::PenStyle style = selectedPenStyle();
					dashOffsetInput->setEnabled(style != Qt::SolidLine);
					dashPatternInput->setEnabled(style == Qt::CustomDashLine);
				};

			auto parseDashPattern = [&](QList<qreal>& output) -> bool
				{
					output.clear();
					QStringList values = dashPatternInput->text().split(',', Qt::KeepEmptyParts);

					if (values.size() < 2 || values.size() % 2 != 0)
						return false;

					for (const QString& value : values)
					{
						bool valid = false;
						qreal number = value.trimmed().toDouble(&valid);

						if (!valid || !std::isfinite(number) || number <= 0)
							return false;

						output.append(number);
					}
					return true;
				};

			auto applyPreview = [&]()
				{
					QRectF newRect(originalRect.topLeft(), QSizeF(widthInput->value(), heightInput->value()));
					rectangle->setRect(newRect);
					rectangle->setTransformOriginPoint(newRect.center());
					rectangle->setRotation(rotationInput->value());

					QPen pen = originalPen;
					pen.setColor(selectedStrokeColor);
					pen.setWidthF(strokeWidthInput->value());
					pen.setJoinStyle(static_cast<Qt::PenJoinStyle>(joinStyleInput->currentData().toInt()));

					Qt::PenStyle style = selectedPenStyle();
					if (style == Qt::CustomDashLine)
					{
						QList<qreal> customPattern;
						if (!parseDashPattern(customPattern))
						{
							QPen currentPen = rectangle->pen();
							currentPen.setColor(selectedStrokeColor);
							currentPen.setWidthF(strokeWidthInput->value());
							currentPen.setJoinStyle(pen.joinStyle());
							rectangle->setPen(currentPen);
						}
						else
						{
							pen.setDashPattern(customPattern);
							pen.setDashOffset(dashOffsetInput->value());
							rectangle->setPen(pen);
						}
					}
					else
					{
						pen.setStyle(style);
						if (style != Qt::SolidLine && dashOffsetInput->value() != 0)
						{
							pen.setDashOffset(dashOffsetInput->value());
						}
						rectangle->setPen(pen);
					}

					if (!fillEnabledCheck->isChecked())
					{
						rectangle->setBrush(Qt::NoBrush);
					}
					else
					{
						rectangle->setBrush(QBrush(selectedBgColor));
					}
				};

			formLayout->addRow("Joint Type", joinStyleInput);
			formLayout->addRow("Stroke Width", strokeWidthInput);
			formLayout->addRow("Stroke Color", strokeColorPicker);
			formLayout->addRow("Stroke Type", strokeTypeInput);
			formLayout->addRow("Dashed Offset", dashOffsetInput);
			formLayout->addRow("Dash Pattern", dashPatternInput);

			QHBoxLayout* bgLayout = new QHBoxLayout();
			bgLayout->setContentsMargins(0, 0, 0, 0);
			bgLayout->addWidget(fillEnabledCheck);
			bgLayout->addWidget(bgColorPicker);
			bgLayout->addStretch();
			formLayout->addRow("Background Color", bgLayout);

			formLayout->addRow("Rotation", rotationInput);
			formLayout->addRow("Width", widthInput);
			formLayout->addRow("Height", heightInput);

			connect(joinStyleInput, &QComboBox::currentIndexChanged, &dialog, [&](int) { applyPreview(); });
			connect(strokeWidthInput, &QDoubleSpinBox::valueChanged, &dialog, [&](double) { applyPreview(); });
			connect(dashOffsetInput, &QDoubleSpinBox::valueChanged, &dialog, [&](double) { applyPreview(); });
			connect(dashPatternInput, &QLineEdit::textChanged, &dialog, [&](const QString&) { applyPreview(); });
			connect(rotationInput, &QDoubleSpinBox::valueChanged, &dialog, [&](double) { applyPreview(); });
			connect(widthInput, &QDoubleSpinBox::valueChanged, &dialog, [&](double) { applyPreview(); });
			connect(heightInput, &QDoubleSpinBox::valueChanged, &dialog, [&](double) { applyPreview(); });

			connect(strokeTypeInput, &QComboBox::currentIndexChanged, &dialog, [&](int)
				{
					updateDashInputs();
					applyPreview();
				});

			connect(fillEnabledCheck, &QCheckBox::toggled, &dialog, [&](bool checked)
				{
					bgColorPicker->setEnabled(checked);
					updateBgColorBtn();
					applyPreview();
				});

			connect(strokeColorPicker, &QToolButton::clicked, &dialog, [&]()
				{
					QColor previousColor = selectedStrokeColor;
					QColorDialog colorDialog(selectedStrokeColor, &dialog);
					colorDialog.setWindowTitle("Select Stroke Color");

					connect(&colorDialog, &QColorDialog::currentColorChanged, &colorDialog, [&](const QColor& color)
						{
							if (color.isValid())
							{
								selectedStrokeColor = color;
								updateStrokeColorBtn();
								applyPreview();
							}
						});

					if (colorDialog.exec() != QDialog::Accepted)
					{
						selectedStrokeColor = previousColor;
						updateStrokeColorBtn();
						applyPreview();
					}
				});

			connect(bgColorPicker, &QToolButton::clicked, &dialog, [&]()
				{
					QColor previousColor = selectedBgColor;
					QColorDialog colorDialog(selectedBgColor, &dialog);
					colorDialog.setWindowTitle("Select Background Color");

					connect(&colorDialog, &QColorDialog::currentColorChanged, &colorDialog, [&](const QColor& color)
						{
							if (color.isValid())
							{
								selectedBgColor = color;
								updateBgColorBtn();
								applyPreview();
							}
						});

					if (colorDialog.exec() != QDialog::Accepted)
					{
						selectedBgColor = previousColor;
						updateBgColorBtn();
						applyPreview();
					}
				});

			updateDashInputs();

			QPushButton* okButton = new QPushButton("OK");
			QPushButton* cancelButton = new QPushButton("Cancel");
			formLayout->addRow(cancelButton, okButton);

			connect(okButton, &QPushButton::clicked, &dialog, [&]()
				{
					if (selectedPenStyle() == Qt::CustomDashLine)
					{
						QList<qreal> pattern;
						if (!parseDashPattern(pattern))
						{
							QMessageBox::warning(
								&dialog,
								"Invalid Pattern",
								"Enter positive dash and gap pairs (e.g. 4, 2, 1, 2)."
							);
							return;
						}
					}

					applyPreview();
					dialog.accept();
				});

			connect(cancelButton, &QPushButton::clicked, &dialog, &QDialog::reject);

			if (dialog.exec() != QDialog::Accepted)
			{
				rectangle->setRect(originalRect);
				rectangle->setPen(originalPen);
				rectangle->setBrush(originalBrush);
				rectangle->setTransformOriginPoint(originalOrigin);
				rectangle->setRotation(originalRotation);
			}

			event->accept();
			return;
		}

		if (auto* triangle = qgraphicsitem_cast<QGraphicsPolygonItem*>(item))
		{
			const QPolygonF originalPolygon = triangle->polygon();
			const QRectF originalBounds = originalPolygon.boundingRect();
			const QPen originalPen = triangle->pen();
			const QBrush originalBrush = triangle->brush();
			const qreal originalRotation = triangle->rotation();
			const QPointF originalOrigin = triangle->transformOriginPoint();

			const qreal originalRadius = triangle->data(0).isValid() ? triangle->data(0).toReal() : 0.0;

			QPolygonF basePolygon = originalPolygon;
			if (triangle->data(1).isValid())
			{
				basePolygon = triangle->data(1).value<QPolygonF>();
			}
			const QRectF baseBounds = basePolygon.boundingRect();

			triangle->setTransformOriginPoint(originalBounds.center());

			QDialog dialog;
			dialog.setWindowTitle("Triangle Properties");

			QFormLayout* formLayout = new QFormLayout(&dialog);

			QComboBox* joinStyleInput = new QComboBox();
			joinStyleInput->addItem("Bevel Join", int(Qt::BevelJoin));
			joinStyleInput->addItem("Miter Join", int(Qt::MiterJoin));
			joinStyleInput->addItem("Round Join", int(Qt::RoundJoin));
			joinStyleInput->setCurrentIndex(joinStyleInput->findData(int(originalPen.joinStyle())));

			QDoubleSpinBox* strokeWidthInput = new QDoubleSpinBox();
			strokeWidthInput->setRange(0.1, 100);
			strokeWidthInput->setDecimals(2);
			strokeWidthInput->setValue(originalPen.widthF());

			QDoubleSpinBox* strokeRadiusInput = new QDoubleSpinBox();
			strokeRadiusInput->setRange(0, 500);
			strokeRadiusInput->setDecimals(2);
			strokeRadiusInput->setValue(originalRadius);

			QColor selectedStrokeColor = originalPen.color();
			QToolButton* strokeColorPicker = new QToolButton();
			strokeColorPicker->setFixedSize(50, 25);

			auto updateStrokeColorBtn = [&]()
				{
					strokeColorPicker->setStyleSheet(QString("background-color: %1; border: 1px solid gray;").arg(selectedStrokeColor.name()));
				};
			updateStrokeColorBtn();

			QComboBox* strokeTypeInput = new QComboBox();
			strokeTypeInput->addItem("Solid Line", int(Qt::SolidLine));
			strokeTypeInput->addItem("Dash Line", int(Qt::DashLine));
			strokeTypeInput->addItem("Dot Line", int(Qt::DotLine));
			strokeTypeInput->addItem("Dash Dot Line", int(Qt::DashDotLine));
			strokeTypeInput->addItem("Dash Dot Dot Line", int(Qt::DashDotDotLine));
			strokeTypeInput->addItem("Custom Dash Line", int(Qt::CustomDashLine));
			strokeTypeInput->setCurrentIndex(strokeTypeInput->findData(int(originalPen.style())));

			QDoubleSpinBox* dashOffsetInput = new QDoubleSpinBox();
			dashOffsetInput->setRange(-1000, 1000);
			dashOffsetInput->setDecimals(2);
			dashOffsetInput->setValue(originalPen.dashOffset());

			QLineEdit* dashPatternInput = new QLineEdit();
			dashPatternInput->setPlaceholderText("4, 2, 1, 2");
			QStringList patternValues;
			if (originalPen.style() == Qt::CustomDashLine)
			{
				for (qreal value : originalPen.dashPattern())
					patternValues << QString::number(value);
			}
			dashPatternInput->setText(patternValues.isEmpty() ? "4, 2" : patternValues.join(", "));

			bool hasFill = (originalBrush.style() != Qt::NoBrush && originalBrush.color().alpha() > 0);
			QColor selectedBgColor = hasFill ? originalBrush.color() : QColor(Qt::white);
			selectedBgColor.setAlpha(255);

			QCheckBox* fillEnabledCheck = new QCheckBox("Enable Fill");
			fillEnabledCheck->setChecked(hasFill);

			QToolButton* bgColorPicker = new QToolButton();
			bgColorPicker->setFixedSize(50, 25);
			bgColorPicker->setEnabled(hasFill);

			auto updateBgColorBtn = [&]()
				{
					if (!fillEnabledCheck->isChecked())
					{
						bgColorPicker->setText("None");
						bgColorPicker->setStyleSheet("background-color: transparent; border: 1px dashed gray; color: gray;");
					}
					else
					{
						bgColorPicker->setText("");
						bgColorPicker->setStyleSheet(QString("background-color: %1; border: 1px solid gray;").arg(selectedBgColor.name()));
					}
				};
			updateBgColorBtn();

			QDoubleSpinBox* rotationInput = new QDoubleSpinBox();
			rotationInput->setRange(-360, 360);
			rotationInput->setDecimals(2);
			rotationInput->setValue(originalRotation);

			QDoubleSpinBox* widthInput = new QDoubleSpinBox();
			widthInput->setRange(1, 10000);
			widthInput->setDecimals(2);
			widthInput->setValue(baseBounds.width() > 0 ? baseBounds.width() : 1.0);

			QDoubleSpinBox* heightInput = new QDoubleSpinBox();
			heightInput->setRange(1, 10000);
			heightInput->setDecimals(2);
			heightInput->setValue(baseBounds.height() > 0 ? baseBounds.height() : 1.0);

			auto selectedPenStyle = [&]() -> Qt::PenStyle
				{
					return static_cast<Qt::PenStyle>(strokeTypeInput->currentData().toInt());
				};

			auto updateDashInputs = [&]()
				{
					Qt::PenStyle style = selectedPenStyle();
					dashOffsetInput->setEnabled(style != Qt::SolidLine);
					dashPatternInput->setEnabled(style == Qt::CustomDashLine);
				};

			auto parseDashPattern = [&](QList<qreal>& output) -> bool
				{
					output.clear();
					QStringList values = dashPatternInput->text().split(',', Qt::KeepEmptyParts);

					if (values.size() < 2 || values.size() % 2 != 0)
						return false;

					for (const QString& value : values)
					{
						bool valid = false;
						qreal number = value.trimmed().toDouble(&valid);

						if (!valid || !std::isfinite(number) || number <= 0)
							return false;

						output.append(number);
					}
					return true;
				};

			auto createRoundedPolygon = [](const QPolygonF& poly, qreal radius) -> QPolygonF
				{
					if (radius <= 0.0 || poly.size() < 3)
						return poly;

					QPainterPath path;
					const int count = poly.size();

					for (int i = 0; i < count; ++i)
					{
						QPointF prev = poly[(i - 1 + count) % count];
						QPointF curr = poly[i];
						QPointF next = poly[(i + 1) % count];

						QLineF line1(curr, prev);
						QLineF line2(curr, next);

						qreal maxR = qMin(line1.length(), line2.length()) * 0.45;
						qreal r = qMin(radius, maxR);

						QPointF startPt = curr + (prev - curr) * (r / line1.length());
						QPointF endPt = curr + (next - curr) * (r / line2.length());

						if (i == 0)
							path.moveTo(startPt);
						else
							path.lineTo(startPt);

						path.quadTo(curr, endPt);
					}

					path.closeSubpath();
					return path.toFillPolygon();
				};

			auto applyPreview = [&]()
				{
					QPolygonF scaledPoly;
					qreal scaleX = (baseBounds.width() > 0) ? (widthInput->value() / baseBounds.width()) : 1.0;
					qreal scaleY = (baseBounds.height() > 0) ? (heightInput->value() / baseBounds.height()) : 1.0;

					for (const QPointF& pt : basePolygon)
					{
						qreal newX = baseBounds.left() + (pt.x() - baseBounds.left()) * scaleX;
						qreal newY = baseBounds.top() + (pt.y() - baseBounds.top()) * scaleY;
						scaledPoly << QPointF(newX, newY);
					}

					QPolygonF finalPoly = createRoundedPolygon(scaledPoly, strokeRadiusInput->value());
					triangle->setPolygon(finalPoly);
					triangle->setTransformOriginPoint(finalPoly.boundingRect().center());
					triangle->setRotation(rotationInput->value());

					triangle->setData(0, strokeRadiusInput->value());
					triangle->setData(1, QVariant::fromValue(scaledPoly));

					QPen pen = originalPen;
					pen.setColor(selectedStrokeColor);
					pen.setWidthF(strokeWidthInput->value());
					pen.setJoinStyle(static_cast<Qt::PenJoinStyle>(joinStyleInput->currentData().toInt()));

					Qt::PenStyle style = selectedPenStyle();
					if (style == Qt::CustomDashLine)
					{
						QList<qreal> customPattern;
						if (!parseDashPattern(customPattern))
						{
							QPen currentPen = triangle->pen();
							currentPen.setColor(selectedStrokeColor);
							currentPen.setWidthF(strokeWidthInput->value());
							currentPen.setJoinStyle(pen.joinStyle());
							triangle->setPen(currentPen);
						}
						else
						{
							pen.setDashPattern(customPattern);
							pen.setDashOffset(dashOffsetInput->value());
							triangle->setPen(pen);
						}
					}
					else
					{
						pen.setStyle(style);
						if (style != Qt::SolidLine && dashOffsetInput->value() != 0)
						{
							pen.setDashOffset(dashOffsetInput->value());
						}
						triangle->setPen(pen);
					}

					if (!fillEnabledCheck->isChecked())
					{
						triangle->setBrush(Qt::NoBrush);
					}
					else
					{
						triangle->setBrush(QBrush(selectedBgColor));
					}
				};

			formLayout->addRow("Joint Type", joinStyleInput);
			formLayout->addRow("Stroke Width", strokeWidthInput);
			formLayout->addRow("Stroke Radius", strokeRadiusInput);
			formLayout->addRow("Stroke Color", strokeColorPicker);
			formLayout->addRow("Stroke Type", strokeTypeInput);
			formLayout->addRow("Dashed Offset", dashOffsetInput);
			formLayout->addRow("Dash Pattern", dashPatternInput);

			QHBoxLayout* bgLayout = new QHBoxLayout();
			bgLayout->setContentsMargins(0, 0, 0, 0);
			bgLayout->addWidget(fillEnabledCheck);
			bgLayout->addWidget(bgColorPicker);
			bgLayout->addStretch();
			formLayout->addRow("Background Color", bgLayout);

			formLayout->addRow("Rotation", rotationInput);
			formLayout->addRow("Width", widthInput);
			formLayout->addRow("Height", heightInput);

			connect(joinStyleInput, &QComboBox::currentIndexChanged, &dialog, [&](int) { applyPreview(); });
			connect(strokeWidthInput, &QDoubleSpinBox::valueChanged, &dialog, [&](double) { applyPreview(); });
			connect(strokeRadiusInput, &QDoubleSpinBox::valueChanged, &dialog, [&](double) { applyPreview(); });
			connect(dashOffsetInput, &QDoubleSpinBox::valueChanged, &dialog, [&](double) { applyPreview(); });
			connect(dashPatternInput, &QLineEdit::textChanged, &dialog, [&](const QString&) { applyPreview(); });
			connect(rotationInput, &QDoubleSpinBox::valueChanged, &dialog, [&](double) { applyPreview(); });
			connect(widthInput, &QDoubleSpinBox::valueChanged, &dialog, [&](double) { applyPreview(); });
			connect(heightInput, &QDoubleSpinBox::valueChanged, &dialog, [&](double) { applyPreview(); });

			connect(strokeTypeInput, &QComboBox::currentIndexChanged, &dialog, [&](int)
				{
					updateDashInputs();
					applyPreview();
				});

			connect(fillEnabledCheck, &QCheckBox::toggled, &dialog, [&](bool checked)
				{
					bgColorPicker->setEnabled(checked);
					updateBgColorBtn();
					applyPreview();
				});

			connect(strokeColorPicker, &QToolButton::clicked, &dialog, [&]()
				{
					QColor previousColor = selectedStrokeColor;
					QColorDialog colorDialog(selectedStrokeColor, &dialog);
					colorDialog.setWindowTitle("Select Stroke Color");

					connect(&colorDialog, &QColorDialog::currentColorChanged, &colorDialog, [&](const QColor& color)
						{
							if (color.isValid())
							{
								selectedStrokeColor = color;
								updateStrokeColorBtn();
								applyPreview();
							}
						});

					if (colorDialog.exec() != QDialog::Accepted)
					{
						selectedStrokeColor = previousColor;
						updateStrokeColorBtn();
						applyPreview();
					}
				});

			connect(bgColorPicker, &QToolButton::clicked, &dialog, [&]()
				{
					QColor previousColor = selectedBgColor;
					QColorDialog colorDialog(selectedBgColor, &dialog);
					colorDialog.setWindowTitle("Select Background Color");

					connect(&colorDialog, &QColorDialog::currentColorChanged, &colorDialog, [&](const QColor& color)
						{
							if (color.isValid())
							{
								selectedBgColor = color;
								updateBgColorBtn();
								applyPreview();
							}
						});

					if (colorDialog.exec() != QDialog::Accepted)
					{
						selectedBgColor = previousColor;
						updateBgColorBtn();
						applyPreview();
					}
				});

			updateDashInputs();

			QPushButton* okButton = new QPushButton("OK");
			QPushButton* cancelButton = new QPushButton("Cancel");
			formLayout->addRow(cancelButton, okButton);

			connect(okButton, &QPushButton::clicked, &dialog, [&]()
				{
					if (selectedPenStyle() == Qt::CustomDashLine)
					{
						QList<qreal> pattern;
						if (!parseDashPattern(pattern))
						{
							QMessageBox::warning(
								&dialog,
								"Invalid Pattern",
								"Enter positive dash and gap pairs (e.g. 4, 2, 1, 2)."
							);
							return;
						}
					}

					applyPreview();
					dialog.accept();
				});

			connect(cancelButton, &QPushButton::clicked, &dialog, &QDialog::reject);

			if (dialog.exec() != QDialog::Accepted)
			{
				triangle->setPolygon(originalPolygon);
				triangle->setPen(originalPen);
				triangle->setBrush(originalBrush);
				triangle->setTransformOriginPoint(originalOrigin);
				triangle->setRotation(originalRotation);
				triangle->setData(0, originalRadius);
				triangle->setData(1, QVariant::fromValue(basePolygon));
			}

			event->accept();
			return;
		}

		if (auto* ellipse = qgraphicsitem_cast<QGraphicsEllipseItem*>(item))
		{
			const QRectF originalRect = ellipse->rect();
			const QPen originalPen = ellipse->pen();
			const QBrush originalBrush = ellipse->brush();
			const qreal originalRotation = ellipse->rotation();
			const QPointF originalOrigin = ellipse->transformOriginPoint();
			const int originalStartAngle = ellipse->startAngle();
			const int originalSpanAngle = ellipse->spanAngle();

			ellipse->setTransformOriginPoint(originalRect.center());

			QDialog dialog;
			dialog.setWindowTitle("Ellipse Properties");

			QFormLayout* formLayout = new QFormLayout(&dialog);

			QDoubleSpinBox* strokeWidthInput = new QDoubleSpinBox();
			strokeWidthInput->setRange(0.1, 100);
			strokeWidthInput->setDecimals(2);
			strokeWidthInput->setValue(originalPen.widthF());

			QColor selectedStrokeColor = originalPen.color();
			QToolButton* strokeColorPicker = new QToolButton();
			strokeColorPicker->setFixedSize(50, 25);

			auto updateStrokeColorBtn = [&]()
				{
					strokeColorPicker->setStyleSheet(QString("background-color: %1; border: 1px solid gray;").arg(selectedStrokeColor.name()));
				};
			updateStrokeColorBtn();

			QComboBox* strokeTypeInput = new QComboBox();
			strokeTypeInput->addItem("Solid Line", int(Qt::SolidLine));
			strokeTypeInput->addItem("Dash Line", int(Qt::DashLine));
			strokeTypeInput->addItem("Dot Line", int(Qt::DotLine));
			strokeTypeInput->addItem("Dash Dot Line", int(Qt::DashDotLine));
			strokeTypeInput->addItem("Dash Dot Dot Line", int(Qt::DashDotDotLine));
			strokeTypeInput->addItem("Custom Dash Line", int(Qt::CustomDashLine));
			strokeTypeInput->setCurrentIndex(strokeTypeInput->findData(int(originalPen.style())));

			QDoubleSpinBox* dashOffsetInput = new QDoubleSpinBox();
			dashOffsetInput->setRange(-1000, 1000);
			dashOffsetInput->setDecimals(2);
			dashOffsetInput->setValue(originalPen.dashOffset());

			QLineEdit* dashPatternInput = new QLineEdit();
			dashPatternInput->setPlaceholderText("4, 2, 1, 2");
			QStringList patternValues;
			if (originalPen.style() == Qt::CustomDashLine)
			{
				for (qreal value : originalPen.dashPattern())
					patternValues << QString::number(value);
			}
			dashPatternInput->setText(patternValues.isEmpty() ? "4, 2" : patternValues.join(", "));

			bool hasFill = (originalBrush.style() != Qt::NoBrush && originalBrush.color().alpha() > 0);
			QColor selectedBgColor = hasFill ? originalBrush.color() : QColor(Qt::white);
			selectedBgColor.setAlpha(255);

			QCheckBox* fillEnabledCheck = new QCheckBox("Enable Fill");
			fillEnabledCheck->setChecked(hasFill);

			QToolButton* bgColorPicker = new QToolButton();
			bgColorPicker->setFixedSize(50, 25);
			bgColorPicker->setEnabled(hasFill);

			auto updateBgColorBtn = [&]()
				{
					if (!fillEnabledCheck->isChecked())
					{
						bgColorPicker->setText("None");
						bgColorPicker->setStyleSheet("background-color: transparent; border: 1px dashed gray; color: gray;");
					}
					else
					{
						bgColorPicker->setText("");
						bgColorPicker->setStyleSheet(QString("background-color: %1; border: 1px solid gray;").arg(selectedBgColor.name()));
					}
				};
			updateBgColorBtn();

			QDoubleSpinBox* rotationInput = new QDoubleSpinBox();
			rotationInput->setRange(-360, 360);
			rotationInput->setDecimals(2);
			rotationInput->setValue(originalRotation);

			QDoubleSpinBox* widthInput = new QDoubleSpinBox();
			widthInput->setRange(1, 10000);
			widthInput->setDecimals(2);
			widthInput->setValue(originalRect.width());

			QDoubleSpinBox* heightInput = new QDoubleSpinBox();
			heightInput->setRange(1, 10000);
			heightInput->setDecimals(2);
			heightInput->setValue(originalRect.height());

			QDoubleSpinBox* startAngleInput = new QDoubleSpinBox();
			startAngleInput->setRange(-360, 360);
			startAngleInput->setDecimals(1);
			startAngleInput->setValue(originalStartAngle / 16.0);

			QDoubleSpinBox* spanAngleInput = new QDoubleSpinBox();
			spanAngleInput->setRange(-360, 360);
			spanAngleInput->setDecimals(1);
			spanAngleInput->setValue(originalSpanAngle / 16.0);

			auto selectedPenStyle = [&]() -> Qt::PenStyle
				{
					return static_cast<Qt::PenStyle>(strokeTypeInput->currentData().toInt());
				};

			auto updateDashInputs = [&]()
				{
					Qt::PenStyle style = selectedPenStyle();
					dashOffsetInput->setEnabled(style != Qt::SolidLine);
					dashPatternInput->setEnabled(style == Qt::CustomDashLine);
				};

			auto parseDashPattern = [&](QList<qreal>& output) -> bool
				{
					output.clear();
					QStringList values = dashPatternInput->text().split(',', Qt::KeepEmptyParts);

					if (values.size() < 2 || values.size() % 2 != 0)
						return false;

					for (const QString& value : values)
					{
						bool valid = false;
						qreal number = value.trimmed().toDouble(&valid);

						if (!valid || !std::isfinite(number) || number <= 0)
							return false;

						output.append(number);
					}
					return true;
				};

			auto applyPreview = [&]()
				{
					QRectF newRect(originalRect.topLeft(), QSizeF(widthInput->value(), heightInput->value()));
					ellipse->setRect(newRect);
					ellipse->setTransformOriginPoint(newRect.center());
					ellipse->setRotation(rotationInput->value());
					ellipse->setStartAngle(qRound(startAngleInput->value() * 16.0));
					ellipse->setSpanAngle(qRound(spanAngleInput->value() * 16.0));

					QPen pen = originalPen;
					pen.setColor(selectedStrokeColor);
					pen.setWidthF(strokeWidthInput->value());

					Qt::PenStyle style = selectedPenStyle();
					if (style == Qt::CustomDashLine)
					{
						QList<qreal> customPattern;
						if (!parseDashPattern(customPattern))
						{
							QPen currentPen = ellipse->pen();
							currentPen.setColor(selectedStrokeColor);
							currentPen.setWidthF(strokeWidthInput->value());
							ellipse->setPen(currentPen);
						}
						else
						{
							pen.setDashPattern(customPattern);
							pen.setDashOffset(dashOffsetInput->value());
							ellipse->setPen(pen);
						}
					}
					else
					{
						pen.setStyle(style);
						if (style != Qt::SolidLine && dashOffsetInput->value() != 0)
						{
							pen.setDashOffset(dashOffsetInput->value());
						}
						ellipse->setPen(pen);
					}

					if (!fillEnabledCheck->isChecked())
					{
						ellipse->setBrush(Qt::NoBrush);
					}
					else
					{
						ellipse->setBrush(QBrush(selectedBgColor));
					}
				};

			formLayout->addRow("Stroke Width", strokeWidthInput);
			formLayout->addRow("Stroke Color", strokeColorPicker);
			formLayout->addRow("Stroke Type", strokeTypeInput);
			formLayout->addRow("Dashed Offset", dashOffsetInput);
			formLayout->addRow("Dash Pattern", dashPatternInput);

			QHBoxLayout* bgLayout = new QHBoxLayout();
			bgLayout->setContentsMargins(0, 0, 0, 0);
			bgLayout->addWidget(fillEnabledCheck);
			bgLayout->addWidget(bgColorPicker);
			bgLayout->addStretch();
			formLayout->addRow("Background Color", bgLayout);

			formLayout->addRow("Rotation", rotationInput);
			formLayout->addRow("Width", widthInput);
			formLayout->addRow("Height", heightInput);
			formLayout->addRow("Start Angle", startAngleInput);
			formLayout->addRow("Span Angle", spanAngleInput);

			connect(strokeWidthInput, &QDoubleSpinBox::valueChanged, &dialog, [&](double) { applyPreview(); });
			connect(dashOffsetInput, &QDoubleSpinBox::valueChanged, &dialog, [&](double) { applyPreview(); });
			connect(dashPatternInput, &QLineEdit::textChanged, &dialog, [&](const QString&) { applyPreview(); });
			connect(rotationInput, &QDoubleSpinBox::valueChanged, &dialog, [&](double) { applyPreview(); });
			connect(widthInput, &QDoubleSpinBox::valueChanged, &dialog, [&](double) { applyPreview(); });
			connect(heightInput, &QDoubleSpinBox::valueChanged, &dialog, [&](double) { applyPreview(); });
			connect(startAngleInput, &QDoubleSpinBox::valueChanged, &dialog, [&](double) { applyPreview(); });
			connect(spanAngleInput, &QDoubleSpinBox::valueChanged, &dialog, [&](double) { applyPreview(); });

			connect(strokeTypeInput, &QComboBox::currentIndexChanged, &dialog, [&](int)
				{
					updateDashInputs();
					applyPreview();
				});

			connect(fillEnabledCheck, &QCheckBox::toggled, &dialog, [&](bool checked)
				{
					bgColorPicker->setEnabled(checked);
					updateBgColorBtn();
					applyPreview();
				});

			connect(strokeColorPicker, &QToolButton::clicked, &dialog, [&]()
				{
					QColor previousColor = selectedStrokeColor;
					QColorDialog colorDialog(selectedStrokeColor, &dialog);
					colorDialog.setWindowTitle("Select Stroke Color");

					connect(&colorDialog, &QColorDialog::currentColorChanged, &colorDialog, [&](const QColor& color)
						{
							if (color.isValid())
							{
								selectedStrokeColor = color;
								updateStrokeColorBtn();
								applyPreview();
							}
						});

					if (colorDialog.exec() != QDialog::Accepted)
					{
						selectedStrokeColor = previousColor;
						updateStrokeColorBtn();
						applyPreview();
					}
				});

			connect(bgColorPicker, &QToolButton::clicked, &dialog, [&]()
				{
					QColor previousColor = selectedBgColor;
					QColorDialog colorDialog(selectedBgColor, &dialog);
					colorDialog.setWindowTitle("Select Background Color");

					connect(&colorDialog, &QColorDialog::currentColorChanged, &colorDialog, [&](const QColor& color)
						{
							if (color.isValid())
							{
								selectedBgColor = color;
								updateBgColorBtn();
								applyPreview();
							}
						});

					if (colorDialog.exec() != QDialog::Accepted)
					{
						selectedBgColor = previousColor;
						updateBgColorBtn();
						applyPreview();
					}
				});

			updateDashInputs();

			QPushButton* okButton = new QPushButton("OK");
			QPushButton* cancelButton = new QPushButton("Cancel");
			formLayout->addRow(cancelButton, okButton);

			connect(okButton, &QPushButton::clicked, &dialog, [&]()
				{
					if (selectedPenStyle() == Qt::CustomDashLine)
					{
						QList<qreal> pattern;
						if (!parseDashPattern(pattern))
						{
							QMessageBox::warning(
								&dialog,
								"Invalid Pattern",
								"Enter positive dash and gap pairs (e.g. 4, 2, 1, 2)."
							);
							return;
						}
					}

					applyPreview();
					dialog.accept();
				});

			connect(cancelButton, &QPushButton::clicked, &dialog, &QDialog::reject);

			if (dialog.exec() != QDialog::Accepted)
			{
				ellipse->setRect(originalRect);
				ellipse->setPen(originalPen);
				ellipse->setBrush(originalBrush);
				ellipse->setTransformOriginPoint(originalOrigin);
				ellipse->setRotation(originalRotation);
				ellipse->setStartAngle(originalStartAngle);
				ellipse->setSpanAngle(originalSpanAngle);
			}

			event->accept();
			return;
		}

		if (auto* textItem = qgraphicsitem_cast<QGraphicsTextItem*>(item))
		{
			const QString originalText = textItem->toPlainText();
			const QFont originalFont = textItem->font();
			const QColor originalTextColor = textItem->defaultTextColor();
			const qreal originalRotation = textItem->rotation();
			const QPointF originalOrigin = textItem->transformOriginPoint();
			const qreal originalTextWidth = textItem->textWidth();
			const Qt::Alignment originalAlignment = textItem->document()->defaultTextOption().alignment();

			const bool originalHasBg = textItem->data(0).isValid() && textItem->data(0).toBool();
			const QColor originalBgColor = textItem->data(1).isValid() ? textItem->data(1).value<QColor>() : QColor(Qt::black);

			textItem->setTransformOriginPoint(textItem->boundingRect().center());

			QDialog dialog;
			dialog.setWindowTitle("Text Properties");

			QFormLayout* formLayout = new QFormLayout(&dialog);

			// 1. Text Content
			QPlainTextEdit* textInput = new QPlainTextEdit();
			textInput->setPlainText(originalText);
			textInput->setMaximumHeight(80);

			// 2. Font Family
			QFontComboBox* fontFamilyInput = new QFontComboBox();
			fontFamilyInput->setCurrentFont(originalFont);

			// 3. Font Size
			QDoubleSpinBox* fontSizeInput = new QDoubleSpinBox();
			fontSizeInput->setRange(1.0, 500.0);
			fontSizeInput->setDecimals(1);
			fontSizeInput->setValue(originalFont.pointSizeF() > 0 ? originalFont.pointSizeF() : 12.0);

			// 4. Font Style (Bold, Italic, Underline)
			QCheckBox* boldCheck = new QCheckBox("Bold");
			boldCheck->setChecked(originalFont.bold());

			QCheckBox* italicCheck = new QCheckBox("Italic");
			italicCheck->setChecked(originalFont.italic());

			QCheckBox* underlineCheck = new QCheckBox("Underline");
			underlineCheck->setChecked(originalFont.underline());

			QHBoxLayout* styleLayout = new QHBoxLayout();
			styleLayout->setContentsMargins(0, 0, 0, 0);
			styleLayout->addWidget(boldCheck);
			styleLayout->addWidget(italicCheck);
			styleLayout->addWidget(underlineCheck);
			styleLayout->addStretch();

			// 5. Text Color
			QColor selectedTextColor = originalTextColor;
			QToolButton* textColorPicker = new QToolButton();
			textColorPicker->setFixedSize(50, 25);

			auto updateTextColorBtn = [&]()
				{
					textColorPicker->setStyleSheet(QString("background-color: %1; border: 1px solid gray;").arg(selectedTextColor.name()));
				};
			updateTextColorBtn();

			// 6. Background Highlight Color
			QColor selectedBgColor = originalBgColor;
			selectedBgColor.setAlpha(255);

			QCheckBox* bgEnabledCheck = new QCheckBox("Enable Background");
			bgEnabledCheck->setChecked(originalHasBg);

			QToolButton* bgColorPicker = new QToolButton();
			bgColorPicker->setFixedSize(50, 25);
			bgColorPicker->setEnabled(originalHasBg);

			auto updateBgColorBtn = [&]()
				{
					if (!bgEnabledCheck->isChecked())
					{
						bgColorPicker->setText("None");
						bgColorPicker->setStyleSheet("background-color: transparent; border: 1px dashed gray; color: gray;");
					}
					else
					{
						bgColorPicker->setText("");
						bgColorPicker->setStyleSheet(QString("background-color: %1; border: 1px solid gray;").arg(selectedBgColor.name()));
					}
				};
			updateBgColorBtn();

			// 7. Alignment
			QComboBox* alignmentInput = new QComboBox();
			alignmentInput->addItem("Left", int(Qt::AlignLeft));
			alignmentInput->addItem("Center", int(Qt::AlignHCenter));
			alignmentInput->addItem("Right", int(Qt::AlignRight));

			int alignIdx = alignmentInput->findData(int(originalAlignment & Qt::AlignHorizontal_Mask));
			alignmentInput->setCurrentIndex(alignIdx >= 0 ? alignIdx : 0);

			// 8. Text Box Width (0 = Auto)
			QDoubleSpinBox* textWidthInput = new QDoubleSpinBox();
			textWidthInput->setRange(0.0, 10000.0);
			textWidthInput->setDecimals(1);
			textWidthInput->setSpecialValueText("Auto");
			textWidthInput->setValue(originalTextWidth > 0 ? originalTextWidth : 0.0);

			// 9. Rotation
			QDoubleSpinBox* rotationInput = new QDoubleSpinBox();
			rotationInput->setRange(-360.0, 360.0);
			rotationInput->setDecimals(2);
			rotationInput->setValue(originalRotation);

			auto applyTextBackground = [&](bool enabled, const QColor& bgColor)
				{
					QTextCursor cursor(textItem->document());
					cursor.select(QTextCursor::Document);
					QTextCharFormat fmt;
					if (enabled)
						fmt.setBackground(QBrush(bgColor));
					else
						fmt.clearBackground();
					cursor.mergeCharFormat(fmt);
				};

			auto applyPreview = [&]()
				{
					textItem->setPlainText(textInput->toPlainText());

					QFont font = fontFamilyInput->currentFont();
					font.setPointSizeF(fontSizeInput->value());
					font.setBold(boldCheck->isChecked());
					font.setItalic(italicCheck->isChecked());
					font.setUnderline(underlineCheck->isChecked());
					textItem->setFont(font);

					textItem->setDefaultTextColor(selectedTextColor);

					qreal w = textWidthInput->value();
					textItem->setTextWidth(w > 0.0 ? w : -1.0);

					QTextOption option = textItem->document()->defaultTextOption();
					option.setAlignment(static_cast<Qt::Alignment>(alignmentInput->currentData().toInt()));
					textItem->document()->setDefaultTextOption(option);

					applyTextBackground(bgEnabledCheck->isChecked(), selectedBgColor);
					textItem->setData(0, bgEnabledCheck->isChecked());
					textItem->setData(1, selectedBgColor);

					textItem->setTransformOriginPoint(textItem->boundingRect().center());
					textItem->setRotation(rotationInput->value());
				};

			formLayout->addRow("Text", textInput);
			formLayout->addRow("Font", fontFamilyInput);
			formLayout->addRow("Size", fontSizeInput);
			formLayout->addRow("Style", styleLayout);
			formLayout->addRow("Text Color", textColorPicker);

			QHBoxLayout* bgLayout = new QHBoxLayout();
			bgLayout->setContentsMargins(0, 0, 0, 0);
			bgLayout->addWidget(bgEnabledCheck);
			bgLayout->addWidget(bgColorPicker);
			bgLayout->addStretch();
			formLayout->addRow("Background", bgLayout);

			formLayout->addRow("Alignment", alignmentInput);
			formLayout->addRow("Box Width", textWidthInput);
			formLayout->addRow("Rotation", rotationInput);

			connect(textInput, &QPlainTextEdit::textChanged, &dialog, [&]() { applyPreview(); });
			connect(fontFamilyInput, &QFontComboBox::currentFontChanged, &dialog, [&](const QFont&) { applyPreview(); });
			connect(fontSizeInput, &QDoubleSpinBox::valueChanged, &dialog, [&](double) { applyPreview(); });
			connect(boldCheck, &QCheckBox::toggled, &dialog, [&](bool) { applyPreview(); });
			connect(italicCheck, &QCheckBox::toggled, &dialog, [&](bool) { applyPreview(); });
			connect(underlineCheck, &QCheckBox::toggled, &dialog, [&](bool) { applyPreview(); });
			connect(alignmentInput, &QComboBox::currentIndexChanged, &dialog, [&](int) { applyPreview(); });
			connect(textWidthInput, &QDoubleSpinBox::valueChanged, &dialog, [&](double) { applyPreview(); });
			connect(rotationInput, &QDoubleSpinBox::valueChanged, &dialog, [&](double) { applyPreview(); });

			connect(bgEnabledCheck, &QCheckBox::toggled, &dialog, [&](bool checked)
				{
					bgColorPicker->setEnabled(checked);
					updateBgColorBtn();
					applyPreview();
				});

			connect(textColorPicker, &QToolButton::clicked, &dialog, [&]()
				{
					QColor previousColor = selectedTextColor;
					QColorDialog colorDialog(selectedTextColor, &dialog);
					colorDialog.setWindowTitle("Select Text Color");

					connect(&colorDialog, &QColorDialog::currentColorChanged, &colorDialog, [&](const QColor& color)
						{
							if (color.isValid())
							{
								selectedTextColor = color;
								updateTextColorBtn();
								applyPreview();
							}
						});

					if (colorDialog.exec() != QDialog::Accepted)
					{
						selectedTextColor = previousColor;
						updateTextColorBtn();
						applyPreview();
					}
				});

			connect(bgColorPicker, &QToolButton::clicked, &dialog, [&]()
				{
					QColor previousColor = selectedBgColor;
					QColorDialog colorDialog(selectedBgColor, &dialog);
					colorDialog.setWindowTitle("Select Background Color");

					connect(&colorDialog, &QColorDialog::currentColorChanged, &colorDialog, [&](const QColor& color)
						{
							if (color.isValid())
							{
								selectedBgColor = color;
								updateBgColorBtn();
								applyPreview();
							}
						});

					if (colorDialog.exec() != QDialog::Accepted)
					{
						selectedBgColor = previousColor;
						updateBgColorBtn();
						applyPreview();
					}
				});

			QPushButton* okButton = new QPushButton("OK");
			QPushButton* cancelButton = new QPushButton("Cancel");
			formLayout->addRow(cancelButton, okButton);

			connect(okButton, &QPushButton::clicked, &dialog, [&]()
				{
					applyPreview();
					dialog.accept();
				});

			connect(cancelButton, &QPushButton::clicked, &dialog, &QDialog::reject);

			if (dialog.exec() != QDialog::Accepted)
			{
				textItem->setPlainText(originalText);
				textItem->setFont(originalFont);
				textItem->setDefaultTextColor(originalTextColor);
				textItem->setTextWidth(originalTextWidth);

				QTextOption option = textItem->document()->defaultTextOption();
				option.setAlignment(originalAlignment);
				textItem->document()->setDefaultTextOption(option);

				applyTextBackground(originalHasBg, originalBgColor);
				textItem->setData(0, originalHasBg);
				textItem->setData(1, originalBgColor);

				textItem->setTransformOriginPoint(originalOrigin);
				textItem->setRotation(originalRotation);
			}

			event->accept();
			return;
		}
	}

	QGraphicsScene::mouseDoubleClickEvent(event);
}

void SchematicScene::SetDrawingTool(DrawingTool tool)
{
	if (drawingState.activeTool == DrawingTool::Text && tool != DrawingTool::Text)
	{
		finishTextEditing();
	}

	if (drawingState.activeTool == DrawingTool::Pin && tool != DrawingTool::Pin)
	{
		if (previewPin != nullptr)
		{
			removeItem(previewPin);
			delete previewPin;
			previewPin = nullptr;
		}
	}

	if (drawingState.activeTool == DrawingTool::Curve && tool != DrawingTool::Curve)
	{
		if (previewCurve != nullptr)
		{
			removeItem(previewCurve);
			delete previewCurve;
			previewCurve = nullptr;
		}
		curveStep = 0;
	}

	updateSnapMarker(QPointF(), false);
	drawingState.activeTool = tool;
}

void SchematicScene::wheelEvent(QGraphicsSceneWheelEvent* event)
{
	// Sahneye baðlý en az bir QGraphicsView olup olmadýðýný kontrol et
	if (!views().isEmpty()) {
		QGraphicsView* view = views().first();

		// Ýmlecin olduðu noktaya odaklanarak zoom yapmasý için
		view->setTransformationAnchor(QGraphicsView::AnchorUnderMouse);

		const double scaleFactor = 1.15;
		if (event->delta() > 0) {
			view->scale(scaleFactor, scaleFactor);
		}
		else {
			view->scale(1.0 / scaleFactor, 1.0 / scaleFactor);
		}

		// Olayýn iþlendiðini belirt (sayfanýn aþaðý/yukarý kaymasýný engeller)
		event->accept();
		return;
	}

	QGraphicsScene::wheelEvent(event);
}

void SchematicScene::contextMenuEvent(QGraphicsSceneContextMenuEvent* event) {
	event->accept();
}