#pragma once

#include <QList>

#include <functional>

class QPainter;

/// One icon: its theme name and how it is drawn on a 50x50 canvas.
struct IconDef
{
    const char *name;
    std::function<void(QPainter &)> draw;
};

const QList<IconDef> &icons();
