#include "pcb_lite.h"
#include "ComponentDraft.h"
#include "ComponentLibrary.h"
#include "FootprintDrawingState.h"
#include "FootprintScene.h"
#include "Layers.h"
#include "SchematicScene.h"
#include "PcbLiteSchematicDrawingState.h"

#include <QDialogButtonBox>
#include <QDoubleSpinBox>
#include <QQuickWidget>
#include <QButtonGroup>
#include <QCheckBox>
#include <QColorDialog>
#include <QComboBox>
#include <QCoreApplication>
#include <QDialog>
#include <QDir>
#include <QDockWidget>
#include <QFile>
#include <QFileDialog>
#include <QFileInfo>
#include <QFontComboBox>
#include <QFormLayout>
#include <QFrame>
#include <QGraphicsEllipseItem>
#include <QGraphicsLineItem>
#include <QGraphicsPathItem>
#include <QGraphicsPolygonItem>
#include <QGraphicsRectItem>
#include <QGraphicsScene>
#include <QGraphicsSceneMouseEvent>
#include <QGraphicsSceneWheelEvent>
#include <QGraphicsSimpleTextItem>
#include <QGraphicsTextItem>
#include <QGraphicsView>
#include <QHBoxLayout>
#include <QHeaderView>
#include <QInputDialog>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QKeyEvent>
#include <QLabel>
#include <QLineEdit>
#include <QListWidget>
#include <qtimer.h>
#include <QMap>
#include <QMenu>
#include <QMessageBox>
#include <QPainter>
#include <QPrinter>
#include <QPrintDialog>
#include <QPdfWriter>
#include <QScrollArea>
#include <QGroupBox>
#include <QTabBar>
#include <QPageSize>
#include <QPageLayout>
#include <QDateTime>
#include <functional>
#include <QPainterPath>
#include <QPolygonF>
#include <QPushButton>
#include <QQuickItem>
#include <QScrollBar>
#include <QSpinBox>
#include <QShortcut>
#include <QStackedWidget>
#include <QStandardPaths>
#include <QToolButton>
#include <QTreeWidget>
#include <QUuid>
#include <QVBoxLayout>
#include <algorithm>
#include <cmath>
#include <QMouseEvent>
#include <memory>

namespace
{
	struct BoardDrawingState
	{
		enum class Tool { None, Line, Rectangle, Ellipse, Curve, Triangle, Remove, Reshape };
		Tool activeTool = Tool::None;
		QGraphicsItem* boardItem = nullptr;
		QGraphicsItem* previewItem = nullptr;
		bool dragging = false;
		QPointF startPos;
		QPainterPath curvePath;
	};

	static void styleBoardItem(QGraphicsItem* item, bool isPreview = false)
	{
		if (!item)
			return;

		QPen pen(QColor("#88c999"), isPreview ? 1.5 : 2.0, isPreview ? Qt::DashLine : Qt::SolidLine);
		QBrush brush(isPreview ? QColor(13, 59, 20, 110) : QColor("#0d3b14"));

		if (auto* rect = dynamic_cast<QGraphicsRectItem*>(item))
		{
			rect->setPen(pen);
			rect->setBrush(brush);
		}
		else if (auto* ell = dynamic_cast<QGraphicsEllipseItem*>(item))
		{
			ell->setPen(pen);
			ell->setBrush(brush);
		}
		else if (auto* poly = dynamic_cast<QGraphicsPolygonItem*>(item))
		{
			poly->setPen(pen);
			poly->setBrush(brush);
		}
		else if (auto* path = dynamic_cast<QGraphicsPathItem*>(item))
		{
			path->setPen(pen);
			path->setBrush(brush);
		}
		else if (auto* line = dynamic_cast<QGraphicsLineItem*>(item))
		{
			line->setPen(QPen(QColor("#88c999"), 2.2, isPreview ? Qt::DashLine : Qt::SolidLine));
		}

		item->setZValue(-20);
		item->setData(0, "BoardOutline");
		item->setFlag(QGraphicsItem::ItemIsSelectable, !isPreview);
		item->setFlag(QGraphicsItem::ItemIsMovable, !isPreview);
	}

	class BoardViewportFilter : public QObject
	{
	public:
		BoardViewportFilter(
			QGraphicsView* view,
			QGraphicsScene* scene,
			std::shared_ptr<BoardDrawingState> state,
			QObject* parent = nullptr)
			: QObject(parent), m_view(view), m_scene(scene), m_state(std::move(state))
		{
		}

	protected:
		bool eventFilter(QObject* watched, QEvent* event) override
		{
			if (!m_view || !m_scene || !m_state || watched != m_view->viewport())
				return QObject::eventFilter(watched, event);

			using Tool = BoardDrawingState::Tool;
			if (m_state->activeTool == Tool::None || m_state->activeTool == Tool::Reshape)
				return false;

			if (event->type() == QEvent::MouseButtonPress)
			{
				auto* me = static_cast<QMouseEvent*>(event);
				if (me->button() != Qt::LeftButton)
					return false;

				const QPointF scenePos = m_view->mapToScene(me->pos());

				if (m_state->activeTool == Tool::Remove)
				{
					QGraphicsItem* hit = m_scene->itemAt(scenePos, QTransform());
					if (hit && hit->data(0).toString() == "BoardOutline")
					{
						if (hit == m_state->boardItem)
							m_state->boardItem = nullptr;
						m_scene->removeItem(hit);
						delete hit;
					}
					return true;
				}

				m_state->dragging = true;
				m_state->startPos = scenePos;

				if (m_state->previewItem)
				{
					m_scene->removeItem(m_state->previewItem);
					delete m_state->previewItem;
					m_state->previewItem = nullptr;
				}

				if (m_state->activeTool == Tool::Rectangle)
				{
					auto* r = m_scene->addRect(QRectF(scenePos, scenePos));
					styleBoardItem(r, true);
					m_state->previewItem = r;
				}
				else if (m_state->activeTool == Tool::Ellipse)
				{
					auto* e = m_scene->addEllipse(QRectF(scenePos, scenePos));
					styleBoardItem(e, true);
					m_state->previewItem = e;
				}
				else if (m_state->activeTool == Tool::Line)
				{
					auto* l = m_scene->addLine(QLineF(scenePos, scenePos));
					styleBoardItem(l, true);
					m_state->previewItem = l;
				}
				else if (m_state->activeTool == Tool::Curve)
				{
					m_state->curvePath = QPainterPath(scenePos);
					auto* p = m_scene->addPath(m_state->curvePath);
					styleBoardItem(p, true);
					m_state->previewItem = p;
				}
				else if (m_state->activeTool == Tool::Triangle)
				{
					QPolygonF tri;
					tri << scenePos << scenePos << scenePos;
					auto* pg = m_scene->addPolygon(tri);
					styleBoardItem(pg, true);
					m_state->previewItem = pg;
				}
				return true;
			}

			if (event->type() == QEvent::MouseMove && m_state->dragging && m_state->previewItem)
			{
				auto* me = static_cast<QMouseEvent*>(event);
				const QPointF curPos = m_view->mapToScene(me->pos());

				if (auto* r = dynamic_cast<QGraphicsRectItem*>(m_state->previewItem))
					r->setRect(QRectF(m_state->startPos, curPos).normalized());
				else if (auto* e = dynamic_cast<QGraphicsEllipseItem*>(m_state->previewItem))
					e->setRect(QRectF(m_state->startPos, curPos).normalized());
				else if (auto* l = dynamic_cast<QGraphicsLineItem*>(m_state->previewItem))
					l->setLine(QLineF(m_state->startPos, curPos));
				else if (auto* pg = dynamic_cast<QGraphicsPolygonItem*>(m_state->previewItem))
				{
					// Isosceles triangle inscribed in the dragged rectangle
					const QRectF bb = QRectF(m_state->startPos, curPos).normalized();
					QPolygonF tri;
					tri << QPointF(bb.left(), bb.bottom())
						<< QPointF(bb.right(), bb.bottom())
						<< QPointF(bb.center().x(), bb.top());
					pg->setPolygon(tri);
				}
				else if (auto* p = dynamic_cast<QGraphicsPathItem*>(m_state->previewItem))
				{
					m_state->curvePath.lineTo(curPos);
					p->setPath(m_state->curvePath);
				}
				return true;
			}

			if (event->type() == QEvent::MouseButtonRelease && m_state->dragging)
			{
				auto* me = static_cast<QMouseEvent*>(event);
				if (me->button() != Qt::LeftButton)
					return false;

				m_state->dragging = false;

				if (m_state->previewItem)
				{
					if (m_state->activeTool == Tool::Rectangle || m_state->activeTool == Tool::Ellipse || m_state->activeTool == Tool::Triangle)
					{
						if (m_state->boardItem && m_state->boardItem != m_state->previewItem)
						{
							m_scene->removeItem(m_state->boardItem);
							delete m_state->boardItem;
						}
						m_state->boardItem = m_state->previewItem;
					}
					styleBoardItem(m_state->previewItem, false);
					m_state->previewItem = nullptr;
					// One shape per pick: return to select mode so components/footprints can be selected
					m_state->activeTool = Tool::None;
					m_view->viewport()->setCursor(Qt::ArrowCursor);
				}
				return true;
			}

			return false;
		}

	private:
		QGraphicsView* m_view = nullptr;
		QGraphicsScene* m_scene = nullptr;
		std::shared_ptr<BoardDrawingState> m_state;
	};

	struct TraceRouteState
	{
		bool modeEnabled = false;
		bool routing = false;
		QList<QPointF> points;
		QGraphicsPathItem* preview = nullptr;
		QGraphicsItem* startPad = nullptr;
		QString netName;
		qreal width = 4.0;
		std::function<void()> onTracksChanged;
	};

	// Altium benzeri: önce eksene paralel, sonra 45° ile hedefe
	static QPointF route45Corner(const QPointF& from, const QPointF& to)
	{
		const qreal dx = to.x() - from.x();
		const qreal dy = to.y() - from.y();
		const qreal adx = std::abs(dx);
		const qreal ady = std::abs(dy);
		const qreal sx = dx < 0.0 ? -1.0 : 1.0;
		const qreal sy = dy < 0.0 ? -1.0 : 1.0;
		if (adx >= ady)
			return QPointF(from.x() + sx * (adx - ady), from.y());
		return QPointF(from.x(), from.y() + sy * (ady - adx));
	}

	class TraceRoutingFilter : public QObject
	{
	public:
		TraceRoutingFilter(QGraphicsView* view, FootprintScene* scene, std::shared_ptr<TraceRouteState> state,
			std::shared_ptr<BoardDrawingState> board, QAction* routeAction, QObject* parent = nullptr)
			: QObject(parent), m_view(view), m_scene(scene), m_state(std::move(state)),
			m_board(std::move(board)), m_routeAction(routeAction)
		{
		}

		void setRouteModeEnabled(bool on)
		{
			m_state->modeEnabled = on;
			if (on)
			{
				m_board->activeTool = BoardDrawingState::Tool::None;
				m_view->viewport()->setCursor(Qt::CrossCursor);
			}
			else
			{
				cancelRoute();
				m_view->viewport()->setCursor(Qt::ArrowCursor);
			}
		}

	protected:
		bool eventFilter(QObject* watched, QEvent* event) override
		{
			if (!m_view || !m_scene || !m_state || !m_board)
				return QObject::eventFilter(watched, event);

			if (watched == m_view && event->type() == QEvent::KeyPress)
			{
				auto* ke = static_cast<QKeyEvent*>(event);
				if (ke->key() == Qt::Key_Escape)
				{
					if (m_state->routing)
					{
						cancelRoute();
						return true;
					}
					if (m_state->modeEnabled && m_routeAction)
					{
						m_routeAction->setChecked(false);
						return true;
					}
					return false;
				}
				if ((ke->key() == Qt::Key_Delete || ke->key() == Qt::Key_Backspace) && !m_state->routing)
					return deleteSelectedTracks();
				return false;
			}

			if (watched != m_view->viewport() || !isRouteActive())
				return QObject::eventFilter(watched, event);

			if (event->type() == QEvent::MouseButtonPress)
			{
				auto* me = static_cast<QMouseEvent*>(event);
				if (me->button() != Qt::LeftButton)
					return false;

				syncRouteWidth();
				const QPointF rawPos = m_view->mapToScene(me->pos());
				QGraphicsItem* pad = padAt(rawPos);

				if (!m_state->routing)
				{
					if (pad)
					{
						m_state->routing = true;
						m_state->startPad = pad;
						m_state->netName = pad->data(2).toString();
						m_state->points.clear();
						m_state->points.append(padCenter(pad));
						ensurePreview();
					}
					if (pad)
						return true;
					// Pad değilse tıklama seçime (track seçimi, kutu seçimi) bırakılır
					return false;
				}

				if (pad)
				{
					if (pad == m_state->startPad)
						return true;
					appendSegment(padCenter(pad));
					commitTrack();
					endRoute();
					return true;
				}

				appendSegment(snapPoint(rawPos));
				return true;
			}

			if (event->type() == QEvent::MouseMove && m_state->routing && m_state->preview)
			{
				syncRouteWidth();
				auto* me = static_cast<QMouseEvent*>(event);
				const QPointF cursor = snapPoint(m_view->mapToScene(me->pos()));
				QPainterPath path;
				path.moveTo(m_state->points.first());
				for (int i = 1; i < m_state->points.size(); ++i)
					path.lineTo(m_state->points[i]);
				path.lineTo(route45Corner(m_state->points.last(), cursor));
				path.lineTo(cursor);
				m_state->preview->setPath(path);
				return false;
			}

			if (event->type() == QEvent::MouseButtonRelease)
			{
				auto* me = static_cast<QMouseEvent*>(event);
				if (me->button() == Qt::RightButton && m_state->routing)
				{
					cancelRoute();
					return true;
				}
			}

			return QObject::eventFilter(watched, event);
		}

	private:
		bool isRouteActive() const
		{
			return m_state->modeEnabled && m_board->activeTool == BoardDrawingState::Tool::None;
		}

		QGraphicsItem* padAt(const QPointF& p) const
		{
			const QList<QGraphicsItem*> hits = m_scene->items(QRectF(p.x() - 1.0, p.y() - 1.0, 2.0, 2.0), Qt::IntersectsItemShape, Qt::DescendingOrder);
			for (QGraphicsItem* it : hits)
			{
				if (it && it->data(0).toString() == "Pad")
					return it;
			}
			return nullptr;
		}

		static QPointF padCenter(QGraphicsItem* pad)
		{
			return pad->sceneBoundingRect().center();
		}

		static QPointF snapPoint(const QPointF& p)
		{
			return QPointF(qRound(p.x() / 5.0) * 5.0, qRound(p.y() / 5.0) * 5.0);
		}

		void appendSegment(const QPointF& to)
		{
			const QPointF from = m_state->points.last();
			const QPointF corner = route45Corner(from, to);
			if ((corner - from).manhattanLength() > 0.01 && (corner - to).manhattanLength() > 0.01)
				m_state->points.append(corner);
			if ((to - m_state->points.last()).manhattanLength() > 0.01)
				m_state->points.append(to);
		}

		void ensurePreview()
		{
			if (m_state->preview)
				return;
			m_state->preview = new QGraphicsPathItem();
			m_state->preview->setPen(QPen(QColor(255, 189, 89, 170), m_routeWidth, Qt::DashLine, Qt::RoundCap, Qt::RoundJoin));
			m_state->preview->setData(0, "TrackPreview");
			m_state->preview->setZValue(2);
			m_scene->addItem(m_state->preview);
		}

		// Route çizilirken genişlik değişirse: o ana kadarki parça eski genişlikle kaydedilir, yeni parça yeni genişlikle devam eder
		void syncRouteWidth()
		{
			if (!m_state->routing)
			{
				m_routeWidth = m_state->width;
				return;
			}
			if (qFuzzyCompare(m_state->width, m_routeWidth))
				return;
			if (m_state->points.size() >= 2)
			{
				commitTrack();
				const QPointF last = m_state->points.last();
				m_state->points.clear();
				m_state->points.append(last);
			}
			m_routeWidth = m_state->width;
			if (m_state->preview)
				m_state->preview->setPen(QPen(QColor(255, 189, 89, 170), m_routeWidth, Qt::DashLine, Qt::RoundCap, Qt::RoundJoin));
		}

		void commitTrack()
		{
			if (m_state->points.size() < 2)
				return;

			QPainterPath path;
			path.moveTo(m_state->points.first());
			for (int i = 1; i < m_state->points.size(); ++i)
				path.lineTo(m_state->points[i]);

			auto* track = new QGraphicsPathItem(path);
			track->setPen(QPen(QColor("#ffbd59"), m_routeWidth, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin));
			track->setBrush(Qt::NoBrush);
			track->setData(0, "Track");
			track->setData(2, m_state->netName);
			track->setFlag(QGraphicsItem::ItemIsSelectable, true);
			track->setZValue(1);
			m_scene->addItem(track);

			if (m_state->onTracksChanged)
				m_state->onTracksChanged();
		}

		void endRoute()
		{
			if (m_state->preview)
			{
				m_scene->removeItem(m_state->preview);
				delete m_state->preview;
				m_state->preview = nullptr;
			}
			m_state->routing = false;
			m_state->startPad = nullptr;
			m_state->netName.clear();
			m_state->points.clear();
		}

		void cancelRoute()
		{
			endRoute();
		}

		bool deleteSelectedTracks()
		{
			QList<QGraphicsItem*> selectedTracks;
			for (QGraphicsItem* it : m_scene->selectedItems())
			{
				if (it && it->data(0).toString() == "Track")
					selectedTracks.append(it);
			}
			if (selectedTracks.isEmpty())
				return false;

			for (QGraphicsItem* it : selectedTracks)
			{
				m_scene->removeItem(it);
				delete it;
			}
			if (m_state->onTracksChanged)
				m_state->onTracksChanged();
			return true;
		}

		QGraphicsView* m_view = nullptr;
		FootprintScene* m_scene = nullptr;
		std::shared_ptr<TraceRouteState> m_state;
		qreal m_routeWidth = 4.0; // Mevcut route parçasının genişliği
		std::shared_ptr<BoardDrawingState> m_board;
		QAction* m_routeAction = nullptr;
	};
} // namespace

// =============================================================================
// NETLIST VE FOOTPRINT SENKRONİZASYON YARDIMCILARI
// =============================================================================

struct NetPinRef
{
	QString reference;
	int pinNumber = 0;
	QPointF scenePos;
};

struct NetConnection
{
	QString netName;
	QList<NetPinRef> pins;
};

struct FootprintShapeData
{
	QString type;        // "rect", "ellipse", "line", "polygon", "path"
	QRectF rect;
	QLineF line;
	QPolygonF polygon;
	QColor strokeColor = QColor("#ff3b30");
	qreal strokeWidth = 1.5;
	Qt::PenStyle strokeStyle = Qt::SolidLine;
	int layerId = 3;     // Top Silkscreen vb.
};


// FootprintPadData içine eklenecek alanlar:
// QColor strokeColor = QColor("#ffbd59");
// qreal strokeWidth = 1.0;
// Qt::PenStyle strokeStyle = Qt::SolidLine;

// Bir noktanın bir polyline'a (wire gövdesi) en kısa uzaklığı
static qreal distanceToPolyline(const QPointF& p, const QList<QPointF>& pts)
{
	if (pts.isEmpty())
		return 1e18;
	if (pts.size() == 1)
		return QLineF(p, pts.first()).length();

	qreal best = 1e18;
	for (int i = 1; i < pts.size(); ++i)
	{
		const QPointF a = pts[i - 1];
		const QPointF ab = pts[i] - a;
		const qreal len2 = ab.x() * ab.x() + ab.y() * ab.y();
		qreal t = 0.0;
		if (len2 > 1e-9)
		{
			const QPointF ap = p - a;
			t = (ap.x() * ab.x() + ap.y() * ab.y()) / len2;
			t = qBound(0.0, t, 1.0);
		}
		const QPointF proj = a + ab * t;
		best = qMin(best, QLineF(p, proj).length());
	}
	return best;
}

static QList<NetConnection> buildSchematicNetlist(
	const QList<PlacedComponentData>& components,
	const QList<WireData>& wires)
{
	QList<NetPinRef> allPins;
	for (const PlacedComponentData& c : components)
	{
		if (!c.group)
			continue;

		QList<QGraphicsItem*> pinItems;
		for (QGraphicsItem* child : c.group->childItems())
		{
			if (child && child->data(0).toString() == "Pin")
				pinItems.append(child);
		}

		// Pin numaraları bileşen içinde benzersiz değilse (ör. hepsi 1) sıra numarası kullan
		QSet<int> seen;
		bool unique = true;
		for (QGraphicsItem* pi : pinItems)
		{
			const int num = pi->data(1).isValid() ? pi->data(1).toInt() : 0;
			if (num <= 0 || seen.contains(num))
			{
				unique = false;
				break;
			}
			seen.insert(num);
		}

		int idx = 1;
		for (QGraphicsItem* pi : pinItems)
		{
			NetPinRef ref;
			ref.reference = c.reference;
			ref.pinNumber = unique ? pi->data(1).toInt() : idx;
			ref.scenePos = pi->sceneBoundingRect().center();
			allPins.append(ref);
			++idx;
		}
	}

	// Düğümler: önce pin'ler, sonra wire'lar
	const int pinCount = allPins.size();
	const int nodeCount = pinCount + wires.size();
	QList<int> parent;
	parent.reserve(nodeCount);
	for (int i = 0; i < nodeCount; ++i)
		parent.append(i);

	auto findRoot = [&](int x) {
		while (parent[x] != x)
		{
			parent[x] = parent[parent[x]];
			x = parent[x];
		}
		return x;
		};
	auto unite = [&](int a, int b) {
		const int ra = findRoot(a);
		const int rb = findRoot(b);
		if (ra != rb)
			parent[rb] = ra;
		};

	const qreal tol = 2.0;

	// Pin wire'ın gövdesi üzerindeyse (uç noktada ya da ara noktada, T-bağlantı) bağlı
	for (int i = 0; i < pinCount; ++i)
	{
		for (int j = 0; j < wires.size(); ++j)
		{
			if (wires[j].points.size() < 2)
				continue;
			if (distanceToPolyline(allPins[i].scenePos, wires[j].points) <= tol)
				unite(i, pinCount + j);
		}
	}

	// Wire'lar: bir wire'ın uç noktası diğerinin gövdesine denk geliyorsa bağlı
	for (int a = 0; a < wires.size(); ++a)
	{
		if (wires[a].points.size() < 2)
			continue;
		const QList<QPointF> ends = { wires[a].points.first(), wires[a].points.last() };
		for (int bIdx = 0; bIdx < wires.size(); ++bIdx)
		{
			if (bIdx == a || wires[bIdx].points.size() < 2)
				continue;
			for (const QPointF& e : ends)
			{
				if (distanceToPolyline(e, wires[bIdx].points) <= tol)
				{
					unite(pinCount + a, pinCount + bIdx);
					break;
				}
			}
		}
	}

	QMap<int, QString> rootNames;
	for (int j = 0; j < wires.size(); ++j)
	{
		const QString name = wires[j].name.trimmed();
		if (!name.isEmpty())
			rootNames[findRoot(pinCount + j)] = name;
	}

	QMap<int, QList<NetPinRef>> groups;
	for (int i = 0; i < pinCount; ++i)
		groups[findRoot(i)].append(allPins[i]);

	QList<NetConnection> result;
	int autoIdx = 1;
	for (auto it = groups.constBegin(); it != groups.constEnd(); ++it)
	{
		if (it.value().size() < 2)
			continue;

		NetConnection net;
		net.netName = rootNames.contains(it.key())
			? rootNames[it.key()]
			: QString("Net%1").arg(autoIdx++);
		net.pins = it.value();
		result.append(net);
	}

	return result;
}

// Footprint sahnesindeki pad'leri ve yolları (Track) kullanarak ratsnest çizgilerini yeniden üretir.
// Aynı ağdaki iki pad, aralarında bir yol varsa bağlı sayılır ve ratsnest çizilmez.
static int ratsnestFindRoot(QList<int>& parent, int x)
{
	while (parent[x] != x)
	{
		parent[x] = parent[parent[x]];
		x = parent[x];
	}
	return x;
}

static void rebuildRatsnest(FootprintScene* footprintScene)
{
	if (!footprintScene)
		return;

	QList<QGraphicsItem*> oldLines;
	QList<QGraphicsPathItem*> tracks;
	QMap<QString, QList<QGraphicsItem*>> netPads;
	for (QGraphicsItem* it : footprintScene->items())
	{
		if (!it)
			continue;
		const QString tag = it->data(0).toString();
		if (tag == "Ratsnest")
		{
			oldLines.append(it);
		}
		else if (tag == "Pad")
		{
			const QString netName = it->data(2).toString();
			if (!netName.isEmpty())
				netPads[netName].append(it);
		}
		else if (tag == "Track")
		{
			if (auto* tr = qgraphicsitem_cast<QGraphicsPathItem*>(it))
				tracks.append(tr);
		}
	}
	for (QGraphicsItem* it : oldLines)
	{
		footprintScene->removeItem(it);
		delete it;
	}

	QPen ratsnestPen(QColor("#ffd166"), 1.0, Qt::DashLine);
	for (auto nit = netPads.constBegin(); nit != netPads.constEnd(); ++nit)
	{
		const QList<QGraphicsItem*>& pads = nit.value();
		const int n = pads.size();

		QList<QPointF> centers;
		for (QGraphicsItem* pad : pads)
			centers.append(pad->sceneBoundingRect().center());

		QList<int> parent;
		for (int i = 0; i < n; ++i)
			parent.append(i);

		for (QGraphicsPathItem* tr : tracks)
		{
			if (tr->data(2).toString() != nit.key())
				continue;

			const QPainterPath path = tr->path();
			if (path.elementCount() < 2)
				continue;

			const QPainterPath::Element first = path.elementAt(0);
			const QPainterPath::Element last = path.elementAt(path.elementCount() - 1);
			const QPointF a(first.x, first.y);
			const QPointF b(last.x, last.y);

			int ia = -1;
			int ib = -1;
			for (int i = 0; i < n; ++i)
			{
				if (ia < 0 && QLineF(centers[i], a).length() <= 1.0)
					ia = i;
				if (ib < 0 && QLineF(centers[i], b).length() <= 1.0)
					ib = i;
			}
			if (ia >= 0 && ib >= 0)
			{
				const int ra = ratsnestFindRoot(parent, ia);
				const int rb = ratsnestFindRoot(parent, ib);
				if (ra != rb)
					parent[rb] = ra;
			}
		}

		for (int i = 1; i < n; ++i)
		{
			const int ra = ratsnestFindRoot(parent, i - 1);
			const int rb = ratsnestFindRoot(parent, i);
			if (ra == rb)
				continue;

			auto* line = footprintScene->addLine(QLineF(centers[i - 1], centers[i]), ratsnestPen);
			line->setData(0, "Ratsnest");
			line->setData(1, nit.key());
			line->setZValue(-1);
			parent[rb] = ra;
		}
	}
}

