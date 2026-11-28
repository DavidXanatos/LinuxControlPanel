#include "Icons.h"

#include "Paint.h"

#include <QtMath>

using namespace Paint;

namespace {

// ------------------------------------------------------------ composites

void docWith(QPainter &p, Badge b)
{
    document(p, QRectF(8, 3, 30, 40));
    badge(p, b);
}

void folderWith(QPainter &p, Badge b)
{
    folder(p, QRectF(3, 7, 40, 33));
    badge(p, b);
}

/// A document with a coloured tag across its lower half: "{ }", "</>", ...
void typedDoc(QPainter &p, const QString &tag, const Tone &tone)
{
    document(p, QRectF(9, 3, 30, 42));
    QPainterPath t = roundRect(QRectF(4, 25, 30, 14), 2.5);
    shadow(p, t);
    fill(p, t, tone);
    text(p, QRectF(4, 25, 30, 14), tag, Qt::white, tag.size() > 2 ? 8.5 : 10);
}

void sliderPanel(QPainter &p, const QRectF &r)
{
    // Three faders, each with its knob at a different height.
    const Tone tones[3] = {Blue, Green, Orange};
    const qreal pos[3] = {0.35, 0.65, 0.45};
    for (int i = 0; i < 3; ++i) {
        const qreal x = r.left() + r.width() * (0.2 + 0.3 * i);
        line(p, QPointF(x, r.top() + 2), QPointF(x, r.bottom() - 2), Dark.light, 2.6);
        line(p, QPointF(x, r.top() + 2), QPointF(x, r.bottom() - 2), Gray.dark, 1.2);
        QPainterPath k = roundRect(QRectF(x - 4.2, r.top() + r.height() * pos[i] - 2.6, 8.4, 5.2), 1.4);
        shadow(p, k, 1.0);
        fill(p, k, tones[i], 0.8);
        gloss(p, k, 0.5, 120);
    }
}

void globe(QPainter &p, const QPointF &c, qreal r)
{
    QPainterPath g = circle(c, r);
    shadow(p, g);
    fill(p, g, Blue);
    // Land in green, kept inside the globe.
    p.save();
    p.setClipPath(g);
    QPainterPath land;
    land.moveTo(c + QPointF(-r * 0.9, -r * 0.2));
    land.cubicTo(c + QPointF(-r * 0.5, -r * 0.8), c + QPointF(-r * 0.05, -r * 0.55), c + QPointF(-r * 0.15, -r * 0.1));
    land.cubicTo(c + QPointF(-r * 0.25, r * 0.3), c + QPointF(-r * 0.05, r * 0.6), c + QPointF(-r * 0.35, r * 0.95));
    land.lineTo(c + QPointF(-r, r));
    land.closeSubpath();
    QPainterPath land2;
    land2.moveTo(c + QPointF(r * 0.15, -r * 0.75));
    land2.cubicTo(c + QPointF(r * 0.7, -r * 0.7), c + QPointF(r * 0.95, -r * 0.2), c + QPointF(r * 0.55, r * 0.05));
    land2.cubicTo(c + QPointF(r * 0.35, r * 0.2), c + QPointF(r * 0.6, r * 0.55), c + QPointF(r * 0.3, r * 0.6));
    land2.cubicTo(c + QPointF(r * 0.05, r * 0.3), c + QPointF(r * 0.2, -r * 0.3), c + QPointF(r * 0.15, -r * 0.75));
    fill(p, land.united(land2), Green, 0.6);
    p.restore();
    gloss(p, g, 0.55, 120);
    p.save();
    p.setBrush(Qt::NoBrush);
    p.setPen(QPen(QColor(255, 255, 255, 90), 0.8));
    p.drawEllipse(c, r * 0.45, r);
    p.drawLine(c + QPointF(-r, 0), c + QPointF(r, 0));
    p.restore();
}

void wiredMonitor(QPainter &p, bool grey)
{
    monitor(p, QRectF(3, 4, 34, 30), grey ? Gray : Screen);
    // The cable from the stand to the plug at the lower right.
    QPainterPath cable;
    cable.moveTo(20, 34);
    cable.cubicTo(20, 44, 30, 44, 36, 40);
    p.save();
    p.setBrush(Qt::NoBrush);
    p.setPen(QPen(Dark.dark, 2.4, Qt::SolidLine, Qt::RoundCap));
    p.drawPath(cable);
    p.restore();
    plug(p, QRectF(35, 33, 12, 12), false);
}

void wifiIcon(QPainter &p, int lit)
{
    wifiArcs(p, QPointF(25, 40), 36, lit, Blue.dark, QColor(0xb9, 0xc3, 0xcd));
}

void user(QPainter &p, const Tone &t)
{
    person(p, QPointF(25, 14), 38, t);
}

void users(QPainter &p)
{
    person(p, QPointF(32, 12), 30, Teal);
    person(p, QPointF(19, 16), 34, Blue);
}

void house(QPainter &p)
{
    QPainterPath walls;
    walls.addRect(QRectF(10, 22, 30, 22));
    shadow(p, walls);
    fill(p, walls, Paper);
    QPainterPath roof;
    roof.moveTo(25, 5);
    roof.lineTo(46, 24);
    roof.lineTo(4, 24);
    roof.closeSubpath();
    shadow(p, roof);
    fill(p, roof, Red);
    gloss(p, roof, 0.5, 90);
    QPainterPath door = roundRect(QRectF(20, 30, 10, 14), 1);
    fill(p, door, Brown, 0.8);
    QPainterPath win = roundRect(QRectF(32, 27, 6, 6), 0.8);
    fill(p, win, LightBlue, 0.8);
}

void calendarClock(QPainter &p)
{
    calendar(p, QRectF(3, 7, 32, 32));
    clockFace(p, QPointF(33, 32), 14);
}

void tiles(QPainter &p)
{
    const Tone ts[4] = {Blue, Green, Orange, Purple};
    for (int i = 0; i < 4; ++i) {
        QPainterPath t = roundRect(QRectF(6 + (i % 2) * 20, 6 + (i / 2) * 20, 18, 18), 3);
        shadow(p, t);
        fill(p, t, ts[i]);
        gloss(p, t, 0.5, 100);
    }
}

void cylinder(QPainter &p, const QRectF &r)
{
    const qreal eh = r.height() * 0.22;
    QPainterPath body;
    body.moveTo(r.left(), r.top() + eh / 2);
    body.lineTo(r.left(), r.bottom() - eh / 2);
    body.arcTo(QRectF(r.left(), r.bottom() - eh, r.width(), eh), 180, 180);
    body.lineTo(r.right(), r.top() + eh / 2);
    body.closeSubpath();
    shadow(p, body);
    fill(p, body, Blue);
    gloss(p, body, 0.4, 60);
    for (qreal y : {r.top() + r.height() * 0.42, r.top() + r.height() * 0.68}) {
        QPainterPath band;
        band.arcMoveTo(QRectF(r.left(), y - eh / 2, r.width(), eh), 180);
        band.arcTo(QRectF(r.left(), y - eh / 2, r.width(), eh), 180, 180);
        p.save();
        p.setBrush(Qt::NoBrush);
        p.setPen(QPen(QColor(255, 255, 255, 120), 1.2));
        p.drawPath(band);
        p.restore();
    }
    QPainterPath top;
    top.addEllipse(QRectF(r.left(), r.top(), r.width(), eh));
    fill(p, top, LightBlue, 1.0);
}

void funnel(QPainter &p)
{
    QPainterPath f;
    f.moveTo(5, 8);
    f.lineTo(45, 8);
    f.lineTo(29, 26);
    f.lineTo(29, 42);
    f.lineTo(21, 46);
    f.lineTo(21, 26);
    f.closeSubpath();
    shadow(p, f);
    fill(p, f, Blue);
    gloss(p, f, 0.4, 110);
    QPainterPath rim;
    rim.addEllipse(QRectF(5, 5, 40, 6));
    fill(p, rim, LightBlue, 1);
}

void box(QPainter &p)
{
    // A cardboard box, the lid's flaps open a little.
    QPainterPath front;
    front.moveTo(5, 18);
    front.lineTo(25, 25);
    front.lineTo(25, 46);
    front.lineTo(5, 39);
    front.closeSubpath();
    QPainterPath side;
    side.moveTo(25, 25);
    side.lineTo(45, 18);
    side.lineTo(45, 39);
    side.lineTo(25, 46);
    side.closeSubpath();
    QPainterPath top;
    top.moveTo(5, 18);
    top.lineTo(25, 11);
    top.lineTo(45, 18);
    top.lineTo(25, 25);
    top.closeSubpath();
    shadow(p, front.united(side));
    fill(p, front, Brown);
    fill(p, side, Tone{Brown.dark, Brown.dark.darker(115), Brown.line});
    fill(p, top, Tone{Brown.light.lighter(108), Brown.light, Brown.line});
    // Tape across the lid and down the front.
    line(p, QPointF(15, 14.5), QPointF(35, 21.5), QColor(0xe9, 0xd9, 0xb5), 3.2);
    line(p, QPointF(15, 21.5), QPointF(15, 42.5), QColor(0xe9, 0xd9, 0xb5, 200), 3.0);
}

void wand(QPainter &p)
{
    line(p, QPointF(9, 43), QPointF(32, 20), Dark.line, 5.2);
    line(p, QPointF(9, 43), QPointF(32, 20), Dark.light, 3.4);
    line(p, QPointF(28, 24), QPointF(33, 19), Qt::white, 3.4);
    sparkle(p, QPointF(37, 13), 8);
    sparkle(p, QPointF(22, 9), 4.5);
    sparkle(p, QPointF(42, 29), 4);
}

void clipboard(QPainter &p, const QRectF &r)
{
    QPainterPath board = roundRect(r, 2.5);
    shadow(p, board);
    fill(p, board, Brown);
    QPainterPath sheet;
    sheet.addRect(r.adjusted(3.5, 6, -3.5, -3));
    fill(p, sheet, Paper, 0.6);
    QPainterPath clip = roundRect(QRectF(r.center().x() - r.width() * 0.22, r.top() - 2, r.width() * 0.44, 7), 2);
    fill(p, clip, Steel);
}

void scissors(QPainter &p)
{
    // Blades crossing at the pivot, handles below.
    p.save();
    QPainterPath blade1;
    blade1.moveTo(14, 4);
    blade1.cubicTo(18, 4, 26, 18, 28, 28);
    blade1.lineTo(24, 30);
    blade1.cubicTo(20, 22, 13, 10, 14, 4);
    QPainterPath blade2;
    blade2.moveTo(36, 4);
    blade2.cubicTo(37, 10, 30, 22, 26, 30);
    blade2.lineTo(22, 28);
    blade2.cubicTo(24, 18, 32, 4, 36, 4);
    fill(p, blade1, Gray);
    fill(p, blade2, Gray);
    fillFlat(p, circle(QPointF(25, 27), 1.8), Steel.line);
    for (const QPointF &c : {QPointF(16, 39), QPointF(34, 39)}) {
        QPainterPath ring = circle(c, 8).subtracted(circle(c, 4.6));
        shadow(p, ring);
        fill(p, ring, Red);
        gloss(p, ring, 0.5, 100);
    }
    p.restore();
}

void eraser(QPainter &p)
{
    p.save();
    p.translate(25, 26);
    p.rotate(-35);
    QPainterPath a = roundRect(QRectF(-18, -8, 18, 16), 2);
    QPainterPath b = roundRect(QRectF(-1, -8, 19, 16), 2);
    shadow(p, a.united(b));
    fill(p, b, Blue);
    fill(p, a, Pink);
    gloss(p, a.united(b), 0.45, 110);
    p.restore();
    line(p, QPointF(8, 45), QPointF(30, 45), Gray.line, 1.6);
    line(p, QPointF(33, 45), QPointF(38, 45), Gray.line, 1.6);
}

void printer(QPainter &p)
{
    QPainterPath paper;
    paper.addRect(QRectF(14, 4, 22, 16));
    fill(p, paper, Paper, 0.8);
    QPainterPath body = roundRect(QRectF(4, 16, 42, 20), 3);
    shadow(p, body);
    fill(p, body, Gray);
    gloss(p, body, 0.5, 120);
    QPainterPath tray = roundRect(QRectF(10, 30, 30, 15), 1);
    fill(p, tray, Paper, 0.8);
    for (int i = 0; i < 3; ++i)
        line(p, QPointF(14, 35 + i * 3), QPointF(36 - (i == 2 ? 8 : 0), 35 + i * 3), QColor(0xa7, 0xb6, 0xc6), 1.4);
    fillFlat(p, circle(QPointF(40, 22), 1.6), Green.dark);
    line(p, QPointF(8, 26), QPointF(42, 26), Steel.line, 1.6);
}

void scanner(QPainter &p)
{
    QPainterPath body = roundRect(QRectF(4, 20, 42, 20), 3);
    shadow(p, body);
    fill(p, body, Gray);
    QPainterPath glass = roundRect(QRectF(8, 23, 34, 9), 1);
    fill(p, glass, LightBlue, 0.6);
    QPainterPath lid;
    lid.moveTo(6, 20);
    lid.lineTo(10, 6);
    lid.lineTo(44, 6);
    lid.lineTo(44, 20);
    lid.closeSubpath();
    fill(p, lid, Steel);
    gloss(p, lid, 0.5, 80);
    line(p, QPointF(8, 36), QPointF(42, 36), QColor(80, 255, 140), 1.6);
}

void keyboard(QPainter &p)
{
    QPainterPath body = roundRect(QRectF(3, 15, 44, 22), 3);
    shadow(p, body);
    fill(p, body, Gray);
    for (int row = 0; row < 3; ++row)
        for (int col = 0; col < 8; ++col) {
            const qreal x = 6 + col * 5 + (row == 1 ? 1.5 : 0);
            if (x > 41)
                continue;
            fill(p, roundRect(QRectF(x, 18 + row * 5, 4, 4), 0.8), Paper, 0.6);
        }
    fill(p, roundRect(QRectF(13, 33, 24, 2.8), 0.8), Paper, 0.6);
}

void mouse(QPainter &p)
{
    QPainterPath m = roundRect(QRectF(13, 6, 24, 38), 12);
    shadow(p, m);
    fill(p, m, Gray);
    gloss(p, m, 0.5, 130);
    line(p, QPointF(25, 7), QPointF(25, 21), Gray.line, 1.2);
    line(p, QPointF(14, 21), QPointF(36, 21), Gray.line, 1.2);
    fill(p, roundRect(QRectF(23, 11, 4, 7), 2), Steel, 0.6);
}

void gamepad(QPainter &p)
{
    QPainterPath g;
    g.moveTo(14, 14);
    g.lineTo(36, 14);
    g.cubicTo(46, 14, 50, 36, 43, 39);
    g.cubicTo(38, 41, 35, 32, 31, 31);
    g.lineTo(19, 31);
    g.cubicTo(15, 32, 12, 41, 7, 39);
    g.cubicTo(0, 36, 4, 14, 14, 14);
    shadow(p, g);
    fill(p, g, Dark);
    gloss(p, g, 0.5, 70);
    // D-pad, and four buttons.
    fillFlat(p, roundRect(QRectF(10, 20.5, 10, 3), 0.6), Gray.dark);
    fillFlat(p, roundRect(QRectF(13.5, 17, 3, 10), 0.6), Gray.dark);
    const Tone b[4] = {Green, Red, Blue, Yellow};
    const QPointF bp[4] = {QPointF(36, 25.5), QPointF(39.5, 22), QPointF(32.5, 22), QPointF(36, 18.5)};
    for (int i = 0; i < 4; ++i)
        fill(p, circle(bp[i], 1.9), b[i], 0.5);
}

void tablet(QPainter &p)
{
    QPainterPath t = roundRect(QRectF(4, 10, 36, 30), 3);
    shadow(p, t);
    fill(p, t, Dark);
    fill(p, roundRect(QRectF(8, 14, 28, 22), 1), LightBlue, 0.5);
    pencil(p, QPointF(26, 30), 28, -55);
}

void camera(QPainter &p)
{
    QPainterPath body = roundRect(QRectF(4, 14, 42, 28), 4);
    QPainterPath top = roundRect(QRectF(15, 9, 16, 8), 2);
    shadow(p, body.united(top));
    fill(p, top, Dark);
    fill(p, body, Dark);
    gloss(p, body, 0.45, 70);
    QPainterPath lens = circle(QPointF(25, 28), 10);
    fill(p, lens, Steel);
    QPainterPath glass = circle(QPointF(25, 28), 6.5);
    QRadialGradient g(QPointF(23, 26), 7);
    g.setColorAt(0, QColor(0x8f, 0xc8, 0xff));
    g.setColorAt(1, QColor(0x0a, 0x2a, 0x55));
    p.save();
    p.setBrush(g);
    p.setPen(Qt::NoPen);
    p.drawPath(glass);
    p.restore();
    fillFlat(p, circle(QPointF(22.5, 25.5), 1.8), QColor(255, 255, 255, 200));
    fill(p, roundRect(QRectF(37, 17, 6, 4), 1), Gold, 0.5);
}

void webcam(QPainter &p)
{
    QPainterPath stand;
    stand.moveTo(20, 35);
    stand.lineTo(30, 35);
    stand.lineTo(36, 45);
    stand.lineTo(14, 45);
    stand.closeSubpath();
    fill(p, stand, Steel);
    QPainterPath ball = circle(QPointF(25, 20), 16);
    shadow(p, ball);
    fill(p, ball, Gray);
    gloss(p, ball, 0.5, 140);
    QPainterPath lens = circle(QPointF(25, 20), 8);
    fill(p, lens, Dark);
    fillFlat(p, circle(QPointF(25, 20), 4.4), QColor(0x1d, 0x5b, 0xa8));
    fillFlat(p, circle(QPointF(23.4, 18.4), 1.6), QColor(255, 255, 255, 200));
    fillFlat(p, circle(QPointF(35, 11), 1.4), Green.dark);
}

void battery(QPainter &p)
{
    QPainterPath b = roundRect(QRectF(3, 15, 40, 20), 3);
    shadow(p, b);
    fill(p, b, Gray);
    fill(p, roundRect(QRectF(43, 21, 4, 8), 1), Steel, 0.6);
    QPainterPath level = roundRect(QRectF(6, 18, 26, 14), 1.5);
    fill(p, level, Green, 0.6);
    gloss(p, level, 0.5, 120);
    gloss(p, b, 0.45, 100);
}

void thermometer(QPainter &p)
{
    QPainterPath tube = roundRect(QRectF(20, 4, 10, 32), 5);
    QPainterPath bulb = circle(QPointF(25, 39), 8);
    QPainterPath t = tube.united(bulb);
    shadow(p, t);
    fill(p, t, Paper);
    QPainterPath mercury = roundRect(QRectF(23, 14, 4, 24), 2).united(circle(QPointF(25, 39), 5.5));
    fill(p, mercury, Red, 0.6);
    for (int i = 0; i < 5; ++i)
        line(p, QPointF(31.5, 8 + i * 5), QPointF(34.5, 8 + i * 5), Gray.line, 1.2);
}

void sun(QPainter &p)
{
    for (int i = 0; i < 8; ++i) {
        const qreal a = i * M_PI / 4;
        line(p, QPointF(25 + 14 * qCos(a), 25 + 14 * qSin(a)), QPointF(25 + 21 * qCos(a), 25 + 21 * qSin(a)), Orange.dark, 3.2);
    }
    QPainterPath s = circle(QPointF(25, 25), 11);
    shadow(p, s);
    fill(p, s, Yellow);
    gloss(p, s, 0.5, 130);
}

void smartcard(QPainter &p)
{
    QPainterPath c = roundRect(QRectF(3, 10, 44, 30), 3.5);
    shadow(p, c);
    fill(p, c, Blue);
    gloss(p, c, 0.5, 90);
    QPainterPath chip = roundRect(QRectF(8, 17, 13, 11), 2);
    fill(p, chip, Gold, 0.8);
    line(p, QPointF(8, 22.5), QPointF(21, 22.5), Gold.line, 0.8);
    line(p, QPointF(14.5, 17), QPointF(14.5, 28), Gold.line, 0.8);
    line(p, QPointF(8, 34), QPointF(32, 34), QColor(255, 255, 255, 170), 2);
}

void usbStick(QPainter &p)
{
    QPainterPath metal;
    metal.addRect(QRectF(19, 3, 12, 12));
    fill(p, metal, Gray);
    fillFlat(p, roundRect(QRectF(21.5, 6, 2.6, 2.6), 0.3), Steel.line);
    fillFlat(p, roundRect(QRectF(26, 6, 2.6, 2.6), 0.3), Steel.line);
    QPainterPath body = roundRect(QRectF(15, 14, 20, 33), 3);
    shadow(p, body);
    fill(p, body, Blue);
    gloss(p, body, 0.5, 100);
    fillFlat(p, circle(QPointF(25, 40), 1.6), Green.light);
}

void usbSymbol(QPainter &p, const QPointF &o, qreal s, const QColor &c)
{
    // The USB trident: a stem with a circle, a square and an arrow.
    line(p, o + QPointF(0, s * 0.5), o + QPointF(0, -s * 0.35), c, s * 0.1);
    QPainterPath head;
    head.moveTo(o + QPointF(0, -s * 0.55));
    head.lineTo(o + QPointF(s * 0.12, -s * 0.33));
    head.lineTo(o + QPointF(-s * 0.12, -s * 0.33));
    head.closeSubpath();
    fillFlat(p, head, c);
    line(p, o + QPointF(0, s * 0.22), o + QPointF(-s * 0.28, 0), c, s * 0.08);
    line(p, o + QPointF(-s * 0.28, 0), o + QPointF(-s * 0.28, -s * 0.12), c, s * 0.08);
    fillFlat(p, circle(o + QPointF(-s * 0.28, -s * 0.18), s * 0.08), c);
    line(p, o + QPointF(0, s * 0.1), o + QPointF(s * 0.28, -s * 0.1), c, s * 0.08);
    fillFlat(p, roundRect(QRectF(o.x() + s * 0.2, o.y() - s * 0.3, s * 0.16, s * 0.16), 0.3), c);
    fillFlat(p, circle(o + QPointF(0, s * 0.52), s * 0.1), c);
}

void sdCard(QPainter &p)
{
    QPainterPath c;
    c.moveTo(12, 4);
    c.lineTo(32, 4);
    c.lineTo(40, 12);
    c.lineTo(40, 44);
    c.quadTo(40, 46, 38, 46);
    c.lineTo(12, 46);
    c.quadTo(10, 46, 10, 44);
    c.lineTo(10, 6);
    c.quadTo(10, 4, 12, 4);
    shadow(p, c);
    fill(p, c, Dark);
    gloss(p, c, 0.4, 60);
    for (int i = 0; i < 5; ++i)
        fillFlat(p, roundRect(QRectF(13 + i * 4.6, 6, 3, 8), 0.6), Gold.dark);
    QPainterPath label = roundRect(QRectF(13, 22, 24, 18), 1.5);
    fill(p, label, Blue, 0.6);
    text(p, QRectF(13, 22, 24, 18), QStringLiteral("SD"), Qt::white, 10);
}

void modem(QPainter &p)
{
    QPainterPath b = roundRect(QRectF(4, 22, 42, 16), 3);
    shadow(p, b);
    fill(p, b, Dark);
    gloss(p, b, 0.45, 70);
    for (int i = 0; i < 4; ++i)
        fillFlat(p, circle(QPointF(11 + i * 6, 31), 1.6), i < 3 ? Green.light : Orange.light);
    line(p, QPointF(14, 22), QPointF(10, 8), Steel.dark, 2.4);
    line(p, QPointF(36, 22), QPointF(40, 8), Steel.dark, 2.4);
}

void phone(QPainter &p, const QRectF &r)
{
    QPainterPath b = roundRect(r, 2.5);
    shadow(p, b);
    fill(p, b, Dark);
    fill(p, roundRect(r.adjusted(1.8, 3, -1.8, -4), 0.8), Screen, 0);
}

void bluetoothRune(QPainter &p, const QPointF &c, qreal s, const QColor &col)
{
    QPainterPath r;
    r.moveTo(c + QPointF(-s * 0.3, -s * 0.25));
    r.lineTo(c + QPointF(s * 0.3, s * 0.25));
    r.lineTo(c + QPointF(0, s * 0.5));
    r.lineTo(c + QPointF(0, -s * 0.5));
    r.lineTo(c + QPointF(s * 0.3, -s * 0.25));
    r.lineTo(c + QPointF(-s * 0.3, s * 0.25));
    p.save();
    p.setBrush(Qt::NoBrush);
    p.setPen(QPen(col, s * 0.11, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin));
    p.drawPath(r);
    p.restore();
}

void connector(QPainter &p, bool joined)
{
    // Two halves of a cable connection, apart or together.
    const qreal gap = joined ? 0 : 8;
    const QRectF l(4, 16, 21 - gap / 2, 18), r(25 + gap / 2, 16, 21 - gap / 2, 18);
    line(p, QPointF(0.5, 25), QPointF(6, 25), Dark.dark, 3.5);
    line(p, QPointF(44, 25), QPointF(49.5, 25), Dark.dark, 3.5);
    for (qreal y : {20.5, 29.5})
        line(p, QPointF(l.right() - 1, y), QPointF(l.right() + (joined ? 6 : 4), y), Gold.dark, 2.4);
    QPainterPath left = roundRect(l, 3.5), right = roundRect(r, 3.5);
    shadow(p, left);
    shadow(p, right);
    fill(p, left, joined ? Green : Gray);
    fill(p, right, joined ? Green : Gray);
    gloss(p, left, 0.5, 110);
    gloss(p, right, 0.5, 110);
}

void mediaPlay(QPainter &p)
{
    QPainterPath t;
    t.moveTo(13, 7);
    t.lineTo(42, 25);
    t.lineTo(13, 43);
    t.closeSubpath();
    shadow(p, t);
    fill(p, t, Green, 1.2);
    gloss(p, t, 0.5, 120);
}

void mediaPause(QPainter &p)
{
    for (qreal x : {11.0, 28.0}) {
        QPainterPath b = roundRect(QRectF(x, 8, 11, 34), 2);
        shadow(p, b);
        fill(p, b, Blue);
        gloss(p, b, 0.5, 110);
    }
}

void mediaStop(QPainter &p)
{
    QPainterPath b = roundRect(QRectF(9, 9, 32, 32), 3);
    shadow(p, b);
    fill(p, b, Red);
    gloss(p, b, 0.5, 110);
}

void bigDisk(QPainter &p, const Tone &t, Badge b)
{
    // dialog-*: one big round sign, with the badge's symbol scaled up.
    const QPointF c(25, 25);
    QPainterPath d = circle(c, 21);
    shadow(p, d);
    fill(p, d, t);
    gloss(p, d, 0.55, 120);
    badge(p, b, c, 19.5);
}

void warningSign(QPainter &p)
{
    const QPointF c(25, 27);
    QPainterPath t;
    t.moveTo(25, 4);
    t.quadTo(27, 4, 28.2, 6);
    t.lineTo(46.5, 40);
    t.quadTo(47.5, 43.5, 44, 44);
    t.lineTo(6, 44);
    t.quadTo(2.5, 43.5, 3.5, 40);
    t.lineTo(21.8, 6);
    t.quadTo(23, 4, 25, 4);
    shadow(p, t);
    fill(p, t, Yellow, 1.2);
    gloss(p, t, 0.5, 120);
    fillFlat(p, roundRect(QRectF(22.6, 15, 4.8, 17), 2), QColor(0x20, 0x20, 0x20));
    fillFlat(p, circle(QPointF(25, 37.5), 2.8), QColor(0x20, 0x20, 0x20));
    Q_UNUSED(c);
}

void listLines(QPainter &p)
{
    const Tone ts[4] = {Blue, Green, Orange, Purple};
    for (int i = 0; i < 4; ++i) {
        const qreal y = 7 + i * 10;
        QPainterPath b = roundRect(QRectF(5, y, 8, 8), 1.5);
        fill(p, b, ts[i], 0.7);
        line(p, QPointF(17, y + 2.5), QPointF(45, y + 2.5), Dark.light, 2.2);
        line(p, QPointF(17, y + 6), QPointF(36, y + 6), Gray.dark, 1.6);
    }
}

void controlPanel(QPainter &p)
{
    window(p, QRectF(3, 5, 44, 40), Blue);
    sliderPanel(p, QRectF(9, 15, 32, 27));
}

void services(QPainter &p)
{
    gear(p, QPointF(19, 20), 15, 10, Steel);
    gear(p, QPointF(35, 35), 11, 8, Blue);
}

void logViewer(QPainter &p)
{
    document(p, QRectF(6, 3, 30, 42), false);
    // Lines with a coloured level mark each: error, warning, information.
    const QColor marks[5] = {Red.dark, Yellow.dark, Blue.dark, Blue.dark, Yellow.dark};
    for (int i = 0; i < 5; ++i) {
        const qreal y = 15 + i * 5.6;
        fillFlat(p, circle(QPointF(11, y), 1.7), marks[i]);
        line(p, QPointF(15, y), QPointF(i % 2 ? 26 : 31, y), QColor(0xa7, 0xb6, 0xc6), 1.7);
    }
    badge(p, Badge::Warning, QPointF(37.5, 38), 9.5);
}

void logFile(QPainter &p)
{
    document(p, QRectF(9, 3, 30, 42), false);
    const QColor marks[6] = {Blue.dark, Blue.dark, Yellow.dark, Blue.dark, Red.dark, Blue.dark};
    for (int i = 0; i < 6; ++i) {
        const qreal y = 15 + i * 5;
        fillFlat(p, roundRect(QRectF(13, y - 1.2, 4, 2.4), 0.6), marks[i]);
        line(p, QPointF(19, y), QPointF(i % 3 == 1 ? 28 : 34, y), QColor(0xa7, 0xb6, 0xc6), 1.7);
    }
}

void theme(QPainter &p)
{
    monitor(p, QRectF(2, 3, 38, 34));
    // A painter's palette in front.
    QPainterPath pal;
    pal.addEllipse(QRectF(22, 26, 26, 20));
    pal = pal.subtracted(circle(QPointF(41, 40), 3));
    shadow(p, pal);
    fill(p, pal, Brown);
    const Tone dots[4] = {Red, Yellow, Green, Blue};
    const QPointF dp[4] = {QPointF(28, 33), QPointF(34, 30), QPointF(41, 32), QPointF(29, 40)};
    for (int i = 0; i < 4; ++i)
        fill(p, circle(dp[i], 2.6), dots[i], 0.5);
}

void network(QPainter &p)
{
    globe(p, QPointF(30, 20), 16);
    monitor(p, QRectF(3, 22, 26, 25));
}

void computer(QPainter &p)
{
    // A tower behind, the screen in front.
    QPainterPath tower = roundRect(QRectF(33, 8, 14, 37), 2);
    shadow(p, tower);
    fill(p, tower, Dark);
    gloss(p, tower, 0.4, 60);
    line(p, QPointF(36, 14), QPointF(44, 14), Steel.light, 1.4);
    line(p, QPointF(36, 18), QPointF(44, 18), Steel.light, 1.4);
    fillFlat(p, circle(QPointF(40, 38), 1.6), QColor(80, 220, 255));
    monitor(p, QRectF(2, 6, 36, 39));
}

void opticalDrive(QPainter &p)
{
    disc(p, QPointF(30, 17), 15);
    drive(p, QRectF(3, 24, 44, 20));
    line(p, QPointF(8, 30), QPointF(30, 30), Steel.line, 1.4);
}

void partition(QPainter &p)
{
    drive(p, QRectF(3, 22, 44, 21));
    // A pie, one slice out.
    QPainterPath pie;
    pie.moveTo(24, 14);
    pie.arcTo(QRectF(13, 3, 22, 22), 90, 270);
    pie.closeSubpath();
    QPainterPath slice;
    slice.moveTo(26, 12);
    slice.arcTo(QRectF(15, 1, 22, 22), 0, 90);
    slice.closeSubpath();
    shadow(p, pie);
    fill(p, pie, Blue);
    fill(p, slice, Orange);
}

void usbReceiver(QPainter &p)
{
    QPainterPath metal;
    metal.addRect(QRectF(4, 19, 14, 12));
    fill(p, metal, Gray);
    QPainterPath body = roundRect(QRectF(17, 15, 29, 20), 4);
    shadow(p, body);
    fill(p, body, Dark);
    gloss(p, body, 0.45, 70);
    usbSymbol(p, QPointF(31.5, 25), 14, Qt::white);
}

void networkCard(QPainter &p)
{
    pcb(p, QRectF(3, 10, 38, 34));
    QPainterPath port = roundRect(QRectF(36, 14, 11, 12), 1.5);
    fill(p, port, Steel);
    fillFlat(p, roundRect(QRectF(38, 17, 7, 6), 0.6), Dark.dark);
}

void wifiP2p(QPainter &p)
{
    phone(p, QRectF(3, 14, 13, 24));
    phone(p, QRectF(34, 14, 13, 24));
    for (int i = 1; i <= 2; ++i) {
        const qreal rr = 3 + i * 4;
        for (auto [cx, start] : {std::pair{17.0, -45.0}, std::pair{33.0, 135.0}}) {
            QPainterPath arc;
            arc.arcMoveTo(QRectF(cx - rr, 26 - rr, 2 * rr, 2 * rr), start);
            arc.arcTo(QRectF(cx - rr, 26 - rr, 2 * rr, 2 * rr), start, 90);
            p.save();
            p.setBrush(Qt::NoBrush);
            p.setPen(QPen(Blue.dark, 2.2, Qt::SolidLine, Qt::RoundCap));
            p.drawPath(arc);
            p.restore();
        }
    }
}

void bluetooth(QPainter &p)
{
    QPainterPath b = roundRect(QRectF(10, 3, 30, 44), 14);
    shadow(p, b);
    fill(p, b, Blue);
    gloss(p, b, 0.5, 110);
    bluetoothRune(p, QPointF(25, 25), 28, Qt::white);
}

void loudspeakers(QPainter &p)
{
    QPainterPath b = roundRect(QRectF(11, 3, 28, 44), 3);
    shadow(p, b);
    fill(p, b, Dark);
    gloss(p, b, 0.4, 60);
    for (auto [c, r] : {std::pair{QPointF(25, 13), 6.0}, std::pair{QPointF(25, 33), 10.0}}) {
        QPainterPath cone = circle(c, r);
        fill(p, cone, Steel, 0.8);
        fillFlat(p, circle(c, r * 0.4), Dark.dark);
    }
}

void runIcon(QPainter &p)
{
    gear(p, QPointF(22, 22), 18, 10, Steel);
    badge(p, Badge::Play);
}

void reboot(QPainter &p)
{
    curvedArrow(p, QPointF(25, 26), 15, 120, -300, Green.dark, 6);
}

void refresh(QPainter &p)
{
    curvedArrow(p, QPointF(25, 25), 15, 160, -140, Blue.dark, 5.5);
    curvedArrow(p, QPointF(25, 25), 15, -20, -140, Blue.dark, 5.5);
}

void undo(QPainter &p, bool redo)
{
    p.save();
    if (redo) {
        p.translate(50, 0);
        p.scale(-1, 1);
    }
    curvedArrow(p, QPointF(29, 32), 15, 0, 165, Blue.dark, 6.5);
    p.restore();
}

void password(QPainter &p)
{
    QPainterPath field = roundRect(QRectF(3, 28, 44, 16), 3);
    shadow(p, field);
    fill(p, field, Paper);
    for (int i = 0; i < 5; ++i)
        fillFlat(p, circle(QPointF(11 + i * 7, 36), 2.4), Dark.dark);
    key(p, QPointF(13, 15), 40, -15);
}

void zoom(QPainter &p, int kind)
{
    magnifier(p, QPointF(20, 20), 14);
    const QColor c = Blue.dark;
    if (kind == 1 || kind == 2)
        line(p, QPointF(13, 20), QPointF(27, 20), c, 3.4);
    if (kind == 1)
        line(p, QPointF(20, 13), QPointF(20, 27), c, 3.4);
    if (kind == 3)
        text(p, QRectF(6, 6, 28, 28), QStringLiteral("1:1"), c, 10.5);
}

void findReplace(QPainter &p)
{
    document(p, QRectF(17, 3, 28, 36));
    magnifier(p, QPointF(17, 25), 10);
    text(p, QRectF(10, 18, 14, 14), QStringLiteral("ab"), Blue.dark, 8);
}

void del(QPainter &p)
{
    for (qreal a : {45.0, -45.0}) {
        p.save();
        p.translate(25, 25);
        p.rotate(a);
        QPainterPath bar = roundRect(QRectF(-21, -5.5, 42, 11), 3);
        shadow(p, bar);
        fill(p, bar, Red, 1.2);
        p.restore();
    }
    p.save();
    p.translate(25, 25);
    p.rotate(45);
    gloss(p, roundRect(QRectF(-21, -5.5, 42, 11), 3), 0.5, 110);
    p.restore();
}

void closeIcon(QPainter &p)
{
    QPainterPath b = roundRect(QRectF(5, 5, 40, 40), 6);
    shadow(p, b);
    fill(p, b, Gray);
    gloss(p, b, 0.5, 120);
    line(p, QPointF(16, 16), QPointF(34, 34), Dark.dark, 4.2);
    line(p, QPointF(34, 16), QPointF(16, 34), Dark.dark, 4.2);
}

void executable(QPainter &p)
{
    window(p, QRectF(3, 7, 44, 36), Blue);
}

void bookmark(QPainter &p)
{
    star(p, QPointF(22, 22), 19, Yellow);
    badge(p, Badge::Plus);
}

void paste(QPainter &p)
{
    clipboard(p, QRectF(4, 6, 30, 40));
    document(p, QRectF(20, 18, 26, 30));
}

void copy(QPainter &p)
{
    document(p, QRectF(5, 3, 26, 34));
    document(p, QRectF(19, 13, 26, 34));
}

} // namespace

