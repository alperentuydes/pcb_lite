#include "StepMeshGeometry.h"
#include <QByteArray>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QUuid>
#include <algorithm>

// OpenCascade Baþlýklarý
#include <STEPControl_Reader.hxx>
#include <TopoDS_Shape.hxx>
#include <TopoDS_Face.hxx>
#include <TopExp_Explorer.hxx>
#include <TopoDS.hxx>
#include <BRepMesh_IncrementalMesh.hxx>
#include <BRep_Tool.hxx>
#include <Poly_Triangulation.hxx>
#include <TopLoc_Location.hxx>
#include <Bnd_Box.hxx>
#include <BRepBndLib.hxx>

StepMeshGeometry::StepMeshGeometry(QQuick3DObject* parent)
    : QQuick3DGeometry(parent)
{
}

void StepMeshGeometry::setSourceFile(const QString& path)
{
    if (m_sourceFile == path)
        return;

    m_sourceFile = path;
    emit sourceFileChanged();
    loadStepFile(path);
}

void StepMeshGeometry::loadStepFile(const QString& path)
{
    clear();

    if (path.isEmpty() || !QFileInfo::exists(path))
    {
        emit loadError("STEP dosyasi bulunamadi.");
        return;
    }

    QString tempStepPath = QDir::temp().filePath(
        QString("pcblite_%1.step").arg(QUuid::createUuid().toString(QUuid::WithoutBraces))
    );
    if (!QFile::copy(path, tempStepPath))
    {
        emit loadError("STEP dosyasi gecici dizine kopyalanamadi.");
        return;
    }

    STEPControl_Reader reader;
    IFSelect_ReturnStatus status = reader.ReadFile(tempStepPath.toUtf8().constData());
    QFile::remove(tempStepPath);

    if (status != IFSelect_RetDone)
    {
        emit loadError("STEP dosyasi okunamadi.");
        return;
    }

    reader.TransferRoots();
    TopoDS_Shape shape = reader.OneShape();
    if (shape.IsNull())
    {
        emit loadError("STEP icinde gecerli 3D geometri yok.");
        return;
    }

    // Sýnýr kutusunu (Bounding Box) hesapla (merkezleme ve ölçekleme için)
    Bnd_Box bbox;
    BRepBndLib::Add(shape, bbox);
    double xmin, ymin, zmin, xmax, ymax, zmax;
    bbox.Get(xmin, ymin, zmin, xmax, ymax, zmax);

    const float cx = static_cast<float>((xmin + xmax) * 0.5);
    const float cy = static_cast<float>((ymin + ymax) * 0.5);
    const float cz = static_cast<float>((zmin + zmax) * 0.5);

    const double maxDim = std::max({ xmax - xmin, ymax - ymin, zmax - zmin, 1e-5 });
    // Mevcut sahnedeki #Cube/#Cylinder (100 birim) ile uyumlu ölçek faktörü
    const float normScale = static_cast<float>(100.0 / maxDim);

    // Yüzeyleri üçgen aða dönüþtür (0.05 doðrusal sapma)
    BRepMesh_IncrementalMesh mesher(shape, 0.05);

    QByteArray vertexData;
    QVector3D minBounds(1e9f, 1e9f, 1e9f);
    QVector3D maxBounds(-1e9f, -1e9f, -1e9f);

    for (TopExp_Explorer exp(shape, TopAbs_FACE); exp.More(); exp.Next())
    {
        TopoDS_Face face = TopoDS::Face(exp.Current());
        TopLoc_Location loc;
        Handle(Poly_Triangulation) tri = BRep_Tool::Triangulation(face, loc);
        if (tri.IsNull())
            continue;

        const gp_Trsf trsf = loc.Transformation();
        const bool isReversed = (face.Orientation() == TopAbs_REVERSED);

        for (int i = 1; i <= tri->NbTriangles(); ++i)
        {
            int n1, n2, n3;
            tri->Triangle(i).Get(n1, n2, n3);
            if (isReversed)
                std::swap(n2, n3);

            gp_Pnt p1 = tri->Node(n1).Transformed(trsf);
            gp_Pnt p2 = tri->Node(n2).Transformed(trsf);
            gp_Pnt p3 = tri->Node(n3).Transformed(trsf);

            // CAD Z-yukarý koordinatýný Qt Quick 3D Y-yukarý sistemine çevir
            QVector3D v1((p1.X() - cx) * normScale, (p1.Z() - cz) * normScale, -(p1.Y() - cy) * normScale);
            QVector3D v2((p2.X() - cx) * normScale, (p2.Z() - cz) * normScale, -(p2.Y() - cy) * normScale);
            QVector3D v3((p3.X() - cx) * normScale, (p3.Z() - cz) * normScale, -(p3.Y() - cy) * normScale);

            QVector3D normal = QVector3D::crossProduct(v2 - v1, v3 - v1).normalized();

            for (const QVector3D& v : { v1, v2, v3 })
            {
                minBounds.setX(std::min(minBounds.x(), v.x()));
                minBounds.setY(std::min(minBounds.y(), v.y()));
                minBounds.setZ(std::min(minBounds.z(), v.z()));
                maxBounds.setX(std::max(maxBounds.x(), v.x()));
                maxBounds.setY(std::max(maxBounds.y(), v.y()));
                maxBounds.setZ(std::max(maxBounds.z(), v.z()));

                float vals[6] = { v.x(), v.y(), v.z(), normal.x(), normal.y(), normal.z() };
                vertexData.append(reinterpret_cast<const char*>(vals), sizeof(vals));
            }
        }
    }

    if (vertexData.isEmpty())
    {
        emit loadError("STEP modelinden ucgen ag olusturulamadi.");
        return;
    }

    setVertexData(vertexData);
    setStride(6 * sizeof(float));
    setBounds(minBounds, maxBounds);
    setPrimitiveType(QQuick3DGeometry::PrimitiveType::Triangles);
    addAttribute(QQuick3DGeometry::Attribute::PositionSemantic, 0, QQuick3DGeometry::Attribute::F32Type);
    addAttribute(QQuick3DGeometry::Attribute::NormalSemantic, 3 * sizeof(float), QQuick3DGeometry::Attribute::F32Type);
    update();
}