static void syncSchematicToFootprintScene(
	pcb_lite_scene* schematicScene,
	FootprintScene* footprintScene,
	const QList<ComponentLibrary>& library)
{
	if (!schematicScene || !footprintScene)
		return;

	QList<QGraphicsItem*> savedTracks;
	for (QGraphicsItem* item : footprintScene->items())
	{
		if (item && item->data(0).toString() == "Track")
		{
			footprintScene->removeItem(item);
			savedTracks.append(item);
		}
	}

	QMap<QString, QPair<QPointF, qreal>> savedPlacement;
	for (QGraphicsItem* item : footprintScene->items())
	{
		if (item && item->data(0).toString() == "FootprintComponent")
			savedPlacement.insert(item->data(1).toString(), qMakePair(item->pos(), item->rotation()));
	}

	footprintScene->clear();

	const QList<PlacedComponentData> placed = schematicScene->placedComponents();
	const QList<WireData> wires = schematicScene->wires();
	const QList<NetConnection> netlist = buildSchematicNetlist(placed, wires);

	QMap<QString, QString> pinToNet;
	for (const NetConnection& net : netlist)
	{
		for (const NetPinRef& p : net.pins)
		{
			pinToNet[QString("%1:%2").arg(p.reference).arg(p.pinNumber)] = net.netName;
		}
	}

	QMap<QString, QList<QPointF>> netPadCenters;

	int col = 0;
	int row = 0;
	const qreal spacingX = 160.0;
	const qreal spacingY = 140.0;

	for (const PlacedComponentData& c : placed)
	{
		const ComponentLibrary* libComp = nullptr;
		for (const ComponentLibrary& item : library)
		{
			if (item.id == c.componentId)
			{
				libComp = &item;
				break;
			}
		}

		const bool isThtComponent =
			c.componentId.endsWith("-tht") ||
			c.componentType.contains("THT", Qt::CaseInsensitive) ||
			(libComp && (libComp->id.endsWith("-tht") || libComp->componentType.contains("THT", Qt::CaseInsensitive)));

		auto* group = new QGraphicsItemGroup();
		group->setFlag(QGraphicsItem::ItemIsMovable, true);
		group->setFlag(QGraphicsItem::ItemIsSelectable, true);
		group->setData(0, "FootprintComponent");
		group->setData(1, c.reference);

		const QPointF basePos(col * spacingX - 200.0, row * spacingY - 120.0);
		group->setPos(basePos);
		footprintScene->addItem(group);
		if (const auto saved = savedPlacement.constFind(c.reference); saved != savedPlacement.constEnd())
		{
			group->setPos(saved.value().first);
			group->setRotation(saved.value().second);
		}

		QList<FootprintPadData> pads;
		if (libComp && !libComp->footprintPads.isEmpty())
		{
			pads = libComp->footprintPads;
		}
		else
		{
			FootprintPadData p1;
			p1.x = -30.0;
			p1.y = 0.0;
			p1.width = isThtComponent ? 22.0 : 16.0;
			p1.height = isThtComponent ? 22.0 : 16.0;
			p1.isRound = isThtComponent;
			p1.shapeType = isThtComponent ? "round" : "rect";

			FootprintPadData p2;
			p2.x = 30.0;
			p2.y = 0.0;
			p2.width = isThtComponent ? 22.0 : 16.0;
			p2.height = isThtComponent ? 22.0 : 16.0;
			p2.isRound = isThtComponent;
			p2.shapeType = isThtComponent ? "round" : "rect";

			pads.append(p1);
			pads.append(p2);
		}

		QRectF padBounds(-42, -20, 84, 40);
		for (const FootprintPadData& pd : pads)
		{
			QRectF pr(pd.x - pd.width * 0.5, pd.y - pd.height * 0.5, pd.width, pd.height);
			padBounds = padBounds.united(pr.adjusted(-8, -8, 8, 8));
		}

		auto* silkRect = new QGraphicsRectItem(padBounds, group);
		silkRect->setPen(QPen(QColor("#e3f2ff"), 1.2, Qt::SolidLine));

		int padNum = 1;
		for (const FootprintPadData& pd : pads)
		{
			QPen padPen(
				pd.strokeColor.isValid() ? pd.strokeColor : QColor("#ffbd59"),
				pd.strokeWidth > 0.0 ? pd.strokeWidth : 1.0,
				pd.strokeStyle
			);
			QBrush padBrush(QColor("#d9534f"));

			QString shape = pd.shapeType.trimmed().toLower();
			const bool throughHoleSync = shape.endsWith("-tht");
			if (throughHoleSync)
				shape.chop(4);
			if (shape.isEmpty())
				shape = pd.isRound ? "round" : "rect";

			QAbstractGraphicsShapeItem* padItem = nullptr;

			if (shape == "octagon")
			{
				const qreal r = qMin(pd.width, pd.height) * 0.5;
				const qreal cut = r * 0.41421356; // tan(22.5 deg)
				QPolygonF oct;
				oct << QPointF(-cut, -r) << QPointF(cut, -r)
					<< QPointF(r, -cut) << QPointF(r, cut)
					<< QPointF(cut, r) << QPointF(-cut, r)
					<< QPointF(-r, cut) << QPointF(-r, -cut);
				auto* polyItem = new QGraphicsPolygonItem(oct, group);
				polyItem->setPos(pd.x, pd.y);
				padItem = polyItem;
			}
			else if (shape == "round" || shape == "ellipse")
			{
				padItem = new QGraphicsEllipseItem(
					pd.x - pd.width * 0.5, pd.y - pd.height * 0.5,
					pd.width, pd.height, group);
			}
			else
			{
				padItem = new QGraphicsRectItem(
					pd.x - pd.width * 0.5, pd.y - pd.height * 0.5,
					pd.width, pd.height, group);
			}

			padItem->setPen(padPen);
			padItem->setBrush(padBrush);
			padItem->setRotation(pd.rotation);

			if (throughHoleSync)
			{
				const qreal dd = qMin(pd.width, pd.height) * 0.45;
				const QPointF cc = (shape == "octagon") ? QPointF(0.0, 0.0) : QPointF(pd.x, pd.y);
				auto* drill = new QGraphicsEllipseItem(QRectF(cc.x() - dd * 0.5, cc.y() - dd * 0.5, dd, dd), padItem);
				drill->setPen(QPen(QColor("#192d3e"), 1.0));
				drill->setBrush(QBrush(QColor("#0f1720")));
				drill->setZValue(2);
			}

			if (isThtComponent)
			{
				const qreal drillDiameter = qMin(pd.width, pd.height) * 0.45;
				auto* drillHole = new QGraphicsEllipseItem(
					pd.x - drillDiameter * 0.5,
					pd.y - drillDiameter * 0.5,
					drillDiameter,
					drillDiameter,
					group
				);
				drillHole->setPen(QPen(QColor("#192d3e"), 1.0));
				drillHole->setBrush(QColor("#0f1720"));
				drillHole->setRotation(pd.rotation);
				drillHole->setZValue(2);
			}

			const QString key = QString("%1:%2").arg(c.reference).arg(padNum);
			const QString netName = pinToNet.value(key);

			padItem->setData(0, "Pad");
			padItem->setData(1, padNum);
			padItem->setData(2, netName);
			padItem->setData(3, throughHoleSync ? shape + "-tht" : shape);

			if (!netName.isEmpty())
			{
				netPadCenters[netName].append(group->mapToScene(QPointF(pd.x, pd.y)));
			}

			++padNum;
		}

		auto* refTxt = new QGraphicsSimpleTextItem(c.reference, group);
		refTxt->setBrush(QColor("#ffbd59"));
		QFont f("Segoe UI", 8);
		f.setBold(true);
		refTxt->setFont(f);
		refTxt->setPos(-refTxt->boundingRect().width() * 0.5, padBounds.top() - 18);

		++col;
		if (col >= 4)
		{
			col = 0;
			++row;
		}
	}

	for (QGraphicsItem* t : savedTracks)
		footprintScene->addItem(t);
	rebuildRatsnest(footprintScene);
}

static QList<ComponentLibrary> createBuiltInComponents()
{
	QList<ComponentLibrary> list;

	auto addItem = [&](const QString& id, const QString& type, const QString& name, const QString& prefix) {
		ComponentLibrary c;
		c.id = id;
		c.componentType = type;
		c.name = name;
		c.referencePrefix = prefix;
		c.symbol = nullptr;
		list.append(c);
		};

	// Pasif Elemanlar (SMD)
	addItem("builtin-resistor", "Resistor", "Resistor (Direnç)", "R");
	addItem("builtin-potentiometer", "Potentiometer", "Potentiometer (Potansiyometre)", "RV");
	addItem("builtin-capacitor", "Capacitor", "Capacitor (Kondansatör)", "C");
	addItem("builtin-inductor", "Inductor", "Inductor (Bobin)", "L");
	addItem("builtin-fuse", "Fuse", "Fuse (Sigorta)", "F");
	addItem("builtin-crystal", "Crystal / Oscillator", "Crystal (Kristal)", "Y");

	// Pasif Elemanlar (THT / Through-Hole)
	addItem("builtin-resistor-tht", "Resistor (THT)", "Resistor THT (Direnç)", "R");
	addItem("builtin-capacitor-tht", "Capacitor (THT)", "Capacitor THT (Kondansatör)", "C");
	addItem("builtin-inductor-tht", "Inductor (THT)", "Inductor THT (Bobin)", "L");
	addItem("builtin-fuse-tht", "Fuse (THT)", "Fuse THT (Sigorta)", "F");

	// Yarı İletkenler (SMD)
	addItem("builtin-diode", "Diode", "Diode (Diyot)", "D");
	addItem("builtin-led", "LED", "LED", "D");
	addItem("builtin-zener", "Zener Diode", "Zener Diode (Zener Diyot)", "D");
	addItem("builtin-schottky", "Schottky Diode", "Schottky Diode", "D");
	addItem("builtin-bjt-npn", "Transistor (BJT)", "NPN Transistor (BJT)", "Q");
	addItem("builtin-mosfet-n", "MOSFET", "N-MOSFET", "Q");

	// Yarı İletkenler (THT / Through-Hole)
	addItem("builtin-diode-tht", "Diode (THT)", "Diode THT (Diyot)", "D");
	addItem("builtin-led-tht", "LED (THT)", "LED THT", "D");
	addItem("builtin-bjt-npn-tht", "Transistor (BJT) (THT)", "NPN Transistor THT (BJT)", "Q");

	// Entegreler & Güç
	addItem("builtin-opamp", "Op-Amp", "Op-Amp", "U");
	addItem("builtin-mcu", "Microcontroller (MCU)", "MCU / IC", "U");
	addItem("builtin-vreg", "Voltage Regulator", "Voltage Regulator", "U");

	// Anahtar & Bağlantı (SMD & THT)
	addItem("builtin-switch", "Switch", "SPST Switch (Anahtar)", "SW");
	addItem("builtin-button", "Push Button", "Push Button (Buton)", "SW");
	addItem("builtin-connector-2p", "Pin Header", "Pin Header 1x2", "J");
	addItem("builtin-connector-2p-tht", "Pin Header (THT)", "Pin Header 1x2 THT", "J");
	addItem("builtin-battery", "Battery / Holder", "Battery (Pil)", "BT");

	// Semboller
	addItem("builtin-gnd", "Other", "GND (Toprak)", "GND");
	addItem("builtin-vcc", "Other", "VCC (+5V / +3.3V)", "PWR");

	return list;
}

static QStringList getComponentTypeList()
{
	return {
		// Pasif Elemanlar
		"Resistor",
		"Resistor (THT)",
		"Potentiometer",
		"Capacitor",
		"Capacitor (THT)",
		"Inductor",
		"Inductor (THT)",
		"Transformer",
		"Crystal / Oscillator",
		"Fuse",
		"Fuse (THT)",
		"Ferrite Bead",
		"Thermistor (NTC/PTC)",
		"Varistor (MOV)",

		// Yarı İletkenler & Aktif Elemanlar
		"Diode",
		"Diode (THT)",
		"LED",
		"LED (THT)",
		"Zener Diode",
		"Schottky Diode",
		"Bridge Rectifier",
		"Transistor (BJT)",
		"Transistor (BJT) (THT)",
		"MOSFET",
		"IGBT",
		"Thyristor / Triac",
		"Optocoupler",

		// Entegreler (IC)
		"IC (Integrated Circuit)",
		"Microcontroller (MCU)",
		"Op-Amp",
		"Voltage Regulator",
		"Logic Gate",
		"Memory / Flash",
		"ADC / DAC",
		"Motor Driver",

		// Bağlantı & Elektromekanik
		"Connector",
		"Pin Header",
		"Pin Header (THT)",
		"Terminal Block",
		"USB / RJ45 / Audio Jack",
		"Switch",
		"Push Button",
		"Relay",
		"Buzzer / Speaker",
		"Battery / Holder",
		"Test Point",
		"Mounting Hole",

		// Sensör & Diğer
		"Sensor",
		"Display / LCD / OLED",
		"Antenna",
		"Other"
	};
}

static void populateBuiltInSchematicFallback(SchematicScene* scene, const ComponentLibrary& comp)
{
	if (!scene)
		return;

	scene->clear();

	QPen bodyPen(QColor("#e3f2ff"), 2.2);
	QPen pinPen(QColor("#ffbd59"), 1.2);
	QBrush pinBrush(QColor("#ffbd59"));

	int pinCounter = 1;
	auto addPin = [&](qreal x, qreal y) {
		const qreal r = 3.5;
		auto* p = scene->addRect(x - r, y - r, r * 2, r * 2, pinPen, pinBrush);
		p->setData(0, "Pin");
		p->setData(1, pinCounter++);
		p->setZValue(5);
		};

	if (comp.id == "builtin-gnd" || comp.referencePrefix == "GND")
	{
		scene->addLine(0, -20, 0, 0, bodyPen);
		scene->addLine(-18, 0, 18, 0, bodyPen);
		scene->addLine(-12, 7, 12, 7, bodyPen);
		scene->addLine(-6, 14, 6, 14, bodyPen);
		addPin(0, -20);
	}
	else if (comp.id == "builtin-vcc" || comp.referencePrefix == "PWR")
	{
		scene->addLine(0, 20, 0, -10, bodyPen);
		scene->addLine(-14, -10, 14, -10, bodyPen);
		addPin(0, 20);
	}
	else if (comp.componentType == "Potentiometer")
	{
		scene->addRect(-30, -12, 60, 24, bodyPen);
		scene->addLine(-50, 0, -30, 0, bodyPen);
		scene->addLine(30, 0, 50, 0, bodyPen);
		scene->addLine(0, -30, 0, -12, bodyPen);
		scene->addLine(-5, -18, 0, -12, bodyPen);
		scene->addLine(5, -18, 0, -12, bodyPen);
		addPin(-50, 0);
		addPin(50, 0);
		addPin(0, -30);
	}
	else if (comp.componentType.startsWith("Resistor"))
	{
		scene->addRect(-30, -12, 60, 24, bodyPen);
		scene->addLine(-50, 0, -30, 0, bodyPen);
		scene->addLine(30, 0, 50, 0, bodyPen);
		addPin(-50, 0);
		addPin(50, 0);
	}
	else if (comp.componentType.startsWith("Capacitor"))
	{
		scene->addLine(-50, 0, -8, 0, bodyPen);
		scene->addLine(-8, -20, -8, 20, bodyPen);
		scene->addLine(8, -20, 8, 20, bodyPen);
		scene->addLine(8, 0, 50, 0, bodyPen);
		addPin(-50, 0);
		addPin(50, 0);
	}
	else if (comp.componentType.startsWith("Inductor"))
	{
		QPainterPath path;
		path.moveTo(-50, 0);
		path.lineTo(-32, 0);
		for (int i = 0; i < 4; ++i)
			path.arcTo(-32 + i * 16, -10, 16, 20, 180, -180);
		path.lineTo(50, 0);
		scene->addPath(path, bodyPen);
		addPin(-50, 0);
		addPin(50, 0);
	}
	else if (comp.componentType.startsWith("Fuse"))
	{
		scene->addRect(-28, -10, 56, 20, bodyPen);
		scene->addLine(-50, 0, 50, 0, bodyPen);
		addPin(-50, 0);
		addPin(50, 0);
	}
	else if (comp.componentType == "Crystal / Oscillator")
	{
		scene->addLine(-40, 0, -12, 0, bodyPen);
		scene->addLine(-12, -18, -12, 18, bodyPen);
		scene->addRect(-6, -20, 12, 40, bodyPen);
		scene->addLine(12, -18, 12, 18, bodyPen);
		scene->addLine(12, 0, 40, 0, bodyPen);
		addPin(-40, 0);
		addPin(40, 0);
	}
	else if (comp.componentType.contains("Diode") || comp.componentType.startsWith("LED"))
	{
		QPolygonF tri;
		tri << QPointF(-14, -14) << QPointF(-14, 14) << QPointF(14, 0);
		scene->addPolygon(tri, bodyPen);
		scene->addLine(14, -14, 14, 14, bodyPen);
		scene->addLine(-40, 0, -14, 0, bodyPen);
		scene->addLine(14, 0, 40, 0, bodyPen);
		addPin(-40, 0);
		addPin(40, 0);

		if (comp.componentType == "Zener Diode")
		{
			scene->addLine(14, -14, 20, -18, bodyPen);
			scene->addLine(14, 14, 8, 18, bodyPen);
		}
		else if (comp.componentType == "Schottky Diode")
		{
			scene->addLine(14, -14, 20, -14, bodyPen);
			scene->addLine(20, -14, 20, -8, bodyPen);
			scene->addLine(14, 14, 8, 14, bodyPen);
			scene->addLine(8, 14, 8, 8, bodyPen);
		}
		else if (comp.componentType.startsWith("LED"))
		{
			scene->addLine(4, -20, 16, -32, bodyPen);
			scene->addLine(16, -32, 10, -32, bodyPen);
			scene->addLine(16, -32, 16, -26, bodyPen);
			scene->addLine(14, -14, 26, -26, bodyPen);
			scene->addLine(26, -26, 20, -26, bodyPen);
			scene->addLine(26, -26, 26, -20, bodyPen);
		}
	}
	else if (comp.componentType.startsWith("Transistor (BJT)"))
	{
		scene->addEllipse(-24, -24, 48, 48, bodyPen);
		scene->addLine(-40, 0, -10, 0, bodyPen);
		scene->addLine(-10, -16, -10, 16, bodyPen);
		scene->addLine(-10, -8, 10, -20, bodyPen);
		scene->addLine(10, -20, 10, -40, bodyPen);
		scene->addLine(-10, 8, 10, 20, bodyPen);
		scene->addLine(10, 20, 10, 40, bodyPen);
		addPin(-40, 0);
		addPin(10, -40);
		addPin(10, 40);
	}
	else if (comp.componentType == "MOSFET")
	{
		scene->addLine(-40, 10, -14, 10, bodyPen);
		scene->addLine(-14, -18, -14, 18, bodyPen);
		scene->addLine(-7, -18, -7, 18, bodyPen);
		scene->addLine(-7, -14, 10, -14, bodyPen);
		scene->addLine(10, -14, 10, -40, bodyPen);
		scene->addLine(-7, 14, 10, 14, bodyPen);
		scene->addLine(10, 14, 10, 40, bodyPen);
		scene->addLine(-7, 0, 10, 0, bodyPen);
		scene->addLine(10, 0, 10, 14, bodyPen);
		addPin(-40, 10);
		addPin(10, -40);
		addPin(10, 40);
	}
	else if (comp.componentType == "Op-Amp")
	{
		QPolygonF tri;
		tri << QPointF(-30, -30) << QPointF(-30, 30) << QPointF(30, 0);
		scene->addPolygon(tri, bodyPen);
		scene->addLine(-50, -20, -30, -20, bodyPen);
		scene->addLine(-50, 20, -30, 20, bodyPen);
		scene->addLine(30, 0, 50, 0, bodyPen);
		addPin(-50, -20);
		addPin(-50, 20);
		addPin(50, 0);
	}
	else if (comp.componentType == "Switch")
	{
		scene->addLine(-40, 0, -14, 0, bodyPen);
		scene->addEllipse(-16, -3, 6, 6, bodyPen);
		scene->addLine(-10, -2, 14, -18, bodyPen);
		scene->addEllipse(10, -3, 6, 6, bodyPen);
		scene->addLine(16, 0, 40, 0, bodyPen);
		addPin(-40, 0);
		addPin(40, 0);
	}
	else if (comp.componentType == "Push Button")
	{
		scene->addLine(-40, 0, -16, 0, bodyPen);
		scene->addLine(16, 0, 40, 0, bodyPen);
		scene->addLine(-16, -12, 16, -12, bodyPen);
		scene->addLine(0, -12, 0, -26, bodyPen);
		scene->addLine(-8, -26, 8, -26, bodyPen);
		addPin(-40, 0);
		addPin(40, 0);
	}
	else if (comp.componentType == "Battery / Holder")
	{
		scene->addLine(-40, 0, -8, 0, bodyPen);
		scene->addLine(-8, -22, -8, 22, bodyPen);
		scene->addLine(8, -12, 8, 12, bodyPen);
		scene->addLine(8, 0, 40, 0, bodyPen);
		addPin(-40, 0);
		addPin(40, 0);
	}
	else if (comp.componentType.startsWith("Pin Header"))
	{
		scene->addRect(-20, -24, 40, 48, bodyPen);
		scene->addLine(-40, -10, -20, -10, bodyPen);
		scene->addLine(-40, 10, -20, 10, bodyPen);
		addPin(-40, -10);
		addPin(-40, 10);
	}
	else
	{
		scene->addRect(-30, -24, 60, 48, bodyPen);
		scene->addLine(-50, 0, -30, 0, bodyPen);
		scene->addLine(30, 0, 50, 0, bodyPen);
		addPin(-50, 0);
		addPin(50, 0);
	}
}

static void populateSchematicSceneFromJson(SchematicScene* scene, const QJsonArray& symbolData)
{
	if (!scene)
		return;

	scene->clear();

	for (const QJsonValue& val : symbolData)
	{
		if (!val.isObject())
			continue;

		QJsonObject obj = val.toObject();
		QString type = obj["type"].toString();
		QPointF pos(obj["posX"].toDouble(), obj["posY"].toDouble());
		QColor penColor(obj["color"].toString("#e3f2ff"));
		qreal penWidth = obj["width"].toDouble(2.0);
		if (penWidth <= 0.0)
			penWidth = 2.0;
		QPen pen(penColor, penWidth);

		if (type == "pin")
		{
			const qreal r = 3.5;
			QColor pinColor(obj["color"].toString("#ffbd59"));
			auto* item = scene->addRect(-r, -r, r * 2, r * 2, QPen(pinColor, 1.2), QBrush(pinColor));
			item->setData(0, "Pin");
			item->setData(1, obj["pinNumber"].toInt(1));
			item->setZValue(5);
			item->setPos(pos);
		}
		else if (type == "line")
		{
			auto* item = scene->addLine(obj["x1"].toDouble(), obj["y1"].toDouble(), obj["x2"].toDouble(), obj["y2"].toDouble(), pen);
			item->setPos(pos);
		}
		else if (type == "rect")
		{
			auto* item = scene->addRect(obj["x"].toDouble(), obj["y"].toDouble(), obj["w"].toDouble(), obj["h"].toDouble(), pen);
			if (obj["isPin"].toBool())
			{
				item->setData(0, "Pin");
				item->setData(1, obj["pinNumber"].toInt(1));
				item->setZValue(5);
			}
			item->setPos(pos);
		}
		else if (type == "ellipse")
		{
			auto* item = scene->addEllipse(obj["x"].toDouble(), obj["y"].toDouble(), obj["w"].toDouble(), obj["h"].toDouble(), pen);
			item->setPos(pos);
		}
		else if (type == "polygon")
		{
			QPolygonF poly;
			for (const QJsonValue& pv : obj["points"].toArray())
			{
				QJsonObject po = pv.toObject();
				poly << QPointF(po["x"].toDouble(), po["y"].toDouble());
			}
			auto* item = scene->addPolygon(poly, pen);
			item->setPos(pos);
		}
		else if (type == "path")
		{
			QPainterPath path;
			QJsonArray elems = obj["elements"].toArray();
			int i = 0;
			while (i < elems.size())
			{
				QJsonObject eo = elems[i].toObject();
				int t = eo["t"].toInt();
				qreal x = eo["x"].toDouble();
				qreal y = eo["y"].toDouble();
				if (t == QPainterPath::MoveToElement)
				{
					path.moveTo(x, y);
					++i;
				}
				else if (t == QPainterPath::LineToElement)
				{
					path.lineTo(x, y);
					++i;
				}
				else if (t == QPainterPath::CurveToElement && i + 2 < elems.size())
				{
					QJsonObject c1 = elems[i + 1].toObject();
					QJsonObject c2 = elems[i + 2].toObject();
					path.cubicTo(x, y, c1["x"].toDouble(), c1["y"].toDouble(), c2["x"].toDouble(), c2["y"].toDouble());
					i += 3;
				}
				else
				{
					++i;
				}
			}
			auto* item = scene->addPath(path, pen);
			item->setPos(pos);
		}
		else if (type == "text")
		{
			auto* item = scene->addSimpleText(obj["text"].toString());
			item->setBrush(penColor);
			QFont f = item->font();
			f.setPointSize(obj["fontSize"].toInt(8));
			item->setFont(f);
			item->setPos(pos);
		}
	}
}

static void openPadPropertiesDialog(QWidget* parent, FootprintPadData& pad, QAbstractGraphicsShapeItem* padItem)
{
	QDialog dlg(parent);
	dlg.setWindowTitle("Pad Properties");
	QFormLayout* form = new QFormLayout(&dlg);

	QSpinBox* widthSpin = new QSpinBox(&dlg);
	widthSpin->setRange(4, 200);
	widthSpin->setValue(qRound(pad.width));

	QSpinBox* heightSpin = new QSpinBox(&dlg);
	heightSpin->setRange(4, 200);
	heightSpin->setValue(qRound(pad.height));

	QDoubleSpinBox* strokeWidthSpin = new QDoubleSpinBox(&dlg);
	strokeWidthSpin->setRange(0.0, 12.0);
	strokeWidthSpin->setSingleStep(0.5);
	strokeWidthSpin->setValue(pad.strokeWidth);

	QComboBox* styleCombo = new QComboBox(&dlg);
	styleCombo->addItem("Solid", static_cast<int>(Qt::SolidLine));
	styleCombo->addItem("Dash", static_cast<int>(Qt::DashLine));
	styleCombo->addItem("Dot", static_cast<int>(Qt::DotLine));
	styleCombo->addItem("DashDot", static_cast<int>(Qt::DashDotLine));
	int styleIdx = styleCombo->findData(static_cast<int>(pad.strokeStyle));
	if (styleIdx >= 0) styleCombo->setCurrentIndex(styleIdx);

	QColor chosenColor = pad.strokeColor.isValid() ? pad.strokeColor : QColor("#ffbd59");
	QPushButton* colorBtn = new QPushButton(chosenColor.name().toUpper(), &dlg);
	QObject::connect(colorBtn, &QPushButton::clicked, &dlg, [&]() {
		QColor c = QColorDialog::getColor(chosenColor, &dlg, "Pad Stroke Color");
		if (c.isValid()) {
			chosenColor = c;
			colorBtn->setText(c.name().toUpper());
		}
		});

	form->addRow("Width:", widthSpin);
	form->addRow("Height:", heightSpin);
	form->addRow("Stroke Width:", strokeWidthSpin);
	form->addRow("Stroke Style:", styleCombo);
	form->addRow("Stroke Color:", colorBtn);

	QDialogButtonBox* btns = new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Cancel, &dlg);
	form->addRow(btns);
	QObject::connect(btns, &QDialogButtonBox::accepted, &dlg, &QDialog::accept);
	QObject::connect(btns, &QDialogButtonBox::rejected, &dlg, &QDialog::reject);

	if (dlg.exec() == QDialog::Accepted)
	{
		pad.width = widthSpin->value();
		pad.height = heightSpin->value();
		pad.strokeWidth = strokeWidthSpin->value();
		pad.strokeStyle = static_cast<Qt::PenStyle>(styleCombo->currentData().toInt());
		pad.strokeColor = chosenColor;

		if (padItem)
		{
			QPen pen(pad.strokeColor, pad.strokeWidth, pad.strokeStyle);
			padItem->setPen(pen);
			if (auto* rectPad = dynamic_cast<QGraphicsRectItem*>(padItem))
			{
				QPointF c = rectPad->rect().center();
				rectPad->setRect(c.x() - pad.width * 0.5, c.y() - pad.height * 0.5, pad.width, pad.height);
			}
			else if (auto* ellPad = dynamic_cast<QGraphicsEllipseItem*>(padItem))
			{
				QPointF c = ellPad->rect().center();
				ellPad->setRect(c.x() - pad.width * 0.5, c.y() - pad.height * 0.5, pad.width, pad.height);
			}
		}
	}
}

static void populateFootprintSceneFromPads(FootprintScene* scene, const QList<FootprintPadData>& pads)
{
	if (!scene)
		return;

	scene->clear();

	int padNum = 1;
	for (const FootprintPadData& pd : pads)
	{
		QPen padPen(
			pd.strokeColor.isValid() ? pd.strokeColor : QColor("#ffbd59"),
			pd.strokeWidth > 0.0 ? pd.strokeWidth : 1.0,
			pd.strokeStyle
		);
		QBrush padBrush(QColor("#d9534f"));

		QAbstractGraphicsShapeItem* padItem = nullptr;

		// Genişlik/yükseklik oranı ve bayraklara göre sekizgen/yuvarlak/dikdörtgen seçimi
		//const bool isSquareLike = qAbs(pd.width - pd.height) < 0.5;
		QString shape = pd.shapeType.trimmed().toLower();
		const bool throughHole = shape.endsWith("-tht");
		if (throughHole)
			shape.chop(4);
		if (shape == "octagon")
		{
			const qreal r = qMin(pd.width, pd.height) * 0.5;
			const qreal cut = r * 0.41421356;
			QPolygonF oct;
			oct << QPointF(-cut, -r) << QPointF(cut, -r)
				<< QPointF(r, -cut) << QPointF(r, cut)
				<< QPointF(cut, r) << QPointF(-cut, r)
				<< QPointF(-r, cut) << QPointF(-r, -cut);
			auto* polyItem = scene->addPolygon(oct, padPen, padBrush);
			polyItem->setPos(pd.x, pd.y);
			padItem = polyItem;
		}
		else if (shape == "round" || shape == "ellipse" || (shape.isEmpty() && pd.isRound))
		{
			padItem = scene->addEllipse(
				pd.x - pd.width * 0.5, pd.y - pd.height * 0.5,
				pd.width, pd.height, padPen, padBrush);
		}
		else
		{
			padItem = scene->addRect(
				pd.x - pd.width * 0.5, pd.y - pd.height * 0.5,
				pd.width, pd.height, padPen, padBrush);
		}

		if (padItem)
		{
			padItem->setRotation(pd.rotation);
			padItem->setFlag(QGraphicsItem::ItemIsMovable, true);
			if (throughHole)
			{
				const qreal dd = qMin(pd.width, pd.height) * 0.45;
				const QPointF cc = (shape == "octagon") ? QPointF(0.0, 0.0) : QPointF(pd.x, pd.y);
				auto* drill = new QGraphicsEllipseItem(QRectF(cc.x() - dd * 0.5, cc.y() - dd * 0.5, dd, dd), padItem);
				drill->setPen(QPen(QColor("#192d3e"), 1.0));
				drill->setBrush(QBrush(QColor("#0f1720")));
				drill->setZValue(2);
			}
			padItem->setData(3, throughHole ? shape + "-tht" : shape);
			padItem->setFlag(QGraphicsItem::ItemIsSelectable, true);
			padItem->setData(0, "Pad");
			padItem->setData(1, pd.isRound);
			padItem->setData(2, padNum++);
		}
	}
}

