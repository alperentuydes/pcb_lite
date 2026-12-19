#include "ComponentLibrary.h"

#include <QFile>
#include <QFileInfo>
#include <QDir>
#include <QJsonDocument>
#include <QJsonArray>

QJsonObject FootprintPadData::toJson() const
{
	QJsonObject obj;
	obj["x"] = x;
	obj["y"] = y;
	obj["width"] = width;
	obj["height"] = height;
	obj["rotation"] = rotation;
	obj["isRound"] = isRound;

	const QString normalizedShape = shapeType.trimmed().isEmpty()
		? (isRound ? QStringLiteral("round") : QStringLiteral("rect"))
		: shapeType.trimmed();
	obj["shapeType"] = normalizedShape;

	obj["layerId"] = layerId;
	obj["strokeColor"] = strokeColor.isValid() ? strokeColor.name(QColor::HexArgb) : QStringLiteral("#ffbd59");
	obj["strokeWidth"] = strokeWidth;
	obj["strokeStyle"] = static_cast<int>(strokeStyle);
	return obj;
}

FootprintPadData FootprintPadData::fromJson(const QJsonObject& obj)
{
	FootprintPadData pad;
	pad.x = obj.value("x").toDouble();
	pad.y = obj.value("y").toDouble();
	pad.width = obj.value("width").toDouble();
	pad.height = obj.value("height").toDouble();
	pad.rotation = obj.value("rotation").toDouble();
	pad.isRound = obj.value("isRound").toBool(false);

	const QString rawShape = obj.value("shapeType").toString().trimmed();
	pad.shapeType = rawShape.isEmpty()
		? (pad.isRound ? QStringLiteral("round") : QStringLiteral("rect"))
		: rawShape;

	pad.layerId = obj.value("layerId").toInt(1);

	const QColor parsedColor(obj.value("strokeColor").toString("#ffbd59"));
	pad.strokeColor = parsedColor.isValid() ? parsedColor : QColor("#ffbd59");

	pad.strokeWidth = obj.value("strokeWidth").toDouble(1.0);
	pad.strokeStyle = static_cast<Qt::PenStyle>(obj.value("strokeStyle").toInt(Qt::SolidLine));
	return pad;
}

QJsonObject Model3DItemData::toJson() const
{
	QJsonObject obj;
	obj["type"] = type;
	obj["stepFilePath"] = stepFilePath;
	obj["posX"] = position.x();
	obj["posY"] = position.y();
	obj["posZ"] = position.z();
	obj["scaleX"] = scale.x();
	obj["scaleY"] = scale.y();
	obj["scaleZ"] = scale.z();
	obj["rotX"] = rotation.x();
	obj["rotY"] = rotation.y();
	obj["rotZ"] = rotation.z();
	obj["color"] = color;
	return obj;
}

Model3DItemData Model3DItemData::fromJson(const QJsonObject& obj)
{
	Model3DItemData m;
	m.type = obj.value("type").toString();
	m.stepFilePath = obj.value("stepFilePath").toString();
	m.position = QVector3D(
		static_cast<float>(obj.value("posX").toDouble(0.0)),
		static_cast<float>(obj.value("posY").toDouble(1.5)),
		static_cast<float>(obj.value("posZ").toDouble(0.0))
	);
	m.scale = QVector3D(
		static_cast<float>(obj.value("scaleX").toDouble(0.03)),
		static_cast<float>(obj.value("scaleY").toDouble(0.03)),
		static_cast<float>(obj.value("scaleZ").toDouble(0.03))
	);
	m.rotation = QVector3D(
		static_cast<float>(obj.value("rotX").toDouble(0.0)),
		static_cast<float>(obj.value("rotY").toDouble(0.0)),
		static_cast<float>(obj.value("rotZ").toDouble(0.0))
	);
	m.color = obj.value("color").toString("#ced4da");
	return m;
}

QJsonObject ComponentLibrary::toJson() const
{
	QJsonObject obj;
	obj["id"] = id;
	obj["name"] = name;
	obj["referencePrefix"] = referencePrefix;
	obj["componentType"] = componentType;

	QJsonArray padsArray;
	for (const FootprintPadData& pad : footprintPads)
		padsArray.append(pad.toJson());
	obj["footprintPads"] = padsArray;

	QJsonArray modelsArray;
	for (const Model3DItemData& m : models3D)
		modelsArray.append(m.toJson());
	obj["models3D"] = modelsArray;

	return obj;
}

ComponentLibrary ComponentLibrary::fromJson(const QJsonObject& obj)
{
	ComponentLibrary comp;
	comp.id = obj.value("id").toString();
	comp.name = obj.value("name").toString();
	comp.referencePrefix = obj.value("referencePrefix").toString();
	comp.componentType = obj.value("componentType").toString();

	const QJsonArray padsArray = obj.value("footprintPads").toArray();
	for (const QJsonValue& val : padsArray)
	{
		if (val.isObject())
			comp.footprintPads.append(FootprintPadData::fromJson(val.toObject()));
	}

	const QJsonArray modelsArray = obj.value("models3D").toArray();
	for (const QJsonValue& val : modelsArray)
	{
		if (val.isObject())
			comp.models3D.append(Model3DItemData::fromJson(val.toObject()));
	}

	return comp;
}

bool ComponentLibrary::saveLibraryToFile(const QList<ComponentLibrary>& components, const QString& filePath)
{
	QFileInfo info(filePath);
	QDir().mkpath(info.absolutePath());

	QJsonArray rootArray;
	for (const ComponentLibrary& comp : components)
		rootArray.append(comp.toJson());

	QFile file(filePath);
	if (!file.open(QIODevice::WriteOnly | QIODevice::Truncate))
		return false;

	file.write(QJsonDocument(rootArray).toJson(QJsonDocument::Indented));
	file.close();
	return true;
}

QList<ComponentLibrary> ComponentLibrary::loadLibraryFromFile(const QString& filePath)
{
	QList<ComponentLibrary> result;
	QFile file(filePath);
	if (!file.open(QIODevice::ReadOnly))
		return result;

	const QJsonDocument doc = QJsonDocument::fromJson(file.readAll());
	file.close();

	if (!doc.isArray())
		return result;

	const QJsonArray arr = doc.array();
	for (const QJsonValue& val : arr)
	{
		if (val.isObject())
			result.append(ComponentLibrary::fromJson(val.toObject()));
	}

	return result;
}

ComponentLibrary* ComponentLibrary::getComponentByID(QList<ComponentLibrary>& components, const QString& id)
{
	if (id.isEmpty() || components.isEmpty())
		return nullptr;

	for (ComponentLibrary& comp : components)
	{
		if (comp.id == id)
			return &comp;
	}

	return nullptr;
}