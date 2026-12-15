#pragma once

#include <QString>
#include <QList>

#include "Pin.h"
#include "GraphicElement.h"

class Symbol
{
private:
	QString id;
	QString name;
	QList<Pin> pins;
	QList<GraphicElement> graphics;
};