static void populateFootprintSceneFromComponent(FootprintScene* scene, const ComponentLibrary& comp)
{
	if (!scene)
		return;

	const QString idLower = comp.id.trimmed().toLower();
	const QString prefixUpper = comp.referencePrefix.trimmed().toUpper();
	const QString type = comp.componentType.trimmed();
	const bool isBuiltIn = idLower.startsWith("builtin-");
	const bool isTht = idLower.endsWith("-tht") || type.contains("THT", Qt::CaseInsensitive);

	if (!comp.footprintPads.isEmpty())
	{
		populateFootprintSceneFromPads(scene, comp.footprintPads);
		return;
	}

	// Kullanıcı bileşeninde footprintPads boşsa bile sahneyi tamamen öldürme;
	// en azından varsayılan 2-pad yerleşimi göster ki düzenlenebilir olsun.
	QList<FootprintPadData> pads;
	QRectF silkBounds(-42, -20, 84, 40);

	const qreal padSize = isTht ? 22.0 : 16.0;
	const bool roundPad = isTht;

	if (!isBuiltIn)
	{
		pads << FootprintPadData{ -30.0, 0.0, padSize, padSize, 0.0, roundPad, roundPad ? "round" : "rect" };
		pads << FootprintPadData{ 30.0, 0.0, padSize, padSize, 0.0, roundPad, roundPad ? "round" : "rect" };
		silkBounds = QRectF(-46, -22, 92, 44);
		populateFootprintSceneFromPads(scene, pads);
		auto* silk = scene->addRect(silkBounds, QPen(QColor("#e3f2ff"), 1.2));
		silk->setFlag(QGraphicsItem::ItemIsSelectable, true);
		return;
	}

	if (idLower == "builtin-gnd" || prefixUpper == "GND" || idLower == "builtin-vcc" || prefixUpper == "PWR")
	{
		pads << FootprintPadData{ 0.0, 0.0, 14.0, 14.0, 0.0, true, "round" };
		silkBounds = QRectF(-24, -24, 48, 48);
	}
	else if (type == "Potentiometer" || prefixUpper == "RV")
	{
		pads << FootprintPadData{ -34.0,  14.0, padSize, padSize, 0.0, roundPad, roundPad ? "round" : "rect" };
		pads << FootprintPadData{ 34.0,  14.0, padSize, padSize, 0.0, roundPad, roundPad ? "round" : "rect" };
		pads << FootprintPadData{ 0.0, -18.0, padSize, padSize, 0.0, roundPad, roundPad ? "round" : "rect" };
		silkBounds = QRectF(-52, -34, 104, 66);
	}
	else if (type.startsWith("Transistor (BJT)") || type == "MOSFET" || type == "Voltage Regulator")
	{
		pads << FootprintPadData{ -28.0,  14.0, padSize, padSize, 0.0, roundPad, roundPad ? "round" : "rect" };
		pads << FootprintPadData{ 0.0, -16.0, padSize, padSize, 0.0, roundPad, roundPad ? "round" : "rect" };
		pads << FootprintPadData{ 28.0,  14.0, padSize, padSize, 0.0, roundPad, roundPad ? "round" : "rect" };
		silkBounds = QRectF(-46, -34, 92, 66);
	}
	else if (type.startsWith("Pin Header") || type == "Connector" || prefixUpper == "J")
	{
		const qreal thtSize = 22.0;
		pads << FootprintPadData{ -24.0, -24.0, thtSize, thtSize, 0.0, true, "round" };
		pads << FootprintPadData{ -24.0,   0.0, thtSize, thtSize, 0.0, true, "round" };
		pads << FootprintPadData{ -24.0,  24.0, thtSize, thtSize, 0.0, true, "round" };
		pads << FootprintPadData{ 24.0, -24.0, thtSize, thtSize, 0.0, true, "round" };
		pads << FootprintPadData{ 24.0,   0.0, thtSize, thtSize, 0.0, true, "round" };
		pads << FootprintPadData{ 24.0,  24.0, thtSize, thtSize, 0.0, true, "round" };
		silkBounds = QRectF(-44, -42, 88, 84);
	}
	else if (type == "Microcontroller (MCU)" || type == "IC (Integrated Circuit)" || type == "Op-Amp")
	{
		const qreal pitchY = 22.0;
		for (int i = 0; i < 4; ++i)
		{
			qreal y = (i - 1.5) * pitchY;
			pads << FootprintPadData{ -40.0, y, 14.0, 18.0, 0.0, false, "rect" };
			pads << FootprintPadData{ 40.0, y, 14.0, 18.0, 0.0, false, "rect" };
		}
		silkBounds = QRectF(-30, -52, 60, 104);
	}
	else if (type == "Push Button" || type == "Switch")
	{
		pads << FootprintPadData{ -32.0, -24.0, 20.0, 20.0, 0.0, true, "round" };
		pads << FootprintPadData{ 32.0, -24.0, 20.0, 20.0, 0.0, true, "round" };
		pads << FootprintPadData{ -32.0,  24.0, 20.0, 20.0, 0.0, true, "round" };
		pads << FootprintPadData{ 32.0,  24.0, 20.0, 20.0, 0.0, true, "round" };
		silkBounds = QRectF(-48, -40, 96, 80);
	}
	else if (type == "Crystal / Oscillator" || prefixUpper == "Y")
	{
		pads << FootprintPadData{ -30.0, 0.0, padSize, padSize, 0.0, roundPad, roundPad ? "round" : "rect" };
		pads << FootprintPadData{ 30.0, 0.0, padSize, padSize, 0.0, roundPad, roundPad ? "round" : "rect" };
		silkBounds = QRectF(-48, -26, 96, 52);
	}
	else
	{
		pads << FootprintPadData{ -30.0, 0.0, padSize, padSize, 0.0, roundPad, roundPad ? "round" : "rect" };
		pads << FootprintPadData{ 30.0, 0.0, padSize, padSize, 0.0, roundPad, roundPad ? "round" : "rect" };
		silkBounds = QRectF(-46, -22, 92, 44);
	}

	populateFootprintSceneFromPads(scene, pads);

	if (isTht)
	{
		for (const FootprintPadData& pd : pads)
		{
			if (!pd.isRound)
				continue;
			const qreal drill = qMin(pd.width, pd.height) * 0.45;
			auto* hole = scene->addEllipse(
				pd.x - drill * 0.5, pd.y - drill * 0.5, drill, drill,
				QPen(QColor("#192d3e"), 1.0), QBrush(QColor("#0f1720"))
			);
			hole->setZValue(2);
		}
	}

	auto* silk = scene->addRect(silkBounds, QPen(QColor("#e3f2ff"), 1.2));
	silk->setFlag(QGraphicsItem::ItemIsSelectable, true);
}

static void syncModelsTo3DViewport(QQuickWidget* threeDViewport, const QList<Model3DItemData>& models)
{
	if (!threeDViewport)
		return;

	if (threeDViewport->status() == QQuickWidget::Loading)
	{
		QList<Model3DItemData> deferred = models;
		QTimer::singleShot(50, threeDViewport, [threeDViewport, deferred]() {
			syncModelsTo3DViewport(threeDViewport, deferred);
			});
		return;
	}

	QQuickItem* rootObj = threeDViewport->rootObject();
	if (!rootObj)
		return;

	QVariantList modelList;
	for (const Model3DItemData& m : models)
	{
		QVariantMap map;
		map["type"] = m.type;
		map["posX"] = m.position.x();
		map["posY"] = m.position.y();
		map["posZ"] = m.position.z();
		map["scaleX"] = m.scale.x();
		map["scaleY"] = m.scale.y();
		map["scaleZ"] = m.scale.z();
		map["rotX"] = m.rotation.x();
		map["rotY"] = m.rotation.y();
		map["rotZ"] = m.rotation.z();
		map["color"] = m.color;
		map["stepFilePath"] = m.stepFilePath;
		modelList.append(map);
	}

	QMetaObject::invokeMethod(rootObj, "clearModels");
	if (!modelList.isEmpty())
		QMetaObject::invokeMethod(rootObj, "loadModels", Q_ARG(QVariant, modelList));
}

// =============================================================================
// PROJE KAYDETME VE YAZDIRMA
// =============================================================================

// Yazdırma sırasında şemanın arka plan ızgarası çizilmesin (drawBackground okur)
static bool s_printingScene = false;

static QJsonArray pathElementsToJson(const QPainterPath& path)
{
	QJsonArray arr;
	for (int i = 0; i < path.elementCount(); ++i)
	{
		const QPainterPath::Element el = path.elementAt(i);
		QJsonObject o;
		o["t"] = static_cast<int>(el.type);
		o["x"] = el.x;
		o["y"] = el.y;
		arr.append(o);
	}
	return arr;
}

static QJsonObject pointToJson(const QPointF& p)
{
	QJsonObject o;
	o["x"] = p.x();
	o["y"] = p.y();
	return o;
}

// Projeyi tek dosyaya (JSON) yazar: şematik yerleşim, wire'lar, footprint konumları, board, yollar ve serbest pad'ler
static bool saveProjectFile(const QString& filePath, const QString& projectName,
	pcb_lite_scene* schematicScene, FootprintScene* footprintScene)
{
	QJsonObject root;
	root["project"] = projectName;
	root["version"] = 1;
	root["savedAt"] = QDateTime::currentDateTime().toString(Qt::ISODate);

	// --- Şematik ---
	QJsonArray comps;
	QJsonArray wires;
	if (schematicScene)
	{
		for (const PlacedComponentData& c : schematicScene->placedComponents())
		{
			if (!c.group)
				continue;
			QJsonObject o;
			o["reference"] = c.reference;
			o["componentId"] = c.componentId;
			o["componentType"] = c.componentType;
			o["name"] = c.name;
			o["posX"] = c.group->pos().x();
			o["posY"] = c.group->pos().y();
			o["rotation"] = c.group->rotation();
			o["showRef"] = c.showRef;
			o["showName"] = c.showName;
			o["fontFamily"] = c.fontFamily;
			o["fontSize"] = c.fontSize;
			o["fontBold"] = c.fontBold;
			o["fontItalic"] = c.fontItalic;
			o["refColor"] = c.refColor.name(QColor::HexArgb);
			o["nameColor"] = c.nameColor.name(QColor::HexArgb);
			comps.append(o);
		}
		for (const WireData& w : schematicScene->wires())
		{
			QJsonObject o;
			o["name"] = w.name;
			o["showName"] = w.showName;
			o["fontSize"] = w.fontSize;
			o["color"] = w.color.name(QColor::HexArgb);
			QJsonArray pts;
			for (const QPointF& pt : w.points)
				pts.append(pointToJson(pt));
			o["points"] = pts;
			wires.append(o);
		}
	}
	QJsonObject schem;
	schem["components"] = comps;
	schem["wires"] = wires;
	root["schematic"] = schem;

	// --- Footprint ---
	QJsonArray placements;
	QJsonArray boards;
	QJsonArray tracks;
	QJsonArray pads;
	if (footprintScene)
	{
		for (QGraphicsItem* it : footprintScene->items())
		{
			if (!it)
				continue;
			const QString tag = it->data(0).toString();

			if (tag == "FootprintComponent")
			{
				QJsonObject o;
				o["reference"] = it->data(1).toString();
				o["posX"] = it->pos().x();
				o["posY"] = it->pos().y();
				o["rotation"] = it->rotation();
				placements.append(o);
			}
			else if (tag == "BoardOutline" && (it->flags() & QGraphicsItem::ItemIsSelectable))
			{
				QJsonObject o;
				o["posX"] = it->pos().x();
				o["posY"] = it->pos().y();
				o["rotation"] = it->rotation();
				if (auto* r = qgraphicsitem_cast<QGraphicsRectItem*>(it))
				{
					o["kind"] = "rect";
					o["x"] = r->rect().x(); o["y"] = r->rect().y();
					o["w"] = r->rect().width(); o["h"] = r->rect().height();
				}
				else if (auto* e = qgraphicsitem_cast<QGraphicsEllipseItem*>(it))
				{
					o["kind"] = "ellipse";
					o["x"] = e->rect().x(); o["y"] = e->rect().y();
					o["w"] = e->rect().width(); o["h"] = e->rect().height();
				}
				else if (auto* pg = qgraphicsitem_cast<QGraphicsPolygonItem*>(it))
				{
					o["kind"] = "polygon";
					QJsonArray pts;
					for (const QPointF& pt : pg->polygon())
						pts.append(pointToJson(pt));
					o["points"] = pts;
				}
				else if (auto* ln = qgraphicsitem_cast<QGraphicsLineItem*>(it))
				{
					o["kind"] = "line";
					o["x1"] = ln->line().x1(); o["y1"] = ln->line().y1();
					o["x2"] = ln->line().x2(); o["y2"] = ln->line().y2();
				}
				else if (auto* pa = qgraphicsitem_cast<QGraphicsPathItem*>(it))
				{
					o["kind"] = "path";
					o["elements"] = pathElementsToJson(pa->path());
				}
				else
				{
					continue;
				}
				boards.append(o);
			}
			else if (tag == "Track")
			{
				auto* pathItem = qgraphicsitem_cast<QGraphicsPathItem*>(it);
				if (!pathItem)
					continue;
				QJsonObject o;
				o["net"] = it->data(2).toString();
				o["width"] = pathItem->pen().widthF();
				o["elements"] = pathElementsToJson(pathItem->path());
				tracks.append(o);
			}
			else if (tag == "Pad" && it->parentItem() == nullptr)
			{
				const QRectF r = it->boundingRect();
				const QPointF c = it->mapToScene(r.center());
				QJsonObject o;
				o["x"] = c.x();
				o["y"] = c.y();
				o["w"] = r.width();
				o["h"] = r.height();
				o["rotation"] = it->rotation();
				o["shape"] = it->data(3).toString();
				o["net"] = it->data(2).toString();
				pads.append(o);
			}
		}
	}
	QJsonObject fp;
	fp["placements"] = placements;
	fp["boards"] = boards;
	fp["tracks"] = tracks;
	fp["pads"] = pads;
	root["footprint"] = fp;

	QFile file(filePath);
	if (!file.open(QIODevice::WriteOnly))
		return false;
	file.write(QJsonDocument(root).toJson(QJsonDocument::Indented));
	return true;
}

// Yazdırma için: ekranda açık renkli öğeleri siyaha, çok koyu dolguları açık griye çevirir (geri alma listesi döner)
static void makePaperColors(QGraphicsScene* scene, QList<std::function<void()>>& restore)
{
	const QList<QGraphicsItem*> all = scene->items();
	for (QGraphicsItem* it : all)
	{
		if (auto* sh = dynamic_cast<QAbstractGraphicsShapeItem*>(it))
		{
			const QPen oldPen = sh->pen();
			const QBrush oldBrush = sh->brush();
			QPen np = oldPen;
			if (oldPen.style() != Qt::NoPen && oldPen.color().lightness() > 100)
				np.setColor(Qt::black);
			QBrush nb = oldBrush;
			if (oldBrush.style() != Qt::NoBrush)
			{
				const int l = oldBrush.color().lightness();
				if (l < 60)
					nb = QBrush(QColor(225, 225, 225));
				else if (l > 180)
					nb = QBrush(Qt::black);
			}
			sh->setPen(np);
			sh->setBrush(nb);
			restore.append([sh, oldPen, oldBrush]() { sh->setPen(oldPen); sh->setBrush(oldBrush); });
		}
		else if (auto* ln = dynamic_cast<QGraphicsLineItem*>(it))
		{
			const QPen oldPen = ln->pen();
			QPen np = oldPen;
			if (oldPen.color().lightness() > 100)
				np.setColor(Qt::black);
			ln->setPen(np);
			restore.append([ln, oldPen]() { ln->setPen(oldPen); });
		}
		else if (auto* st = dynamic_cast<QGraphicsSimpleTextItem*>(it))
		{
			const QBrush oldBrush = st->brush();
			if (oldBrush.color().lightness() > 100)
				st->setBrush(QBrush(Qt::black));
			restore.append([st, oldBrush]() { st->setBrush(oldBrush); });
		}
		else if (auto* tx = dynamic_cast<QGraphicsTextItem*>(it))
		{
			const QColor oldColor = tx->defaultTextColor();
			if (oldColor.lightness() > 100)
				tx->setDefaultTextColor(Qt::black);
			restore.append([tx, oldColor]() { tx->setDefaultTextColor(oldColor); });
		}
	}
}

// Proje bilgileri: antet ve revizyon tablosunda kullanılır
struct ProjectInfo
{
	QString projectName;
	QString drawnBy;
	QString approvedBy;
	QString scale;
	QString revision;
	QString revDescription;
	QString date;
};

// Yazdırma, PDF ve önizleme için bir sayfanın kaynağı: sahne veya 3D görüntüsü
struct ProjectSheetSource
{
	QString title;
	QGraphicsScene* scene = nullptr;
	QImage image;
};

// Tek bir A3 yatay pafta sayfasını verilen painter'a çizer (yazıcı, PDF ve önizleme için ortak)
static void paintProjectSheet(QPainter& painter, const ProjectInfo& info,
	const ProjectSheetSource& src, int index, int count)
{
	const QPaintDevice* device = painter.device();
	const qreal pxPerMm = device->logicalDpiX() / 25.4;
	const QRectF pageArea(0, 0, device->width(), device->height());

	// Pafta yapısı: dış çerçeve, bölge şeridi, iç çerçeve, antet ve revizyon tablosu
	const QRectF outer = pageArea.adjusted(10 * pxPerMm, 10 * pxPerMm, -10 * pxPerMm, -10 * pxPerMm);
	const QRectF inner = outer.adjusted(6 * pxPerMm, 6 * pxPerMm, -6 * pxPerMm, -6 * pxPerMm);
	const qreal tbW = 180.0 * pxPerMm;
	const qreal tbH = 40.0 * pxPerMm;
	const qreal revH = 22.0 * pxPerMm;
	const QRectF titleBlock(inner.right() - tbW, inner.bottom() - tbH, tbW, tbH);
	const QRectF revBlock(titleBlock.left(), titleBlock.top() - revH, tbW, revH);
	const QRectF drawArea(inner.left(), inner.top(), inner.width(), revBlock.top() - inner.top());

	auto drawCell = [&](const QRectF& r, const QString& label, const QString& value, qreal valuePt, bool bold) {
		painter.setPen(QPen(Qt::black, 0.15 * pxPerMm));
		painter.setBrush(Qt::NoBrush);
		painter.drawRect(r);
		QFont lf("Arial");
		lf.setPointSizeF(5.5);
		painter.setFont(lf);
		painter.drawText(r.adjusted(1.5 * pxPerMm, 1.0 * pxPerMm, -1.5 * pxPerMm, 0), Qt::AlignLeft | Qt::AlignTop, label);
		QFont vf("Arial");
		vf.setPointSizeF(valuePt);
		vf.setBold(bold);
		painter.setFont(vf);
		painter.drawText(r.adjusted(1.5 * pxPerMm, 0, -1.5 * pxPerMm, -1.0 * pxPerMm), Qt::AlignLeft | Qt::AlignBottom, value);
		};

	painter.setPen(QPen(Qt::black, 0.25 * pxPerMm));
	painter.setBrush(Qt::NoBrush);
	painter.drawRect(outer);
	painter.drawRect(inner);

	// Bölge işaretleri: üst/alt şeritte 1-8, sol/sağ şeritte A-F
	const int cols = 8;
	const int rows = 6;
	const qreal stripW = 6.0 * pxPerMm;
	QFont zf("Arial");
	zf.setPointSizeF(6.0);
	painter.setFont(zf);
	for (int c = 0; c < cols; ++c)
	{
		const qreal x0 = inner.left() + c * inner.width() / cols;
		const qreal x1 = inner.left() + (c + 1) * inner.width() / cols;
		painter.drawText(QRectF(x0, outer.top(), x1 - x0, stripW), Qt::AlignCenter, QString::number(c + 1));
		painter.drawText(QRectF(x0, inner.bottom(), x1 - x0, stripW), Qt::AlignCenter, QString::number(c + 1));
		painter.drawLine(QPointF(x0, outer.top()), QPointF(x0, inner.top()));
		painter.drawLine(QPointF(x0, inner.bottom()), QPointF(x0, outer.bottom()));
	}
	for (int r = 0; r < rows; ++r)
	{
		const qreal y0 = inner.top() + r * inner.height() / rows;
		const qreal y1 = inner.top() + (r + 1) * inner.height() / rows;
		const QString letter = QString(QChar('A' + r));
		painter.drawText(QRectF(outer.left(), y0, stripW, y1 - y0), Qt::AlignCenter, letter);
		painter.drawText(QRectF(inner.right(), y0, stripW, y1 - y0), Qt::AlignCenter, letter);
		painter.drawLine(QPointF(outer.left(), y0), QPointF(inner.left(), y0));
		painter.drawLine(QPointF(inner.right(), y0), QPointF(outer.right(), y0));
	}

	// Çizim alanı
	const QRectF target = drawArea.adjusted(4 * pxPerMm, 4 * pxPerMm, -4 * pxPerMm, -4 * pxPerMm);
	if (src.scene)
	{
		QRectF srcRect = src.scene->itemsBoundingRect();
		srcRect = srcRect.isEmpty() ? QRectF(-200, -150, 400, 300) : srcRect.adjusted(-20, -20, 20, 20);

		const QList<QGraphicsItem*> selected = src.scene->selectedItems();
		src.scene->clearSelection();
		QList<std::function<void()>> restore;
		makePaperColors(src.scene, restore);

		s_printingScene = true;
		src.scene->render(&painter, target, srcRect, Qt::KeepAspectRatio);
		s_printingScene = false;

		for (const auto& undo : restore)
			undo();
		for (QGraphicsItem* it : selected)
			it->setSelected(true);
	}
	else if (!src.image.isNull())
	{
		QRectF dst(QPointF(0, 0), QSizeF(src.image.size()).scaled(target.size(), Qt::KeepAspectRatio));
		dst.moveCenter(target.center());
		painter.drawImage(dst, src.image);
	}
	else
	{
		painter.setPen(QColor(120, 120, 120));
		QFont mf("Arial");
		mf.setPointSizeF(10);
		painter.setFont(mf);
		painter.drawText(target, Qt::AlignCenter, "3D view not captured. Open the 3D mode and try again.");
	}

	// Antet (proje ve sayfa bilgileri)
	drawCell(QRectF(titleBlock.left(), titleBlock.top(), tbW, tbH * 0.4), "PROJECT", info.projectName, 14, true);
	const qreal r2y = titleBlock.top() + tbH * 0.4;
	const qreal r2h = tbH * 0.3;
	drawCell(QRectF(titleBlock.left(), r2y, tbW / 3, r2h), "DOCUMENT", src.title, 9, true);
	drawCell(QRectF(titleBlock.left() + tbW / 3, r2y, tbW / 3, r2h), "DATE", info.date, 9, false);
	drawCell(QRectF(titleBlock.left() + 2 * tbW / 3, r2y, tbW / 3, r2h), "SCALE", info.scale, 9, false);
	const qreal r3y = r2y + r2h;
	const qreal r3h = tbH * 0.3;
	drawCell(QRectF(titleBlock.left(), r3y, tbW / 3, r3h), "DRAWN BY", info.drawnBy, 9, false);
	drawCell(QRectF(titleBlock.left() + tbW / 3, r3y, tbW / 3, r3h), "APPROVED BY", info.approvedBy, 9, false);
	drawCell(QRectF(titleBlock.left() + 2 * tbW / 3, r3y, tbW / 3, r3h), "SHEET",
		QString("%1 / %2").arg(index + 1).arg(count), 9, true);

	// Revizyon tablosu
	const QStringList revHeaders = { "REV", "DATE", "DESCRIPTION", "APPROVED" };
	const QStringList revValues = { info.revision, info.date, info.revDescription, info.approvedBy };
	const qreal revFractions[] = { 0.10, 0.20, 0.50, 0.20 };
	const qreal revRowH = revH / 2.0;
	qreal rx = revBlock.left();
	for (int c = 0; c < 4; ++c)
	{
		const qreal cw = tbW * revFractions[c];
		drawCell(QRectF(rx, revBlock.top(), cw, revRowH), revHeaders[c], "", 6, false);
		drawCell(QRectF(rx, revBlock.top() + revRowH, cw, revRowH), "", revValues[c], 8, false);
		rx += cw;
	}
}

static QList<ProjectSheetSource> buildProjectSheets(QGraphicsScene* schematic, QGraphicsScene* footprint, const QImage& threeD)
{
	ProjectSheetSource schem;
	schem.title = "Schematic";
	schem.scene = schematic;

	ProjectSheetSource fp;
	fp.title = "Footprint & Board";
	fp.scene = footprint;

	ProjectSheetSource view3d;
	view3d.title = "3D View";
	view3d.image = threeD;

	QList<ProjectSheetSource> sheets;
	sheets.append(schem);
	sheets.append(fp);
	sheets.append(view3d);
	return sheets;
}

// Yazdırılacak sayfalar: 3D görüntüsü alınamadıysa 3D sayfası basılmaz
static QList<ProjectSheetSource> printableSheets(const QList<ProjectSheetSource>& all)
{
	QList<ProjectSheetSource> out;
	for (const ProjectSheetSource& s : all)
	{
		if (s.scene || !s.image.isNull())
			out.append(s);
	}
	return out;
}

static void printProjectSheets(QWidget* parent, const ProjectInfo& info, const QList<ProjectSheetSource>& sheets)
{
	QPrinter printer(QPrinter::HighResolution);
	printer.setPageSize(QPageSize(QPageSize::A3));
	printer.setPageOrientation(QPageLayout::Landscape);

	QPrintDialog dialog(&printer, parent);
	dialog.setWindowTitle("Print Project");
	if (dialog.exec() != QDialog::Accepted)
		return;

	QPainter painter(&printer);
	if (!painter.isActive())
		return;

	for (int i = 0; i < sheets.size(); ++i)
	{
		if (i > 0)
			printer.newPage();
		paintProjectSheet(painter, info, sheets[i], i, sheets.size());
	}
	painter.end();
}

static bool saveProjectPdf(const QString& filePath, const ProjectInfo& info, const QList<ProjectSheetSource>& sheets)
{
	QPdfWriter writer(filePath);
	writer.setResolution(300);
	writer.setPageSize(QPageSize(QPageSize::A3));
	writer.setPageOrientation(QPageLayout::Landscape);

	QPainter painter(&writer);
	if (!painter.isActive())
		return false;

	for (int i = 0; i < sheets.size(); ++i)
	{
		if (i > 0)
			writer.newPage();
		paintProjectSheet(painter, info, sheets[i], i, sheets.size());
	}
	painter.end();
	return true;
}

// Önizleme: sayfa, verilen genişliğe göre (A3 oranında) doğrudan o çözünürlükte çizilir
static QImage renderProjectSheetPreview(const ProjectInfo& info, const ProjectSheetSource& src, int index, int count, int pixelWidth)
{
	const int w = pixelWidth;
	const int h = qRound(w * 297.0 / 420.0);
	QImage img(w, h, QImage::Format_RGB32);
	const int dotsPerMeter = qRound(w / 420.0 * 1000.0);
	img.setDotsPerMeterX(dotsPerMeter);
	img.setDotsPerMeterY(dotsPerMeter);
	img.fill(Qt::white);

	QPainter painter(&img);
	paintProjectSheet(painter, info, src, index, count);
	painter.end();
	return img;
}

// Önizleme alanı: boyut değişince yeniden çizilmesi için bildirim verir
class ProjectPreviewScroll : public QScrollArea
{
public:
	std::function<void()> onResized;

protected:
	void resizeEvent(QResizeEvent* event) override
	{
		QScrollArea::resizeEvent(event);
		if (onResized)
			onResized();
	}
};

// Print Project: ön izleme penceresi (proje bilgileri, Schematic / Footprint / 3D sekmeleri),
// PDF Format işaretliyse PDF kaydedilir, işaretli değilse yazıcı penceresi açılır
static void showProjectPreview(QWidget* parent, const QString& projectName, const QString& projectPath,
	QGraphicsScene* schematic, QGraphicsScene* footprint, QQuickWidget* threeD)
{
	const QImage threeDImage = threeD ? threeD->grabFramebuffer() : QImage();
	const QList<ProjectSheetSource> sheets = buildProjectSheets(schematic, footprint, threeDImage);

	ProjectInfo info;
	info.projectName = projectName;
	info.scale = "NTS";
	info.revision = "A";
	info.revDescription = "Initial release";
	info.date = QDateTime::currentDateTime().toString("dd.MM.yyyy");

	QDialog dlg(parent);
	dlg.setWindowTitle("Print Preview");
	dlg.resize(1150, 800);

	// Sol panel: proje bilgileri
	QGroupBox* infoBox = new QGroupBox("Project Information", &dlg);
	infoBox->setMaximumWidth(300);
	QFormLayout* form = new QFormLayout(infoBox);
	QLineEdit* nameEdit = new QLineEdit(info.projectName, infoBox);
	QLineEdit* drawnEdit = new QLineEdit(infoBox);
	QLineEdit* approvedEdit = new QLineEdit(infoBox);
	QLineEdit* scaleEdit = new QLineEdit(info.scale, infoBox);
	QLineEdit* revEdit = new QLineEdit(info.revision, infoBox);
	QLineEdit* revDescEdit = new QLineEdit(info.revDescription, infoBox);
	QLineEdit* dateEdit = new QLineEdit(info.date, infoBox);
	drawnEdit->setPlaceholderText("e.g. Alperen");
	approvedEdit->setPlaceholderText("e.g. Supervisor");
	form->addRow("Project Name:", nameEdit);
	form->addRow("Drawn By:", drawnEdit);
	form->addRow("Approved By:", approvedEdit);
	form->addRow("Scale:", scaleEdit);
	form->addRow("Revision:", revEdit);
	form->addRow("Rev. Description:", revDescEdit);
	form->addRow("Date:", dateEdit);
	QVBoxLayout* infoLayout = new QVBoxLayout();
	infoLayout->addWidget(infoBox);
	infoLayout->addStretch();

	// Sağ taraf: sekmeler ve önizleme
	QTabBar* tabs = new QTabBar(&dlg);
	tabs->addTab("Schematic");
	tabs->addTab("Footprint");
	tabs->addTab("3D");

	ProjectPreviewScroll* scroll = new ProjectPreviewScroll();
	scroll->setAlignment(Qt::AlignCenter);
	scroll->setStyleSheet("background-color: #2b2b2b;");
	scroll->setMinimumSize(640, 480);
	QLabel* previewLabel = new QLabel();
	previewLabel->setAlignment(Qt::AlignCenter);
	scroll->setWidget(previewLabel);

	QVBoxLayout* rightLayout = new QVBoxLayout();
	rightLayout->addWidget(tabs);
	rightLayout->addWidget(scroll, 1);

	QHBoxLayout* middle = new QHBoxLayout();
	middle->addLayout(infoLayout);
	middle->addLayout(rightLayout, 1);

	QCheckBox* pdfCheck = new QCheckBox("PDF Format", &dlg);
	QPushButton* printButton = new QPushButton("Print", &dlg);
	printButton->setMinimumSize(160, 44);

	QHBoxLayout* bottom = new QHBoxLayout();
	bottom->addWidget(pdfCheck);
	bottom->addStretch();
	bottom->addWidget(printButton);

	QVBoxLayout* layout = new QVBoxLayout(&dlg);
	layout->addLayout(middle, 1);
	layout->addLayout(bottom);

	int current = 0;
	auto syncInfo = [&]() {
		info.projectName = nameEdit->text().trimmed();
		info.drawnBy = drawnEdit->text().trimmed();
		info.approvedBy = approvedEdit->text().trimmed();
		info.scale = scaleEdit->text().trimmed();
		info.revision = revEdit->text().trimmed();
		info.revDescription = revDescEdit->text().trimmed();
		info.date = dateEdit->text().trimmed();
		};

	// Sayfa, önizleme alanına sığacak şekilde (A3 oranında) çizilir
	auto refreshPreview = [&]() {
		const int viewW = scroll->viewport()->width() - 4;
		const int viewH = scroll->viewport()->height() - 4;
		if (viewW < 50 || viewH < 50)
			return;
		const int pixW = qMin(viewW, qRound(viewH * 420.0 / 297.0));
		const QImage img = renderProjectSheetPreview(info, sheets[current], current, sheets.size(), pixW);
		const QPixmap pix = QPixmap::fromImage(img);
		previewLabel->setPixmap(pix);
		previewLabel->resize(pix.size());
		};

	scroll->onResized = [&]() { refreshPreview(); };

	QObject::connect(tabs, &QTabBar::currentChanged, &dlg, [&](int idx) {
		current = idx;
		refreshPreview();
		});

	auto watchEdit = [&](QLineEdit* edit) {
		QObject::connect(edit, &QLineEdit::textChanged, &dlg, [&](const QString&) {
			syncInfo();
			refreshPreview();
			});
		};
	watchEdit(nameEdit);
	watchEdit(drawnEdit);
	watchEdit(approvedEdit);
	watchEdit(scaleEdit);
	watchEdit(revEdit);
	watchEdit(revDescEdit);
	watchEdit(dateEdit);

	QObject::connect(printButton, &QPushButton::clicked, &dlg, [&]() {
		const QList<ProjectSheetSource> toPrint = printableSheets(sheets);
		if (toPrint.isEmpty())
			return;

		if (pdfCheck->isChecked())
		{
			const QString suggested = projectPath + "/" + info.projectName + ".pdf";
			QString filePath = QFileDialog::getSaveFileName(&dlg, "Save PDF", suggested, "PDF Files (*.pdf)");
			if (filePath.isEmpty())
				return;
			if (!filePath.endsWith(".pdf", Qt::CaseInsensitive))
				filePath += ".pdf";

			if (saveProjectPdf(filePath, info, toPrint))
				QMessageBox::information(&dlg, "Save PDF", "PDF saved: " + filePath);
			else
				QMessageBox::warning(&dlg, "Save PDF", "The PDF could not be saved.");
		}
		else
		{
			printProjectSheets(&dlg, info, toPrint);
		}
		});

	tabs->setCurrentIndex(0);
	syncInfo();
	refreshPreview();
	dlg.exec();
}

