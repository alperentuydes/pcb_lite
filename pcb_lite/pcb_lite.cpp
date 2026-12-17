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
#include <QCoreApplication>
#include <QDialog>
#include <QDir>
#include <QDockWidget>
#include <QFileDialog>
#include <QFileInfo>
#include <QFormLayout>
#include <QFrame>
#include <QGraphicsScene>
#include <QGraphicsView>
#include <QHBoxLayout>
#include <QHeaderView>
#include <QLabel>
#include <QLineEdit>
#include <QListWidget>
#include <QMap>
#include <QMenu>
#include <QPainterPath>
#include <QPushButton>
#include <QQuickItem>
#include <QToolButton>
#include <QTreeWidget>
#include <QUuid>
#include <QVBoxLayout>
#include <QStandardPaths>
#include <QStackedWidget>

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

	/*fileMenu->addAction("New Project");
	fileMenu->addAction("Open Project");
	fileMenu->addAction("Save Project");*/

	QAction* actionNewFile = fileMenu->addAction("New Project");


	QAction* createLibraryAction = componentsMenu->addAction("Create Library");

	connect(
		createLibraryAction,
		&QAction::triggered,
		this,
		[this]()
		{
			// Mevcut kayıtlı bileşenleri koruyarak üzerine ekleme/düzenleme yap
			QList<ComponentLibrary> workingComponents = m_savedComponents;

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

			// --- 4.2. Schematic Araç Çubuğu Bağlantıları ---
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

			// --- 4.3. Footprint Araç Çubuğu ve Pad Bağlantıları ---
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

			// --- 4.4. 3D Araç Çubuğu Bağlantıları ---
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

			// --- 4.5. Footprint Pedlerini 3D Sahneye Yansıtma ---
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

			// --- 4.6. Aktif Bileşeni Kaydetme (Save) ve İptal (Cancel) ---
			auto captureCurrentComponentState = [&](int index) {
				if (index < 0 || index >= workingComponents.size())
					return;

				ComponentLibrary& comp = workingComponents[index];

				// 1. Footprint pedlerini kaydet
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

				// 2. 3D modelleri al ve STEP dosyalarını kütüphane klasörüne kopyala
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

	m_componentsTree = new QTreeWidget(componentDockWidget);
	m_componentsTree->setColumnCount(2);
	m_componentsTree->setHeaderLabels(QStringList() << "Component" << "Prefix");
	m_componentsTree->header()->setSectionResizeMode(0, QHeaderView::Stretch);
	m_componentsTree->header()->setSectionResizeMode(1, QHeaderView::ResizeToContents);
	m_componentsTree->setAlternatingRowColors(true);
	m_componentsTree->setContextMenuPolicy(Qt::CustomContextMenu); // Sağ tık menüsü politikasını aktif eder. Connect içerisindeki için
	componentDockWidget->setWidget(m_componentsTree);

	connect(
		m_componentsTree,
		&QTreeWidget::customContextMenuRequested,
		this,
		[this](const QPoint& pos)
		{
			// Tıklanan koordinattaki öğeyi bul
			QTreeWidgetItem* clickedItem = m_componentsTree->itemAt(pos);

			// Boş bir yere veya üst kategori başlığına (parent == nullptr) tıklandıysa menü açma
			if (!clickedItem || clickedItem->parent() == nullptr)
				return;

			// Tıklanan bileşenin gizli ID'sini al (reloadComponentsDock'ta Qt::UserRole ile saklamıştık)
			QString componentId = clickedItem->data(0, Qt::UserRole).toString();

			QMenu contextMenu(this);
			QAction* placeAction = contextMenu.addAction("Place Component");
			QAction* editAction = contextMenu.addAction("Edit");
			contextMenu.addSeparator();
			QAction* deleteAction = contextMenu.addAction("Delete");

			// Menüyü farenin tam ucunda aç ve kullanıcının seçtiği aksiyonu bekle
			QAction* selectedAction = contextMenu.exec(m_componentsTree->viewport()->mapToGlobal(pos));

			if (selectedAction == deleteAction)
			{
				removeComponentByID(componentId);
			}
			else if (selectedAction == editAction)
			{
				// Düzenleme işlemi buraya gelecek
			}
		}
	);

	// Uygulama açıldığında mevcut components.json dosyasını yükle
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
				pathRowLayout->addWidget(newProjectFilePathLineEdit, 1); // Kalan tüm genişliği LineEdit alsın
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

				/*QWidget* projectPage = new QWidget(this);
				middleTabWidget->addTab(projectPage, "None");*/
			}
			else
				return;
		}
	);

	setCentralWidget(middleTabWidget);

#pragma endregion

}

void pcb_lite::reloadComponentsDock()
{
	if (!m_componentsTree)
		return;

	const QString libFilePath = QCoreApplication::applicationDirPath() + "/libraries/components.json";
	m_savedComponents = ComponentLibrary::loadLibraryFromFile(libFilePath);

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

			const QString libFilePath = QCoreApplication::applicationDirPath() + "/libraries/components.json";
			if (ComponentLibrary::saveLibraryToFile(m_savedComponents, libFilePath))
			{
				reloadComponentsDock();
			}
			return;
		}
	}
}

