#pragma once

#include <QString>
#include <QColor>
#include <QVector>

enum class LayerType
{
    TopCopper = 1,
    BottomCopper,
    TopSilkscreen,
    BottomSilkscreen,
    BoardOutline
};

struct LayerInfo
{
    int id;
    LayerType type;
    QString displayName;
    QColor color;
    bool isVisible = true;
};

// Projenin her yerinden varsayýlan katman listesini tek seferde çekmek için yardýmcý fonksiyon
inline QVector<LayerInfo> getDefaultLayers()
{
    return {
        { 1, LayerType::TopCopper,        "Top Copper",        QColor("#c83737"), true },
        { 2, LayerType::BottomCopper,     "Bottom Copper",     QColor("#3771c8"), true },
        { 3, LayerType::TopSilkscreen,    "Top Silkscreen",    QColor("#d4aa00"), true },
        { 4, LayerType::BottomSilkscreen, "Bottom Silkscreen", QColor("#00a896"), true },
        { 5, LayerType::BoardOutline,     "Board Outline",     QColor("#44aa00"), true }
    };
}