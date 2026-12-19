#pragma once

#include <QString>
#include <QList>
#include <QVector3D>
#include <QColor>
#include <QJsonObject>
#include <memory>
#include "Symbol.h"

struct FootprintPadData
{
	double x = 0.0;
	double y = 0.0;
	double width = 0.0;
	double height = 0.0;
	double rotation = 0.0;
	bool isRound = false;
	QString shapeType = "rect"; // "rect", "round", "octagon", "roundedRect"
	int layerId = 1;
	QColor strokeColor = QColor("#ffbd59");
	qreal strokeWidth = 1.0;
	Qt::PenStyle strokeStyle = Qt::SolidLine;

	QJsonObject toJson() const;
	static FootprintPadData fromJson(const QJsonObject& obj);
};

struct Model3DItemData
{
	QString type;        // "STEP", "Cylinder", "Rectangle", "Cone", "Sphere"
	QString stepFilePath; // Kütüphane klasörüne kopyalanmýþ göreceli veya tam yol
	QVector3D position = QVector3D(0.0f, 1.5f, 0.0f);
	QVector3D scale = QVector3D(0.03f, 0.03f, 0.03f);
	QVector3D rotation = QVector3D(0.0f, 0.0f, 0.0f);
	QString color = "#ced4da";

	QJsonObject toJson() const;
	static Model3DItemData fromJson(const QJsonObject& obj);
};

class ComponentLibrary
{
public:
	QString id;
	QString name;
	QString referencePrefix;
	QString componentType;
	std::shared_ptr<const Symbol> symbol;

	QList<FootprintPadData> footprintPads;
	QList<Model3DItemData> models3D;

	QJsonObject toJson() const;
	static ComponentLibrary fromJson(const QJsonObject& obj);

	static bool saveLibraryToFile(const QList<ComponentLibrary>& components, const QString& filePath);
	static QList<ComponentLibrary> loadLibraryFromFile(const QString& filePath);

	static ComponentLibrary* getComponentByID(QList<ComponentLibrary>& components, const QString& id);
};