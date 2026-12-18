#include "pcb_lite.h"
#include "ComponentDraft.h"
#include "ComponentLibrary.h"
#include "FootprintDrawingState.h"
#include "FootprintScene.h"
#include "Layers.h"
#include "SchematicScene.h"
#include "PcbLiteSchematicDrawingState.h"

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
#include <QMap>
#include <QMenu>
#include <QPainterPath>
#include <QPolygonF>
#include <QPushButton>
#include <QQuickItem>
#include <QScrollBar>
#include <QSpinBox>
#include <QStackedWidget>
#include <QStandardPaths>
#include <QToolButton>
#include <QTreeWidget>
#include <QUuid>
#include <QVBoxLayout>
#include <cmath>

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

static QList<NetConnection> buildSchematicNetlist(
	const QList<PlacedComponentData>& components,
	const QList<WireData>& wires)
{
	QList<NetPinRef> allPins;
	for (const PlacedComponentData& c : components)
	{
		if (!c.group)
			continue;

		int fallbackIdx = 1;
		for (QGraphicsItem* child : c.group->childItems())
		{
			if (!child || child->data(0).toString() != "Pin")
				continue;

			NetPinRef ref;
			ref.reference = c.reference;
			ref.pinNumber = child->data(1).isValid() ? child->data(1).toInt() : fallbackIdx;
			ref.scenePos = child->sceneBoundingRect().center();
			allPins.append(ref);
			++fallbackIdx;
		}
	}

	// Basit birleşik-bulma (Disjoint Set) ile aynı wire üzerinde buluşan pinleri grupla
	QList<int> parent;
	parent.reserve(allPins.size());
	for (int i = 0; i < allPins.size(); ++i)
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
		int ra = findRoot(a);
		int rb = findRoot(b);
		if (ra != rb)
			parent[rb] = ra;
		};

	QMap<int, QString> rootNames;
	const qreal tol = 2.0;

	for (const WireData& w : wires)
	{
		if (w.points.size() < 2)
			continue;

		QList<int> touchedPins;
		for (int i = 0; i < allPins.size(); ++i)
		{
			for (const QPointF& wp : { w.points.first(), w.points.last() })
			{
				if (QLineF(allPins[i].scenePos, wp).length() <= tol)
				{
					touchedPins.append(i);
					break;
				}
			}
		}

		for (int k = 1; k < touchedPins.size(); ++k)
			unite(touchedPins[0], touchedPins[k]);

		if (!touchedPins.isEmpty() && !w.name.trimmed().isEmpty())
		{
			int r = findRoot(touchedPins[0]);
			rootNames[r] = w.name.trimmed();
		}
	}

	QMap<int, QList<NetPinRef>> groups;
	for (int i = 0; i < allPins.size(); ++i)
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

