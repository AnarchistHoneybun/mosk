#pragma once

#include "layoutstore.h"
#include "theme.h"

// Runs `mosk edit` until its window closes.
int runEditor(LayoutStore *store, ThemeStore *themes, const QString &layoutId);