// =============================================================================
// PROJE AÇMA YARDIMCILARI
// =============================================================================

// JSON'daki path elemanlarından QPainterPath üretir (Save Project ile birebir)
static QPainterPath pathFromJsonElements(const QJsonArray& elems)
{
	QPainterPath path;
	int i = 0;
	while (i < elems.size())
	{
		const QJsonObject eo = elems[i].toObject();
		const int t = eo.value("t").toInt();
		const qreal x = eo.value("x").toDouble();
		const qreal y = eo.value("y").toDouble();
		if (t == QPainterPath::MoveToElement)
		{
			path.moveTo(x, y);
			++i;
		}
		else if (t == QPainterPath::LineToElement)
		{
			path.lineTo(x, y);
			++i;
		}
		else if (t == QPainterPath::CurveToElement && i + 2 < elems.size())
		{
			const QJsonObject c1 = elems[i + 1].toObject();
			const QJsonObject c2 = elems[i + 2].toObject();
			path.cubicTo(x, y,
				c1.value("x").toDouble(), c1.value("y").toDouble(),
				c2.value("x").toDouble(), c2.value("y").toDouble());
			i += 3;
		}
		else
		{
			++i;
		}
	}
	return path;
}

void pcb_lite_scene::restorePlacedComponent(const ComponentLibrary& comp, const QJsonArray& symbolData,
	const PlacedComponentData& saved, const QPointF& pos, qreal rotation)
{
	QGraphicsSimpleTextItem* refLabel = nullptr;
	QGraphicsSimpleTextItem* nameLabel = nullptr;
	QGraphicsItemGroup* group = buildComponentGraphics(comp, symbolData, saved.reference, false, &refLabel, &nameLabel);

	addItem(group);
	group->setPos(pos);
	group->setRotation(rotation);

	if (refLabel)
	{
		addItem(refLabel);
		refLabel->setPos(pos + refLabel->pos());
	}
	if (nameLabel)
	{
		addItem(nameLabel);
		nameLabel->setPos(pos + nameLabel->pos());
	}

	PlacedComponentData placed = saved;
	placed.group = group;
	placed.refLabel = refLabel;
	placed.nameLabel = nameLabel;
	m_placedComponents.append(placed);
	applyComponentLabelStyle(m_placedComponents.last());

	// Referans sayacı: sonradan yerleştirilen komponent, açılan projedeki numarayı tekrar almasın
	const QString ref = saved.reference;
	int digitStart = ref.size();
	while (digitStart > 0 && ref[digitStart - 1].isDigit())
		--digitStart;
	if (digitStart < ref.size())
	{
		const QString prefix = ref.left(digitStart);
		const int num = ref.mid(digitStart).toInt();
		m_refCounters[prefix] = qMax(m_refCounters.value(prefix, 0), num);
	}
}

void pcb_lite_scene::restoreWire(const WireData& saved)
{
	if (saved.points.size() < 2)
		return;

	WireData w;
	w.points = saved.points;
	w.name = saved.name;
	w.showName = saved.showName;
	w.fontSize = saved.fontSize;
	w.color = saved.color;

	QPen pen(w.color, 2, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin);
	w.item = addPath(buildPathFromPoints(w.points), pen);
	w.item->setFlag(QGraphicsItem::ItemIsSelectable, true);
	w.item->setData(0, "Wire");
	m_wires.append(w);
	applyWireStyle(m_wires.last());
}

pcb_lite::pcb_lite(QWidget* parent) : QMainWindow(parent)
{
	ui.setupUi(this);
	ui.mainToolBar->hide();

	loadSchematicSymbols();

#pragma region Upper Menu

	QMenuBar* menu = menuBar();

	QMenu* fileMenu = menu->addMenu("File");
	QMenu* editMenu = menu->addMenu("Edit");
	QMenu* viewMenu = menu->addMenu("View");
	QMenu* settingsMenu = menu->addMenu("Settings");
	QMenu* componentsMenu = menu->addMenu("Components");
	QMenu* helpMenu = menu->addMenu("Help");

	QAction* actionNewFile = fileMenu->addAction("New Project");
	QAction* actionOpenProject = fileMenu->addAction("Open Project");
	QAction* actionSaveProject = fileMenu->addAction("Save Project");
	QAction* actionPrintProject = fileMenu->addAction("Print Project");
	QAction* createLibraryAction = componentsMenu->addAction("Create Library");

	auto openLibraryEditorDialog = [this](int initialEditIndex)
		{
			const bool isEditMode = (initialEditIndex >= 0 && initialEditIndex < m_savedComponents.size());
			QList<ComponentLibrary> workingComponents = m_savedComponents;

			QDialog dialog(this);
			dialog.setWindowTitle(isEditMode ? "Edit Component" : "Create Library");
			dialog.setMinimumSize(800, 600);

			QFormLayout* formLayout = new QFormLayout();
			formLayout->setVerticalSpacing(10);

			QComboBox* componentTypeComboBox = new QComboBox();
			componentTypeComboBox->addItems(getComponentTypeList());

			QLineEdit* componentNameLineEdit = new QLineEdit();
			QLineEdit* componentReferencePrefixLineEdit = new QLineEdit();

			formLayout->addRow("Component Type", componentTypeComboBox);
			formLayout->addRow("Name", componentNameLineEdit);
			formLayout->addRow("Reference Prefix", componentReferencePrefixLineEdit);

			QLabel* errorMessage = new QLabel();

			/*QPushButton* clearButton = new QPushButton("Clear");
			clearButton->setFixedSize(100, 20);

			QPushButton* addButton = new QPushButton("Add");
			addButton->setFixedSize(100, 20);*/

			QPushButton* clearButton = new QPushButton("Clear");
			clearButton->setFixedSize(100, 20);

			QPushButton* addButton = new QPushButton("Add");
			addButton->setFixedSize(100, 20);

			// Edit Component modunda yeni bileşen eklemeyi ve temizlemeyi kilitle
			addButton->setEnabled(!isEditMode);
			clearButton->setEnabled(!isEditMode);

			QHBoxLayout* buttonHorizontalLayout = new QHBoxLayout();
			buttonHorizontalLayout->setSpacing(10);
			buttonHorizontalLayout->addWidget(errorMessage);
			buttonHorizontalLayout->addStretch();
			buttonHorizontalLayout->addWidget(clearButton);
			buttonHorizontalLayout->addWidget(addButton);

			QFrame* dialogSeperator = new QFrame();
			dialogSeperator->setFrameShape(QFrame::HLine);
			dialogSeperator->setFrameShadow(QFrame::Raised);

			formLayout->addRow(buttonHorizontalLayout);
			formLayout->addRow(dialogSeperator);

			QListWidget* componentLibraryListWidget = new QListWidget();
			for (const ComponentLibrary& existing : workingComponents)
			{
				componentLibraryListWidget->addItem(existing.name);
			}

			QTabWidget* drawingTabWidget = new QTabWidget();

			// -------------------------------------------------------------------------
			// 2.1. SCHEMATIC SEKME KURULUMU
			// -------------------------------------------------------------------------
			QWidget* schematicTab = new QWidget();

			QToolBar* schematicToolBar = new QToolBar();
			QAction* lineAction = schematicToolBar->addAction("Line");
			QAction* rectangleAction = schematicToolBar->addAction("Rectangle");
			QAction* triangleAction = schematicToolBar->addAction("Triangle");
			QAction* ellipsAction = schematicToolBar->addAction("Elips");
			QAction* curveAction = schematicToolBar->addAction("Curve");
			QAction* pinAction = schematicToolBar->addAction("Pin");
			QAction* textAction = schematicToolBar->addAction("Text");
			QAction* mouseAction = schematicToolBar->addAction("Mouse");
			QAction* removeAction = schematicToolBar->addAction("Remove");

			SchematicScene* schematicScene = new SchematicScene(&dialog);
			schematicScene->setSceneRect(-500, -500, 1000, 750);

			QGraphicsView* schematicView = new QGraphicsView(schematicScene);
			schematicView->setRenderHints(QPainter::Antialiasing | QPainter::TextAntialiasing | QPainter::SmoothPixmapTransform);
			schematicView->centerOn(0, 0);

			QVBoxLayout* schematicLayout = new QVBoxLayout();
			schematicLayout->setContentsMargins(0, 0, 0, 0);
			schematicLayout->setSpacing(0);
			schematicLayout->addWidget(schematicToolBar);
			schematicLayout->addWidget(schematicView, 1);

			schematicTab->setLayout(schematicLayout);

			// -------------------------------------------------------------------------
			// 2.2. FOOTPRINT SEKME KURULUMU
			// -------------------------------------------------------------------------
			QWidget* footprintTab = new QWidget();

			QToolBar* footprintToolBar = new QToolBar();
			QAction* footprintLineAction = footprintToolBar->addAction("Line");
			QAction* footprintRectangleAction = footprintToolBar->addAction("Rectangle");
			QAction* footprintTriangleAction = footprintToolBar->addAction("Triangle");
			QAction* footprintEllipsAction = footprintToolBar->addAction("Elips");
			QAction* footprintCurveAction = footprintToolBar->addAction("Curve");

			QToolButton* footprintPadButton = new QToolButton(footprintToolBar);
			footprintPadButton->setText("Pad");
			footprintPadButton->setPopupMode(QToolButton::InstantPopup);

			QMenu* padMenu = new QMenu(footprintPadButton);
			QMenu* smdPadMenu = padMenu->addMenu("SMD");
			QAction* roundPadAction = smdPadMenu->addAction("Round");
			QAction* rectangularPadAction = smdPadMenu->addAction("Rectangular");
			QAction* octagonalPadAction = smdPadMenu->addAction("Octagonal");
			QAction* roundedRectPadAction = smdPadMenu->addAction("Rounded Rectangle");
			QMenu* thtPadMenu = padMenu->addMenu("THT");
			QAction* roundThtPadAction = thtPadMenu->addAction("Round");
			QAction* rectangularThtPadAction = thtPadMenu->addAction("Rectangular");
			QAction* octagonalThtPadAction = thtPadMenu->addAction("Octagonal");
			QAction* roundedRectThtPadAction = thtPadMenu->addAction("Rounded Rectangle");

			footprintPadButton->setMenu(padMenu);
			footprintToolBar->addWidget(footprintPadButton);

			QAction* footprintMouseAction = footprintToolBar->addAction("Mouse");

			FootprintScene* footprintScene = new FootprintScene(&dialog);
			footprintScene->setSceneRect(-500, -500, 1000, 750);

			QGraphicsView* footprintView = new QGraphicsView(footprintScene);
			footprintView->setRenderHints(QPainter::Antialiasing | QPainter::TextAntialiasing | QPainter::SmoothPixmapTransform);
			footprintView->centerOn(0, 0);

			QGridLayout* rightSideLayerGridLayout = new QGridLayout(footprintView);
			rightSideLayerGridLayout->setContentsMargins(0, 0, 24, 24);

			QWidget* rightOverlayWidget = new QWidget(footprintView);
			rightOverlayWidget->setAttribute(Qt::WA_TranslucentBackground);
			rightSideLayerGridLayout->addWidget(rightOverlayWidget, 0, 0, Qt::AlignRight | Qt::AlignCenter);

			QVBoxLayout* outerVBox = new QVBoxLayout(rightOverlayWidget);
			outerVBox->setContentsMargins(0, 0, 0, 0);
			outerVBox->setSpacing(5);

			QVBoxLayout* layersStackVBox = new QVBoxLayout();
			layersStackVBox->setSpacing(6);
			layersStackVBox->setDirection(QBoxLayout::BottomToTop);
			outerVBox->addLayout(layersStackVBox);

			QButtonGroup* layerBtnGroup = new QButtonGroup(rightOverlayWidget);
			layerBtnGroup->setExclusive(true);

			for (const LayerInfo& layer : getDefaultLayers())
			{
				QHBoxLayout* rowHBox = new QHBoxLayout();
				rowHBox->setSpacing(2);
				rowHBox->setAlignment(Qt::AlignRight);

				QLabel* label = new QLabel(layer.displayName, rightOverlayWidget);
				label->setStyleSheet(
					"background-color: #252525; color: #e0e0e0; padding: 0px 10px; "
					"border: 1px solid #444; border-radius: 3px; font-size: 6pt;"
				);

				QPushButton* squareBtn = new QPushButton(QString::number(layer.id), rightOverlayWidget);
				squareBtn->setFixedSize(32, 32);
				squareBtn->setCursor(Qt::PointingHandCursor);
				squareBtn->setCheckable(true);
				squareBtn->setStyleSheet(
					QString("QPushButton { background-color: %1; color: white; font-weight: bold; border: 1px solid #333; border-radius: 3px; } "
						"QPushButton:checked { border: 2px solid #ffffff; }")
					.arg(layer.color.name())
				);

				if (layer.type == LayerType::TopCopper)
				{
					squareBtn->setChecked(true);
					footprintScene->setActiveLayer(layer);
				}

				layerBtnGroup->addButton(squareBtn, layer.id);

				connect(squareBtn, &QPushButton::clicked, &dialog, [footprintScene, layer]() {
					footprintScene->setActiveLayer(layer);
					});

				rowHBox->addWidget(label);
				rowHBox->addWidget(squareBtn);
				layersStackVBox->addLayout(rowHBox);
			}

			QVBoxLayout* footprintLayout = new QVBoxLayout();
			footprintLayout->setContentsMargins(0, 0, 0, 0);
			footprintLayout->setSpacing(0);
			footprintLayout->addWidget(footprintToolBar);
			footprintLayout->addWidget(footprintView, 1);

			footprintTab->setLayout(footprintLayout);

			footprintView->setContextMenuPolicy(Qt::CustomContextMenu);
			connect(
				footprintView,
				&QWidget::customContextMenuRequested,
				&dialog,
				[footprintView, footprintScene, &dialog](const QPoint& pos) {
					QPointF scenePos = footprintView->mapToScene(pos);
					const QList<QGraphicsItem*> itemsAtPos = footprintScene->items(scenePos, Qt::IntersectsItemShape, Qt::DescendingOrder);

					QAbstractGraphicsShapeItem* padShape = nullptr;
					for (QGraphicsItem* it : itemsAtPos)
					{
						if (!it)
							continue;
						if (it->data(0).toString() == "Pad")
						{
							padShape = dynamic_cast<QAbstractGraphicsShapeItem*>(it);
							break;
						}
					}

					QMenu menu(&dialog);
					if (padShape)
					{
						QAction* padPropsAction = menu.addAction("Pad Properties...");
						menu.addSeparator();
						QAction* removeAction = menu.addAction("Remove");
						QAction* changeLayerAction = menu.addAction("Change Item Layer");

						QAction* chosen = menu.exec(footprintView->viewport()->mapToGlobal(pos));
						if (chosen == padPropsAction)
						{
							QRectF localRect = padShape->boundingRect();
							if (auto* r = dynamic_cast<QGraphicsRectItem*>(padShape))
								localRect = r->rect();
							else if (auto* e = dynamic_cast<QGraphicsEllipseItem*>(padShape))
								localRect = e->rect();

							QPointF centerScene = padShape->mapToScene(localRect.center());
							FootprintPadData padData;
							padData.x = centerScene.x();
							padData.y = centerScene.y();
							padData.width = localRect.width();
							padData.height = localRect.height();
							padData.rotation = padShape->rotation();
							padData.isRound = padShape->data(1).toBool();
							padData.strokeColor = padShape->pen().color();
							padData.strokeWidth = padShape->pen().widthF();
							padData.strokeStyle = padShape->pen().style();

							openPadPropertiesDialog(&dialog, padData, padShape);
							padShape->setData(1, padData.isRound);
						}
						else if (chosen == removeAction)
						{
							footprintScene->removeItem(padShape);
							delete padShape;
						}
						else if (chosen == changeLayerAction)
						{
							// Mevcut katman değiştirme akışın varsa buraya bağla
						}
					}
				}
			);

			// -------------------------------------------------------------------------
			// 2.3. 3D SEKME KURULUMU
			// -------------------------------------------------------------------------
			QWidget* threeDTab = new QWidget();

			QToolBar* threeDToolBar = new QToolBar();
			QAction* threeDTabCylinderAction = threeDToolBar->addAction("Cylinder");
			QAction* threeDTabRectangleAction = threeDToolBar->addAction("Rectangle");
			QAction* threeDTabSphereAction = threeDToolBar->addAction("Sphere");

			QWidget* threeDSpacer = new QWidget();
			threeDSpacer->setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Preferred);
			threeDToolBar->addWidget(threeDSpacer);

			QPushButton* selectStepFileButton = new QPushButton("Select a File");
			selectStepFileButton->setCursor(Qt::PointingHandCursor);
			selectStepFileButton->setFixedHeight(24);
			selectStepFileButton->setStyleSheet("padding: 0px 12px;");
			threeDToolBar->addWidget(selectStepFileButton);

			QQuickWidget* threeDViewport = new QQuickWidget();
			threeDViewport->setResizeMode(QQuickWidget::SizeRootObjectToView);
			threeDViewport->setContextMenuPolicy(Qt::PreventContextMenu);
			threeDViewport->setMouseTracking(true);
			threeDViewport->setFocusPolicy(Qt::StrongFocus);
			threeDViewport->setSource(QUrl("qrc:/pcb_lite/Component3DEditor.qml"));

			QVBoxLayout* threeDLayout = new QVBoxLayout();
			threeDLayout->setContentsMargins(0, 0, 0, 0);
			threeDLayout->setSpacing(0);
			threeDLayout->addWidget(threeDToolBar);
			threeDLayout->addWidget(threeDViewport, 1);

			threeDTab->setLayout(threeDLayout);

			drawingTabWidget->addTab(schematicTab, "Schematic");
			drawingTabWidget->addTab(footprintTab, "Footprint");
			drawingTabWidget->addTab(threeDTab, "3D");

			QHBoxLayout* drawingAndListingHorizontalBox = new QHBoxLayout();
			drawingAndListingHorizontalBox->setSpacing(10);
			drawingAndListingHorizontalBox->addWidget(componentLibraryListWidget, 1);
			drawingAndListingHorizontalBox->addWidget(drawingTabWidget, 4);

			formLayout->addRow(drawingAndListingHorizontalBox);

			QCheckBox* autoAlignmentCheckBox = new QCheckBox("Auto Alignment");
			autoAlignmentCheckBox->setChecked(true);

			QHBoxLayout* formHorizontalAutoLayout = new QHBoxLayout();
			formHorizontalAutoLayout->setAlignment(Qt::AlignRight);
			formHorizontalAutoLayout->addWidget(autoAlignmentCheckBox);

			QPushButton* cancelButton = new QPushButton("Cancel");
			cancelButton->setFixedSize(120, 40);

			QPushButton* saveButton = new QPushButton("Save");
			saveButton->setFixedSize(120, 40);

			QHBoxLayout* formHorizontalButtonsLayout = new QHBoxLayout();
			formHorizontalButtonsLayout->setSpacing(15);
			formHorizontalButtonsLayout->addStretch();
			formHorizontalButtonsLayout->addWidget(cancelButton);
			formHorizontalButtonsLayout->addWidget(saveButton);

			formLayout->addRow(formHorizontalAutoLayout);
			formLayout->addRow(formHorizontalButtonsLayout);

			connect(
				clearButton,
				&QPushButton::clicked,
				&dialog,
				[componentNameLineEdit, componentReferencePrefixLineEdit, errorMessage]() {
					componentNameLineEdit->setText("");
					componentReferencePrefixLineEdit->setText("");
					errorMessage->setText("");
				}
			);

			connect(
				addButton,
				&QPushButton::clicked,
				&dialog,
				[componentNameLineEdit, componentReferencePrefixLineEdit, componentTypeComboBox, errorMessage, componentLibraryListWidget, &workingComponents, footprintScene]() {
					QString name = componentNameLineEdit->text().trimmed();
					QString prefix = componentReferencePrefixLineEdit->text().trimmed();
					QString type = componentTypeComboBox->currentText();

					if (name.isEmpty() || prefix.isEmpty() || type.isEmpty())
					{
						errorMessage->setText("Please check type, reference prefix and name");
						errorMessage->setStyleSheet("Color: Red;");
					}
					else
					{
						ComponentLibrary componentLibrary;
						componentLibrary.id = QUuid::createUuid().toString(QUuid::WithoutBraces);
						componentLibrary.name = name;
						componentLibrary.referencePrefix = prefix;
						componentLibrary.componentType = type;
						componentLibrary.symbol = nullptr;
						// footprintPads ve footprintShapes boş kalsın; kullanıcı kendisi çizecek.

						workingComponents.append(componentLibrary);
						componentLibraryListWidget->addItem(componentLibrary.name);
						componentLibraryListWidget->setCurrentRow(componentLibraryListWidget->count() - 1);
						errorMessage->setText("");
					}
				}
			);

			connect(
				autoAlignmentCheckBox,
				&QCheckBox::toggled,
				&dialog,
				[schematicScene, footprintScene](bool checked) {
					schematicScene->SetAutoAlignment(checked);
					footprintScene->setAutoAlignment(checked);
				}
			);

			connect(lineAction, &QAction::triggered, &dialog, [schematicScene, schematicView]() {
				schematicScene->SetDrawingTool(DrawingTool::Line);
				schematicView->viewport()->setCursor(Qt::CrossCursor);
				});

			connect(rectangleAction, &QAction::triggered, &dialog, [schematicScene, schematicView]() {
				schematicScene->SetDrawingTool(DrawingTool::Square);
				schematicView->viewport()->setCursor(Qt::CrossCursor);
				});

			connect(triangleAction, &QAction::triggered, &dialog, [schematicScene, schematicView]() {
				schematicScene->SetDrawingTool(DrawingTool::Triangle);
				schematicView->viewport()->setCursor(Qt::CrossCursor);
				});

			connect(ellipsAction, &QAction::triggered, &dialog, [schematicScene, schematicView]() {
				schematicScene->SetDrawingTool(DrawingTool::Ellipse);
				schematicView->setCursor(Qt::CrossCursor);
				});

			connect(curveAction, &QAction::triggered, &dialog, [schematicScene, schematicView]() {
				schematicScene->SetDrawingTool(DrawingTool::Curve);
				schematicView->viewport()->setCursor(Qt::CrossCursor);
				});

			connect(pinAction, &QAction::triggered, &dialog, [schematicScene, schematicView]() {
				schematicView->viewport()->setCursor(Qt::CrossCursor);
				schematicScene->SetDrawingTool(DrawingTool::Pin);
				schematicView->setMouseTracking(true);
				});

			connect(textAction, &QAction::triggered, &dialog, [schematicScene, schematicView]() {
				schematicScene->SetDrawingTool(DrawingTool::Text);
				schematicView->viewport()->setCursor(Qt::IBeamCursor);
				});

			connect(mouseAction, &QAction::triggered, &dialog, [schematicScene, schematicView]() {
				schematicScene->SetDrawingTool(DrawingTool::None);
				schematicView->viewport()->setCursor(Qt::ArrowCursor);
				});

			connect(removeAction, &QAction::triggered, &dialog, [schematicScene, schematicView]() {
				schematicScene->SetDrawingTool(DrawingTool::Delete);
				schematicView->viewport()->setCursor(Qt::ForbiddenCursor);
				});

			connect(footprintLineAction, &QAction::triggered, &dialog, [footprintScene]() {
				footprintScene->setFootprintDrawingTool(footprintDrawingTool::Line);
				});

			connect(footprintRectangleAction, &QAction::triggered, &dialog, [footprintScene]() {
				footprintScene->setFootprintDrawingTool(footprintDrawingTool::Rectangle);
				});

			connect(footprintEllipsAction, &QAction::triggered, &dialog, [footprintScene]() {
				footprintScene->setFootprintDrawingTool(footprintDrawingTool::Ellipse);
				});

			connect(footprintMouseAction, &QAction::triggered, &dialog, [footprintScene]() {
				footprintScene->setFootprintDrawingTool(footprintDrawingTool::None);
				});

			connect(roundPadAction, &QAction::triggered, &dialog, [footprintScene, footprintPadButton]() {
				footprintPadButton->setText("Pad (Round)");
				footprintScene->setPadShape(PadShape::Round);
				footprintScene->setPadThroughHole(false);
				footprintScene->setFootprintDrawingTool(footprintDrawingTool::Pad);
				});

			connect(rectangularPadAction, &QAction::triggered, &dialog, [footprintScene, footprintPadButton]() {
				footprintPadButton->setText("Pad (Rectangular)");
				footprintScene->setPadShape(PadShape::Rectangular);
				footprintScene->setPadThroughHole(false);
				footprintScene->setFootprintDrawingTool(footprintDrawingTool::Pad);
				});

			connect(octagonalPadAction, &QAction::triggered, &dialog, [footprintScene, footprintPadButton]() {
				footprintPadButton->setText("Pad (Octagonal)");
				footprintScene->setPadShape(PadShape::Octagonal);
				footprintScene->setPadThroughHole(false);
				footprintScene->setFootprintDrawingTool(footprintDrawingTool::Pad);
				});

			connect(roundedRectPadAction, &QAction::triggered, &dialog, [footprintScene, footprintPadButton]() {
				footprintPadButton->setText("Pad (Rounded Rect)");
				footprintScene->setPadShape(PadShape::RoundedRectangle);
				footprintScene->setPadThroughHole(false);
				footprintScene->setFootprintDrawingTool(footprintDrawingTool::Pad);
				});

			connect(roundThtPadAction, &QAction::triggered, &dialog, [footprintScene, footprintPadButton]() {
				footprintPadButton->setText("Pad (THT Round)");
				footprintScene->setPadShape(PadShape::Round);
				footprintScene->setPadThroughHole(true);
				footprintScene->setFootprintDrawingTool(footprintDrawingTool::Pad);
				});

			connect(rectangularThtPadAction, &QAction::triggered, &dialog, [footprintScene, footprintPadButton]() {
				footprintPadButton->setText("Pad (THT Rectangular)");
				footprintScene->setPadShape(PadShape::Rectangular);
				footprintScene->setPadThroughHole(true);
				footprintScene->setFootprintDrawingTool(footprintDrawingTool::Pad);
				});

			connect(octagonalThtPadAction, &QAction::triggered, &dialog, [footprintScene, footprintPadButton]() {
				footprintPadButton->setText("Pad (THT Octagonal)");
				footprintScene->setPadShape(PadShape::Octagonal);
				footprintScene->setPadThroughHole(true);
				footprintScene->setFootprintDrawingTool(footprintDrawingTool::Pad);
				});

			connect(roundedRectThtPadAction, &QAction::triggered, &dialog, [footprintScene, footprintPadButton]() {
				footprintPadButton->setText("Pad (THT Rounded Rect)");
				footprintScene->setPadShape(PadShape::RoundedRectangle);
				footprintScene->setPadThroughHole(true);
				footprintScene->setFootprintDrawingTool(footprintDrawingTool::Pad);
				});

			auto add3DShapeToScene = [threeDViewport](const QString& shapeType) {
				if (QQuickItem* rootObj = threeDViewport->rootObject())
				{
					QMetaObject::invokeMethod(rootObj, "addShape", Q_ARG(QVariant, shapeType));
				}
				};

			connect(threeDTabCylinderAction, &QAction::triggered, &dialog, [add3DShapeToScene]() {
				add3DShapeToScene("Cylinder");
				});

			connect(threeDTabRectangleAction, &QAction::triggered, &dialog, [add3DShapeToScene]() {
				add3DShapeToScene("Rectangle");
				});

			connect(threeDTabSphereAction, &QAction::triggered, &dialog, [add3DShapeToScene]() {
				add3DShapeToScene("Sphere");
				});

			connect(
				selectStepFileButton,
				&QPushButton::clicked,
				&dialog,
				[&dialog, threeDViewport]() {
					QString filePath = QFileDialog::getOpenFileName(
						&dialog,
						"Select STEP File",
						"",
						"STEP Files (*.step *.stp)"
					);

					if (!filePath.isEmpty())
					{
						if (QQuickItem* rootObj = threeDViewport->rootObject())
						{
							QMetaObject::invokeMethod(rootObj, "addStepModel", Q_ARG(QVariant, filePath));
						}
					}
				}
			);

			connect(
				drawingTabWidget,
				&QTabWidget::currentChanged,
				&dialog,
				[drawingTabWidget, footprintTab, threeDTab, footprintScene, footprintView, threeDViewport, componentLibraryListWidget, &workingComponents, this]() {
					QWidget* current = drawingTabWidget->currentWidget();

					if (current == footprintTab)
					{
						footprintScene->update();
						footprintView->resetTransform();
						const QRectF fpBounds = footprintScene->itemsBoundingRect();
						if (!fpBounds.isEmpty())
							footprintView->fitInView(fpBounds.adjusted(-30, -30, 30, 30), Qt::KeepAspectRatio);
						else
							footprintView->centerOn(0, 0);
						return;
					}

					if (current != threeDTab)
						return;

					QVariantList padsList;

					for (QGraphicsItem* item : footprintScene->items())
					{
						if (!item || !item->isVisible() || item->parentItem() != nullptr)
							continue;

						if (dynamic_cast<QGraphicsTextItem*>(item) || dynamic_cast<QGraphicsSimpleTextItem*>(item))
							continue;

						QRectF rect = item->sceneBoundingRect();
						if (rect.width() <= 0 || rect.height() <= 0 || rect.width() > 300.0 || rect.height() > 300.0)
							continue;

						bool isTaggedPad = (item->data(0).toString() == "Pad");
						auto* shapeItem = dynamic_cast<QAbstractGraphicsShapeItem*>(item);
						if (!isTaggedPad && (!shapeItem || shapeItem->brush().style() == Qt::NoBrush))
							continue;

						bool isRound = item->data(1).isValid()
							? item->data(1).toBool()
							: (qAbs(rect.width() - rect.height()) < 0.01);

						QVariantMap padMap;
						padMap["x"] = rect.center().x();
						padMap["y"] = rect.center().y();
						padMap["width"] = rect.width();
						padMap["height"] = rect.height();
						padMap["isRound"] = isRound;
						padMap["rotation"] = item->rotation();

						padsList.append(padMap);
					}

					if (QQuickItem* rootObj = threeDViewport->rootObject())
					{
						QMetaObject::invokeMethod(rootObj, "syncFootprintPads", Q_ARG(QVariant, padsList));
					}

					const int curIdx = componentLibraryListWidget->currentRow();
					if (curIdx >= 0 && curIdx < workingComponents.size())
					{
						ComponentLibrary& comp = workingComponents[curIdx];
						if (comp.models3D.isEmpty())
						{
							for (const ComponentLibrary& saved : m_savedComponents)
							{
								const bool sameId = !saved.id.isEmpty() && saved.id == comp.id;
								const bool sameName = !saved.name.isEmpty() &&
									saved.name.compare(comp.name, Qt::CaseInsensitive) == 0;
								if ((sameId || sameName) && !saved.models3D.isEmpty())
								{
									comp.models3D = saved.models3D;
									break;
								}
							}
						}

						syncModelsTo3DViewport(threeDViewport, comp.models3D);
					}
				}
			);

			auto captureCurrentComponentState = [&](int index) {
				if (index < 0 || index >= workingComponents.size())
					return;

				ComponentLibrary& comp = workingComponents[index];

				const QString typedName = componentNameLineEdit->text().trimmed();
				const QString typedPrefix = componentReferencePrefixLineEdit->text().trimmed();
				const QString typedType = componentTypeComboBox->currentText().trimmed();
				if (!typedName.isEmpty())
					comp.name = typedName;
				if (!typedPrefix.isEmpty())
					comp.referencePrefix = typedPrefix;
				if (!typedType.isEmpty())
					comp.componentType = typedType;

				m_schematicSymbols[comp.id] = serializeSchematicScene(schematicScene);

				comp.footprintPads.clear();
				for (QGraphicsItem* item : footprintScene->items())
				{
					if (!item || !item->isVisible() || item->parentItem() != nullptr)
						continue;
					if (dynamic_cast<QGraphicsTextItem*>(item) || dynamic_cast<QGraphicsSimpleTextItem*>(item))
						continue;

					const QRectF rect = item->sceneBoundingRect();
					if (rect.width() <= 0 || rect.height() <= 0 || rect.width() > 300.0 || rect.height() > 300.0)
						continue;

					const bool isTaggedPad = (item->data(0).toString() == "Pad");
					auto* shapeItem = dynamic_cast<QAbstractGraphicsShapeItem*>(item);
					if (!isTaggedPad && (!shapeItem || shapeItem->brush().style() == Qt::NoBrush))
						continue;

					FootprintPadData padData;
					padData.x = rect.center().x();
					padData.y = rect.center().y();
					padData.width = rect.width();
					padData.height = rect.height();
					padData.rotation = item->rotation();
					padData.isRound = item->data(1).isValid()
						? item->data(1).toBool()
						: (qAbs(rect.width() - rect.height()) < 0.01);

					const QString taggedShape = item->data(3).toString().trimmed().toLower();
					if (!taggedShape.isEmpty())
						padData.shapeType = taggedShape;
					else if (dynamic_cast<QGraphicsPolygonItem*>(item))
						padData.shapeType = "octagon";
					else if (dynamic_cast<QGraphicsEllipseItem*>(item))
						padData.shapeType = "round";
					else
						padData.shapeType = "rect";

					if (shapeItem)
					{
						padData.strokeColor = shapeItem->pen().color();
						padData.strokeWidth = shapeItem->pen().widthF();
						padData.strokeStyle = shapeItem->pen().style();
					}

					comp.footprintPads.append(padData);
				}

				const QList<Model3DItemData> previousModels = comp.models3D;
				QList<Model3DItemData> exportedModels;
				bool exportedValid = false;

				if (threeDViewport)
				{
					if (QQuickItem* rootObj = threeDViewport->rootObject())
					{
						QVariant returnedVal;
						const bool invoked = QMetaObject::invokeMethod(
							rootObj,
							"exportModels",
							Q_RETURN_ARG(QVariant, returnedVal)
						);

						if (invoked && returnedVal.canConvert<QVariantList>())
						{
							const QVariantList modelsList = returnedVal.toList();
							exportedValid = true;

							const QString modelsDir = QCoreApplication::applicationDirPath() + "/libraries/models";
							QDir().mkpath(modelsDir);

							for (const QVariant& v : modelsList)
							{
								if (!v.canConvert<QVariantMap>())
									continue;

								const QVariantMap m = v.toMap();
								Model3DItemData mData;
								mData.type = m.value("type").toString().trimmed();
								mData.position = QVector3D(
									m.value("posX").toFloat(),
									m.value("posY").toFloat(),
									m.value("posZ").toFloat()
								);
								mData.scale = QVector3D(
									m.value("scaleX", 1.0f).toFloat(),
									m.value("scaleY", 1.0f).toFloat(),
									m.value("scaleZ", 1.0f).toFloat()
								);
								mData.rotation = QVector3D(
									m.value("rotX").toFloat(),
									m.value("rotY").toFloat(),
									m.value("rotZ").toFloat()
								);
								mData.color = m.value("color").toString();

								const QString srcStep = m.value("stepFilePath").toString().trimmed();
								if (mData.type.isEmpty() && !srcStep.isEmpty())
									mData.type = "STEP";

								if (mData.type == "STEP" && !srcStep.isEmpty())
								{
									const QFileInfo srcInfo(srcStep);
									if (srcInfo.exists())
									{
										const QString srcAbs = srcInfo.absoluteFilePath();
										QString destStep = modelsDir + "/" + srcInfo.fileName();
										const QFileInfo destInfo(destStep);

										if (srcAbs != destInfo.absoluteFilePath())
										{
											if (destInfo.exists() && destInfo.size() != srcInfo.size())
											{
												const QString uniqueSuffix = QString::number(
													qHash(srcAbs) & 0xffffffff, 16
												);
												destStep = QString("%1/%2_%3.%4")
													.arg(modelsDir, srcInfo.completeBaseName(), uniqueSuffix, srcInfo.suffix());
											}

											if (!QFileInfo::exists(destStep) && !QFile::copy(srcAbs, destStep))
												destStep = srcAbs;
										}
										mData.stepFilePath = destStep;
									}
									else
									{
										mData.stepFilePath = srcStep;
									}
								}

								exportedModels.append(mData);
							}
						}
					}
				}

				if (exportedValid && !exportedModels.isEmpty())
					comp.models3D = exportedModels;
				else if (!exportedValid && !previousModels.isEmpty())
					comp.models3D = previousModels;
				else if (exportedValid && exportedModels.isEmpty() && threeDViewport && threeDViewport->status() != QQuickWidget::Ready)
					comp.models3D = previousModels;
				else
					comp.models3D = exportedModels;

				if (auto* listItem = componentLibraryListWidget->item(index))
					listItem->setText(comp.name);
				};

			auto resolveEffectiveType = [](const ComponentLibrary& c) -> QString {
				const QString id = c.id.trimmed().toLower();
				const QString prefix = c.referencePrefix.trimmed().toUpper();

				if (id == "builtin-switch" || id.contains("switch")) return "Switch";
				if (id == "builtin-button" || id.contains("button")) return "Push Button";
				if (id == "builtin-potentiometer" || id.contains("potentiometer") || prefix == "RV") return "Potentiometer";
				if (id == "builtin-resistor-tht" || id.contains("resistor-tht")) return "Resistor (THT)";
				if (id == "builtin-resistor" || id.contains("resistor")) return "Resistor";
				if (id == "builtin-capacitor-tht" || id.contains("capacitor-tht")) return "Capacitor (THT)";
				if (id == "builtin-capacitor" || id.contains("capacitor")) return "Capacitor";
				if (id == "builtin-inductor-tht" || id.contains("inductor-tht")) return "Inductor (THT)";
				if (id == "builtin-inductor" || id.contains("inductor")) return "Inductor";
				if (id == "builtin-fuse-tht" || id.contains("fuse-tht")) return "Fuse (THT)";
				if (id == "builtin-fuse" || id.contains("fuse")) return "Fuse";
				if (id == "builtin-crystal" || id.contains("crystal")) return "Crystal / Oscillator";
				if (id == "builtin-led-tht" || id.contains("led-tht")) return "LED (THT)";
				if (id == "builtin-led" || id.contains("led")) return "LED";
				if (id == "builtin-zener" || id.contains("zener")) return "Zener Diode";
				if (id == "builtin-schottky" || id.contains("schottky")) return "Schottky Diode";
				if (id == "builtin-diode-tht" || id.contains("diode-tht")) return "Diode (THT)";
				if (id == "builtin-diode" || id.contains("diode")) return "Diode";
				if (id == "builtin-bjt-npn-tht" || id.contains("bjt") && id.contains("tht")) return "Transistor (BJT) (THT)";
				if (id == "builtin-bjt-npn" || id.contains("bjt")) return "Transistor (BJT)";
				if (id == "builtin-mosfet-n" || id.contains("mosfet")) return "MOSFET";
				if (id == "builtin-opamp" || id.contains("opamp")) return "Op-Amp";
				if (id == "builtin-vreg" || id.contains("vreg")) return "Voltage Regulator";
				if (id == "builtin-mcu" || id.contains("mcu")) return "Microcontroller (MCU)";
				if (id == "builtin-connector-2p-tht" || id.contains("connector") && id.contains("tht")) return "Pin Header (THT)";
				if (id == "builtin-connector-2p" || id.contains("connector")) return "Pin Header";
				if (id == "builtin-battery" || id.contains("battery")) return "Battery / Holder";
				if (id == "builtin-gnd" || prefix == "GND") return "Other";
				if (id == "builtin-vcc" || prefix == "PWR") return "Other";

				return c.componentType.trimmed().isEmpty() ? QString("Other") : c.componentType.trimmed();
				};

			auto loadComponentIntoEditor = [&](int index) {
				if (index < 0 || index >= workingComponents.size())
					return;

				ComponentLibrary& comp = workingComponents[index];

				const QString idLower = comp.id.trimmed().toLower();
				const QString prefixUpper = comp.referencePrefix.trimmed().toUpper();
				const bool isBuiltIn = idLower.startsWith("builtin-");

				QString resolvedType = comp.componentType.trimmed();
				if (isBuiltIn || resolvedType.isEmpty())
				{
					if (idLower == "builtin-switch" || idLower.contains("switch") || prefixUpper == "SW")
						resolvedType = "Switch";
					else if (idLower == "builtin-button" || idLower.contains("button"))
						resolvedType = "Push Button";
					else if (idLower.contains("potentiometer") || prefixUpper == "RV")
						resolvedType = "Potentiometer";
					else if (idLower == "builtin-resistor-tht" || idLower.contains("resistor-tht"))
						resolvedType = "Resistor (THT)";
					else if (idLower == "builtin-resistor" || idLower.contains("resistor") || prefixUpper == "R")
						resolvedType = "Resistor";
					else if (idLower == "builtin-capacitor-tht" || idLower.contains("capacitor-tht"))
						resolvedType = "Capacitor (THT)";
					else if (idLower == "builtin-capacitor" || idLower.contains("capacitor") || prefixUpper == "C")
						resolvedType = "Capacitor";
					else if (idLower == "builtin-inductor-tht" || idLower.contains("inductor-tht"))
						resolvedType = "Inductor (THT)";
					else if (idLower == "builtin-inductor" || idLower.contains("inductor") || prefixUpper == "L")
						resolvedType = "Inductor";
					else if (idLower == "builtin-fuse-tht" || idLower.contains("fuse-tht"))
						resolvedType = "Fuse (THT)";
					else if (idLower == "builtin-fuse" || idLower.contains("fuse") || prefixUpper == "F")
						resolvedType = "Fuse";
					else if (idLower.contains("crystal") || prefixUpper == "Y")
						resolvedType = "Crystal / Oscillator";
					else if (idLower == "builtin-led-tht" || idLower.contains("led-tht"))
						resolvedType = "LED (THT)";
					else if (idLower.contains("led"))
						resolvedType = "LED";
					else if (idLower.contains("zener"))
						resolvedType = "Zener Diode";
					else if (idLower.contains("schottky"))
						resolvedType = "Schottky Diode";
					else if (idLower == "builtin-diode-tht" || idLower.contains("diode-tht"))
						resolvedType = "Diode (THT)";
					else if (idLower.contains("diode") || prefixUpper == "D")
						resolvedType = "Diode";
					else if (idLower.contains("bjt") && idLower.contains("tht"))
						resolvedType = "Transistor (BJT) (THT)";
					else if (idLower.contains("bjt") || prefixUpper == "Q")
						resolvedType = "Transistor (BJT)";
					else if (idLower.contains("mosfet"))
						resolvedType = "MOSFET";
					else if (idLower.contains("opamp"))
						resolvedType = "Op-Amp";
					else if (idLower.contains("vreg"))
						resolvedType = "Voltage Regulator";
					else if (idLower.contains("mcu"))
						resolvedType = "Microcontroller (MCU)";
					else if (idLower.contains("connector") && idLower.contains("tht"))
						resolvedType = "Pin Header (THT)";
					else if (idLower.contains("connector") || prefixUpper == "J")
						resolvedType = "Pin Header";
					else if (idLower.contains("battery") || prefixUpper == "BT")
						resolvedType = "Battery / Holder";
					else if (resolvedType.isEmpty())
						resolvedType = "Other";
				}
				comp.componentType = resolvedType;

				int typeIdx = componentTypeComboBox->findText(comp.componentType);
				if (typeIdx == -1 && !comp.componentType.isEmpty())
				{
					componentTypeComboBox->addItem(comp.componentType);
					typeIdx = componentTypeComboBox->count() - 1;
				}
				if (typeIdx >= 0)
					componentTypeComboBox->setCurrentIndex(typeIdx);

				componentNameLineEdit->setText(comp.name);
				componentReferencePrefixLineEdit->setText(comp.referencePrefix);

				QJsonArray sym = m_schematicSymbols.value(comp.id);
				QJsonArray effectiveSym = sym;

				if (effectiveSym.isEmpty())
				{
					for (auto it = m_schematicSymbols.constBegin(); it != m_schematicSymbols.constEnd(); ++it)
					{
						if (it.key().compare(comp.name, Qt::CaseInsensitive) == 0 && !it.value().isEmpty())
						{
							effectiveSym = it.value();
							m_schematicSymbols.insert(comp.id, effectiveSym);
							break;
						}
					}
				}

				if (effectiveSym.isEmpty())
				{
					const QString symPath = QCoreApplication::applicationDirPath() + "/libraries/schematic_symbols.json";
					QFile symFile(symPath);
					if (symFile.open(QIODevice::ReadOnly))
					{
						const QJsonDocument doc = QJsonDocument::fromJson(symFile.readAll());
						if (doc.isObject())
						{
							const QJsonObject root = doc.object();
							if (root.contains(comp.id) && root.value(comp.id).isArray())
							{
								effectiveSym = root.value(comp.id).toArray();
								m_schematicSymbols.insert(comp.id, effectiveSym);
							}
							else
							{
								for (auto it = root.begin(); it != root.end(); ++it)
								{
									if (it.key().compare(comp.name, Qt::CaseInsensitive) == 0 &&
										it.value().isArray() &&
										!it.value().toArray().isEmpty())
									{
										effectiveSym = it.value().toArray();
										m_schematicSymbols.insert(comp.id, effectiveSym);
										break;
									}
								}
							}
						}
					}
				}

				const bool hasDrawableSymbol = std::any_of(effectiveSym.begin(), effectiveSym.end(), [](const QJsonValue& v) {
					if (!v.isObject()) return false;
					const QString t = v.toObject()["type"].toString();
					return t == "line" || t == "rect" || t == "ellipse" || t == "polygon" || t == "path" || t == "pin";
					});

				if (hasDrawableSymbol)
					populateSchematicSceneFromJson(schematicScene, effectiveSym);
				else if (isBuiltIn)
					populateBuiltInSchematicFallback(schematicScene, comp);
				else
					schematicScene->clear();

				schematicScene->update();
				schematicView->resetTransform();
				const QRectF symBounds = schematicScene->itemsBoundingRect();
				if (!symBounds.isEmpty())
					schematicView->fitInView(symBounds.adjusted(-30, -30, 30, 30), Qt::KeepAspectRatio);
				else
					schematicView->centerOn(0, 0);

				ComponentLibrary effectiveComp = comp;
				if (effectiveComp.footprintPads.isEmpty())
				{
					for (const ComponentLibrary& saved : m_savedComponents)
					{
						const bool sameId = !saved.id.isEmpty() && saved.id == comp.id;
						const bool sameName = !saved.name.isEmpty() &&
							saved.name.compare(comp.name, Qt::CaseInsensitive) == 0;
						if ((sameId || sameName) && !saved.footprintPads.isEmpty())
						{
							effectiveComp.footprintPads = saved.footprintPads;
							comp.footprintPads = saved.footprintPads;
							break;
						}
					}
				}

				if (effectiveComp.models3D.isEmpty())
				{
					for (const ComponentLibrary& saved : m_savedComponents)
					{
						const bool sameId = !saved.id.isEmpty() && saved.id == comp.id;
						const bool sameName = !saved.name.isEmpty() &&
							saved.name.compare(comp.name, Qt::CaseInsensitive) == 0;
						if ((sameId || sameName) && !saved.models3D.isEmpty())
						{
							effectiveComp.models3D = saved.models3D;
							comp.models3D = saved.models3D;
							break;
						}
					}
				}

				populateFootprintSceneFromComponent(footprintScene, effectiveComp);
				footprintScene->update();
				footprintView->resetTransform();
				const QRectF fpBounds = footprintScene->itemsBoundingRect();
				if (!fpBounds.isEmpty())
					footprintView->fitInView(fpBounds.adjusted(-30, -30, 30, 30), Qt::KeepAspectRatio);
				else
					footprintView->centerOn(0, 0);

				syncModelsTo3DViewport(threeDViewport, effectiveComp.models3D);
				};


			int previousRow = -1;
			connect(
				componentLibraryListWidget,
				&QListWidget::currentRowChanged,
				&dialog,
				[&](int currentRow) {
					if (previousRow >= 0 && previousRow < workingComponents.size())
						captureCurrentComponentState(previousRow);

					previousRow = currentRow;
					drawingTabWidget->setEnabled(currentRow >= 0);

					if (currentRow >= 0)
						loadComponentIntoEditor(currentRow);
				}
			);

			connect(cancelButton, &QPushButton::clicked, &dialog, &QDialog::reject);

			connect(
				saveButton,
				&QPushButton::clicked,
				&dialog,
				[&]() {
					int currentIdx = componentLibraryListWidget->currentRow();
					if (currentIdx >= 0)
						captureCurrentComponentState(currentIdx);

					saveSchematicSymbols();

					QString libFilePath = QCoreApplication::applicationDirPath() + "/libraries/components.json";
					if (ComponentLibrary::saveLibraryToFile(workingComponents, libFilePath))
					{
						m_savedComponents = workingComponents;
						reloadComponentsDock();
						dialog.accept();
					}
					else
					{
						errorMessage->setText("Kutuphane dosyasi kaydedilemedi!");
						errorMessage->setStyleSheet("color: red;");
					}
				}
			);

			schematicScene->SetAutoAlignment(autoAlignmentCheckBox->isChecked());
			footprintScene->setAutoAlignment(autoAlignmentCheckBox->isChecked());

			if (isEditMode)
			{
				const QSignalBlocker blocker(componentLibraryListWidget);
				componentLibraryListWidget->setCurrentRow(initialEditIndex);
				previousRow = initialEditIndex;
				drawingTabWidget->setEnabled(true);
				loadComponentIntoEditor(initialEditIndex);
			}
			else
			{
				drawingTabWidget->setEnabled(componentLibraryListWidget->currentItem() != nullptr);
			}

			dialog.setLayout(formLayout);
			dialog.resize(960, 680);

			if (isEditMode)
			{
				QTimer::singleShot(0, &dialog, [schematicView, schematicScene]() {
					QRectF b = schematicScene->itemsBoundingRect();
					if (!b.isEmpty())
						schematicView->fitInView(b.adjusted(-30, -30, 30, 30), Qt::KeepAspectRatio);
					});
			}

			dialog.exec();
		};

	connect(
		createLibraryAction,
		&QAction::triggered,
		this,
		[openLibraryEditorDialog]()
		{
			openLibraryEditorDialog(-1);
		}
	);

