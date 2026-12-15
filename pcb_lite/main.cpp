#include "pcb_lite.h"

#include <QApplication>
#include <QStyleFactory>

int main(int argc, char *argv[])
{
    QApplication app(argc, argv);

    app.setApplicationName("PcbLite");
    app.setStyle(QStyleFactory::create("Fusion"));

    pcb_lite window;
    window.setMinimumSize(600, 600);
    window.showMaximized();

    return app.exec();
}