static void syncSchematicToFootprintScene(
	pcb_lite_scene* schematicScene,
	FootprintScene* footprintScene,
	const QList<ComponentLibrary>& library)
{
	if (!schematicScene || !footprintScene)
		return;

	footprintScene->clear();

	const QList<PlacedComponentData> placed = schematicScene->placedComponents();
	const QList<WireData> wires = schematicScene->wires();
	const QList<NetConnection> netlist = buildSchematicNetlist(placed, wires);

	// Her (ref, pinNumber) için net adı haritası
	QMap<QString, QString> pinToNet;
	for (const NetConnection& net : netlist)
	{
		for (const NetPinRef& p : net.pins)
		{
			pinToNet[QString("%1:%2").arg(p.reference).arg(p.pinNumber)] = net.netName;
		}
	}

	// Her net için footprint sahnesindeki pad merkezlerini tut
	QMap<QString, QList<QPointF>> netPadCenters;

	int col = 0;
	int row = 0;
	const qreal spacingX = 140.0;
	const qreal spacingY = 120.0;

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

		auto* group = new QGraphicsItemGroup();
		group->setFlag(QGraphicsItem::ItemIsMovable, true);
		group->setFlag(QGraphicsItem::ItemIsSelectable, true);
		group->setData(0, "FootprintComponent");
		group->setData(1, c.reference);

		const QPointF basePos(col * spacingX - 200.0, row * spacingY - 120.0);
		group->setPos(basePos);
		footprintScene->addItem(group);

		// Kayıtlı footprint pad'leri varsa onları kullan, yoksa varsayılan 2-pad çiz
		QList<FootprintPadData> pads;
		if (libComp && !libComp->footprintPads.isEmpty())
		{
			pads = libComp->footprintPads;
		}
		else
		{
			FootprintPadData p1;
			p1.x = -30.0; p1.y = 0.0; p1.width = 16.0; p1.height = 16.0; p1.isRound = false;
			FootprintPadData p2;
			p2.x = 30.0; p2.y = 0.0; p2.width = 16.0; p2.height = 16.0; p2.isRound = false;
			pads.append(p1);
			pads.append(p2);
		}

		// İpek ekran çerçevesi
		auto* silkRect = new QGraphicsRectItem(-42, -20, 84, 40, group);
		silkRect->setPen(QPen(QColor("#e3f2ff"), 1.2, Qt::SolidLine));

		int padNum = 1;
		for (const FootprintPadData& pd : pads)
		{
			QAbstractGraphicsShapeItem* padItem = nullptr;
			if (pd.isRound)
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

			padItem->setPen(QPen(QColor("#ffbd59"), 1.0));
			padItem->setBrush(QColor("#d9534f")); // TopCopper rengi
			padItem->setRotation(pd.rotation);

			const QString key = QString("%1:%2").arg(c.reference).arg(padNum);
			const QString netName = pinToNet.value(key);

			padItem->setData(0, "Pad");
			padItem->setData(1, padNum);
			padItem->setData(2, netName);

			if (!netName.isEmpty())
			{
				netPadCenters[netName].append(basePos + QPointF(pd.x, pd.y));
			}

			++padNum;
		}

		auto* refTxt = new QGraphicsSimpleTextItem(c.reference, group);
		refTxt->setBrush(QColor("#ffbd59"));
		QFont f("Segoe UI", 8);
		f.setBold(true);
		refTxt->setFont(f);
		refTxt->setPos(-refTxt->boundingRect().width() * 0.5, -36);

		++col;
		if (col >= 4)
		{
			col = 0;
			++row;
		}
	}

	// Aynı net'teki pad'ler arasına Ratsnest (kesikli kılavuz) çizgisi ekle
	QPen ratsnestPen(QColor("#ffd166"), 1.0, Qt::DashLine);
	for (auto it = netPadCenters.constBegin(); it != netPadCenters.constEnd(); ++it)
	{
		const QList<QPointF>& pts = it.value();
		for (int i = 1; i < pts.size(); ++i)
		{
			auto* line = footprintScene->addLine(QLineF(pts[i - 1], pts[i]), ratsnestPen);
			line->setData(0, "Ratsnest");
			line->setData(1, it.key());
			line->setZValue(-1);
		}
	}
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

	// Pasif Elemanlar
	addItem("builtin-resistor", "Resistor", "Resistor (Direnç)", "R");
	addItem("builtin-potentiometer", "Potentiometer", "Potentiometer (Potansiyometre)", "RV");
	addItem("builtin-capacitor", "Capacitor", "Capacitor (Kondansatör)", "C");
	addItem("builtin-inductor", "Inductor", "Inductor (Bobin)", "L");
	addItem("builtin-fuse", "Fuse", "Fuse (Sigorta)", "F");
	addItem("builtin-crystal", "Crystal / Oscillator", "Crystal (Kristal)", "Y");

	// Yarı İletkenler
	addItem("builtin-diode", "Diode", "Diode (Diyot)", "D");
	addItem("builtin-led", "LED", "LED", "D");
	addItem("builtin-zener", "Zener Diode", "Zener Diode (Zener Diyot)", "D");
	addItem("builtin-schottky", "Schottky Diode", "Schottky Diode", "D");
	addItem("builtin-bjt-npn", "Transistor (BJT)", "NPN Transistor (BJT)", "Q");
	addItem("builtin-mosfet-n", "MOSFET", "N-MOSFET", "Q");

	// Entegreler & Güç
	addItem("builtin-opamp", "Op-Amp", "Op-Amp", "U");
	addItem("builtin-mcu", "Microcontroller (MCU)", "MCU / IC", "U");
	addItem("builtin-vreg", "Voltage Regulator", "Voltage Regulator", "U");

	// Anahtar & Bağlantı
	addItem("builtin-switch", "Switch", "SPST Switch (Anahtar)", "SW");
	addItem("builtin-button", "Push Button", "Push Button (Buton)", "SW");
	addItem("builtin-connector-2p", "Pin Header", "Pin Header 1x2", "J");
	addItem("builtin-battery", "Battery / Holder", "Battery (Pil)", "BT");

	// Semboller
	addItem("builtin-gnd", "Other", "GND (Toprak)", "GND");
	addItem("builtin-vcc", "Other", "VCC (+5V / +3.3V)", "PWR");

	return list;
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
	QAction* createLibraryAction = componentsMenu->addAction("Create Library");

	connect(
		createLibraryAction,
		&QAction::triggered,
		this,
		[this]()
		{
			QList<ComponentLibrary> workingComponents = m_savedComponents;

			QDialog dialog(this);
			dialog.setWindowTitle("Create Library");
			dialog.setMinimumSize(800, 600);

			QFormLayout* formLayout = new QFormLayout();
			formLayout->setVerticalSpacing(10);

			QComboBox* componentTypeComboBox = new QComboBox();
			componentTypeComboBox->addItems({
				// Pasif Elemanlar
				"Resistor",
				"Potentiometer",
				"Capacitor",
				"Inductor",
				"Transformer",
				"Crystal / Oscillator",
				"Fuse",
				"Ferrite Bead",
				"Thermistor (NTC/PTC)",
				"Varistor (MOV)",

				// Yarı İletkenler & Aktif Elemanlar
				"Diode",
				"LED",
				"Zener Diode",
				"Schottky Diode",
				"Bridge Rectifier",
				"Transistor (BJT)",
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
				});

			QLineEdit* componentNameLineEdit = new QLineEdit();
			QLineEdit* componentReferencePrefixLineEdit = new QLineEdit();

			formLayout->addRow("Component Type", componentTypeComboBox);
			formLayout->addRow("Name", componentNameLineEdit);
			formLayout->addRow("Reference Prefix", componentReferencePrefixLineEdit);

			QLabel* errorMessage = new QLabel();

			QPushButton* clearButton = new QPushButton("Clear");
			clearButton->setFixedSize(100, 20);

			QPushButton* addButton = new QPushButton("Add");
			addButton->setFixedSize(100, 20);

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
			QAction* roundPadAction = padMenu->addAction("Round");
			QAction* rectangularPadAction = padMenu->addAction("Rectangular");
			QAction* octagonalPadAction = padMenu->addAction("Octagonal");
			QAction* roundedRectPadAction = padMenu->addAction("Rounded Rectangle");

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
				[componentNameLineEdit, componentReferencePrefixLineEdit, componentTypeComboBox, errorMessage, componentLibraryListWidget, &workingComponents]() {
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

						workingComponents.append(componentLibrary);
						componentLibraryListWidget->addItem(componentLibrary.name);
						componentLibraryListWidget->setCurrentRow(componentLibraryListWidget->count() - 1);
						errorMessage->setText("");
					}
				}
			);

			connect(
				componentLibraryListWidget,
				&QListWidget::itemSelectionChanged,
				&dialog,
				[componentLibraryListWidget, drawingTabWidget]() {
					drawingTabWidget->setEnabled(componentLibraryListWidget->currentItem() != nullptr);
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
				footprintScene->setFootprintDrawingTool(footprintDrawingTool::Pad);
				});

			connect(rectangularPadAction, &QAction::triggered, &dialog, [footprintScene, footprintPadButton]() {
				footprintPadButton->setText("Pad (Rectangular)");
				footprintScene->setPadShape(PadShape::Rectangular);
				footprintScene->setFootprintDrawingTool(footprintDrawingTool::Pad);
				});

			connect(octagonalPadAction, &QAction::triggered, &dialog, [footprintScene, footprintPadButton]() {
				footprintPadButton->setText("Pad (Octagonal)");
				footprintScene->setPadShape(PadShape::Octagonal);
				footprintScene->setFootprintDrawingTool(footprintDrawingTool::Pad);
				});

			connect(roundedRectPadAction, &QAction::triggered, &dialog, [footprintScene, footprintPadButton]() {
				footprintPadButton->setText("Pad (Rounded Rect)");
				footprintScene->setPadShape(PadShape::RoundedRectangle);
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
				[drawingTabWidget, threeDTab, footprintScene, threeDViewport]() {
					if (drawingTabWidget->currentWidget() != threeDTab)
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
				}
			);

			auto captureCurrentComponentState = [&](int index) {
				if (index < 0 || index >= workingComponents.size())
					return;

				ComponentLibrary& comp = workingComponents[index];

				m_schematicSymbols[comp.id] = serializeSchematicScene(schematicScene);

				comp.footprintPads.clear();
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

					FootprintPadData padData;
					padData.x = rect.center().x();
					padData.y = rect.center().y();
					padData.width = rect.width();
					padData.height = rect.height();
					padData.rotation = item->rotation();
					padData.isRound = item->data(1).isValid()
						? item->data(1).toBool()
						: (qAbs(rect.width() - rect.height()) < 0.01);

					comp.footprintPads.append(padData);
				}

				comp.models3D.clear();
				if (QQuickItem* rootObj = threeDViewport->rootObject())
				{
					QVariant returnedVal;
					QMetaObject::invokeMethod(rootObj, "exportModels", Q_RETURN_ARG(QVariant, returnedVal));
					const QVariantList modelsList = returnedVal.toList();

					QString modelsDir = QCoreApplication::applicationDirPath() + "/libraries/models";
					QDir().mkpath(modelsDir);

					for (const QVariant& v : modelsList)
					{
						QVariantMap m = v.toMap();
						Model3DItemData mData;
						mData.type = m["type"].toString();
						mData.position = QVector3D(m["posX"].toFloat(), m["posY"].toFloat(), m["posZ"].toFloat());
						mData.scale = QVector3D(m["scaleX"].toFloat(), m["scaleY"].toFloat(), m["scaleZ"].toFloat());
						mData.rotation = QVector3D(m["rotX"].toFloat(), m["rotY"].toFloat(), m["rotZ"].toFloat());
						mData.color = m["color"].toString();

						QString srcStep = m["stepFilePath"].toString();
						if (mData.type == "STEP" && !srcStep.isEmpty() && QFileInfo::exists(srcStep))
						{
							QFileInfo srcInfo(srcStep);
							QString destStep = modelsDir + "/" + srcInfo.fileName();
							if (QFileInfo(srcStep).absoluteFilePath() != QFileInfo(destStep).absoluteFilePath())
							{
								QFile::remove(destStep);
								QFile::copy(srcStep, destStep);
							}
							mData.stepFilePath = destStep;
						}

						comp.models3D.append(mData);
					}
				}
				};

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
			drawingTabWidget->setEnabled(componentLibraryListWidget->currentItem() != nullptr);

			dialog.setLayout(formLayout);
			dialog.exec();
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
		[this](const QPoint& pos)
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
				// Düzenleme işlemi buraya gelecek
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
			obj["type"] = "rect";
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
	schematicView->setRenderHints(QPainter::Antialiasing | QPainter::TextAntialiasing | QPainter::SmoothPixmapTransform);
	schematicView->setMouseTracking(true);
	schematicView->viewport()->setMouseTracking(true);
	schematicView->setFocusPolicy(Qt::StrongFocus);
	schematicView->setTransformationAnchor(QGraphicsView::AnchorUnderMouse);
	schematicView->centerOn(0, 0);

	// Sağ tık menüsünden (Place Component) aktif sekmenin sahnesine ve görünümüne erişim için
	page->setProperty("schematicScene", QVariant::fromValue<QObject*>(schematicScene));
	page->setProperty("schematicView", QVariant::fromValue<QObject*>(schematicView));
	page->setProperty("modeStack", QVariant::fromValue<QObject*>(modeStack));

	schematicLayout->addWidget(schematicToolBar);
	schematicLayout->addWidget(schematicView, 1);

	connect(
		selectAction,
		&QAction::triggered,
		page,
		[schematicScene, schematicView]()
		{
			schematicScene->setPcbLiteSchematicDrawingTool(PcbLiteSchematicDrawingTool::None);
			schematicView->viewport()->setCursor(Qt::ArrowCursor);
		}
	);

	connect(
		wireAction,
		&QAction::triggered,
		page,
		[schematicScene, schematicView]()
		{
			schematicScene->setPcbLiteSchematicDrawingTool(PcbLiteSchematicDrawingTool::Wire);
			schematicView->viewport()->setCursor(Qt::CrossCursor);
		}
	);

	connect(
		addComponentAction,
		&QAction::triggered,
		page,
		[this, schematicScene, schematicView]()
		{
			if (m_savedComponents.isEmpty())
				return;

			QDialog pickDialog(this);
			pickDialog.setWindowTitle("Add Component");
			pickDialog.setMinimumSize(360, 420);

			QVBoxLayout* layout = new QVBoxLayout(&pickDialog);
			QListWidget* list = new QListWidget(&pickDialog);

			for (const ComponentLibrary& comp : m_savedComponents)
			{
				QString label = QString("%1  [%2]  -  %3")
					.arg(comp.name, comp.referencePrefix, comp.componentType);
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
		}
	);

	QWidget* footprintPage = new QWidget(modeStack);
	QVBoxLayout* footprintLayout = new QVBoxLayout(footprintPage);
	footprintLayout->setContentsMargins(0, 0, 0, 0);
	footprintLayout->setSpacing(0);

	QToolBar* footprintToolBar = new QToolBar(footprintPage);
	QAction* syncFromSchematicAction = footprintToolBar->addAction("Sync from Schematic");
	footprintToolBar->addSeparator();
	footprintToolBar->addAction("Line");
	footprintToolBar->addAction("Pad");

	FootprintScene* footprintScene = new FootprintScene(footprintPage);
	footprintScene->setSceneRect(-500, -500, 1000, 750);

	QGraphicsView* footprintView = new QGraphicsView(footprintScene, footprintPage);
	footprintView->setRenderHints(QPainter::Antialiasing | QPainter::TextAntialiasing | QPainter::SmoothPixmapTransform);
	footprintView->centerOn(0, 0);

	footprintLayout->addWidget(footprintToolBar);
	footprintLayout->addWidget(footprintView, 1);

	connect(
		syncFromSchematicAction,
		&QAction::triggered,
		page,
		[this, schematicScene, footprintScene]()
		{
			syncSchematicToFootprintScene(schematicScene, footprintScene, m_savedComponents);
		}
	);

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

	modeStack->addWidget(schematicPage);
	modeStack->addWidget(footprintPage);
	modeStack->addWidget(threeDPage);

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

	connect(pageProjectTypeButtonGroup, &QButtonGroup::idClicked, page, [this, modeStack, schematicScene, footprintScene](int id) {
		modeStack->setCurrentIndex(id);
		if (id == 1)
		{
			syncSchematicToFootprintScene(schematicScene, footprintScene, m_savedComponents);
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
		int i = tabWidget->indexOf(page);
		if (i != -1) {
			tabWidget->removeTab(i);
			page->deleteLater();
		}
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
	// Önce yakındaki bir pin ucuna yapışmayı dene (wire tam pinin merkezine otursun)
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
		wire.label->setFlag(QGraphicsItem::ItemIsSelectable, false);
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

	// Özel çizilmiş sembol varsa onu yükle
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

			if (type == "line")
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

		// Özel sembolleri merkeze alıp grid'e hizala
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

	// Yerleşik bileşenler (Tam 10px grid hizalı, büyütülmüş ve Kare Pin noktalı)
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
		else if (comp.componentType == "Resistor")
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
		else if (comp.componentType == "Capacitor")
		{
			addLine(-50, 0, -8, 0);
			addLine(-8, -20, -8, 20);
			addLine(8, -20, 8, 20);
			addLine(8, 0, 50, 0);
			addPin(-50, 0);
			addPin(50, 0);
		}
		else if (comp.componentType == "Inductor")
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
		else if (comp.componentType == "Fuse")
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
		else if (comp.componentType == "Diode" || comp.componentType == "LED" || comp.componentType == "Zener Diode" || comp.componentType == "Schottky Diode")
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
			else if (comp.componentType == "LED")
			{
				addLine(4, -20, 16, -32);
				addLine(16, -32, 10, -32);
				addLine(16, -32, 16, -26);
				addLine(14, -14, 26, -26);
				addLine(26, -26, 20, -26);
				addLine(26, -26, 26, -20);
			}
		}
		else if (comp.componentType == "Transistor (BJT)")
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
		else if (comp.componentType == "Pin Header")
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

void pcb_lite_scene::mousePressEvent(QGraphicsSceneMouseEvent* event)
{
	if (event->button() == Qt::RightButton)
	{
		if (m_isDrawingWire)
		{
			finishActiveWire();
			return;
		}

		if (m_isPlacingComponent)
		{
			cancelPlacingComponent();
			if (event->widget())
				event->widget()->setCursor(Qt::ArrowCursor);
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
			}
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
			return;
		}

		QGraphicsItem* clickedItem = itemAt(event->scenePos(), QTransform());
		int wireIdx = findWireIndexByItem(clickedItem);
		if (wireIdx != -1)
		{
			int vIdx = findVertexIndex(m_wires[wireIdx], event->scenePos());
			if (vIdx != -1)
			{
				m_isReshapingWire = true;
				m_reshapeWireIndex = wireIdx;
				m_reshapePointIndex = vIdx;
				clearSelection();
				if (m_wires[wireIdx].item)
					m_wires[wireIdx].item->setSelected(true);
				return;
			}
		}
	}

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

	QGraphicsScene::mouseReleaseEvent(event);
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

pcb_lite::~pcb_lite()
{
}