#pragma endregion

#pragma region Left Side

	QDockWidget* componentDockWidget = new QDockWidget("Components", this);
	componentDockWidget->setMaximumWidth(400);
	componentDockWidget->setMinimumWidth(200);
	componentDockWidget->setAllowedAreas(Qt::DockWidgetArea::LeftDockWidgetArea | Qt::DockWidgetArea::RightDockWidgetArea);
	addDockWidget(Qt::LeftDockWidgetArea, componentDockWidget);

	m_componentsTree = new QTreeWidget(componentDockWidget);
	m_componentsTree->setColumnCount(2);
	m_componentsTree->setHeaderLabels(QStringList() << "Component" << "Prefix");
	m_componentsTree->header()->setSectionResizeMode(0, QHeaderView::Stretch);
	m_componentsTree->header()->setSectionResizeMode(1, QHeaderView::ResizeToContents);
	m_componentsTree->setAlternatingRowColors(false);
	m_componentsTree->setContextMenuPolicy(Qt::CustomContextMenu);
	componentDockWidget->setWidget(m_componentsTree);

	connect(
		m_componentsTree,
		&QTreeWidget::customContextMenuRequested,
		this,
		[this, openLibraryEditorDialog](const QPoint& pos)
		{
			QTreeWidgetItem* clickedItem = m_componentsTree->itemAt(pos);
			if (!clickedItem || clickedItem->parent() == nullptr)
				return;

			QString componentId = clickedItem->data(0, Qt::UserRole).toString();

			QMenu contextMenu(this);
			QAction* placeAction = contextMenu.addAction("Place Component");
			QAction* editAction = contextMenu.addAction("Edit");
			contextMenu.addSeparator();
			QAction* deleteAction = contextMenu.addAction("Delete");

			QAction* selectedAction = contextMenu.exec(m_componentsTree->viewport()->mapToGlobal(pos));

			if (selectedAction == placeAction)
			{
				QTabWidget* middleTabWidget = qobject_cast<QTabWidget*>(centralWidget());
				if (!middleTabWidget)
					return;

				QWidget* activePage = middleTabWidget->currentWidget();
				if (!activePage)
					return;

				const ComponentLibrary* chosenComp = nullptr;
				for (const ComponentLibrary& c : m_savedComponents)
				{
					if (c.id == componentId)
					{
						chosenComp = &c;
						break;
					}
				}
				if (!chosenComp)
					return;

				if (auto* modeStack = qobject_cast<QStackedWidget*>(activePage->property("modeStack").value<QObject*>()))
				{
					modeStack->setCurrentIndex(0);
				}

				auto* schematicScene = qobject_cast<pcb_lite_scene*>(activePage->property("schematicScene").value<QObject*>());
				auto* schematicView = qobject_cast<QGraphicsView*>(activePage->property("schematicView").value<QObject*>());

				if (schematicScene && schematicView)
				{
					QJsonArray symData = m_schematicSymbols.value(chosenComp->id);
					schematicScene->startPlacingComponent(*chosenComp, symData);
					schematicView->viewport()->setCursor(Qt::CrossCursor);
					schematicView->setFocus();
				}
			}
			else if (selectedAction == deleteAction)
			{
				removeComponentByID(componentId);
			}
			else if (selectedAction == editAction)
			{
				int compIdx = -1;
				for (int i = 0; i < m_savedComponents.size(); ++i)
				{
					if (m_savedComponents[i].id == componentId)
					{
						compIdx = i;
						break;
					}
				}
				if (compIdx != -1)
					openLibraryEditorDialog(compIdx);
			}
		}
	);

	reloadComponentsDock();

#pragma endregion

