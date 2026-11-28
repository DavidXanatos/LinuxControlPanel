#pragma once

#include <QColor>
#include <QPainter>
#include <QPainterPath>
#include <QPointF>
#include <QRectF>

//
// The building blocks the icons are drawn from, on a 50x50 canvas: flat
// shapes with a soft top-to-bottom gradient, a darker outline and a light
// drop shadow -- the Windows 10/11 look -- and the small round badges
// (plus, cross, check, ...) that Windows sets on a base picture's corner.
//
namespace Paint {

struct Tone
{
    QColor light, dark, line;
};

extern const Tone Blue, LightBlue, Green, Red, Yellow, Gold, FolderBack, FolderFront, Orange, Gray, Steel, Dark,
    Paper, Teal, Purple, Brown, Pink, Screen;

QPainterPath roundRect(const QRectF &r, qreal radius);
QPainterPath circle(const QPointF &c, qreal r);

/// \a path with a vertical gradient from tone.light to tone.dark, outlined.
void fill(QPainter &p, const QPainterPath &path, const Tone &tone, qreal pen = 1.0);
void fillFlat(QPainter &p, const QPainterPath &path, const QColor &color);
void shadow(QPainter &p, const QPainterPath &path, qreal dy = 1.4, int alpha = 50);
/// The light upper half that makes a shape look rounded.
void gloss(QPainter &p, const QPainterPath &path, qreal fraction = 0.5, int alpha = 110);
void line(QPainter &p, const QPointF &a, const QPointF &b, const QColor &color, qreal width);

// Bases.
void document(QPainter &p, const QRectF &r, bool lines = true);
void folder(QPainter &p, const QRectF &r, bool open = false);
/// The folder's front panel only (to draw something between back and front).
void folderBack(QPainter &p, const QRectF &r);
void folderFront(QPainter &p, const QRectF &r, bool open = false);
void monitor(QPainter &p, const QRectF &r, const Tone &screen = Screen);
void window(QPainter &p, const QRectF &r, const Tone &title = Blue);
void drive(QPainter &p, const QRectF &r);
void gear(QPainter &p, const QPointF &c, qreal outer, int teeth, const Tone &tone);
void person(QPainter &p, const QPointF &head, qreal size, const Tone &tone);
void shield(QPainter &p, const QRectF &r, const Tone &tone);
void padlock(QPainter &p, const QRectF &r, bool open);
void magnifier(QPainter &p, const QPointF &lens, qreal r);
void clockFace(QPainter &p, const QPointF &c, qreal r);
void calendar(QPainter &p, const QRectF &r);
void star(QPainter &p, const QPointF &c, qreal r, const Tone &tone);
void sparkle(QPainter &p, const QPointF &c, qreal r);
void disc(QPainter &p, const QPointF &c, qreal r);
void wifiArcs(QPainter &p, const QPointF &base, qreal size, int lit, const QColor &on, const QColor &off);
void arrowCircle(QPainter &p, const QPointF &c, qreal r, qreal angleDeg, const Tone &tone);
/// A thick arc with an arrowhead at its end; angles in degrees, Qt's sense.
void curvedArrow(QPainter &p, const QPointF &c, qreal r, qreal startDeg, qreal spanDeg, const QColor &color, qreal width);
void floppy(QPainter &p, const QRectF &r);
void pencil(QPainter &p, const QPointF &tip, qreal length, qreal angleDeg);
void plug(QPainter &p, const QRectF &r, bool socket);
void pcb(QPainter &p, const QRectF &r);
void speaker(QPainter &p, const QRectF &r, int waves);
void key(QPainter &p, const QPointF &ring, qreal size, qreal angleDeg);
void text(QPainter &p, const QRectF &r, const QString &s, const QColor &color, qreal px, bool bold = true);

// Badges in the lower right corner (center 37,37 by default).
enum class Badge { Plus, Minus, Cross, Check, Info, Warning, Error, Gear, Lock, Play, Arrow, Shield, Terminal, Pencil, Star };
void badge(QPainter &p, Badge b, const QPointF &c = QPointF(37.5, 37.5), qreal r = 10.5);

} // namespace Paint
