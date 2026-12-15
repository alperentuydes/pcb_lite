#pragma once

#include <qstring.h>
#include <memory.h>
#include "Symbol.h"

class ComponentLibrary
{
public:
	QString id;
	QString name;
	QString referencePrefix;
	QString componentType;
	std::shared_ptr<const Symbol> symbol;
};

