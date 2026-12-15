#pragma once

#include <QtWidgets/QMainWindow>
#include "ui_pcb_lite.h"

class pcb_lite : public QMainWindow
{
    Q_OBJECT

public:
    pcb_lite(QWidget *parent = nullptr);
    ~pcb_lite();

private:
    Ui::pcb_liteClass ui;

protected:
    //bool eventFilter(QObject* watched, QEvent* event) override;
    // protected → Sınıfın kendisinden ve türetilmiş sınıflardan erişilebilir.
    // eventFilter, Qt'nin QObject sınıfından gelen sanal (virtual) bir fonksiyondur.
    // QObject* watched → Hangi nesnenin olayını yakaladığımızı belirtir.
    // QEvent* event → QEvent* event (Örneğin kullanıcı X butonuna bastığında bir kapatma olayı meydana gelebilir.)

};