const QList<IconDef> &icons()
{
    static const QList<IconDef> list{
        // Applications, places, the suite's tools
        {"computer", computer},
        {"preferences-system", controlPanel},
        {"preferences-other", [](QPainter &p) { window(p, QRectF(3, 5, 44, 40), Steel); sliderPanel(p, QRectF(9, 15, 32, 27)); }},
        {"preferences-system-services", services},
        {"preferences-system-network", network},
        {"preferences-desktop-theme", theme},
        {"preferences-desktop-display", [](QPainter &p) { monitor(p, QRectF(3, 5, 44, 40)); }},
        {"video-display", [](QPainter &p) { monitor(p, QRectF(3, 5, 44, 40)); }},
        {"utilities-log-viewer", logViewer},
        {"chronometer", calendarClock},
        {"system-users", users},
        {"user-identity", [](QPainter &p) { user(p, Blue); }},
        {"user-home", house},
        {"list-add-user", [](QPainter &p) { person(p, QPointF(21, 14), 36, Blue); badge(p, Badge::Plus); }},
        {"resource-group-new", [](QPainter &p) { users(p); badge(p, Badge::Plus); }},
        {"applications-system", [](QPainter &p) { executable(p); badge(p, Badge::Gear); }},
        {"applications-other", tiles},
        {"application-x-executable", executable},
        {"system-run", runIcon},
        {"system-reboot", reboot},
        {"package-x-generic", box},
        {"tools-wizard", wand},

        // Folders
        {"folder", [](QPainter &p) { folder(p, QRectF(3, 7, 44, 36)); }},
        {"folder-open", [](QPainter &p) { folder(p, QRectF(3, 7, 44, 36), true); }},
        {"folder-new", [](QPainter &p) { folder(p, QRectF(3, 9, 44, 35)); sparkle(p, QPointF(39, 10), 8); }},
        {"folder-root", [](QPainter &p) { folderWith(p, Badge::Shield); }},
        {"folder-development", [](QPainter &p) { folderWith(p, Badge::Gear); }},
        {"folder-favorites", [](QPainter &p) { folder(p, QRectF(3, 7, 44, 36)); star(p, QPointF(25, 30), 9, Yellow); }},
        {"folder-documents",
         [](QPainter &p) {
             folderBack(p, QRectF(3, 7, 44, 36));
             document(p, QRectF(12, 6, 24, 26), true);
             folderFront(p, QRectF(3, 7, 44, 36));
         }},
        {"folder-text",
         [](QPainter &p) {
             folder(p, QRectF(3, 7, 44, 36));
             for (int i = 0; i < 3; ++i)
                 line(p, QPointF(12, 26 + i * 4.5), QPointF(i == 2 ? 30 : 38, 26 + i * 4.5), QColor(0xb3, 0x82, 0x10), 2);
         }},

        // Documents and files
        {"text-plain", [](QPainter &p) { document(p, QRectF(9, 3, 32, 44)); }},
        {"text-x-generic", [](QPainter &p) { document(p, QRectF(9, 3, 32, 44)); }},
        {"text-x-log", logFile},
        {"text-x-script", [](QPainter &p) { docWith(p, Badge::Terminal); }},
        {"application-x-shellscript", [](QPainter &p) { docWith(p, Badge::Terminal); }},
        {"application-json", [](QPainter &p) { typedDoc(p, QStringLiteral("{ }"), Orange); }},
        {"application-xml", [](QPainter &p) { typedDoc(p, QStringLiteral("</>"), Green); }},
        {"application-x-yaml", [](QPainter &p) { typedDoc(p, QStringLiteral("YML"), Purple); }},
        {"text-x-python", [](QPainter &p) { typedDoc(p, QStringLiteral("Py"), Blue); }},
        {"application-x-desktop", [](QPainter &p) { document(p, QRectF(9, 3, 30, 42), false); executable(p); }},
        {"document-new", [](QPainter &p) { document(p, QRectF(10, 5, 30, 42)); sparkle(p, QPointF(11, 9), 8); }},
        {"document-save", [](QPainter &p) { floppy(p, QRectF(5, 5, 40, 40)); }},
        {"document-save-as", [](QPainter &p) { floppy(p, QRectF(3, 3, 36, 36)); badge(p, Badge::Pencil); }},
        {"document-revert", [](QPainter &p) { docWith(p, Badge::Arrow); }},
        {"document-properties", [](QPainter &p) { docWith(p, Badge::Gear); }},
        {"documentinfo", [](QPainter &p) { docWith(p, Badge::Info); }},
        {"data-error", [](QPainter &p) { cylinder(p, QRectF(6, 4, 30, 38)); badge(p, Badge::Error); }},

        // Editing
        {"edit-copy", copy},
        {"edit-cut", scissors},
        {"edit-paste", paste},
        {"edit-delete", del},
        {"edit-clear", eraser},
        {"edit-undo", [](QPainter &p) { undo(p, false); }},
        {"edit-redo", [](QPainter &p) { undo(p, true); }},
        {"edit-find", [](QPainter &p) { magnifier(p, QPointF(20, 20), 14); }},
        {"edit-find-replace", findReplace},
        {"zoom-in", [](QPainter &p) { zoom(p, 1); }},
        {"zoom-out", [](QPainter &p) { zoom(p, 2); }},
        {"zoom-original", [](QPainter &p) { zoom(p, 3); }},
        {"bookmark-new", bookmark},
        {"view-filter", funnel},
        {"view-list-details", listLines},
        {"view-refresh", refresh},
        {"view-calendar", [](QPainter &p) { calendar(p, QRectF(5, 7, 40, 38)); }},
        {"view-calendar-day",
         [](QPainter &p) {
             calendar(p, QRectF(5, 7, 40, 38));
             QPainterPath d = roundRect(QRectF(15, 22, 20, 18), 2);
             fill(p, d, Blue, 0.8);
             text(p, QRectF(15, 22, 20, 18), QStringLiteral("1"), Qt::white, 13);
         }},
        {"view-calendar-tasks", [](QPainter &p) { calendar(p, QRectF(3, 5, 38, 36)); badge(p, Badge::Check); }},

        // Navigation, lists, media
        {"go-previous", [](QPainter &p) { arrowCircle(p, QPointF(25, 25), 21, 180, Blue); }},
        {"go-next", [](QPainter &p) { arrowCircle(p, QPointF(25, 25), 21, 0, Blue); }},
        {"go-up", [](QPainter &p) { arrowCircle(p, QPointF(25, 25), 21, -90, Blue); }},
        {"go-down", [](QPainter &p) { arrowCircle(p, QPointF(25, 25), 21, 90, Blue); }},
        {"go-jump", [](QPainter &p) { curvedArrow(p, QPointF(21, 32), 15, 180, -165, Blue.dark, 6.5); }},
        {"list-add", [](QPainter &p) { bigDisk(p, Green, Badge::Plus); }},
        {"list-remove", [](QPainter &p) { bigDisk(p, Red, Badge::Minus); }},
        {"media-playback-start", mediaPlay},
        {"media-playback-pause", mediaPause},
        {"media-playback-stop", mediaStop},

        // Messages
        {"dialog-information", [](QPainter &p) { bigDisk(p, Blue, Badge::Info); }},
        {"dialog-error", [](QPainter &p) { bigDisk(p, Red, Badge::Error); }},
        {"dialog-warning", warningSign},
        {"dialog-question",
         [](QPainter &p) {
             QPainterPath d = circle(QPointF(25, 25), 21);
             shadow(p, d);
             fill(p, d, Blue);
             gloss(p, d, 0.55, 120);
             text(p, QRectF(4, 3, 42, 44), QStringLiteral("?"), Qt::white, 30);
         }},
        {"dialog-ok-apply", [](QPainter &p) { bigDisk(p, Green, Badge::Check); }},
        {"dialog-close", closeIcon},
        {"dialog-cancel",
         [](QPainter &p) {
             // A "no" sign: a red ring, struck through.
             QPainterPath ring = circle(QPointF(25, 25), 20).subtracted(circle(QPointF(25, 25), 14));
             p.save();
             p.translate(25, 25);
             p.rotate(45);
             QPainterPath bar = roundRect(QRectF(-15, -3.5, 30, 7), 1);
             p.restore();
             QTransform t;
             t.translate(25, 25);
             t.rotate(45);
             const QPainterPath sign = ring.united(t.map(bar));
             shadow(p, sign);
             fill(p, sign, Red, 1.2);
             gloss(p, sign, 0.5, 100);
         }},
        {"dialog-password", password},

        // Security
        {"security-high",
         [](QPainter &p) {
             shield(p, QRectF(7, 3, 36, 44), Blue);
             QPainterPath ck;
             ck.moveTo(15, 25);
             ck.lineTo(22, 32);
             ck.lineTo(35, 17);
             p.save();
             p.setBrush(Qt::NoBrush);
             p.setPen(QPen(Qt::white, 4.5, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin));
             p.drawPath(ck);
             p.restore();
         }},
        {"object-locked", [](QPainter &p) { padlock(p, QRectF(9, 3, 32, 44), false); }},
        {"object-unlocked", [](QPainter &p) { padlock(p, QRectF(7, 5, 32, 42), true); }},
        {"auth-smartcard", smartcard},

        // Hardware
        {"drive-harddisk", [](QPainter &p) { drive(p, QRectF(3, 13, 44, 24)); }},
        {"drive-optical", opticalDrive},
        {"drive-partition", partition},
        {"drive-removable-media-usb", usbStick},
        {"media-flash", sdCard},
        {"media-optical", [](QPainter &p) { disc(p, QPointF(25, 25), 21); }},
        {"usb-receiver", usbReceiver},
        {"network-card", networkCard},
        {"modem", modem},
        {"audio-card", [](QPainter &p) { speaker(p, QRectF(3, 6, 44, 38), 3); }},
        {"audio-speakers", loudspeakers},
        {"camera-web", webcam},
        {"camera-photo", camera},
        {"input-keyboard", keyboard},
        {"input-mouse", mouse},
        {"input-tablet", tablet},
        {"input-gaming", gamepad},
        {"printer", printer},
        {"scanner", scanner},
        {"battery", battery},
        {"sensors-applet", thermometer},
        {"display-brightness", sun},
        {"bluetooth", bluetooth},

        // Network
        {"network-wired", [](QPainter &p) { wiredMonitor(p, false); }},
        {"network-wired-activated", [](QPainter &p) { wiredMonitor(p, false); badge(p, Badge::Check, QPointF(38, 12), 9.5); }},
        {"network-wired-disconnected", [](QPainter &p) { wiredMonitor(p, false); badge(p, Badge::Cross, QPointF(38, 12), 9.5); }},
        {"network-wired-unavailable", [](QPainter &p) { wiredMonitor(p, true); badge(p, Badge::Minus, QPointF(38, 12), 9.5); }},
        {"network-wireless", [](QPainter &p) { wifiIcon(p, 4); }},
        {"network-wireless-signal-excellent", [](QPainter &p) { wifiIcon(p, 4); }},
        {"network-wireless-signal-good", [](QPainter &p) { wifiIcon(p, 3); }},
        {"network-wireless-signal-ok", [](QPainter &p) { wifiIcon(p, 2); }},
        {"network-wireless-signal-weak", [](QPainter &p) { wifiIcon(p, 1); }},
        {"network-wireless-disconnected", [](QPainter &p) { wifiIcon(p, 0); badge(p, Badge::Cross); }},
        {"network-connect", [](QPainter &p) { connector(p, true); }},
        {"network-disconnect", [](QPainter &p) { connector(p, false); badge(p, Badge::Cross, QPointF(25, 41), 8.5); }},
        {"wifi-p2p", wifiP2p},
    };
    return list;
}
