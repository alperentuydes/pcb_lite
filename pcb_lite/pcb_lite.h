#pragma once

#include <QtWidgets/QMainWindow>
#include <QColor>
#include <QList>
#include <QMap>
#include <QTreeWidget>
#include <QGraphicsView>
#include <QGraphicsScene>
#include <QGraphicsPathItem>
#include <QGraphicsSimpleTextItem>
#include <QGraphicsItemGroup>
#include <QPointF>
#include <QLabel>
#include <QJsonArray>
#include "ui_pcb_lite.h"
#include "ComponentLibrary.h"
#include "PcbLiteSchematicDrawingState.h"

class pcb_lite : public QMainWindow
{
    Q_OBJECT

public:
    pcb_lite(QWidget* parent = nullptr);
    ~pcb_lite();

    QTabWidget* m_projectTabWidget = nullptr;

private:
    void reloadComponentsDock();

    Ui::pcb_liteClass ui;
    QList<ComponentLibrary> m_savedComponents;
    QTreeWidget* m_componentsTree = nullptr;
    QString projectNameGeneral;
    QString projectFilePathGeneral;
    QLabel* m_mousePositionLabel = nullptr;


    // Her bileşenin Schematic sekmesinde çizilen gerçek sembol verisi (id -> JSON şekil dizisi)
    QMap<QString, QJsonArray> m_schematicSymbols;

    void loadSchematicSymbols();
    void saveSchematicSymbols() const;
    QJsonArray serializeSchematicScene(QGraphicsScene* scene) const;

    void removeComponentByID(const QString& id);
    void createTab(const QString& projectNameGeneral, const QString& projectFilePathGeneral, QTabWidget* tabWidget);
    bool checkMiddleWidget();
};

// Her bir kabloyu, köşe noktalarını, rengini ve isim etiketini tutan yapı
struct WireData
{
    QGraphicsPathItem* item = nullptr;
    QGraphicsSimpleTextItem* label = nullptr;
    QList<QPointF> points;
    QString name;
    bool showName = true;
    int fontSize = 8;
    QColor color = QColor("#00ff66");
};

// Sahneye yerleştirilmiş her bir şematik bileşeni tutan yapı
struct PlacedComponentData
{
    QGraphicsItemGroup* group = nullptr;
    QGraphicsSimpleTextItem* refLabel = nullptr;
    QGraphicsSimpleTextItem* nameLabel = nullptr;
    QString componentId;
    QString componentType;
    QString name;
    QString reference; // Örn: R1, C2, D1
    bool showRef = true;
    bool showName = true;
    QString fontFamily = "Segoe UI";
    int fontSize = 8;
    bool fontBold = true;
    bool fontItalic = false;
    QColor refColor = QColor("#ffbd59");
    QColor nameColor = QColor("#88aac7");
};

class pcb_lite_scene : public QGraphicsScene
{
    Q_OBJECT

public:
    explicit pcb_lite_scene(QObject* parent = nullptr) : QGraphicsScene(parent) {}

    QPoint panStartPoint;
    QPointF mouseScenePoint;
    QPointF clickedStartPoint;
    PcbLiteSchematicDrawingTool pcbLiteSchematicDrawingTool = PcbLiteSchematicDrawingTool::None;
    const QList<PlacedComponentData>& placedComponents() const { return m_placedComponents; }
    const QList<WireData>& wires() const { return m_wires; }
    // Proje açma: kayıtlı komponent ve wire'ları sahneye geri yükler
    void restorePlacedComponent(const ComponentLibrary& comp, const QJsonArray& symbolData, const PlacedComponentData& saved, const QPointF& pos, qreal rotation);
    void restoreWire(const WireData& saved);

    void setPcbLiteSchematicDrawingTool(PcbLiteSchematicDrawingTool selectedTool);
    void startPlacingComponent(const ComponentLibrary& comp, const QJsonArray& symbolData = QJsonArray());

    bool m_isMovingComponent = false;
    int m_movingComponentIndex = -1;
    QPointF m_lastComponentPos;
    QPointF m_componentDragStartScenePos;

    QPointF snapPointToGrid(const QPointF& pos, qreal gridSize = 10.0) const;

signals:
    void mousePositionChanged(const QPointF& pos);

protected:
    void drawBackground(QPainter* painter, const QRectF& rect) override;
    void mousePressEvent(QGraphicsSceneMouseEvent* event) override;
    void mouseMoveEvent(QGraphicsSceneMouseEvent* event) override;
    void mouseReleaseEvent(QGraphicsSceneMouseEvent* event) override;
    void mouseDoubleClickEvent(QGraphicsSceneMouseEvent* event) override;
    void wheelEvent(QGraphicsSceneWheelEvent* event) override;
    void keyPressEvent(QKeyEvent* event) override;

private:
    // Aktif kablo çizim durumu
    bool m_isDrawingWire = false;
    QGraphicsPathItem* m_activeWireItem = nullptr;
    QPointF m_lastCornerPoint;
    QList<QPointF> m_committedPoints;

    // Kayıtlı kablolar
    QList<WireData> m_wires;

    // Köşe sürükleyerek yeniden şekillendirme (reshape) durumu
    bool m_isReshapingWire = false;
    int m_reshapeWireIndex = -1;
    int m_reshapePointIndex = -1;

    // Bileşen yerleştirme durumu
    bool m_isPlacingComponent = false;
    ComponentLibrary m_pendingComponent;
    QJsonArray m_pendingSymbolData;
    QGraphicsItemGroup* m_previewComponentItem = nullptr;
    qreal m_pendingRotation = 0.0;
    QList<PlacedComponentData> m_placedComponents;
    QMap<QString, int> m_refCounters;

    // Kablo yardımcı fonksiyonları
    QPointF snapToGrid(const QPointF& pos, qreal gridSize = 10.0) const;
    QPointF calculateCornerPoint(const QPointF& start, const QPointF& end) const;
    QPainterPath buildPathFromPoints(const QList<QPointF>& pts) const;
    int findWireIndexByItem(QGraphicsItem* item) const;
    int findVertexIndex(const WireData& wire, const QPointF& scenePos, qreal tolerance = 8.0) const;
    void updateWireGeometry(WireData& wire);
    void updateWireLabelPosition(WireData& wire);
    void applyWireStyle(WireData& wire);
    void openWirePropertiesDialog(int wireIndex);
    void deleteWire(int wireIndex);
    void deleteSelectedWires();
    void finishActiveWire();
    void cancelActiveWire();

    // Bileşen yardımcı fonksiyonları
    QGraphicsItemGroup* buildComponentGraphics(const ComponentLibrary& comp, const QJsonArray& symbolData, const QString& referenceText, bool isPreview, QGraphicsSimpleTextItem** outRefLabel = nullptr, QGraphicsSimpleTextItem** outNameLabel = nullptr);
    QString nextReferenceForPrefix(const QString& prefix);
    int findComponentIndexByItem(QGraphicsItem* item) const;
    void applyComponentLabelStyle(PlacedComponentData& comp);
    void openComponentPropertiesDialog(int compIndex);
    void cancelPlacingComponent();
    void deleteComponent(int compIndex);
    void deleteSelectedComponents();
    void rotateGroupInPlace(QGraphicsItemGroup* group, qreal deltaDegrees);
    void rotateComponent(int compIndex, qreal deltaDegrees);
    void rotateSelectedComponents(qreal deltaDegrees);
};