#pragma region Middle

	QTabWidget* middleTabWidget = new QTabWidget(this);

	connect(
		actionNewFile,
		&QAction::triggered,
		this,
		[this, middleTabWidget]() {
			if (checkMiddleWidget())
			{
				QDialog* newProjectDialog = new QDialog(this);
				newProjectDialog->setFixedSize(450, 165);
				newProjectDialog->setWindowTitle("New Project");

				QFormLayout* newProjectFormLayout = new QFormLayout(newProjectDialog);
				QLineEdit* newProjectNameLineEdit = new QLineEdit(newProjectDialog);
				newProjectNameLineEdit->setPlaceholderText("e.g. MyPCBProject");

				QLineEdit* newProjectFilePathLineEdit = new QLineEdit(newProjectDialog);
				newProjectFilePathLineEdit->setPlaceholderText("Select project folder...");
				newProjectFilePathLineEdit->setReadOnly(true);

				QString defaultProjectPath = QStandardPaths::writableLocation(QStandardPaths::DocumentsLocation) + "/PCBliteProjects";
				newProjectFilePathLineEdit->setText(defaultProjectPath);

				QPushButton* browseButton = new QPushButton("...", newProjectDialog);
				browseButton->setFixedWidth(36);
				browseButton->setCursor(Qt::PointingHandCursor);

				QHBoxLayout* pathRowLayout = new QHBoxLayout();
				pathRowLayout->setContentsMargins(0, 0, 0, 0);
				pathRowLayout->setSpacing(6);
				pathRowLayout->addWidget(newProjectFilePathLineEdit, 1);
				pathRowLayout->addWidget(browseButton);

				connect(browseButton, &QPushButton::clicked, newProjectDialog, [newProjectDialog, newProjectFilePathLineEdit]() {
					QString selectedDir = QFileDialog::getExistingDirectory(
						newProjectDialog,
						"Select Project Directory",
						QDir::homePath(),
						QFileDialog::ShowDirsOnly | QFileDialog::DontResolveSymlinks
					);

					if (!selectedDir.isEmpty())
					{
						newProjectFilePathLineEdit->setText(selectedDir);
					}
					});

				QLabel* errorMessage = new QLabel(newProjectDialog);
				errorMessage->setStyleSheet("color: red;");

				QPushButton* cancelButton = new QPushButton("Cancel", newProjectDialog);
				QPushButton* createButton = new QPushButton("Create", newProjectDialog);

				connect(cancelButton, &QPushButton::clicked, newProjectDialog, &QDialog::reject);

				connect(
					createButton,
					&QPushButton::clicked,
					newProjectDialog,
					[newProjectDialog, newProjectNameLineEdit, newProjectFilePathLineEdit, errorMessage, this, middleTabWidget]()
					{
						QString projectName = newProjectNameLineEdit->text().trimmed();
						QString projectPath = newProjectFilePathLineEdit->text().trimmed();

						if (projectName.isEmpty())
						{
							errorMessage->setText("Please enter a project name.");
							return;
						}

						if (projectPath.isEmpty())
						{
							errorMessage->setText("Please select a project path.");
							return;
						}

						if (!projectPath.isEmpty() && !projectName.isEmpty())
						{
							projectNameGeneral = projectName;
							projectFilePathGeneral = projectPath;
							createTab(projectNameGeneral, projectFilePathGeneral, middleTabWidget);
						}

						errorMessage->clear();
						newProjectDialog->accept();
					}
				);

				connect(newProjectNameLineEdit, &QLineEdit::textChanged, errorMessage, &QLabel::clear);

				QHBoxLayout* buttonsLayout = new QHBoxLayout();
				buttonsLayout->addWidget(errorMessage);
				buttonsLayout->addStretch();
				buttonsLayout->addWidget(cancelButton);
				buttonsLayout->addWidget(createButton);
				buttonsLayout->setSpacing(5);

				newProjectFormLayout->addRow("Project Name:", newProjectNameLineEdit);
				newProjectFormLayout->addRow("Project Path:", pathRowLayout);
				newProjectFormLayout->addRow(buttonsLayout);
				newProjectFormLayout->setContentsMargins(8, 10, 8, 10);
				newProjectFormLayout->setSpacing(20);

				newProjectDialog->setLayout(newProjectFormLayout);
				newProjectDialog->exec();
			}
		}
	);

	// File > Open Project: .pcblite dosyasını okur, yeni sekmede şematik ve footprint'i geri yükler
	connect(actionOpenProject, &QAction::triggered, this, [this, middleTabWidget]() {
		const QString defaultDir = QStandardPaths::writableLocation(QStandardPaths::DocumentsLocation) + "/PCBliteProjects";
		const QString filePath = QFileDialog::getOpenFileName(this, "Open Project", defaultDir, "PCB Lite Project (*.pcblite)");
		if (filePath.isEmpty())
			return;

		QFile file(filePath);
		if (!file.open(QIODevice::ReadOnly))
		{
			QMessageBox::warning(this, "Open Project", "The project file could not be opened.");
			return;
		}
		const QJsonDocument doc = QJsonDocument::fromJson(file.readAll());
		if (!doc.isObject())
		{
			QMessageBox::warning(this, "Open Project", "The project file is not valid.");
			return;
		}
		const QJsonObject root = doc.object();

		QString projectName = root.value("project").toString();
		if (projectName.isEmpty())
			projectName = QFileInfo(filePath).completeBaseName();
		const QString projectDir = QFileInfo(filePath).absolutePath();

		projectNameGeneral = projectName;
		projectFilePathGeneral = projectDir;
		createTab(projectName, projectDir, middleTabWidget);

		QWidget* page = middleTabWidget->currentWidget();
		if (!page)
			return;
		auto* schematic = static_cast<pcb_lite_scene*>(page->property("schematicScene").value<QObject*>());
		auto* footprint = static_cast<FootprintScene*>(page->property("footprintScene").value<QObject*>());
		auto* boardState = reinterpret_cast<BoardDrawingState*>(page->property("boardStatePtr").value<quintptr>());
		if (!schematic || !footprint)
			return;

		// 1) Şematik: komponentler (kütüphaneden) ve wire'lar
		QStringList missing;
		const QJsonObject schem = root.value("schematic").toObject();
		for (const QJsonValue& v : schem.value("components").toArray())
		{
			const QJsonObject o = v.toObject();
			const QString id = o.value("componentId").toString();

			const ComponentLibrary* lib = nullptr;
			for (const ComponentLibrary& c : m_savedComponents)
			{
				if (c.id == id)
				{
					lib = &c;
					break;
				}
			}
			if (!lib)
			{
				missing << o.value("reference").toString();
				continue;
			}

			PlacedComponentData saved;
			saved.componentId = id;
			saved.componentType = o.value("componentType").toString();
			saved.name = o.value("name").toString();
			saved.reference = o.value("reference").toString();
			saved.showRef = o.value("showRef").toBool(true);
			saved.showName = o.value("showName").toBool(true);
			saved.fontFamily = o.value("fontFamily").toString("Segoe UI");
			saved.fontSize = o.value("fontSize").toInt(8);
			saved.fontBold = o.value("fontBold").toBool(true);
			saved.fontItalic = o.value("fontItalic").toBool(false);
			saved.refColor = QColor(o.value("refColor").toString("#ffbd59"));
			saved.nameColor = QColor(o.value("nameColor").toString("#88aac7"));

			const QPointF pos(o.value("posX").toDouble(), o.value("posY").toDouble());
			const QJsonArray sym = m_schematicSymbols.value(lib->id);
			schematic->restorePlacedComponent(*lib, sym, saved, pos, o.value("rotation").toDouble());
		}

		for (const QJsonValue& v : schem.value("wires").toArray())
		{
			const QJsonObject o = v.toObject();
			WireData w;
			w.name = o.value("name").toString();
			w.showName = o.value("showName").toBool(true);
			w.fontSize = o.value("fontSize").toInt(8);
			w.color = QColor(o.value("color").toString("#00ff66"));
			for (const QJsonValue& pv : o.value("points").toArray())
			{
				const QJsonObject po = pv.toObject();
				w.points.append(QPointF(po.value("x").toDouble(), po.value("y").toDouble()));
			}
			schematic->restoreWire(w);
		}

		// 2) Footprint: şematikten oluştur, sonra kayıtlı konum/rotasyonları uygula
		syncSchematicToFootprintScene(schematic, footprint, m_savedComponents);

		const QJsonObject fp = root.value("footprint").toObject();
		QMap<QString, QJsonObject> placementMap;
		for (const QJsonValue& v : fp.value("placements").toArray())
		{
			const QJsonObject o = v.toObject();
			placementMap.insert(o.value("reference").toString(), o);
		}
		for (QGraphicsItem* it : footprint->items())
		{
			if (!it || it->data(0).toString() != "FootprintComponent")
				continue;
			const auto found = placementMap.constFind(it->data(1).toString());
			if (found == placementMap.constEnd())
				continue;
			it->setPos(found.value().value("posX").toDouble(), found.value().value("posY").toDouble());
			it->setRotation(found.value().value("rotation").toDouble());
		}

		// Board şekilleri
		for (const QJsonValue& v : fp.value("boards").toArray())
		{
			const QJsonObject o = v.toObject();
			const QString kind = o.value("kind").toString();
			QGraphicsItem* item = nullptr;
			bool isOutline = true;

			if (kind == "rect")
			{
				item = footprint->addRect(o.value("x").toDouble(), o.value("y").toDouble(),
					o.value("w").toDouble(), o.value("h").toDouble());
			}
			else if (kind == "ellipse")
			{
				item = footprint->addEllipse(o.value("x").toDouble(), o.value("y").toDouble(),
					o.value("w").toDouble(), o.value("h").toDouble());
			}
			else if (kind == "polygon")
			{
				QPolygonF poly;
				for (const QJsonValue& pv : o.value("points").toArray())
				{
					const QJsonObject po = pv.toObject();
					poly << QPointF(po.value("x").toDouble(), po.value("y").toDouble());
				}
				item = footprint->addPolygon(poly);
			}
			else if (kind == "line")
			{
				item = footprint->addLine(o.value("x1").toDouble(), o.value("y1").toDouble(),
					o.value("x2").toDouble(), o.value("y2").toDouble());
			}
			else if (kind == "path")
			{
				item = footprint->addPath(pathFromJsonElements(o.value("elements").toArray()));
			}
			else
			{
				continue;
			}

			item->setPos(o.value("posX").toDouble(), o.value("posY").toDouble());
			item->setRotation(o.value("rotation").toDouble());
			styleBoardItem(item, false);

			// Silme/yeniden şekillendirme ve senkronizasyonun board'u koruyabilmesi için ilk şekli aktif board yap
			if (boardState && isOutline && !boardState->boardItem)
				boardState->boardItem = item;
		}

		// Track'ler
		for (const QJsonValue& v : fp.value("tracks").toArray())
		{
			const QJsonObject o = v.toObject();
			auto* track = new QGraphicsPathItem(pathFromJsonElements(o.value("elements").toArray()));
			track->setPen(QPen(QColor("#ffbd59"), o.value("width").toDouble(4.0), Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin));
			track->setBrush(Qt::NoBrush);
			track->setData(0, "Track");
			track->setData(2, o.value("net").toString());
			track->setFlag(QGraphicsItem::ItemIsSelectable, true);
			track->setZValue(1);
			footprint->addItem(track);
		}

		rebuildRatsnest(footprint);

		if (!missing.isEmpty())
		{
			QMessageBox::warning(this, "Open Project",
				"These components were not found in the library and were skipped:\n" + missing.join(", "));
		}
		statusBar()->showMessage("Project opened: " + filePath, 4000);
		});

	// File > Save Project / Print Project: aktif proje sekmesi üzerinde çalışır
	connect(actionSaveProject, &QAction::triggered, this, [this, middleTabWidget]() {
		QWidget* page = middleTabWidget->currentWidget();
		if (!page)
			return;
		const QString name = page->property("projectName").toString();
		const QString path = page->property("projectPath").toString();
		if (name.isEmpty() || path.isEmpty())
			return;

		auto* schematic = static_cast<pcb_lite_scene*>(page->property("schematicScene").value<QObject*>());
		auto* footprint = static_cast<FootprintScene*>(page->property("footprintScene").value<QObject*>());

		QDir().mkpath(path);
		const QString filePath = path + "/" + name + ".pcblite";
		if (saveProjectFile(filePath, name, schematic, footprint))
			statusBar()->showMessage("Project saved: " + filePath, 4000);
		else
			QMessageBox::warning(this, "Save Project", "The project could not be saved.");
		});

	connect(actionPrintProject, &QAction::triggered, this, [this, middleTabWidget]() {
		QWidget* page = middleTabWidget->currentWidget();
		if (!page)
			return;
		const QString name = page->property("projectName").toString();
		const QString path = page->property("projectPath").toString();
		auto* schematic = static_cast<QGraphicsScene*>(static_cast<pcb_lite_scene*>(page->property("schematicScene").value<QObject*>()));
		auto* footprint = static_cast<QGraphicsScene*>(static_cast<FootprintScene*>(page->property("footprintScene").value<QObject*>()));
		auto* threeD = static_cast<QQuickWidget*>(page->property("threeDViewport").value<QObject*>());
		showProjectPreview(this, name, path, schematic, footprint, threeD);
		});

	setCentralWidget(middleTabWidget);

#pragma endregion

#pragma region Bottom

	QStatusBar* applicationStatusBar = statusBar();

	m_mousePositionLabel = new QLabel("X: 0, Y: 0", applicationStatusBar);
	m_mousePositionLabel->setContentsMargins(5, 5, 20, 5);
	applicationStatusBar->addPermanentWidget(m_mousePositionLabel);

#pragma endregion
}

void pcb_lite::loadSchematicSymbols()
{
	m_schematicSymbols.clear();
	const QString path = QCoreApplication::applicationDirPath() + "/libraries/schematic_symbols.json";
	QFile file(path);
	if (!file.open(QIODevice::ReadOnly))
		return;

	QJsonDocument doc = QJsonDocument::fromJson(file.readAll());
	if (!doc.isObject())
		return;

	QJsonObject root = doc.object();
	for (auto it = root.begin(); it != root.end(); ++it)
	{
		if (it.value().isArray())
			m_schematicSymbols.insert(it.key(), it.value().toArray());
	}
}

void pcb_lite::saveSchematicSymbols() const
{
	const QString dirPath = QCoreApplication::applicationDirPath() + "/libraries";
	QDir().mkpath(dirPath);
	const QString path = dirPath + "/schematic_symbols.json";

	QJsonObject root;
	for (auto it = m_schematicSymbols.constBegin(); it != m_schematicSymbols.constEnd(); ++it)
	{
		root.insert(it.key(), it.value());
	}

	QFile file(path);
	if (file.open(QIODevice::WriteOnly))
	{
		file.write(QJsonDocument(root).toJson(QJsonDocument::Indented));
	}
}

QJsonArray pcb_lite::serializeSchematicScene(QGraphicsScene* scene) const
{
	QJsonArray arr;
	if (!scene)
		return arr;

	for (QGraphicsItem* item : scene->items())
	{
		if (!item || !item->isVisible())
			continue;

		QJsonObject obj;
		QPointF p = item->pos();
		obj["posX"] = p.x();
		obj["posY"] = p.y();

		if (auto* line = dynamic_cast<QGraphicsLineItem*>(item))
		{
			QLineF l = line->line();
			obj["type"] = "line";
			obj["x1"] = l.x1();
			obj["y1"] = l.y1();
			obj["x2"] = l.x2();
			obj["y2"] = l.y2();
			obj["color"] = line->pen().color().name(QColor::HexArgb);
			obj["width"] = line->pen().widthF();
			arr.append(obj);
		}
		else if (auto* rect = dynamic_cast<QGraphicsRectItem*>(item))
		{
			QRectF r = rect->rect();
			const bool isPin = (rect->data(0).toString() == "Pin");
			obj["type"] = isPin ? "pin" : "rect";
			obj["isPin"] = isPin;
			if (isPin)
				obj["pinNumber"] = rect->data(1).isValid() ? rect->data(1).toInt() : 1;
			obj["x"] = r.x();
			obj["y"] = r.y();
			obj["w"] = r.width();
			obj["h"] = r.height();
			obj["color"] = rect->pen().color().name(QColor::HexArgb);
			obj["width"] = rect->pen().widthF();
			arr.append(obj);
		}
		else if (auto* ell = dynamic_cast<QGraphicsEllipseItem*>(item))
		{
			QRectF r = ell->rect();
			obj["type"] = "ellipse";
			obj["x"] = r.x();
			obj["y"] = r.y();
			obj["w"] = r.width();
			obj["h"] = r.height();
			obj["color"] = ell->pen().color().name(QColor::HexArgb);
			obj["width"] = ell->pen().widthF();
			arr.append(obj);
		}
		else if (auto* poly = dynamic_cast<QGraphicsPolygonItem*>(item))
		{
			QJsonArray pts;
			for (const QPointF& pt : poly->polygon())
			{
				QJsonObject po;
				po["x"] = pt.x();
				po["y"] = pt.y();
				pts.append(po);
			}
			obj["type"] = "polygon";
			obj["points"] = pts;
			obj["color"] = poly->pen().color().name(QColor::HexArgb);
			obj["width"] = poly->pen().widthF();
			arr.append(obj);
		}
		else if (auto* gpath = dynamic_cast<QGraphicsPathItem*>(item))
		{
			QPainterPath path = gpath->path();
			QJsonArray elems;
			for (int i = 0; i < path.elementCount(); ++i)
			{
				QPainterPath::Element el = path.elementAt(i);
				QJsonObject eo;
				eo["t"] = static_cast<int>(el.type);
				eo["x"] = el.x;
				eo["y"] = el.y;
				elems.append(eo);
			}
			obj["type"] = "path";
			obj["elements"] = elems;
			obj["color"] = gpath->pen().color().name(QColor::HexArgb);
			obj["width"] = gpath->pen().widthF();
			arr.append(obj);
		}
		else if (auto* stxt = dynamic_cast<QGraphicsSimpleTextItem*>(item))
		{
			obj["type"] = "text";
			obj["text"] = stxt->text();
			obj["color"] = stxt->brush().color().name(QColor::HexArgb);
			obj["fontSize"] = stxt->font().pointSize() > 0 ? stxt->font().pointSize() : 8;
			arr.append(obj);
		}
		else if (auto* txt = dynamic_cast<QGraphicsTextItem*>(item))
		{
			obj["type"] = "text";
			obj["text"] = txt->toPlainText();
			obj["color"] = txt->defaultTextColor().name(QColor::HexArgb);
			obj["fontSize"] = txt->font().pointSize() > 0 ? txt->font().pointSize() : 8;
			arr.append(obj);
		}
	}

	return arr;
}

void pcb_lite::reloadComponentsDock()
{
	if (!m_componentsTree)
		return;

	const QString libDir = QCoreApplication::applicationDirPath() + "/libraries";
	QDir().mkpath(libDir);
	const QString libFilePath = libDir + "/components.json";

	m_savedComponents = ComponentLibrary::loadLibraryFromFile(libFilePath);

	const QList<ComponentLibrary> builtIns = createBuiltInComponents();
	bool addedBuiltIn = false;
	for (const ComponentLibrary& bi : builtIns)
	{
		bool exists = false;
		for (const ComponentLibrary& saved : m_savedComponents)
		{
			if (saved.id == bi.id)
			{
				exists = true;
				break;
			}
		}
		if (!exists)
		{
			m_savedComponents.append(bi);
			addedBuiltIn = true;
		}
	}
	if (addedBuiltIn)
	{
		ComponentLibrary::saveLibraryToFile(m_savedComponents, libFilePath);
	}

	m_componentsTree->clear();

	QMap<QString, QTreeWidgetItem*> categoryNodes;
	for (const ComponentLibrary& comp : m_savedComponents)
	{
		const QString category = comp.componentType.isEmpty() ? "Other" : comp.componentType;
		if (!categoryNodes.contains(category))
		{
			auto* catItem = new QTreeWidgetItem(m_componentsTree);
			catItem->setText(0, category);
			catItem->setExpanded(true);
			QFont f = catItem->font(0);
			f.setBold(true);
			catItem->setFont(0, f);
			categoryNodes.insert(category, catItem);
		}

		auto* compItem = new QTreeWidgetItem(categoryNodes[category]);
		compItem->setText(0, comp.name);
		compItem->setText(1, comp.referencePrefix);
		compItem->setData(0, Qt::UserRole, comp.id);
	}
}

void pcb_lite::removeComponentByID(const QString& id)
{
	if (id.isEmpty())
		return;

	for (int i = 0; i < m_savedComponents.count(); ++i)
	{
		if (m_savedComponents[i].id == id)
		{
			m_savedComponents.remove(i);
			m_schematicSymbols.remove(id);
			saveSchematicSymbols();

			const QString libFilePath = QCoreApplication::applicationDirPath() + "/libraries/components.json";
			if (ComponentLibrary::saveLibraryToFile(m_savedComponents, libFilePath))
			{
				reloadComponentsDock();
			}
			return;
		}
	}
}

bool pcb_lite::checkMiddleWidget()
{
	QTabWidget* middleTabWidget = qobject_cast<QTabWidget*>(centralWidget());
	if (!middleTabWidget)
		return false;

	return true;
}

void pcb_lite::createTab(const QString& projectNameGeneral, const QString& projectFilePathGeneral, QTabWidget* tabWidget)
{
	if (projectNameGeneral.isEmpty() || projectFilePathGeneral.isEmpty())
		return;

	QWidget* page = new QWidget(tabWidget);
	QVBoxLayout* pageLayout = new QVBoxLayout(page);
	pageLayout->setContentsMargins(0, 0, 0, 0);
	pageLayout->setSpacing(0);

	QStackedWidget* modeStack = new QStackedWidget(page);

	// --- Schematic ---
	QWidget* schematicPage = new QWidget(modeStack);
	QVBoxLayout* schematicLayout = new QVBoxLayout(schematicPage);
	schematicLayout->setContentsMargins(0, 0, 0, 0);
	schematicLayout->setSpacing(0);

	QToolBar* schematicToolBar = new QToolBar(schematicPage);
	QAction* selectAction = schematicToolBar->addAction("Select");
	QAction* wireAction = schematicToolBar->addAction("Wire");
	QAction* addComponentAction = schematicToolBar->addAction("Add Component");

	pcb_lite_scene* schematicScene = new pcb_lite_scene(schematicPage);
	schematicScene->setSceneRect(-1000, -1000, 2000, 2000);

	QGraphicsView* schematicView = new QGraphicsView(schematicScene, schematicPage);
	schematicView->setDragMode(QGraphicsView::RubberBandDrag);
	schematicView->setRubberBandSelectionMode(Qt::ContainsItemShape);
	auto selectionExpanding = std::make_shared<bool>(false);
	connect(schematicScene, &QGraphicsScene::selectionChanged, page, [schematicScene, selectionExpanding]() {
		if (*selectionExpanding)
			return;
		*selectionExpanding = true;
		for (const PlacedComponentData& c : schematicScene->placedComponents())
		{
			if (!c.group || !c.group->isSelected())
				continue;
			if (c.refLabel)
				c.refLabel->setSelected(true);
			if (c.nameLabel)
				c.nameLabel->setSelected(true);
		}
		for (const WireData& w : schematicScene->wires())
		{
			if (w.item && w.item->isSelected() && w.label)
				w.label->setSelected(true);
		}
		*selectionExpanding = false;
		});
	schematicView->setRenderHints(QPainter::Antialiasing | QPainter::TextAntialiasing | QPainter::SmoothPixmapTransform);
	schematicView->setMouseTracking(true);
	schematicView->viewport()->setMouseTracking(true);
	schematicView->setFocusPolicy(Qt::StrongFocus);
	schematicView->setTransformationAnchor(QGraphicsView::AnchorUnderMouse);
	schematicView->centerOn(0, 0);

	page->setProperty("schematicScene", QVariant::fromValue<QObject*>(schematicScene));
	page->setProperty("schematicView", QVariant::fromValue<QObject*>(schematicView));
	page->setProperty("modeStack", QVariant::fromValue<QObject*>(modeStack));
	page->setProperty("projectName", projectNameGeneral);
	page->setProperty("projectPath", projectFilePathGeneral);

	schematicLayout->addWidget(schematicToolBar);
	schematicLayout->addWidget(schematicView, 1);

	connect(selectAction, &QAction::triggered, page, [schematicScene, schematicView]() {
		schematicScene->setPcbLiteSchematicDrawingTool(PcbLiteSchematicDrawingTool::None);
		schematicView->viewport()->setCursor(Qt::ArrowCursor);
		});

	connect(wireAction, &QAction::triggered, page, [schematicScene, schematicView]() {
		schematicScene->setPcbLiteSchematicDrawingTool(PcbLiteSchematicDrawingTool::Wire);
		schematicView->viewport()->setCursor(Qt::CrossCursor);
		});

	connect(addComponentAction, &QAction::triggered, page, [this, schematicScene, schematicView]() {
		if (m_savedComponents.isEmpty())
			return;

		QDialog pickDialog(this);
		pickDialog.setWindowTitle("Add Component");
		pickDialog.setMinimumSize(360, 420);

		QVBoxLayout* layout = new QVBoxLayout(&pickDialog);
		QListWidget* list = new QListWidget(&pickDialog);

		for (const ComponentLibrary& comp : m_savedComponents)
		{
			QString label = QString("%1  [%2]  -  %3").arg(comp.name, comp.referencePrefix, comp.componentType);
			list->addItem(label);
		}
		list->setCurrentRow(0);

		QHBoxLayout* btnLayout = new QHBoxLayout();
		QPushButton* cancelBtn = new QPushButton("Cancel", &pickDialog);
		QPushButton* placeBtn = new QPushButton("Place", &pickDialog);
		placeBtn->setDefault(true);
		btnLayout->addStretch();
		btnLayout->addWidget(cancelBtn);
		btnLayout->addWidget(placeBtn);

		layout->addWidget(list, 1);
		layout->addLayout(btnLayout);

		connect(cancelBtn, &QPushButton::clicked, &pickDialog, &QDialog::reject);
		connect(placeBtn, &QPushButton::clicked, &pickDialog, &QDialog::accept);
		connect(list, &QListWidget::itemDoubleClicked, &pickDialog, &QDialog::accept);

		if (pickDialog.exec() == QDialog::Accepted)
		{
			int row = list->currentRow();
			if (row >= 0 && row < m_savedComponents.size())
			{
				const ComponentLibrary& chosen = m_savedComponents[row];
				QJsonArray symData = m_schematicSymbols.value(chosen.id);
				schematicScene->startPlacingComponent(chosen, symData);
				schematicView->viewport()->setCursor(Qt::CrossCursor);
			}
		}
		});

	// --- Footprint & Board ---
	QWidget* footprintPage = new QWidget(modeStack);
	QVBoxLayout* footprintLayout = new QVBoxLayout(footprintPage);
	footprintLayout->setContentsMargins(0, 0, 0, 0);
	footprintLayout->setSpacing(0);

	QToolBar* footprintToolBar = new QToolBar(footprintPage);
	QAction* syncFromSchematicAction = footprintToolBar->addAction("Sync from Schematic");
	footprintToolBar->addSeparator();
	QAction* boardSelectAction = footprintToolBar->addAction("Select");
	QAction* rotateFootprintAction = footprintToolBar->addAction("Rotate");
	QAction* routeAction = footprintToolBar->addAction("Route");
	routeAction->setCheckable(true);
	footprintToolBar->addWidget(new QLabel("Width:"));
	QDoubleSpinBox* routeWidthSpin = new QDoubleSpinBox(footprintToolBar);
	routeWidthSpin->setRange(1.0, 30.0);
	routeWidthSpin->setSingleStep(0.5);
	routeWidthSpin->setValue(4.0);
	footprintToolBar->addWidget(routeWidthSpin);
	footprintToolBar->addSeparator();

	// "Board" menu: Draw Board > (Line, Rectangle, Curve, Ellipse, Triangle), Delete Board
	QToolButton* boardMenuButton = new QToolButton(footprintToolBar);
	boardMenuButton->setText("Board");
	boardMenuButton->setPopupMode(QToolButton::InstantPopup);

	QMenu* boardMenu = new QMenu(boardMenuButton);
	QMenu* drawBoardMenu = boardMenu->addMenu("Draw Board");
	QAction* boardLineAction = drawBoardMenu->addAction("Line");
	QAction* boardRectAction = drawBoardMenu->addAction("Rectangle");
	QAction* boardCurveAction = drawBoardMenu->addAction("Curve");
	QAction* boardEllipseAction = drawBoardMenu->addAction("Ellipse");
	QAction* boardTriangleAction = drawBoardMenu->addAction("Triangle");
	boardMenu->addSeparator();
	QAction* boardRemoveAction = boardMenu->addAction("Delete Board");

	boardMenuButton->setMenu(boardMenu);
	footprintToolBar->addWidget(boardMenuButton);

	// Board tools are now driven by the menu above; this toolbar is kept hidden
	// so the existing mode-switch code that references it still works.
	QToolBar* boardToolBar = new QToolBar(footprintPage);
	boardToolBar->setVisible(false);

	FootprintScene* footprintScene = new FootprintScene(footprintPage);
	footprintScene->setResizeLocked(true);
	footprintScene->onComponentsMoved = [footprintScene]() { rebuildRatsnest(footprintScene); };
	footprintScene->setSceneRect(-500, -500, 1000, 750);

	QGraphicsView* footprintView = new QGraphicsView(footprintScene, footprintPage);
	footprintView->setDragMode(QGraphicsView::RubberBandDrag);
	footprintView->setRubberBandSelectionMode(Qt::ContainsItemShape);
	footprintView->setMouseTracking(true);
	footprintView->viewport()->setMouseTracking(true);
	footprintView->setRenderHints(QPainter::Antialiasing | QPainter::TextAntialiasing | QPainter::SmoothPixmapTransform);
	footprintView->centerOn(0, 0);

	footprintLayout->addWidget(footprintToolBar);
	footprintLayout->addWidget(boardToolBar);
	footprintLayout->addWidget(footprintView, 1);

	auto boardState = std::make_shared<BoardDrawingState>();
	auto* boardFilter = new BoardViewportFilter(footprintView, footprintScene, boardState, footprintPage);
	footprintView->viewport()->installEventFilter(boardFilter);

	auto routeState = std::make_shared<TraceRouteState>();
	routeState->onTracksChanged = [footprintScene]() { rebuildRatsnest(footprintScene); };
	auto* routeFilter = new TraceRoutingFilter(footprintView, footprintScene, routeState, boardState, routeAction, footprintPage);
	footprintView->viewport()->installEventFilter(routeFilter);
	footprintView->installEventFilter(routeFilter);
	connect(routeAction, &QAction::toggled, page, [routeFilter](bool on) { routeFilter->setRouteModeEnabled(on); });
	connect(routeWidthSpin, static_cast<void (QDoubleSpinBox::*)(double)>(&QDoubleSpinBox::valueChanged), page, [routeState, footprintScene](double v) {
		routeState->width = v;
		if (routeState->routing)
			return;
		// Seçili track'lerin genişliğini değiştir
		for (QGraphicsItem* it : footprintScene->selectedItems())
		{
			auto* track = qgraphicsitem_cast<QGraphicsPathItem*>(it);
			if (!track || track->data(0).toString() != "Track")
				continue;
			QPen pen = track->pen();
			pen.setWidthF(v);
			track->setPen(pen);
		}
		});
	for (QAction* other : { boardSelectAction, boardLineAction, boardRectAction, boardCurveAction, boardEllipseAction, boardTriangleAction, boardRemoveAction })
		connect(other, &QAction::triggered, page, [routeAction]() { routeAction->setChecked(false); });

	auto clearBoard = [footprintScene, boardState]() {
		if (boardState->previewItem)
		{
			footprintScene->removeItem(boardState->previewItem);
			delete boardState->previewItem;
			boardState->previewItem = nullptr;
		}
		if (boardState->boardItem)
		{
			footprintScene->removeItem(boardState->boardItem);
			delete boardState->boardItem;
			boardState->boardItem = nullptr;
		}
		const QList<QGraphicsItem*> items = footprintScene->items();
		for (QGraphicsItem* it : items)
		{
			if (it && it->data(0).toString() == "BoardOutline")
			{
				footprintScene->removeItem(it);
				delete it;
			}
		}
		boardState->dragging = false;
		};

	auto setBoardTool = [boardState, footprintView](BoardDrawingState::Tool t, Qt::CursorShape cursor) {
		boardState->activeTool = t;
		footprintView->viewport()->setCursor(cursor);
		};

	connect(boardLineAction, &QAction::triggered, page, [setBoardTool]() {
		setBoardTool(BoardDrawingState::Tool::Line, Qt::CrossCursor);
		});
	connect(boardRectAction, &QAction::triggered, page, [setBoardTool]() {
		setBoardTool(BoardDrawingState::Tool::Rectangle, Qt::CrossCursor);
		});
	connect(boardEllipseAction, &QAction::triggered, page, [setBoardTool]() {
		setBoardTool(BoardDrawingState::Tool::Ellipse, Qt::CrossCursor);
		});
	connect(boardCurveAction, &QAction::triggered, page, [setBoardTool]() {
		setBoardTool(BoardDrawingState::Tool::Curve, Qt::CrossCursor);
		});
	connect(boardTriangleAction, &QAction::triggered, page, [setBoardTool]() {
		setBoardTool(BoardDrawingState::Tool::Triangle, Qt::CrossCursor);
		});
	auto rotateSelectedFootprints = [footprintScene](qreal deltaDegrees) {
		QList<QGraphicsItem*> components;
		for (QGraphicsItem* item : footprintScene->selectedItems())
		{
			// Pads are children of the component group: walk up to the group
			QGraphicsItem* top = item;
			while (top->parentItem())
				top = top->parentItem();
			if (top->data(0).toString() == "FootprintComponent" && !components.contains(top))
				components.append(top);
		}
		for (QGraphicsItem* comp : components)
		{
			qreal angle = std::fmod(comp->rotation() + deltaDegrees, 360.0);
			if (angle < 0.0)
				angle += 360.0;
			comp->setRotation(angle);
		}
		rebuildRatsnest(footprintScene);
		};

	connect(rotateFootprintAction, &QAction::triggered, page, [rotateSelectedFootprints]() {
		rotateSelectedFootprints(90.0);
		});

	QShortcut* rotateShortcut = new QShortcut(QKeySequence(Qt::Key_R), footprintView);
	rotateShortcut->setContext(Qt::WidgetWithChildrenShortcut);
	connect(rotateShortcut, &QShortcut::activated, page, [rotateSelectedFootprints]() {
		rotateSelectedFootprints(90.0);
		});

	connect(boardSelectAction, &QAction::triggered, page, [setBoardTool]() {
		setBoardTool(BoardDrawingState::Tool::None, Qt::ArrowCursor);
		});
	connect(boardRemoveAction, &QAction::triggered, page, [clearBoard, setBoardTool]() {
		clearBoard();
		setBoardTool(BoardDrawingState::Tool::None, Qt::ArrowCursor);
		});

	connect(syncFromSchematicAction, &QAction::triggered, page, [this, schematicScene, footprintScene, boardState]() {
		QGraphicsItem* savedBoard = boardState->boardItem;
		if (savedBoard && savedBoard->scene() == footprintScene)
			footprintScene->removeItem(savedBoard);

		syncSchematicToFootprintScene(schematicScene, footprintScene, m_savedComponents);

		if (savedBoard)
		{
			footprintScene->addItem(savedBoard);
			styleBoardItem(savedBoard, false);
		}
		});

	page->setProperty("boardToolBar", QVariant::fromValue<QObject*>(boardToolBar));
	page->setProperty("footprintView", QVariant::fromValue<QObject*>(footprintView));
	page->setProperty("footprintScene", QVariant::fromValue<QObject*>(footprintScene));
	page->setProperty("boardStatePtr", QVariant::fromValue<quintptr>(reinterpret_cast<quintptr>(boardState.get())));

	// --- 3D ---
	QWidget* threeDPage = new QWidget(modeStack);
	QVBoxLayout* threeDLayout = new QVBoxLayout(threeDPage);
	threeDLayout->setContentsMargins(0, 0, 0, 0);
	threeDLayout->setSpacing(0);

	QToolBar* threeDToolBar = new QToolBar(threeDPage);
	threeDToolBar->addAction("Rotate");
	threeDToolBar->addAction("Reset View");

	QQuickWidget* threeDViewport = new QQuickWidget(threeDPage);
	threeDViewport->setResizeMode(QQuickWidget::SizeRootObjectToView);
	threeDViewport->setContextMenuPolicy(Qt::PreventContextMenu);
	threeDViewport->setMouseTracking(true);
	threeDViewport->setFocusPolicy(Qt::StrongFocus);
	threeDViewport->setSource(QUrl("qrc:/pcb_lite/Component3DEditor.qml"));

	threeDLayout->addWidget(threeDToolBar);
	threeDLayout->addWidget(threeDViewport, 1);

	page->setProperty("threeDViewport", QVariant::fromValue<QObject*>(threeDViewport));
	modeStack->addWidget(schematicPage);
	modeStack->addWidget(footprintPage);
	modeStack->addWidget(threeDPage);

	// --- Alt Mod Çubuğu ---
	QStatusBar* pageStatusBar = new QStatusBar(page);

	QButtonGroup* pageProjectTypeButtonGroup = new QButtonGroup(page);
	pageProjectTypeButtonGroup->setExclusive(true);

	QPushButton* pageSchematicButton = new QPushButton("Schematic", pageStatusBar);
	QPushButton* pageFootprintButton = new QPushButton("Footprint", pageStatusBar);
	QPushButton* page3DButton = new QPushButton("3D", pageStatusBar);

	QString modeBtnStyle =
		"QPushButton { padding: 2px 12px; }"
		"QPushButton:checked { background-color: #39536a; color: white; border: 1px solid #88aac7; }";

	for (QPushButton* btn : { pageSchematicButton, pageFootprintButton, page3DButton })
	{
		btn->setCheckable(true);
		btn->setCursor(Qt::PointingHandCursor);
		btn->setStyleSheet(modeBtnStyle);
	}

	pageSchematicButton->setChecked(true);

	pageProjectTypeButtonGroup->addButton(pageSchematicButton, 0);
	pageProjectTypeButtonGroup->addButton(pageFootprintButton, 1);
	pageProjectTypeButtonGroup->addButton(page3DButton, 2);

	pageStatusBar->addPermanentWidget(pageSchematicButton);
	pageStatusBar->addPermanentWidget(pageFootprintButton);
	pageStatusBar->addPermanentWidget(page3DButton);

	connect(pageProjectTypeButtonGroup, &QButtonGroup::idClicked, page, [this, modeStack, schematicScene, footprintScene, boardToolBar, boardState, footprintView, threeDViewport](int id) {
		modeStack->setCurrentIndex(id);
		if (id == 2)
		{
			// 3D sahnesi: board, pad'ler, yollar ve komponent 3D modelleri footprint'ten alınır
			const qreal fpScale = 0.015; // QML tarafındaki footprintScale ile aynı olmalı
			const qreal piValue = 3.14159265358979323846;

			QVariantList boardShapes, pads, tracks, models;
			QMap<QString, QPointF> groupPos;
			QMap<QString, qreal> groupRot;

			for (QGraphicsItem* it : footprintScene->items())
			{
				if (!it)
					continue;
				const QString tag = it->data(0).toString();

				if (tag == "BoardOutline" && (it->flags() & QGraphicsItem::ItemIsSelectable))
				{
					const QRectF r = it->sceneBoundingRect();
					QVariantMap m;
					m["kind"] = qgraphicsitem_cast<QGraphicsEllipseItem*>(it) ? "ellipse" : "rect";
					m["cx"] = r.center().x();
					m["cy"] = r.center().y();
					m["w"] = r.width();
					m["h"] = r.height();
					boardShapes.append(m);
				}
				else if (tag == "FootprintComponent")
				{
					groupPos.insert(it->data(1).toString(), it->pos());
					groupRot.insert(it->data(1).toString(), it->rotation());
				}
				else if (tag == "Pad")
				{
					const QRectF r = it->boundingRect();
					const QPointF c = it->mapToScene(r.center());
					const QTransform t = it->sceneTransform();
					const qreal rotDeg = std::atan2(t.m12(), t.m11()) * 180.0 / piValue;
					const QString shape = it->data(3).toString();
					const bool tht = shape.endsWith("-tht");
					QVariantMap m;
					m["x"] = c.x();
					m["y"] = c.y();
					m["w"] = r.width();
					m["h"] = r.height();
					m["rot"] = rotDeg;
					m["shape"] = tht ? shape.left(shape.size() - 4) : shape;
					m["tht"] = tht;
					pads.append(m);
				}
				else if (tag == "Track")
				{
					auto* pathItem = qgraphicsitem_cast<QGraphicsPathItem*>(it);
					if (!pathItem)
						continue;
					const QPainterPath path = pathItem->path();
					const qreal w = pathItem->pen().widthF();
					for (int i = 1; i < path.elementCount(); ++i)
					{
						const QPointF a = it->mapToScene(QPointF(path.elementAt(i - 1).x, path.elementAt(i - 1).y));
						const QPointF b = it->mapToScene(QPointF(path.elementAt(i).x, path.elementAt(i).y));
						QVariantMap m;
						m["x1"] = a.x();
						m["y1"] = a.y();
						m["x2"] = b.x();
						m["y2"] = b.y();
						m["w"] = w;
						tracks.append(m);
					}
				}
			}

			// Komponent 3D modelleri: her yerleştirilmiş komponentin kütüphane modelleri footprint konumuna göre dizilir
			for (const PlacedComponentData& pc : schematicScene->placedComponents())
			{
				if (!groupPos.contains(pc.reference))
					continue;

				const ComponentLibrary* lib = nullptr;
				for (const ComponentLibrary& item : m_savedComponents)
				{
					if (item.id == pc.componentId)
					{
						lib = &item;
						break;
					}
				}
				if (!lib)
					continue;

				const QPointF gp = groupPos.value(pc.reference);
				const qreal gr = groupRot.value(pc.reference);
				const qreal a = -gr * piValue / 180.0;

				for (const Model3DItemData& md : lib->models3D)
				{
					const qreal mx = md.position.x();
					const qreal mz = md.position.z();
					QVariantMap m;
					m["type"] = (md.type.isEmpty() && !md.stepFilePath.isEmpty()) ? QString("STEP") : md.type;
					m["stepFilePath"] = md.stepFilePath;
					m["posX"] = gp.x() * fpScale + mx * std::cos(a) + mz * std::sin(a);
					m["posY"] = md.position.y();
					m["posZ"] = gp.y() * fpScale - mx * std::sin(a) + mz * std::cos(a);
					m["scaleX"] = md.scale.x();
					m["scaleY"] = md.scale.y();
					m["scaleZ"] = md.scale.z();
					m["rotX"] = md.rotation.x();
					m["rotY"] = md.rotation.y() - gr;
					m["rotZ"] = md.rotation.z();
					m["color"] = md.color;
					models.append(m);
				}
			}

			QVariantMap scene;
			scene["boards"] = boardShapes;
			scene["pads"] = pads;
			scene["tracks"] = tracks;
			scene["models"] = models;

			if (threeDViewport->status() == QQuickWidget::Ready)
			{
				if (QQuickItem* rootObj = threeDViewport->rootObject())
					QMetaObject::invokeMethod(rootObj, "syncScene", Q_ARG(QVariant, QVariant(scene)));
			}
		}
		if (id != 1)
		{
			boardToolBar->setVisible(false);
			boardState->activeTool = BoardDrawingState::Tool::None;
			footprintView->viewport()->setCursor(Qt::ArrowCursor);
			return;
		}

		QGraphicsItem* savedBoard = boardState->boardItem;
		if (savedBoard && savedBoard->scene() == footprintScene)
			footprintScene->removeItem(savedBoard);

		syncSchematicToFootprintScene(schematicScene, footprintScene, m_savedComponents);

		if (savedBoard)
		{
			footprintScene->addItem(savedBoard);
			styleBoardItem(savedBoard, false);
		}
		});

	pageLayout->addWidget(modeStack, 1);
	pageLayout->addWidget(pageStatusBar);

	int index = tabWidget->addTab(page, projectNameGeneral);

	QWidget* btnContainer = new QWidget(tabWidget);
	QHBoxLayout* btnLayout = new QHBoxLayout(btnContainer);
	btnLayout->setContentsMargins(12, 0, 2, 0);
	btnLayout->setSpacing(0);

	QPushButton* closeBtn = new QPushButton("×", btnContainer);
	closeBtn->setFixedSize(16, 16);
	closeBtn->setCursor(Qt::PointingHandCursor);
	btnLayout->addWidget(closeBtn);

	tabWidget->tabBar()->setTabButton(index, QTabBar::RightSide, btnContainer);

	connect(closeBtn, &QPushButton::clicked, [tabWidget, page]() {
		// Kaydedilmemiş değişiklikler için onay: Hayır -> proje açık kalır, Evet -> sekme kapanır
		const QMessageBox::StandardButton answer = QMessageBox::question(
			tabWidget,
			"Close Project",
			"There are unsaved changes. Are you sure you don't want to save the latest version of the project?",
			QMessageBox::Yes | QMessageBox::No,
			QMessageBox::No);
		if (answer != QMessageBox::Yes)
			return;

		int i = tabWidget->indexOf(page);
		if (i != -1) {
			tabWidget->removeTab(i);
			page->deleteLater();
		}
		});

	// Schematic her değiştiğinde footprint'i kısa gecikmeyle (debounce) otomatik yeniden senkronize et
	auto* footprintResyncTimer = new QTimer(page);
	footprintResyncTimer->setSingleShot(true);
	footprintResyncTimer->setInterval(120);
	connect(footprintResyncTimer, &QTimer::timeout, page, [this, schematicScene, footprintScene, boardState]() {
		QGraphicsItem* savedBoard = boardState->boardItem;
		if (savedBoard && savedBoard->scene() == footprintScene)
			footprintScene->removeItem(savedBoard);

		syncSchematicToFootprintScene(schematicScene, footprintScene, m_savedComponents);

		if (savedBoard)
		{
			footprintScene->addItem(savedBoard);
			styleBoardItem(savedBoard, false);
		}
		});
	connect(schematicScene, &QGraphicsScene::changed, page, [footprintResyncTimer]() {
		footprintResyncTimer->start();
		});

	connect(schematicScene, &pcb_lite_scene::mousePositionChanged, this, [this](const QPointF& pos) {
		if (m_mousePositionLabel)
		{
			m_mousePositionLabel->setText(
				QString("X: %1, Y: %2").arg(qRound(pos.x())).arg(qRound(pos.y()))
			);
		}
		});

	tabWidget->setCurrentIndex(index);
}

