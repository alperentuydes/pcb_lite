#include "pcb_lite.h"
#include "StepMeshGeometry.h"

#include <QApplication>
#include <QQmlEngine>
#include <QStyleFactory>

int main(int argc, char* argv[])
{
    QApplication app(argc, argv);

    app.setApplicationName("PcbLite");
    app.setStyle(QStyleFactory::create("Fusion"));

    qmlRegisterType<StepMeshGeometry>("pcb_lite", 1, 0, "StepMeshGeometry");

    pcb_lite window;
    window.setMinimumSize(600, 600);
    window.showMaximized();

    return app.exec();
}