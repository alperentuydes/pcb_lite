#pragma once

#include <QtWidgets/QMainWindow>
#include <QList>
#include <QTreeWidget>
#include <qgraphicsview.h>
#include <qgraphicsscene.h>
#include "ui_pcb_lite.h"
#include "ComponentLibrary.h"

class pcb_lite : public QMainWindow
{
    Q_OBJECT

public:
    pcb_lite(QWidget *parent = nullptr);
    ~pcb_lite();

    QTabWidget* m_projectTabWidget = nullptr;

private:
    void reloadComponentsDock();

    Ui::pcb_liteClass ui;
    QList<ComponentLibrary> m_savedComponents;
    QTreeWidget* m_componentsTree = nullptr;
    QString projectNameGeneral;
    QString projectFilePathGeneral;

    void removeComponentByID(const QString& id);
    void createTab(const QString& projectNameGeneral, const QString& projectFilePathGeneral, QTabWidget* tabWidget);
    bool checkMiddleWidget();


};

class pcb_lite_scene : public QGraphicsScene
{
public:
    explicit pcb_lite_scene(QObject* parent = nullptr) : QGraphicsScene(parent) {}

protected:
    void drawBackground(QPainter* painter, const QRectF& rect) override;
};