// =============================================================================
// pcb_lite_scene — WIRE VE BİLEŞEN YÖNETİMİ
// =============================================================================

QPointF pcb_lite_scene::snapToGrid(const QPointF& pos, qreal gridSize) const
{
	constexpr qreal pinSnapRadius = 12.0;
	QPointF bestPin;
	qreal bestDist = pinSnapRadius;
	bool foundPin = false;

	for (const PlacedComponentData& c : m_placedComponents)
	{
		if (!c.group)
			continue;

		for (QGraphicsItem* child : c.group->childItems())
		{
			if (child && child->data(0).toString() == "Pin")
			{
				QPointF pinScenePos = child->sceneBoundingRect().center();
				qreal d = QLineF(pos, pinScenePos).length();
				if (d < bestDist)
				{
					bestDist = d;
					bestPin = pinScenePos;
					foundPin = true;
				}
			}
		}
	}

	if (foundPin)
		return bestPin;

	return QPointF(
		qRound(pos.x() / gridSize) * gridSize,
		qRound(pos.y() / gridSize) * gridSize
	);
}

QPointF pcb_lite_scene::calculateCornerPoint(const QPointF& start, const QPointF& end) const
{
	qreal dx = std::abs(end.x() - start.x());
	qreal dy = std::abs(end.y() - start.y());
	return (dx >= dy) ? QPointF(end.x(), start.y()) : QPointF(start.x(), end.y());
}

QPainterPath pcb_lite_scene::buildPathFromPoints(const QList<QPointF>& pts) const
{
	QPainterPath path;
	if (pts.isEmpty())
		return path;

	path.moveTo(pts.first());
	for (int i = 1; i < pts.size(); ++i)
		path.lineTo(pts[i]);

	return path;
}

int pcb_lite_scene::findWireIndexByItem(QGraphicsItem* item) const
{
	if (!item)
		return -1;

	for (int i = 0; i < m_wires.size(); ++i)
	{
		if (m_wires[i].item == item || m_wires[i].label == item)
			return i;
	}
	return -1;
}

int pcb_lite_scene::findVertexIndex(const WireData& wire, const QPointF& scenePos, qreal tolerance) const
{
	for (int i = 0; i < wire.points.size(); ++i)
	{
		if (QLineF(wire.points[i], scenePos).length() <= tolerance)
			return i;
	}
	return -1;
}

void pcb_lite_scene::updateWireLabelPosition(WireData& wire)
{
	if (!wire.label || wire.points.size() < 2)
		return;

	QPointF mid = (wire.points[0] + wire.points[1]) * 0.5;
	wire.label->setPos(mid + QPointF(4, -18));
}

void pcb_lite_scene::updateWireGeometry(WireData& wire)
{
	if (wire.item)
		wire.item->setPath(buildPathFromPoints(wire.points));

	updateWireLabelPosition(wire);
}

void pcb_lite_scene::applyWireStyle(WireData& wire)
{
	if (wire.item)
	{
		QPen pen(wire.color, 2, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin);
		wire.item->setPen(pen);
	}

	if (wire.name.isEmpty())
	{
		if (wire.label)
		{
			removeItem(wire.label);
			delete wire.label;
			wire.label = nullptr;
		}
		return;
	}

	if (!wire.label)
	{
		wire.label = addSimpleText(wire.name);
		wire.label->setBrush(QColor("#ffd166"));
		wire.label->setFlag(QGraphicsItem::ItemIsSelectable, true);
	}
	else
	{
		wire.label->setText(wire.name);
	}

	QFont f = wire.label->font();
	f.setPointSize(wire.fontSize);
	f.setBold(true);
	wire.label->setFont(f);
	wire.label->setVisible(wire.showName);

	updateWireLabelPosition(wire);
}

void pcb_lite_scene::openWirePropertiesDialog(int wireIndex)
{
	if (wireIndex < 0 || wireIndex >= m_wires.size())
		return;

	WireData& w = m_wires[wireIndex];
	QColor selectedColor = w.color;

	QDialog dialog;
	dialog.setWindowTitle("Wire Properties");
	dialog.setMinimumWidth(300);

	QFormLayout* form = new QFormLayout(&dialog);

	QLineEdit* nameEdit = new QLineEdit(w.name, &dialog);
	QCheckBox* showNameCheck = new QCheckBox("Show Wire Name", &dialog);
	showNameCheck->setChecked(w.showName);

	QSpinBox* fontSizeSpin = new QSpinBox(&dialog);
	fontSizeSpin->setRange(4, 72);
	fontSizeSpin->setValue(w.fontSize);

	QPushButton* colorBtn = new QPushButton(selectedColor.name().toUpper(), &dialog);
	auto updateColorBtn = [colorBtn](const QColor& c) {
		colorBtn->setText(c.name().toUpper());
		colorBtn->setStyleSheet(
			QString("QPushButton { background-color: %1; color: %2; font-weight: bold; padding: 4px 10px; border: 1px solid #555; }")
			.arg(c.name(), (c.lightness() > 128) ? "black" : "white")
		);
		};
	updateColorBtn(selectedColor);

	QObject::connect(colorBtn, &QPushButton::clicked, &dialog, [&dialog, &selectedColor, updateColorBtn]() {
		QColor chosen = QColorDialog::getColor(selectedColor, &dialog, "Select Wire Color");
		if (chosen.isValid())
		{
			selectedColor = chosen;
			updateColorBtn(selectedColor);
		}
		});

	QPushButton* cancelBtn = new QPushButton("Cancel", &dialog);
	QPushButton* okBtn = new QPushButton("OK", &dialog);
	okBtn->setDefault(true);

	QHBoxLayout* btnLayout = new QHBoxLayout();
	btnLayout->addStretch();
	btnLayout->addWidget(cancelBtn);
	btnLayout->addWidget(okBtn);

	form->addRow("Wire / Net Name:", nameEdit);
	form->addRow("", showNameCheck);
	form->addRow("Name Font Size (pt):", fontSizeSpin);
	form->addRow("Wire Color:", colorBtn);
	form->addRow(btnLayout);

	QObject::connect(cancelBtn, &QPushButton::clicked, &dialog, &QDialog::reject);
	QObject::connect(okBtn, &QPushButton::clicked, &dialog, &QDialog::accept);

	if (dialog.exec() == QDialog::Accepted)
	{
		w.name = nameEdit->text().trimmed();
		w.showName = showNameCheck->isChecked();
		w.fontSize = fontSizeSpin->value();
		w.color = selectedColor;
		applyWireStyle(w);
	}
}

void pcb_lite_scene::deleteWire(int wireIndex)
{
	if (wireIndex < 0 || wireIndex >= m_wires.size())
		return;

	WireData w = m_wires.takeAt(wireIndex);
	if (w.label)
	{
		removeItem(w.label);
		delete w.label;
	}
	if (w.item)
	{
		removeItem(w.item);
		delete w.item;
	}
}

void pcb_lite_scene::deleteSelectedWires()
{
	for (int i = m_wires.size() - 1; i >= 0; --i)
	{
		if (m_wires[i].item && m_wires[i].item->isSelected())
			deleteWire(i);
	}
}

void pcb_lite_scene::finishActiveWire()
{
	if (!m_isDrawingWire)
		return;

	if (m_activeWireItem && m_committedPoints.size() >= 2)
	{
		m_activeWireItem->setPath(buildPathFromPoints(m_committedPoints));
		m_activeWireItem->setFlag(QGraphicsItem::ItemIsSelectable, true);
		m_activeWireItem->setData(0, "Wire");

		WireData data;
		data.item = m_activeWireItem;
		data.points = m_committedPoints;
		m_wires.append(data);
	}
	else if (m_activeWireItem)
	{
		removeItem(m_activeWireItem);
		delete m_activeWireItem;
	}

	m_isDrawingWire = false;
	m_activeWireItem = nullptr;
	m_committedPoints.clear();
}

void pcb_lite_scene::cancelActiveWire()
{
	if (!m_isDrawingWire)
		return;

	if (m_activeWireItem)
	{
		removeItem(m_activeWireItem);
		delete m_activeWireItem;
	}

	m_isDrawingWire = false;
	m_activeWireItem = nullptr;
	m_committedPoints.clear();
}

QString pcb_lite_scene::nextReferenceForPrefix(const QString& prefix)
{
	QString p = prefix.trimmed().isEmpty() ? "U" : prefix.trimmed();
	int nextNum = m_refCounters.value(p, 0) + 1;
	m_refCounters[p] = nextNum;
	return QString("%1%2").arg(p).arg(nextNum);
}

QGraphicsItemGroup* pcb_lite_scene::buildComponentGraphics(const ComponentLibrary& comp, const QJsonArray& symbolData, const QString& referenceText, bool isPreview, QGraphicsSimpleTextItem** outRefLabel, QGraphicsSimpleTextItem** outNameLabel)
{
	QGraphicsItemGroup* group = new QGraphicsItemGroup();
	QColor fallbackColor = isPreview ? QColor(136, 170, 199, 170) : QColor("#e3f2ff");
	QColor pinColor = isPreview ? QColor(255, 189, 89, 160) : QColor("#ffbd59");
	bool builtCustom = false;

	if (!symbolData.isEmpty())
	{
		for (const QJsonValue& val : symbolData)
		{
			if (!val.isObject())
				continue;

			QJsonObject obj = val.toObject();
			QString type = obj["type"].toString();
			QPointF pos(obj["posX"].toDouble(), obj["posY"].toDouble());
			QColor penColor = isPreview ? fallbackColor : QColor(obj["color"].toString(fallbackColor.name()));
			qreal penWidth = obj["width"].toDouble(2.0);
			if (penWidth <= 0.0) penWidth = 2.0;
			QPen pen(penColor, penWidth);

			if (type == "pin")
			{
				const qreal r = 3.5;
				auto* item = new QGraphicsRectItem(-r, -r, r * 2, r * 2, group);
				item->setPen(QPen(pinColor, 1.2));
				item->setBrush(QBrush(pinColor));
				item->setData(0, "Pin");
				item->setData(1, obj["pinNumber"].toInt(1));
				item->setZValue(5);
				item->setPos(pos);
				builtCustom = true;
			}
			else if (type == "line")
			{
				auto* item = new QGraphicsLineItem(obj["x1"].toDouble(), obj["y1"].toDouble(), obj["x2"].toDouble(), obj["y2"].toDouble(), group);
				item->setPen(pen);
				item->setPos(pos);
				builtCustom = true;
			}
			else if (type == "rect")
			{
				auto* item = new QGraphicsRectItem(obj["x"].toDouble(), obj["y"].toDouble(), obj["w"].toDouble(), obj["h"].toDouble(), group);
				item->setPen(pen);
				if (obj["isPin"].toBool())
				{
					item->setBrush(QBrush(pinColor));
					item->setData(0, "Pin");
					item->setData(1, obj["pinNumber"].toInt(1));
					item->setZValue(5);
				}
				item->setPos(pos);
				builtCustom = true;
			}
			else if (type == "ellipse")
			{
				auto* item = new QGraphicsEllipseItem(obj["x"].toDouble(), obj["y"].toDouble(), obj["w"].toDouble(), obj["h"].toDouble(), group);
				item->setPen(pen);
				item->setPos(pos);
				builtCustom = true;
			}
			else if (type == "polygon")
			{
				QPolygonF poly;
				for (const QJsonValue& pv : obj["points"].toArray())
				{
					QJsonObject po = pv.toObject();
					poly << QPointF(po["x"].toDouble(), po["y"].toDouble());
				}
				auto* item = new QGraphicsPolygonItem(poly, group);
				item->setPen(pen);
				item->setPos(pos);
				builtCustom = true;
			}
			else if (type == "path")
			{
				QPainterPath path;
				QJsonArray elems = obj["elements"].toArray();
				int i = 0;
				while (i < elems.size())
				{
					QJsonObject eo = elems[i].toObject();
					int t = eo["t"].toInt();
					qreal x = eo["x"].toDouble();
					qreal y = eo["y"].toDouble();
					if (t == QPainterPath::MoveToElement)
					{
						path.moveTo(x, y);
						++i;
					}
					else if (t == QPainterPath::LineToElement)
					{
						path.lineTo(x, y);
						++i;
					}
					else if (t == QPainterPath::CurveToElement && i + 2 < elems.size())
					{
						QJsonObject c1 = elems[i + 1].toObject();
						QJsonObject c2 = elems[i + 2].toObject();
						path.cubicTo(x, y, c1["x"].toDouble(), c1["y"].toDouble(), c2["x"].toDouble(), c2["y"].toDouble());
						i += 3;
					}
					else
					{
						++i;
					}
				}
				auto* item = new QGraphicsPathItem(path, group);
				item->setPen(pen);
				item->setPos(pos);
				builtCustom = true;
			}
			else if (type == "text")
			{
				auto* item = new QGraphicsSimpleTextItem(obj["text"].toString(), group);
				item->setBrush(penColor);
				QFont f = item->font();
				f.setPointSize(obj["fontSize"].toInt(8));
				item->setFont(f);
				item->setPos(pos);
				builtCustom = true;
			}
		}

		QRectF rawBounds = group->childrenBoundingRect();
		if (!rawBounds.isEmpty())
		{
			QPointF rawCenter = rawBounds.center();
			qreal ox = qRound(rawCenter.x() / 10.0) * 10.0;
			qreal oy = qRound(rawCenter.y() / 10.0) * 10.0;
			for (QGraphicsItem* child : group->childItems())
			{
				child->moveBy(-ox, -oy);
			}
		}
	}

	if (!builtCustom)
	{
		QPen bodyPen(fallbackColor, 2.2);
		QPen pinDotPen(pinColor, 1.0);
		QBrush pinDotBrush(pinColor);

		auto addLine = [&](qreal x1, qreal y1, qreal x2, qreal y2) {
			auto* l = new QGraphicsLineItem(x1, y1, x2, y2, group);
			l->setPen(bodyPen);
			};

		int pinCounter = 1;
		auto addPin = [&](qreal x, qreal y) {
			const qreal r = 3.5;
			auto* p = new QGraphicsRectItem(x - r, y - r, r * 2, r * 2, group);
			p->setPen(pinDotPen);
			p->setBrush(pinDotBrush);
			p->setData(0, "Pin");
			p->setData(1, pinCounter++);
			p->setZValue(5);
			};

		if (comp.id == "builtin-gnd" || comp.referencePrefix == "GND")
		{
			addLine(0, -20, 0, 0);
			addLine(-18, 0, 18, 0);
			addLine(-12, 7, 12, 7);
			addLine(-6, 14, 6, 14);
			addPin(0, -20);
		}
		else if (comp.id == "builtin-vcc" || comp.referencePrefix == "PWR")
		{
			addLine(0, 20, 0, -10);
			addLine(-14, -10, 14, -10);
			addPin(0, 20);
		}
		else if (comp.componentType == "Resistor" || comp.componentType == "Resistor (THT)")
		{
			auto* body = new QGraphicsRectItem(-30, -12, 60, 24, group);
			body->setPen(bodyPen);
			addLine(-50, 0, -30, 0);
			addLine(30, 0, 50, 0);
			addPin(-50, 0);
			addPin(50, 0);
		}
		else if (comp.componentType == "Potentiometer")
		{
			auto* body = new QGraphicsRectItem(-30, -12, 60, 24, group);
			body->setPen(bodyPen);
			addLine(-50, 0, -30, 0);
			addLine(30, 0, 50, 0);
			addLine(0, -30, 0, -12);
			addLine(-5, -18, 0, -12);
			addLine(5, -18, 0, -12);
			addPin(-50, 0);
			addPin(50, 0);
			addPin(0, -30);
		}
		else if (comp.componentType == "Capacitor" || comp.componentType == "Capacitor (THT)")
		{
			addLine(-50, 0, -8, 0);
			addLine(-8, -20, -8, 20);
			addLine(8, -20, 8, 20);
			addLine(8, 0, 50, 0);
			addPin(-50, 0);
			addPin(50, 0);
		}
		else if (comp.componentType == "Inductor" || comp.componentType == "Inductor (THT)")
		{
			QPainterPath path;
			path.moveTo(-50, 0);
			path.lineTo(-32, 0);
			for (int i = 0; i < 4; ++i)
			{
				qreal x = -32 + i * 16;
				path.arcTo(x, -10, 16, 20, 180, -180);
			}
			path.lineTo(50, 0);
			auto* pItem = new QGraphicsPathItem(path, group);
			pItem->setPen(bodyPen);
			addPin(-50, 0);
			addPin(50, 0);
		}
		else if (comp.componentType == "Fuse" || comp.componentType == "Fuse (THT)")
		{
			auto* body = new QGraphicsRectItem(-28, -10, 56, 20, group);
			body->setPen(bodyPen);
			addLine(-50, 0, 50, 0);
			addPin(-50, 0);
			addPin(50, 0);
		}
		else if (comp.componentType == "Crystal / Oscillator")
		{
			addLine(-40, 0, -12, 0);
			addLine(-12, -18, -12, 18);
			auto* body = new QGraphicsRectItem(-6, -20, 12, 40, group);
			body->setPen(bodyPen);
			addLine(12, -18, 12, 18);
			addLine(12, 0, 40, 0);
			addPin(-40, 0);
			addPin(40, 0);
		}
		else if (comp.componentType == "Diode" || comp.componentType == "Diode (THT)" ||
			comp.componentType == "LED" || comp.componentType == "LED (THT)" ||
			comp.componentType == "Zener Diode" || comp.componentType == "Schottky Diode")
		{
			QPolygonF tri;
			tri << QPointF(-14, -14) << QPointF(-14, 14) << QPointF(14, 0);
			auto* triItem = new QGraphicsPolygonItem(tri, group);
			triItem->setPen(bodyPen);
			addLine(14, -14, 14, 14);
			addLine(-40, 0, -14, 0);
			addLine(14, 0, 40, 0);
			addPin(-40, 0);
			addPin(40, 0);

			if (comp.componentType == "Zener Diode")
			{
				addLine(14, -14, 20, -18);
				addLine(14, 14, 8, 18);
			}
			else if (comp.componentType == "Schottky Diode")
			{
				addLine(14, -14, 20, -14);
				addLine(20, -14, 20, -8);
				addLine(14, 14, 8, 14);
				addLine(8, 14, 8, 8);
			}
			else if (comp.componentType == "LED" || comp.componentType == "LED (THT)")
			{
				addLine(4, -20, 16, -32);
				addLine(16, -32, 10, -32);
				addLine(16, -32, 16, -26);
				addLine(14, -14, 26, -26);
				addLine(26, -26, 20, -26);
				addLine(26, -26, 26, -20);
			}
		}
		else if (comp.componentType == "Transistor (BJT)" || comp.componentType == "Transistor (BJT) (THT)")
		{
			auto* circle = new QGraphicsEllipseItem(-24, -24, 48, 48, group);
			circle->setPen(bodyPen);
			addLine(-40, 0, -10, 0);
			addLine(-10, -16, -10, 16);
			addLine(-10, -8, 10, -20);
			addLine(10, -20, 10, -40);
			addLine(-10, 8, 10, 20);
			addLine(10, 20, 10, 40);
			addLine(2, 16, 10, 20);
			addLine(6, 10, 10, 20);
			addPin(-40, 0);
			addPin(10, -40);
			addPin(10, 40);
		}
		else if (comp.componentType == "MOSFET")
		{
			addLine(-40, 10, -14, 10);
			addLine(-14, -18, -14, 18);
			addLine(-7, -18, -7, 18);
			addLine(-7, -14, 10, -14);
			addLine(10, -14, 10, -40);
			addLine(-7, 14, 10, 14);
			addLine(10, 14, 10, 40);
			addLine(-7, 0, 10, 0);
			addLine(10, 0, 10, 14);
			addPin(-40, 10);
			addPin(10, -40);
			addPin(10, 40);
		}
		else if (comp.componentType == "Op-Amp")
		{
			QPolygonF tri;
			tri << QPointF(-30, -30) << QPointF(-30, 30) << QPointF(30, 0);
			auto* triItem = new QGraphicsPolygonItem(tri, group);
			triItem->setPen(bodyPen);
			addLine(-50, -20, -30, -20);
			addLine(-50, 20, -30, 20);
			addLine(30, 0, 50, 0);
			addPin(-50, -20);
			addPin(-50, 20);
			addPin(50, 0);
			auto* plus = new QGraphicsSimpleTextItem("+", group);
			plus->setBrush(fallbackColor);
			plus->setPos(-25, -28);
			auto* minus = new QGraphicsSimpleTextItem("-", group);
			minus->setBrush(fallbackColor);
			minus->setPos(-24, 8);
		}
		else if (comp.componentType == "Switch")
		{
			addLine(-40, 0, -14, 0);
			auto* c1 = new QGraphicsEllipseItem(-16, -3, 6, 6, group);
			c1->setPen(bodyPen);
			addLine(-10, -2, 14, -18);
			auto* c2 = new QGraphicsEllipseItem(10, -3, 6, 6, group);
			c2->setPen(bodyPen);
			addLine(16, 0, 40, 0);
			addPin(-40, 0);
			addPin(40, 0);
		}
		else if (comp.componentType == "Push Button")
		{
			addLine(-40, 0, -16, 0);
			addLine(16, 0, 40, 0);
			addLine(-16, -12, 16, -12);
			addLine(0, -12, 0, -26);
			addLine(-8, -26, 8, -26);
			addPin(-40, 0);
			addPin(40, 0);
		}
		else if (comp.componentType == "Battery / Holder")
		{
			addLine(-40, 0, -8, 0);
			addLine(-8, -22, -8, 22);
			addLine(8, -12, 8, 12);
			addLine(8, 0, 40, 0);
			addPin(-40, 0);
			addPin(40, 0);
		}
		else if (comp.componentType == "Pin Header" || comp.componentType == "Pin Header (THT)")
		{
			auto* body = new QGraphicsRectItem(-20, -24, 40, 48, group);
			body->setPen(bodyPen);
			addLine(-40, -10, -20, -10);
			addLine(-40, 10, -20, 10);
			addPin(-40, -10);
			addPin(-40, 10);
		}
		else
		{
			auto* body = new QGraphicsRectItem(-30, -24, 60, 48, group);
			body->setPen(bodyPen);
			addLine(-50, 0, -30, 0);
			addLine(30, 0, 50, 0);
			addPin(-50, 0);
			addPin(50, 0);
		}
	}

	QRectF bounds = group->childrenBoundingRect();
	if (bounds.isEmpty())
		bounds = QRectF(-30, -20, 60, 40);

	QGraphicsSimpleTextItem* refLabel = new QGraphicsSimpleTextItem(referenceText, isPreview ? group : nullptr);
	refLabel->setBrush(isPreview ? QColor(255, 189, 89, 170) : QColor("#ffbd59"));
	QFont rf("Segoe UI", 9);
	rf.setBold(true);
	refLabel->setFont(rf);
	refLabel->setPos(-refLabel->boundingRect().width() * 0.5, bounds.top() - 20);

	QGraphicsSimpleTextItem* nameLabel = new QGraphicsSimpleTextItem(comp.name, isPreview ? group : nullptr);
	nameLabel->setBrush(isPreview ? QColor(227, 242, 255, 160) : QColor("#88aac7"));
	QFont nf("Segoe UI", 8);
	nameLabel->setFont(nf);
	nameLabel->setPos(-nameLabel->boundingRect().width() * 0.5, bounds.bottom() + 4);

	if (!isPreview)
	{
		group->setFlag(QGraphicsItem::ItemIsSelectable, true);
		group->setFlag(QGraphicsItem::ItemIsMovable, true);
		group->setData(0, "Component");

		refLabel->setFlag(QGraphicsItem::ItemIsSelectable, true);
		refLabel->setFlag(QGraphicsItem::ItemIsMovable, true);
		refLabel->setData(0, "ComponentLabel");
		refLabel->setZValue(10);

		nameLabel->setFlag(QGraphicsItem::ItemIsSelectable, true);
		nameLabel->setFlag(QGraphicsItem::ItemIsMovable, true);
		nameLabel->setData(0, "ComponentLabel");
		nameLabel->setZValue(10);

		if (outRefLabel) *outRefLabel = refLabel;
		if (outNameLabel) *outNameLabel = nameLabel;
	}
	else
	{
		group->setOpacity(0.75);
		group->setZValue(100);
	}

	return group;
}