bool  pcb_lite::checkMiddleWidget()
{
	QTabWidget* middleTabWidget = qobject_cast<QTabWidget*>(centralWidget());

	if (!middleTabWidget)
	{
		return false;
	}

	if (middleTabWidget->count() == 0)
	{
		return true;
	}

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

	// Modlar arası geçiş yapacak QStackedWidget
	QStackedWidget* modeStack = new QStackedWidget(page);

	// -------------------------------------------------------------------------
	// 1. SCHEMATIC SAYFASI (Index 0)
	// -------------------------------------------------------------------------
	QWidget* schematicPage = new QWidget(modeStack);
	QVBoxLayout* schematicLayout = new QVBoxLayout(schematicPage);
	schematicLayout->setContentsMargins(0, 0, 0, 0);
	schematicLayout->setSpacing(0);

	QToolBar* schematicToolBar = new QToolBar(schematicPage);
	QAction* wireAction = schematicToolBar->addAction("Wire");
	QAction* addComponentAction = schematicToolBar->addAction("Add Component");

	pcb_lite_scene* schematicScene = new pcb_lite_scene(schematicPage);
	schematicScene->setSceneRect(-500, -500, 1000, 750);

	QGraphicsView* schematicView = new QGraphicsView(schematicScene, schematicPage);
	schematicView->setRenderHints(QPainter::Antialiasing | QPainter::TextAntialiasing | QPainter::SmoothPixmapTransform);
	schematicView->centerOn(0, 0);

	schematicLayout->addWidget(schematicToolBar);
	schematicLayout->addWidget(schematicView, 1);

	// -------------------------------------------------------------------------
	// 2. FOOTPRINT SAYFASI (Index 1)
	// -------------------------------------------------------------------------
	QWidget* footprintPage = new QWidget(modeStack);
	QVBoxLayout* footprintLayout = new QVBoxLayout(footprintPage);
	footprintLayout->setContentsMargins(0, 0, 0, 0);
	footprintLayout->setSpacing(0);

	QToolBar* footprintToolBar = new QToolBar(footprintPage);
	footprintToolBar->addAction("Line");
	footprintToolBar->addAction("Pad");

	FootprintScene* footprintScene = new FootprintScene(footprintPage);
	footprintScene->setSceneRect(-500, -500, 1000, 750);

	QGraphicsView* footprintView = new QGraphicsView(footprintScene, footprintPage);
	footprintView->setRenderHints(QPainter::Antialiasing | QPainter::TextAntialiasing | QPainter::SmoothPixmapTransform);
	footprintView->centerOn(0, 0);

	footprintLayout->addWidget(footprintToolBar);
	footprintLayout->addWidget(footprintView, 1);

	// -------------------------------------------------------------------------
	// 3. 3D SAYFASI (Index 2)
	// -------------------------------------------------------------------------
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

	// Sayfaları stack'e ekle
	modeStack->addWidget(schematicPage); // 0
	modeStack->addWidget(footprintPage); // 1
	modeStack->addWidget(threeDPage);    // 2

	// -------------------------------------------------------------------------
	// 4. ALT STATUS BAR VE MOD GEÇİŞ BUTONLARI
	// -------------------------------------------------------------------------
	QStatusBar* pageStatusBar = new QStatusBar(page);

	QButtonGroup* pageProjectTypeButtonGroup = new QButtonGroup(page);
	pageProjectTypeButtonGroup->setExclusive(true);

	QPushButton* pageSchematicButton = new QPushButton("Schematic", pageStatusBar);
	QPushButton* pageFootprintButton = new QPushButton("Footprint", pageStatusBar);
	QPushButton* page3DButton = new QPushButton("3D", pageStatusBar);

	// Aktif modun seçili kalması ve vurgulanması için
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

	// Butona tıklandığında ilgili sahneyi aç
	connect(pageProjectTypeButtonGroup, &QButtonGroup::idClicked, page, [modeStack](int id) {
		modeStack->setCurrentIndex(id);
	});

	// Ana sekme layout'una ekle
	pageLayout->addWidget(modeStack, 1);
	pageLayout->addWidget(pageStatusBar);

	// -------------------------------------------------------------------------
	// 5. SEKMEYİ EKLEME VE KAPATMA BUTONU
	// -------------------------------------------------------------------------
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

	tabWidget->setCurrentIndex(index);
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
	{
		painter->drawLine(QPointF(x, top), QPointF(x, bottom));
	}

	qreal startY = std::floor(top / gridSize) * gridSize;

	for (qreal y = startY; y <= bottom; y += gridSize)
	{
		painter->drawLine(QPointF(left, y), QPointF(right, y));
	}
}

pcb_lite::~pcb_lite()
{
}