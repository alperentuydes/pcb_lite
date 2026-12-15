#pragma once

#include "Pin.h"
#include <qgraphicsitem.h>
#include <qcolor.h>

class PinGraphicsItem : QGraphicsItem
{

public:
	qreal innerStrokeRadius;
	qreal outerStrokeRadius;

	QColor innerStrokeColor;
	QColor outerStrokeColor;

	qreal innerWidth;
	qreal outerWidth;

	qreal innerHeight;
	qreal outerHeight;

private:

};