void pcb_lite_scene::applyComponentLabelStyle(PlacedComponentData& comp)
{
	QFont refFont(comp.fontFamily, comp.fontSize);
	refFont.setBold(comp.fontBold);
	refFont.setItalic(comp.fontItalic);

	QFont nameFont(comp.fontFamily, comp.fontSize);
	nameFont.setBold(comp.fontBold);
	nameFont.setItalic(comp.fontItalic);

	if (comp.refLabel)
	{
		comp.refLabel->setText(comp.reference);
		comp.refLabel->setFont(refFont);
		comp.refLabel->setBrush(comp.refColor);
		comp.refLabel->setVisible(comp.showRef);
	}

	if (comp.nameLabel)
	{
		comp.nameLabel->setText(comp.name);
		comp.nameLabel->setFont(nameFont);
		comp.nameLabel->setBrush(comp.nameColor);
		comp.nameLabel->setVisible(comp.showName);
	}
}

void pcb_lite_scene::openComponentPropertiesDialog(int compIndex)
{
	if (compIndex < 0 || compIndex >= m_placedComponents.size())
		return;

	PlacedComponentData& c = m_placedComponents[compIndex];
	QColor selectedRefColor = c.refColor;
	QColor selectedNameColor = c.nameColor;

	QDialog dialog;
	dialog.setWindowTitle("Component Properties");
	dialog.setMinimumWidth(340);

	QFormLayout* form = new QFormLayout(&dialog);

	QLineEdit* refEdit = new QLineEdit(c.reference, &dialog);
	QCheckBox* showRefCheck = new QCheckBox("Show Reference", &dialog);
	showRefCheck->setChecked(c.showRef);

	QLineEdit* nameEdit = new QLineEdit(c.name, &dialog);
	QCheckBox* showNameCheck = new QCheckBox("Show Name", &dialog);
	showNameCheck->setChecked(c.showName);

	QFontComboBox* fontCombo = new QFontComboBox(&dialog);
	fontCombo->setCurrentFont(QFont(c.fontFamily));

	QSpinBox* fontSizeSpin = new QSpinBox(&dialog);
	fontSizeSpin->setRange(4, 72);
	fontSizeSpin->setValue(c.fontSize);

	QCheckBox* boldCheck = new QCheckBox("Bold", &dialog);
	boldCheck->setChecked(c.fontBold);

	QCheckBox* italicCheck = new QCheckBox("Italic", &dialog);
	italicCheck->setChecked(c.fontItalic);

	QHBoxLayout* styleRow = new QHBoxLayout();
	styleRow->addWidget(boldCheck);
	styleRow->addWidget(italicCheck);
	styleRow->addStretch();

	auto makeColorBtn = [&](const QColor& col) {
		QPushButton* btn = new QPushButton(col.name().toUpper(), &dialog);
		btn->setStyleSheet(
			QString("QPushButton { background-color: %1; color: %2; font-weight: bold; padding: 4px 10px; border: 1px solid #555; }")
			.arg(col.name(), (col.lightness() > 128) ? "black" : "white")
		);
		return btn;
		};

	QPushButton* refColorBtn = makeColorBtn(selectedRefColor);
	QPushButton* nameColorBtn = makeColorBtn(selectedNameColor);

	QObject::connect(refColorBtn, &QPushButton::clicked, &dialog, [&dialog, &selectedRefColor, refColorBtn]() {
		QColor chosen = QColorDialog::getColor(selectedRefColor, &dialog, "Select Reference Color");
		if (chosen.isValid())
		{
			selectedRefColor = chosen;
			refColorBtn->setText(chosen.name().toUpper());
			refColorBtn->setStyleSheet(
				QString("QPushButton { background-color: %1; color: %2; font-weight: bold; padding: 4px 10px; border: 1px solid #555; }")
				.arg(chosen.name(), (chosen.lightness() > 128) ? "black" : "white")
			);
		}
		});

	QObject::connect(nameColorBtn, &QPushButton::clicked, &dialog, [&dialog, &selectedNameColor, nameColorBtn]() {
		QColor chosen = QColorDialog::getColor(selectedNameColor, &dialog, "Select Name Color");
		if (chosen.isValid())
		{
			selectedNameColor = chosen;
			nameColorBtn->setText(chosen.name().toUpper());
			nameColorBtn->setStyleSheet(
				QString("QPushButton { background-color: %1; color: %2; font-weight: bold; padding: 4px 10px; border: 1px solid #555; }")
				.arg(chosen.name(), (chosen.lightness() > 128) ? "black" : "white")
			);
		}
		});

	QPushButton* cancelBtn = new QPushButton("Cancel", &dialog);
	QPushButton* okBtn = new QPushButton("OK", &dialog);
	okBtn->setDefault(true);

	QHBoxLayout* btnLayout = new QHBoxLayout();
	btnLayout->addStretch();
	btnLayout->addWidget(cancelBtn);
	btnLayout->addWidget(okBtn);

	form->addRow("Reference:", refEdit);
	form->addRow("", showRefCheck);
	form->addRow("Component Name:", nameEdit);
	form->addRow("", showNameCheck);
	form->addRow("Font Family:", fontCombo);
	form->addRow("Font Size (pt):", fontSizeSpin);
	form->addRow("Font Style:", styleRow);
	form->addRow("Reference Color:", refColorBtn);
	form->addRow("Name Color:", nameColorBtn);
	form->addRow(btnLayout);

	QObject::connect(cancelBtn, &QPushButton::clicked, &dialog, &QDialog::reject);
	QObject::connect(okBtn, &QPushButton::clicked, &dialog, &QDialog::accept);

	if (dialog.exec() == QDialog::Accepted)
	{
		c.reference = refEdit->text().trimmed();
		c.showRef = showRefCheck->isChecked();
		c.name = nameEdit->text().trimmed();
		c.showName = showNameCheck->isChecked();
		c.fontFamily = fontCombo->currentFont().family();
		c.fontSize = fontSizeSpin->value();
		c.fontBold = boldCheck->isChecked();
		c.fontItalic = italicCheck->isChecked();
		c.refColor = selectedRefColor;
		c.nameColor = selectedNameColor;
		applyComponentLabelStyle(c);
	}
}

void pcb_lite_scene::startPlacingComponent(const ComponentLibrary& comp, const QJsonArray& symbolData)
{
	cancelActiveWire();
	cancelPlacingComponent();

	m_isPlacingComponent = true;
	m_pendingComponent = comp;
	m_pendingSymbolData = symbolData;
	m_pendingRotation = 0.0;
	pcbLiteSchematicDrawingTool = PcbLiteSchematicDrawingTool::PlaceComponent;

	QString previewRef = QString("%1?").arg(comp.referencePrefix.isEmpty() ? "U" : comp.referencePrefix);
	m_previewComponentItem = buildComponentGraphics(comp, m_pendingSymbolData, previewRef, true);
	addItem(m_previewComponentItem);
	m_previewComponentItem->setPos(snapToGrid(mouseScenePoint));
}

void pcb_lite_scene::cancelPlacingComponent()
{
	if (!m_isPlacingComponent)
		return;

	if (m_previewComponentItem)
	{
		removeItem(m_previewComponentItem);
		delete m_previewComponentItem;
		m_previewComponentItem = nullptr;
	}

	m_isPlacingComponent = false;
	m_pendingRotation = 0.0;
	m_pendingSymbolData = QJsonArray();
	if (pcbLiteSchematicDrawingTool == PcbLiteSchematicDrawingTool::PlaceComponent)
		pcbLiteSchematicDrawingTool = PcbLiteSchematicDrawingTool::None;
}

int pcb_lite_scene::findComponentIndexByItem(QGraphicsItem* item) const
{
	if (!item)
		return -1;

	QGraphicsItem* target = item;
	while (target->parentItem())
		target = target->parentItem();

	for (int i = 0; i < m_placedComponents.size(); ++i)
	{
		if (m_placedComponents[i].group == target ||
			m_placedComponents[i].refLabel == target ||
			m_placedComponents[i].nameLabel == target)
			return i;
	}
	return -1;
}

void pcb_lite_scene::deleteComponent(int compIndex)
{
	if (compIndex < 0 || compIndex >= m_placedComponents.size())
		return;

	PlacedComponentData c = m_placedComponents.takeAt(compIndex);
	if (c.refLabel)
	{
		removeItem(c.refLabel);
		delete c.refLabel;
	}
	if (c.nameLabel)
	{
		removeItem(c.nameLabel);
		delete c.nameLabel;
	}
	if (c.group)
	{
		removeItem(c.group);
		delete c.group;
	}
}

void pcb_lite_scene::deleteSelectedComponents()
{
	for (int i = m_placedComponents.size() - 1; i >= 0; --i)
	{
		if (m_placedComponents[i].group && m_placedComponents[i].group->isSelected())
			deleteComponent(i);
	}
}

void pcb_lite_scene::rotateGroupInPlace(QGraphicsItemGroup* group, qreal deltaDegrees)
{
	if (!group)
		return;

	qreal newAngle = std::fmod(group->rotation() + deltaDegrees, 360.0);
	if (newAngle < 0.0)
		newAngle += 360.0;
	group->setRotation(newAngle);
}

void pcb_lite_scene::rotateComponent(int compIndex, qreal deltaDegrees)
{
	if (compIndex < 0 || compIndex >= m_placedComponents.size())
		return;

	rotateGroupInPlace(m_placedComponents[compIndex].group, deltaDegrees);
}

void pcb_lite_scene::rotateSelectedComponents(qreal deltaDegrees)
{
	for (int i = 0; i < m_placedComponents.size(); ++i)
	{
		if (m_placedComponents[i].group && m_placedComponents[i].group->isSelected())
			rotateComponent(i, deltaDegrees);
	}
}

void pcb_lite_scene::drawBackground(QPainter* painter, const QRectF& rect)
{
	if (s_printingScene)
		return;

	qreal left = rect.left();
	qreal right = rect.right();
	qreal top = rect.top();
	qreal bottom = rect.bottom();
	qreal gridSize = 10;

	painter->setPen(QPen(QColor(80, 80, 80), 1));

	qreal startX = std::floor(left / gridSize) * gridSize;
	for (qreal x = startX; x <= right; x += gridSize)
		painter->drawLine(QPointF(x, top), QPointF(x, bottom));

	qreal startY = std::floor(top / gridSize) * gridSize;
	for (qreal y = startY; y <= bottom; y += gridSize)
		painter->drawLine(QPointF(left, y), QPointF(right, y));
}

// Kutuyla seçim: sürükleme başlangıcı ve bayrağı
static QPointF s_boxStart;
static bool s_boxActive = false;

void pcb_lite_scene::mousePressEvent(QGraphicsSceneMouseEvent* event)
{
	s_boxActive = false;
	if (event->button() == Qt::RightButton)
	{
		if (m_isDrawingWire)
		{
			finishActiveWire();
			pcbLiteSchematicDrawingTool = PcbLiteSchematicDrawingTool::None;
			if (event->widget())
				event->widget()->setCursor(Qt::ArrowCursor);
			event->accept();
			return;
		}

		if (m_isPlacingComponent)
		{
			cancelPlacingComponent();
			if (event->widget())
				event->widget()->setCursor(Qt::ArrowCursor);
			event->accept();
			return;
		}

		QGraphicsItem* clickedItem = itemAt(event->scenePos(), QTransform());
		int wireIdx = findWireIndexByItem(clickedItem);

		if (wireIdx != -1)
		{
			QMenu menu;
			QAction* propsAction = menu.addAction("Wire Properties...");
			menu.addSeparator();
			QAction* deleteAction = menu.addAction("Delete Wire");

			QAction* chosen = menu.exec(event->screenPos());
			if (chosen == propsAction)
				openWirePropertiesDialog(wireIdx);
			else if (chosen == deleteAction)
				deleteWire(wireIdx);

			event->accept();
			return;
		}

		int compIdx = findComponentIndexByItem(clickedItem);
		if (compIdx != -1)
		{
			QMenu menu;
			QAction* rotateCWAction = menu.addAction("Rotate 90° CW (R)");
			QAction* rotateCCWAction = menu.addAction("Rotate 90° CCW");
			QAction* propsCompAction = menu.addAction("Component Properties...");
			menu.addSeparator();
			QAction* deleteCompAction = menu.addAction("Delete Component");

			QAction* chosen = menu.exec(event->screenPos());
			if (chosen == rotateCWAction)
				rotateComponent(compIdx, 90.0);
			else if (chosen == rotateCCWAction)
				rotateComponent(compIdx, -90.0);
			else if (chosen == propsCompAction)
				openComponentPropertiesDialog(compIdx);
			else if (chosen == deleteCompAction)
				deleteComponent(compIdx);

			event->accept();
			return;
		}

		panStartPoint = event->screenPos();
		return;
	}

	if (event->button() == Qt::LeftButton)
	{
		if (pcbLiteSchematicDrawingTool == PcbLiteSchematicDrawingTool::Wire)
		{
			QPointF snappedPos = snapToGrid(event->scenePos());

			if (!m_isDrawingWire)
			{
				m_isDrawingWire = true;
				m_committedPoints.clear();
				m_committedPoints.append(snappedPos);
				m_lastCornerPoint = snappedPos;

				QPainterPath path;
				path.moveTo(snappedPos);

				QPen wirePen(QColor("#00ff66"), 2, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin);
				m_activeWireItem = addPath(path, wirePen);
			}
			else
			{
				QPointF corner = calculateCornerPoint(m_lastCornerPoint, snappedPos);
				if (corner != m_lastCornerPoint)
					m_committedPoints.append(corner);
				if (snappedPos != corner)
					m_committedPoints.append(snappedPos);

				m_lastCornerPoint = snappedPos;

				if (m_activeWireItem)
					m_activeWireItem->setPath(buildPathFromPoints(m_committedPoints));

				// Pin'e tıklanınca wire biter (footprint route'undaki gibi); araç modu açık kalır
				const bool onPin = [this, &event]() {
					for (const PlacedComponentData& c : m_placedComponents)
					{
						if (!c.group)
							continue;
						for (QGraphicsItem* child : c.group->childItems())
						{
							if (child && child->data(0).toString() == "Pin" &&
								QLineF(event->scenePos(), child->sceneBoundingRect().center()).length() <= 12.0)
								return true;
						}
					}
					return false;
					}();
				if (onPin)
					finishActiveWire();
			}
			event->accept();
			return;
		}

		if (pcbLiteSchematicDrawingTool == PcbLiteSchematicDrawingTool::PlaceComponent && m_isPlacingComponent)
		{
			QPointF snappedPos = snapToGrid(event->scenePos());
			QString ref = nextReferenceForPrefix(m_pendingComponent.referencePrefix);

			QGraphicsSimpleTextItem* refLabel = nullptr;
			QGraphicsSimpleTextItem* nameLabel = nullptr;
			QGraphicsItemGroup* group = buildComponentGraphics(m_pendingComponent, m_pendingSymbolData, ref, false, &refLabel, &nameLabel);

			addItem(group);
			group->setPos(snappedPos);
			if (m_pendingRotation != 0.0)
				rotateGroupInPlace(group, m_pendingRotation);

			if (refLabel)
			{
				addItem(refLabel);
				refLabel->setPos(snappedPos + refLabel->pos());
			}
			if (nameLabel)
			{
				addItem(nameLabel);
				nameLabel->setPos(snappedPos + nameLabel->pos());
			}

			PlacedComponentData placed;
			placed.group = group;
			placed.refLabel = refLabel;
			placed.nameLabel = nameLabel;
			placed.componentId = m_pendingComponent.id;
			placed.componentType = m_pendingComponent.componentType;
			placed.name = m_pendingComponent.name;
			placed.reference = ref;
			m_placedComponents.append(placed);

			cancelPlacingComponent();
			if (event->widget())
				event->widget()->setCursor(Qt::ArrowCursor);
			event->accept();
			return;
		}

		QGraphicsItem* clickedItem = itemAt(event->scenePos(), QTransform());
		int wireIdx = findWireIndexByItem(clickedItem);
		if (wireIdx != -1)
		{
			// Köşe sürükleme yalnızca wire zaten seçiliyken; aksi halde kutu seçimi başlar
			int vIdx = (m_wires[wireIdx].item && m_wires[wireIdx].item->isSelected())
				? findVertexIndex(m_wires[wireIdx], event->scenePos()) : -1;
			if (vIdx != -1)
			{
				m_isReshapingWire = true;
				m_reshapeWireIndex = wireIdx;
				m_reshapePointIndex = vIdx;
				clearSelection();
				if (m_wires[wireIdx].item)
					m_wires[wireIdx].item->setSelected(true);
				event->accept();
				return;
			}
		}

		const bool isComponentLabel = (clickedItem && clickedItem->data(0).toString() == "ComponentLabel");
		int compIdx = isComponentLabel ? -1 : findComponentIndexByItem(clickedItem);
		if (compIdx != -1 && m_placedComponents[compIdx].group)
		{
			// Ctrl/Shift ile tıklama: seçime ekle ya da seçimden çıkar, taşımaya başlama
			if (event->modifiers() & (Qt::ControlModifier | Qt::ShiftModifier))
			{
				m_placedComponents[compIdx].group->setSelected(!m_placedComponents[compIdx].group->isSelected());
				event->accept();
				return;
			}

			m_isMovingComponent = true;
			m_movingComponentIndex = compIdx;
			m_lastComponentPos = m_placedComponents[compIdx].group->pos();
			m_componentDragStartScenePos = event->scenePos();

			if (!m_placedComponents[compIdx].group->isSelected())
			{
				clearSelection();
				m_placedComponents[compIdx].group->setSelected(true);
			}
			event->accept();
			return;
		}
	}

	s_boxStart = event->scenePos();
	s_boxActive = true;
	QGraphicsScene::mousePressEvent(event);
}

void pcb_lite_scene::mouseMoveEvent(QGraphicsSceneMouseEvent* event)
{
	if (event->buttons() & Qt::RightButton)
	{
		if (event->widget())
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
	}

	if (m_isReshapingWire && m_reshapeWireIndex >= 0 && m_reshapeWireIndex < m_wires.size())
	{
		WireData& w = m_wires[m_reshapeWireIndex];
		if (m_reshapePointIndex >= 0 && m_reshapePointIndex < w.points.size())
		{
			w.points[m_reshapePointIndex] = snapToGrid(event->scenePos());
			updateWireGeometry(w);
		}
	}

	if (m_isMovingComponent && m_movingComponentIndex >= 0 && m_movingComponentIndex < m_placedComponents.size())
	{
		PlacedComponentData& c = m_placedComponents[m_movingComponentIndex];
		if (c.group)
		{
			QPointF rawTarget = m_lastComponentPos + (event->scenePos() - m_componentDragStartScenePos);
			QPointF snappedPos = snapPointToGrid(rawTarget);
			QPointF delta = snappedPos - c.group->pos();

			if (!delta.isNull())
			{
				for (PlacedComponentData& other : m_placedComponents)
				{
					if (!other.group || !other.group->isSelected())
						continue;
					other.group->moveBy(delta.x(), delta.y());
					if (other.refLabel)
						other.refLabel->moveBy(delta.x(), delta.y());
					if (other.nameLabel)
						other.nameLabel->moveBy(delta.x(), delta.y());
				}
			}
		}

		mouseScenePoint = event->scenePos();
		emit mousePositionChanged(mouseScenePoint);
		event->accept();
		return;
	}

	if (m_isDrawingWire && m_activeWireItem && !m_committedPoints.isEmpty())
	{
		QPointF snappedPos = snapToGrid(event->scenePos());
		QPointF corner = calculateCornerPoint(m_lastCornerPoint, snappedPos);

		QList<QPointF> previewPoints = m_committedPoints;
		if (corner != m_lastCornerPoint)
			previewPoints.append(corner);
		if (snappedPos != corner)
			previewPoints.append(snappedPos);

		m_activeWireItem->setPath(buildPathFromPoints(previewPoints));
	}

	if (m_isPlacingComponent && m_previewComponentItem)
	{
		m_previewComponentItem->setPos(snapToGrid(event->scenePos()));
	}

	mouseScenePoint = event->scenePos();
	emit mousePositionChanged(mouseScenePoint);

	QGraphicsScene::mouseMoveEvent(event);
}

void pcb_lite_scene::mouseReleaseEvent(QGraphicsSceneMouseEvent* event)
{
	if (event->button() == Qt::RightButton && event->widget())
		event->widget()->unsetCursor();

	if (m_isReshapingWire)
	{
		m_isReshapingWire = false;
		m_reshapeWireIndex = -1;
		m_reshapePointIndex = -1;
		return;
	}

	if (m_isMovingComponent)
	{
		if (m_movingComponentIndex >= 0 && m_movingComponentIndex < m_placedComponents.size())
		{
			PlacedComponentData& c = m_placedComponents[m_movingComponentIndex];
			if (c.group)
			{
				QPointF snappedPos = snapPointToGrid(c.group->pos());
				QPointF delta = snappedPos - c.group->pos();
				c.group->setPos(snappedPos);
				if (!delta.isNull())
				{
					if (c.refLabel)
						c.refLabel->moveBy(delta.x(), delta.y());
					if (c.nameLabel)
						c.nameLabel->moveBy(delta.x(), delta.y());
				}
			}
		}

		m_isMovingComponent = false;
		m_movingComponentIndex = -1;
		event->accept();
		return;
	}

	QGraphicsScene::mouseReleaseEvent(event);

	// Kutu seçimi: kutunun tamamen içinde kalan komponent ve wire'ları seç
	if (s_boxActive && event->button() == Qt::LeftButton)
	{
		s_boxActive = false;
		const QRectF box = QRectF(s_boxStart, event->scenePos()).normalized();
		if (box.width() > 4.0 || box.height() > 4.0)
		{
			if (!(event->modifiers() & (Qt::ControlModifier | Qt::ShiftModifier)))
				clearSelection();
			// Kutunun içinde tamamen kalan her üst seviye öğe: komponent, komponent adı, wire, wire adı, yazı
			for (QGraphicsItem* it : items(box, Qt::ContainsItemBoundingRect))
			{
				if (it->parentItem() == nullptr && (it->flags() & QGraphicsItem::ItemIsSelectable))
					it->setSelected(true);
			}
			// Wire'lar kutunun kenarına değse bile seçilir (bir kısmı kutunun içindeyse yeterli)
			for (const WireData& w : m_wires)
			{
				if (w.item && box.intersects(w.item->sceneBoundingRect()))
					w.item->setSelected(true);
			}
		}
	}

	for (const PlacedComponentData& c : m_placedComponents)
	{
		if (c.refLabel && c.refLabel->isSelected())
			c.refLabel->setPos(snapPointToGrid(c.refLabel->pos()));
		if (c.nameLabel && c.nameLabel->isSelected())
			c.nameLabel->setPos(snapPointToGrid(c.nameLabel->pos()));
	}
}

void pcb_lite_scene::mouseDoubleClickEvent(QGraphicsSceneMouseEvent* event)
{
	if (event->button() == Qt::LeftButton && !m_isDrawingWire && !m_isPlacingComponent)
	{
		QGraphicsItem* clickedItem = itemAt(event->scenePos(), QTransform());
		int wireIdx = findWireIndexByItem(clickedItem);
		if (wireIdx != -1)
		{
			openWirePropertiesDialog(wireIdx);
			return;
		}

		int compIdx = findComponentIndexByItem(clickedItem);
		if (compIdx != -1)
		{
			openComponentPropertiesDialog(compIdx);
			return;
		}
	}

	QGraphicsScene::mouseDoubleClickEvent(event);
}

void pcb_lite_scene::wheelEvent(QGraphicsSceneWheelEvent* event)
{
	if (!event->widget())
		return;

	if (auto* view = qobject_cast<QGraphicsView*>(event->widget()->parentWidget()))
	{
		qreal deltaScale = 1.15;
		if (event->delta() > 0)
			view->scale(deltaScale, deltaScale);
		else
			view->scale(1.0 / deltaScale, 1.0 / deltaScale);

		event->accept();
		return;
	}
}

void pcb_lite_scene::keyPressEvent(QKeyEvent* event)
{
	if (event->key() == Qt::Key_R)
	{
		if (m_isPlacingComponent && m_previewComponentItem)
		{
			m_pendingRotation = std::fmod(m_pendingRotation + 90.0, 360.0);
			rotateGroupInPlace(m_previewComponentItem, 90.0);
		}
		else
		{
			rotateSelectedComponents(90.0);
		}
		return;
	}

	if (event->key() == Qt::Key_Escape)
	{
		cancelActiveWire();
		cancelPlacingComponent();
		return;
	}

	if (event->key() == Qt::Key_Delete || event->key() == Qt::Key_Backspace)
	{
		deleteSelectedWires();
		deleteSelectedComponents();
		return;
	}

	QGraphicsScene::keyPressEvent(event);
}

void pcb_lite_scene::setPcbLiteSchematicDrawingTool(PcbLiteSchematicDrawingTool tool)
{
	if (m_isDrawingWire && tool != PcbLiteSchematicDrawingTool::Wire)
		finishActiveWire();

	if (m_isPlacingComponent && tool != PcbLiteSchematicDrawingTool::PlaceComponent)
		cancelPlacingComponent();

	pcbLiteSchematicDrawingTool = tool;
}

QPointF pcb_lite_scene::snapPointToGrid(const QPointF& pos, qreal gridSize) const
{
	return QPointF(
		qRound(pos.x() / gridSize) * gridSize,
		qRound(pos.y() / gridSize) * gridSize
	);
}

pcb_lite::~pcb_lite()
{
}