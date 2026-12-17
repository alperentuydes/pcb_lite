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
    obj["layerId"] = layerId;
    return obj;
}

FootprintPadData FootprintPadData::fromJson(const QJsonObject& obj)
{
    FootprintPadData p;
    p.x = obj["x"].toDouble();
    p.y = obj["y"].toDouble();
    p.width = obj["width"].toDouble();
    p.height = obj["height"].toDouble();
    p.rotation = obj["rotation"].toDouble();
    p.isRound = obj["isRound"].toBool();
    p.layerId = obj["layerId"].toInt(1);
    return p;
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
    m.type = obj["type"].toString();
    m.stepFilePath = obj["stepFilePath"].toString();
    m.position = QVector3D(
        static_cast<float>(obj["posX"].toDouble()),
        static_cast<float>(obj["posY"].toDouble(1.5)),
        static_cast<float>(obj["posZ"].toDouble())
    );
    m.scale = QVector3D(
        static_cast<float>(obj["scaleX"].toDouble(0.03)),
        static_cast<float>(obj["scaleY"].toDouble(0.03)),
        static_cast<float>(obj["scaleZ"].toDouble(0.03))
    );
    m.rotation = QVector3D(
        static_cast<float>(obj["rotX"].toDouble()),
        static_cast<float>(obj["rotY"].toDouble()),
        static_cast<float>(obj["rotZ"].toDouble())
    );
    m.color = obj["color"].toString("#ced4da");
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
    comp.id = obj["id"].toString();
    comp.name = obj["name"].toString();
    comp.referencePrefix = obj["referencePrefix"].toString();
    comp.componentType = obj["componentType"].toString();

    const QJsonArray padsArray = obj["footprintPads"].toArray();
    for (const QJsonValue& val : padsArray)
        comp.footprintPads.append(FootprintPadData::fromJson(val.toObject()));

    const QJsonArray modelsArray = obj["models3D"].toArray();
    for (const QJsonValue& val : modelsArray)
        comp.models3D.append(Model3DItemData::fromJson(val.toObject()));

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

    QJsonDocument doc = QJsonDocument::fromJson(file.readAll());
    file.close();

    if (!doc.isArray())
        return result;

    for (const QJsonValue& val : doc.array())
        result.append(ComponentLibrary::fromJson(val.toObject()));

    return result;
}

ComponentLibrary* getComponentByID(QList<ComponentLibrary>& components, const QString& id)
{

    if(id.isEmpty() || components.isEmpty())
		return nullptr;

        for(ComponentLibrary& comp : components)
        {
            if(comp.id == id)
                return &comp;
		}

    return nullptr;
}