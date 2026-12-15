#pragma once

#include <qstring.h>
#include <qpoint.h>


class Pin
{
	QString id;
	QString name;
	QString number;
	QPointF location;

	bool nameIsVisible;
	bool numberIsVisible;

	QPointF nameTextOffset;
	QPointF numberTextOffset;
};

