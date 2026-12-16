#pragma once
#include <QQuick3DGeometry>
#include <QString>
#include <QVector3D>

class StepMeshGeometry : public QQuick3DGeometry
{
    Q_OBJECT
        Q_PROPERTY(QString sourceFile READ sourceFile WRITE setSourceFile NOTIFY sourceFileChanged)

public:
    explicit StepMeshGeometry(QQuick3DObject* parent = nullptr);

    QString sourceFile() const { return m_sourceFile; }
    void setSourceFile(const QString& path);

signals:
    void sourceFileChanged();
    void loadError(const QString& message);

private:
    void loadStepFile(const QString& path);
    QString m_sourceFile;
};