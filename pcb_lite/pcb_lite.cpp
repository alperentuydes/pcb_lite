#include "pcb_lite.h"
#include "ComponentDraft.h"
#include "ComponentLibrary.h"
#include "FootprintDrawingState.h"
#include "FootprintScene.h"
#include "Layers.h"
#include "SchematicScene.h"

#include <QQuickWidget>
#include <QButtonGroup>
#include <QCheckBox>
#include <QComboBox>
#include <QDialog>
#include <QDockWidget>
#include <QFileDialog>
#include <QFormLayout>
#include <QFrame>
#include <QGraphicsScene>
#include <QGraphicsView>
#include <QHBoxLayout>
#include <QLabel>
#include <QLineEdit>
#include <QListWidget>
#include <QMenu>
#include <QPushButton>
#include <QToolButton>
#include <QUuid>
#include <QVBoxLayout>
#include <QQuickItem>

pcb_lite::pcb_lite(QWidget* parent) : QMainWindow(parent)
{
	ui.setupUi(this);
	ui.mainToolBar->hide();

#pragma region Upper Menu

	QMenuBar* menu = menuBar();

	QMenu* fileMenu = menu->addMenu("File");
	QMenu* editMenu = menu->addMenu("Edit");
	QMenu* viewMenu = menu->addMenu("View");
	QMenu* settingsMenu = menu->addMenu("Settings");
	QMenu* componentsMenu = menu->addMenu("Components");
	QMenu* helpMenu = menu->addMenu("Help");

	fileMenu->addAction("New Project");
	fileMenu->addAction("Open Project");
	fileMenu->addAction("Save Project");

	QAction* createLibraryAction = componentsMenu->addAction("Create Library");

	connect(
		createLibraryAction,
		&QAction::triggered,
		this,
		[this]()
		{
			QList<ComponentLibrary> workingComponents;

			// =========================================================================
			// 1. DIALOG VE ÜST FORM ALANLARI
			// =========================================================================
			QDialog dialog(this);
			dialog.setWindowTitle("Create Library");
			dialog.setMinimumSize(800, 600);

			QFormLayout* formLayout = new QFormLayout();
			formLayout->setVerticalSpacing(10);

			QComboBox* componentTypeComboBox = new QComboBox();
			componentTypeComboBox->addItem("Resistor");
			componentTypeComboBox->addItem("Capacitor");
			componentTypeComboBox->addItem("Diode");

			QLineEdit* componentNameLineEdit = new QLineEdit();
			QLineEdit* componentReferencePrefixLineEdit = new QLineEdit();

			formLayout->addRow("Component Type", componentTypeComboBox);
			formLayout->addRow("Name", componentNameLineEdit);
			formLayout->addRow("Reference Prefix", componentReferencePrefixLineEdit);

			// Üst Form Butonları (Clear / Add) ve Hata Mesajı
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

			// =========================================================================
			// 2. ORTA ALAN: SOL LİSTE VE SAĞ ÇİZİM SEKMELERİ (TAB WIDGET)
			// =========================================================================
			QListWidget* componentLibraryListWidget = new QListWidget();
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

			// Pad Açılır Menü Butonu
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

			// Katman Paneli (Layers Overlay)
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

			// 3D Görüntüleme Alanı (QQuickWidget)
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

			// -------------------------------------------------------------------------
			// 2.4. SEKMELERİ VE LİSTEYİ ANA YERLEŞİME EKLEME
			// -------------------------------------------------------------------------
			drawingTabWidget->addTab(schematicTab, "Schematic");
			drawingTabWidget->addTab(footprintTab, "Footprint");
			drawingTabWidget->addTab(threeDTab, "3D");

			QHBoxLayout* drawingAndListingHorizontalBox = new QHBoxLayout();
			drawingAndListingHorizontalBox->setSpacing(10);
			drawingAndListingHorizontalBox->addWidget(componentLibraryListWidget, 1);
			drawingAndListingHorizontalBox->addWidget(drawingTabWidget, 4);

			formLayout->addRow(drawingAndListingHorizontalBox);

			// =========================================================================
			// 3. ALT ALAN: AUTO ALIGNMENT VE SAVE / CANCEL BUTONLARI
			// =========================================================================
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

			// =========================================================================
			// 4. SİNYAL / SLOT BAĞLANTILARI (CONNECTS)
			// =========================================================================

			// --- 4.1. Form ve Liste Kontrolleri ---
			connect(
				clearButton,
				&QPushButton::clicked,
				&dialog,
				[componentNameLineEdit, componentReferencePrefixLineEdit, componentTypeComboBox, errorMessage]() {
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

			// --- 4.2. Schematic Araç Çubuğu Bağlantıları ---
			connect(
				lineAction,
				&QAction::triggered,
				&dialog,
				[schematicScene, schematicView]() {
					schematicScene->SetDrawingTool(DrawingTool::Line);
					schematicView->viewport()->setCursor(Qt::CrossCursor);
				}
			);

			connect(
				rectangleAction,
				&QAction::triggered,
				&dialog,
				[schematicScene, schematicView]() {
					schematicScene->SetDrawingTool(DrawingTool::Square);
					schematicView->viewport()->setCursor(Qt::CrossCursor);
				}
			);

			connect(
				triangleAction,
				&QAction::triggered,
				&dialog,
				[schematicScene, schematicView]() {
					schematicScene->SetDrawingTool(DrawingTool::Triangle);
					schematicView->viewport()->setCursor(Qt::CrossCursor);
				}
			);

			connect(
				ellipsAction,
				&QAction::triggered,
				&dialog,
				[schematicScene, schematicView]() {
					schematicScene->SetDrawingTool(DrawingTool::Ellipse);
					schematicView->setCursor(Qt::CrossCursor);
				}
			);

			connect(
				curveAction,
				&QAction::triggered,
				&dialog,
				[schematicScene, schematicView]() {
					schematicScene->SetDrawingTool(DrawingTool::Curve);
					schematicView->viewport()->setCursor(Qt::CrossCursor);
				}
			);

			connect(
				pinAction,
				&QAction::triggered,
				&dialog,
				[schematicScene, schematicView]() {
					schematicView->viewport()->setCursor(Qt::CrossCursor);
					schematicScene->SetDrawingTool(DrawingTool::Pin);
					schematicView->setMouseTracking(true);
				}
			);

			connect(
				textAction,
				&QAction::triggered,
				&dialog,
				[schematicScene, schematicView]() {
					schematicScene->SetDrawingTool(DrawingTool::Text);
					schematicView->viewport()->setCursor(Qt::IBeamCursor);
				}
			);

			connect(
				mouseAction,
				&QAction::triggered,
				&dialog,
				[schematicScene, schematicView]() {
					schematicScene->SetDrawingTool(DrawingTool::None);
					schematicView->viewport()->setCursor(Qt::ArrowCursor);
				}
			);

			connect(
				removeAction,
				&QAction::triggered,
				&dialog,
				[schematicScene, schematicView]() {
					schematicScene->SetDrawingTool(DrawingTool::Delete);
					schematicView->viewport()->setCursor(Qt::ForbiddenCursor);
				}
			);

			// --- 4.3. Footprint Araç Çubuğu ve Pad Bağlantıları ---
			connect(
				footprintLineAction,
				&QAction::triggered,
				&dialog,
				[footprintView, footprintScene]() {
					footprintScene->setFootprintDrawingTool(footprintDrawingTool::Line);
				}
			);

			connect(
				footprintRectangleAction,
				&QAction::triggered,
				&dialog,
				[footprintView, footprintScene]() {
					footprintScene->setFootprintDrawingTool(footprintDrawingTool::Rectangle);
				}
			);

			connect(
				footprintEllipsAction,
				&QAction::triggered,
				&dialog,
				[footprintScene, footprintView]() {
					footprintScene->setFootprintDrawingTool(footprintDrawingTool::Ellipse);
				}
			);

			connect(
				footprintMouseAction,
				&QAction::triggered,
				&dialog,
				[footprintScene, footprintView]() {
					footprintScene->setFootprintDrawingTool(footprintDrawingTool::None);
				}
			);

			connect(
				roundPadAction,
				&QAction::triggered,
				&dialog,
				[footprintScene, footprintPadButton]() {
					footprintPadButton->setText("Pad (Round)");
					footprintScene->setPadShape(PadShape::Round);
					footprintScene->setFootprintDrawingTool(footprintDrawingTool::Pad);
				}
			);

			connect(
				rectangularPadAction,
				&QAction::triggered,
				&dialog,
				[footprintScene, footprintPadButton]() {
					footprintPadButton->setText("Pad (Rectangular)");
					footprintScene->setPadShape(PadShape::Rectangular);
					footprintScene->setFootprintDrawingTool(footprintDrawingTool::Pad);
				}
			);

			connect(
				octagonalPadAction,
				&QAction::triggered,
				&dialog,
				[footprintScene, footprintPadButton]() {
					footprintPadButton->setText("Pad (Octagonal)");
					footprintScene->setPadShape(PadShape::Octagonal);
					footprintScene->setFootprintDrawingTool(footprintDrawingTool::Pad);
				}
			);

			connect(
				roundedRectPadAction,
				&QAction::triggered,
				&dialog,
				[footprintScene, footprintPadButton]() {
					footprintPadButton->setText("Pad (Rounded Rect)");
					footprintScene->setPadShape(PadShape::RoundedRectangle);
					footprintScene->setFootprintDrawingTool(footprintDrawingTool::Pad);
				}
			);

			// --- 4.4. 3D Araç Çubuğu Bağlantıları ---
			auto add3DShapeToScene = [threeDViewport](const QString& shapeType) {
				if (QQuickItem* rootObj = threeDViewport->rootObject())
				{
					QMetaObject::invokeMethod(
						rootObj,
						"addShape",
						Q_ARG(QVariant, shapeType)
					);
				}
				};

			connect(
				threeDTabCylinderAction,
				&QAction::triggered,
				&dialog,
				[add3DShapeToScene]() {
					add3DShapeToScene("Cylinder");
				}
			);

			connect(
				threeDTabRectangleAction,
				&QAction::triggered,
				&dialog,
				[add3DShapeToScene]() {
					add3DShapeToScene("Rectangle");
				}
			);

			connect(
				threeDTabSphereAction,
				&QAction::triggered,
				&dialog,
				[add3DShapeToScene]() {
					add3DShapeToScene("Sphere");
				}
			);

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
							QMetaObject::invokeMethod(
								rootObj,
								"addStepModel",
								Q_ARG(QVariant, filePath)
							);
						}
					}
				}
			);

			// =========================================================================
			// 5. BAŞLANGIÇ DURUMLARI VE DIALOG ÇALIŞTIRMA
			// =========================================================================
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

	QWidget* componentWidget = new QWidget(componentDockWidget);

#pragma endregion
}

pcb_lite::~pcb_lite()
{
}