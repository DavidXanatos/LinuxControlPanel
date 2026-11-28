#include "Paint.h"

#include <QConicalGradient>
#include <QFont>
#include <QLinearGradient>
#include <QRadialGradient>
#include <QtMath>

namespace Paint {

namespace {
QColor hex(const char *s)
{
    return QColor(QLatin1String(s));
}
} // namespace

const Tone Blue{hex("#4ea8f5"), hex("#0a67c9"), hex("#05478f")};
const Tone LightBlue{hex("#d9ecff"), hex("#9cc8f2"), hex("#4a86c2")};
const Tone Green{hex("#63cf5f"), hex("#178a1e"), hex("#0d6413")};
const Tone Red{hex("#ff6b6b"), hex("#d0142a"), hex("#930b1b")};
const Tone Yellow{hex("#ffe27a"), hex("#f6b81f"), hex("#b98208")};
const Tone Gold{hex("#ffe08a"), hex("#dca11a"), hex("#9c6d07")};
const Tone FolderBack{hex("#f2b93b"), hex("#dc9a19"), hex("#b37b0c")};
const Tone FolderFront{hex("#ffe48f"), hex("#f9c440"), hex("#c7900f")};
const Tone Orange{hex("#ffb65c"), hex("#e86c0c"), hex("#a84d05")};
const Tone Gray{hex("#f3f5f7"), hex("#c3c9cf"), hex("#77808a")};
const Tone Steel{hex("#b3bcc5"), hex("#66717c"), hex("#3f4850")};
const Tone Dark{hex("#646d76"), hex("#2a2f35"), hex("#16191c")};
const Tone Paper{hex("#ffffff"), hex("#eef2f6"), hex("#8592a0")};
const Tone Teal{hex("#5fd8cb"), hex("#119286"), hex("#0a6a61")};
const Tone Purple{hex("#bb98ff"), hex("#7042d6"), hex("#4b2a9c")};
const Tone Brown{hex("#e6bb85"), hex("#b5803f"), hex("#7c5424")};
const Tone Pink{hex("#ffb3c4"), hex("#e5577b"), hex("#a8324f")};
const Tone Screen{hex("#56b4ff"), hex("#0b4fa8"), hex("#0a3a78")};

QPainterPath roundRect(const QRectF &r, qreal radius)
{
    QPainterPath path;
    path.addRoundedRect(r, radius, radius);
    return path;
}

QPainterPath circle(const QPointF &c, qreal r)
{
    QPainterPath path;
    path.addEllipse(c, r, r);
    return path;
}

void fill(QPainter &p, const QPainterPath &path, const Tone &tone, qreal pen)
{
    p.save();
    const QRectF r = path.boundingRect();
    QLinearGradient g(r.topLeft(), r.bottomLeft());
    g.setColorAt(0, tone.light);
    g.setColorAt(1, tone.dark);
    p.setBrush(g);
    p.setPen(pen > 0 ? QPen(tone.line, pen, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin) : QPen(Qt::NoPen));
    p.drawPath(path);
    p.restore();
}

void fillFlat(QPainter &p, const QPainterPath &path, const QColor &color)
{
    p.save();
    p.setPen(Qt::NoPen);
    p.setBrush(color);
    p.drawPath(path);
    p.restore();
}

void shadow(QPainter &p, const QPainterPath &path, qreal dy, int alpha)
{
    p.save();
    p.setPen(Qt::NoPen);
    p.setBrush(QColor(0, 0, 0, alpha / 2));
    p.drawPath(path.translated(0.4, dy + 0.6));
    p.setBrush(QColor(0, 0, 0, alpha));
    p.drawPath(path.translated(0.2, dy));
    p.restore();
}

void gloss(QPainter &p, const QPainterPath &path, qreal fraction, int alpha)
{
    p.save();
    p.setClipPath(path);
    const QRectF r = path.boundingRect();
    QLinearGradient g(r.topLeft(), QPointF(r.left(), r.top() + r.height() * fraction));
    g.setColorAt(0, QColor(255, 255, 255, alpha));
    g.setColorAt(1, QColor(255, 255, 255, 0));
    p.setPen(Qt::NoPen);
    p.setBrush(g);
    p.drawRect(QRectF(r.left(), r.top(), r.width(), r.height() * fraction));
    p.restore();
}

void line(QPainter &p, const QPointF &a, const QPointF &b, const QColor &color, qreal width)
{
    p.save();
    p.setPen(QPen(color, width, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin));
    p.drawLine(a, b);
    p.restore();
}

void text(QPainter &p, const QRectF &r, const QString &s, const QColor &color, qreal px, bool bold)
{
    p.save();
    QFont f(QStringLiteral("DejaVu Sans"));
    f.setPixelSize(qRound(px));
    f.setBold(bold);
    f.setHintingPreference(QFont::PreferNoHinting);
    p.setFont(f);
    p.setPen(color);
    p.drawText(r, Qt::AlignCenter, s);
    p.restore();
}

// ------------------------------------------------------------------ bases

void document(QPainter &p, const QRectF &r, bool lines)
{
    const qreal fold = r.width() * 0.3;
    QPainterPath page;
    page.moveTo(r.left(), r.top());
    page.lineTo(r.right() - fold, r.top());
    page.lineTo(r.right(), r.top() + fold);
    page.lineTo(r.right(), r.bottom());
    page.lineTo(r.left(), r.bottom());
    page.closeSubpath();
    shadow(p, page);
    fill(p, page, Paper);
    QPainterPath corner;
    corner.moveTo(r.right() - fold, r.top());
    corner.lineTo(r.right() - fold, r.top() + fold);
    corner.lineTo(r.right(), r.top() + fold);
    corner.closeSubpath();
    fill(p, corner, Gray);
    if (lines) {
        const QColor c = hex("#a7b6c6");
        qreal y = r.top() + fold + 3.5;
        line(p, QPointF(r.left() + 4.5, r.top() + 5.5), QPointF(r.right() - fold - 3, r.top() + 5.5), c, 1.7);
        if (r.top() + 10 < r.top() + fold + 1)
            line(p, QPointF(r.left() + 4.5, r.top() + 10), QPointF(r.right() - fold - 3, r.top() + 10), c, 1.7);
        int i = 0;
        for (; y < r.bottom() - 4; y += 4.6, ++i)
            line(p, QPointF(r.left() + 4.5, y), QPointF(r.right() - (i % 3 == 2 ? 10 : 4.5), y), c, 1.7);
    }
}

void folderBack(QPainter &p, const QRectF &r)
{
    const qreal tab = r.height() * 0.17;
    QPainterPath back = roundRect(QRectF(r.left(), r.top() + tab, r.width(), r.height() - tab), 2.2);
    QPainterPath t;
    t.moveTo(r.left(), r.top() + tab + 2);
    t.lineTo(r.left(), r.top() + 2);
    t.quadTo(r.left(), r.top(), r.left() + 2, r.top());
    t.lineTo(r.left() + r.width() * 0.36, r.top());
    t.lineTo(r.left() + r.width() * 0.46, r.top() + tab);
    t.lineTo(r.left() + r.width() * 0.6, r.top() + tab);
    t.lineTo(r.left() + r.width() * 0.6, r.top() + tab + 4);
    t.lineTo(r.left(), r.top() + tab + 4);
    t.closeSubpath();
    back = back.united(t);
    shadow(p, back);
    fill(p, back, FolderBack);
}

void folderFront(QPainter &p, const QRectF &r, bool open)
{
    const qreal top = r.top() + r.height() * 0.33;
    QPainterPath front;
    if (open) {
        front.moveTo(r.left() + r.width() * 0.16, top + 1);
        front.lineTo(r.right() + 1.5, top + 1);
        front.lineTo(r.right() - r.width() * 0.1, r.bottom());
        front.lineTo(r.left(), r.bottom());
        front.closeSubpath();
    } else {
        front = roundRect(QRectF(r.left(), top, r.width(), r.bottom() - top), 2.2);
    }
    fill(p, front, FolderFront);
    gloss(p, front, 0.35, 90);
}

void folder(QPainter &p, const QRectF &r, bool open)
{
    folderBack(p, r);
    if (open) {
        // A sheet inside, seen over the front's edge.
        QPainterPath sheet = roundRect(QRectF(r.left() + r.width() * 0.14, r.top() + r.height() * 0.2, r.width() * 0.74, r.height() * 0.5), 1);
        fill(p, sheet, Paper, 0.8);
    }
    folderFront(p, r, open);
}

void monitor(QPainter &p, const QRectF &r, const Tone &screen)
{
    const QRectF bezel(r.left(), r.top(), r.width(), r.height() * 0.76);
    // Stand: neck and foot.
    const qreal cx = r.center().x();
    QPainterPath neck;
    neck.moveTo(cx - r.width() * 0.08, bezel.bottom() - 1);
    neck.lineTo(cx + r.width() * 0.08, bezel.bottom() - 1);
    neck.lineTo(cx + r.width() * 0.11, r.bottom() - 2.5);
    neck.lineTo(cx - r.width() * 0.11, r.bottom() - 2.5);
    neck.closeSubpath();
    fill(p, neck, Steel, 0.8);
    QPainterPath foot = roundRect(QRectF(cx - r.width() * 0.25, r.bottom() - 3.5, r.width() * 0.5, 3.5), 1.5);
    shadow(p, foot, 1.0);
    fill(p, foot, Steel, 0.8);

    QPainterPath b = roundRect(bezel, 2.5);
    shadow(p, b);
    fill(p, b, Dark);
    const QRectF s = bezel.adjusted(2.4, 2.4, -2.4, -2.4);
    QPainterPath sp = roundRect(s, 1);
    fill(p, sp, screen, 0);
    // The wallpaper's light: a soft glow from the upper left.
    p.save();
    p.setClipPath(sp);
    QRadialGradient glow(QPointF(s.left() + s.width() * 0.35, s.top() + s.height() * 0.3), s.width() * 0.7);
    glow.setColorAt(0, QColor(255, 255, 255, 120));
    glow.setColorAt(1, QColor(255, 255, 255, 0));
    p.setPen(Qt::NoPen);
    p.setBrush(glow);
    p.drawRect(s);
    QPainterPath ray;
    ray.moveTo(s.left() + s.width() * 0.45, s.bottom());
    ray.lineTo(s.right(), s.top() + s.height() * 0.2);
    ray.lineTo(s.right(), s.top() + s.height() * 0.55);
    ray.lineTo(s.left() + s.width() * 0.75, s.bottom());
    ray.closeSubpath();
    p.setBrush(QColor(255, 255, 255, 40));
    p.drawPath(ray);
    p.restore();
}

void window(QPainter &p, const QRectF &r, const Tone &title)
{
    QPainterPath body = roundRect(r, 2.2);
    shadow(p, body);
    fill(p, body, Paper);
    const qreal th = qMax(5.0, r.height() * 0.2);
    p.save();
    p.setClipPath(body);
    QPainterPath bar;
    bar.addRect(QRectF(r.left(), r.top(), r.width(), th));
    fill(p, bar, title, 0);
    p.restore();
    p.save();
    p.setPen(QPen(Paper.line, 1.0));
    p.setBrush(Qt::NoBrush);
    p.drawPath(body);
    p.restore();
    // The three buttons of the title bar.
    for (int i = 0; i < 3; ++i)
        fillFlat(p, circle(QPointF(r.right() - 3.5 - i * 3.6, r.top() + th / 2), 1.0), QColor(255, 255, 255, 220));
}

void drive(QPainter &p, const QRectF &r)
{
    QPainterPath body = roundRect(r, 3);
    shadow(p, body);
    fill(p, body, Gray);
    const QRectF strip(r.left() + 1.5, r.top() + r.height() * 0.58, r.width() - 3, r.height() * 0.42 - 1.5);
    QPainterPath sp = roundRect(strip, 1.5);
    fill(p, sp, Steel, 0);
    gloss(p, body, 0.45, 140);
    // The activity light.
    const QPointF led(strip.right() - 4.5, strip.center().y());
    fillFlat(p, circle(led, 2.6), QColor(80, 255, 120, 70));
    QPainterPath l = circle(led, 1.6);
    fill(p, l, Green, 0.5);
    for (int i = 0; i < 4; ++i)
        line(p, QPointF(strip.left() + 4 + i * 3, strip.top() + 2.5), QPointF(strip.left() + 4 + i * 3, strip.bottom() - 2.5),
             QColor(255, 255, 255, 60), 1.2);
}

void gear(QPainter &p, const QPointF &c, qreal outer, int teeth, const Tone &tone)
{
    const qreal inner = outer * 0.74;
    QPolygonF poly;
    const qreal step = 2 * M_PI / teeth;
    for (int i = 0; i < teeth; ++i) {
        const qreal a = i * step;
        const qreal w1 = step * 0.30, w2 = step * 0.19;
        for (auto [ang, rad] : {std::pair{a - w1, inner}, std::pair{a - w2, outer}, std::pair{a + w2, outer}, std::pair{a + w1, inner}})
            poly << QPointF(c.x() + rad * qCos(ang), c.y() + rad * qSin(ang));
    }
    QPainterPath g;
    g.addPolygon(poly);
    g.closeSubpath();
    g = g.subtracted(circle(c, outer * 0.32));
    shadow(p, g);
    fill(p, g, tone);
    gloss(p, g, 0.5, 90);
}

void person(QPainter &p, const QPointF &head, qreal size, const Tone &tone)
{
    const qreal hr = size * 0.2;
    QPainterPath body;
    const qreal top = head.y() + hr * 0.9;
    const qreal w = size * 0.44;
    body.moveTo(head.x() - w, top + size * 0.62);
    body.cubicTo(head.x() - w, top + size * 0.1, head.x() - w * 0.55, top + size * 0.02, head.x(), top + size * 0.02);
    body.cubicTo(head.x() + w * 0.55, top + size * 0.02, head.x() + w, top + size * 0.1, head.x() + w, top + size * 0.62);
    body.closeSubpath();
    shadow(p, body);
    fill(p, body, tone);
    gloss(p, body, 0.5, 80);
    QPainterPath h = circle(head, hr);
    shadow(p, h);
    fill(p, h, tone);
    gloss(p, h, 0.6, 120);
}

void shield(QPainter &p, const QRectF &r, const Tone &tone)
{
    const qreal cx = r.center().x();
    QPainterPath s;
    s.moveTo(cx, r.top());
    s.cubicTo(cx + r.width() * 0.22, r.top() + r.height() * 0.1, r.right() - r.width() * 0.1, r.top() + r.height() * 0.1, r.right(),
              r.top() + r.height() * 0.1);
    s.lineTo(r.right(), r.top() + r.height() * 0.45);
    s.cubicTo(r.right(), r.top() + r.height() * 0.75, cx + r.width() * 0.22, r.bottom() - r.height() * 0.06, cx, r.bottom());
    s.cubicTo(cx - r.width() * 0.22, r.bottom() - r.height() * 0.06, r.left(), r.top() + r.height() * 0.75, r.left(),
              r.top() + r.height() * 0.45);
    s.lineTo(r.left(), r.top() + r.height() * 0.1);
    s.cubicTo(r.left() + r.width() * 0.1, r.top() + r.height() * 0.1, cx - r.width() * 0.22, r.top() + r.height() * 0.1, cx, r.top());
    s.closeSubpath();
    shadow(p, s);
    fill(p, s, tone);
    // The left half a shade lighter: the shield's bevel.
    p.save();
    p.setClipPath(s);
    p.setPen(Qt::NoPen);
    p.setBrush(QColor(255, 255, 255, 55));
    p.drawRect(QRectF(r.left(), r.top(), r.width() / 2, r.height()));
    p.restore();
}

void padlock(QPainter &p, const QRectF &r, bool open)
{
    const QRectF body(r.left(), r.top() + r.height() * 0.42, r.width(), r.height() * 0.58);
    const qreal sw = r.width() * 0.62;
    const QRectF arc(r.center().x() - sw / 2 + (open ? r.width() * 0.28 : 0), r.top() + (open ? -r.height() * 0.06 : 0), sw,
                     r.height() * 0.7);
    QPainterPath shackle;
    shackle.moveTo(arc.left(), body.top() + 1 - (open ? r.height() * 0.06 : 0));
    shackle.lineTo(arc.left(), arc.top() + sw / 2);
    shackle.arcTo(QRectF(arc.left(), arc.top(), sw, sw), 180, -180);
    shackle.lineTo(arc.right(), body.top() + 1);
    p.save();
    p.setBrush(Qt::NoBrush);
    p.setPen(QPen(Steel.line, r.width() * 0.2 + 1.6, Qt::SolidLine, Qt::FlatCap));
    p.drawPath(shackle);
    p.setPen(QPen(Steel.light, r.width() * 0.2, Qt::SolidLine, Qt::FlatCap));
    p.drawPath(shackle);
    p.restore();
    QPainterPath b = roundRect(body, 2.5);
    shadow(p, b);
    fill(p, b, Gold);
    gloss(p, b, 0.5, 120);
    QPainterPath hole = circle(QPointF(body.center().x(), body.center().y() - body.height() * 0.08), body.height() * 0.13);
    QPainterPath slot = roundRect(QRectF(body.center().x() - body.width() * 0.05, body.center().y() - body.height() * 0.05,
                                         body.width() * 0.1, body.height() * 0.3), 0.8);
    fillFlat(p, hole.united(slot), Gold.line.darker(140));
}

void magnifier(QPainter &p, const QPointF &lens, qreal r)
{
    const qreal a = qDegreesToRadians(45.0);
    const QPointF from(lens.x() + r * qCos(a), lens.y() + r * qSin(a));
    const QPointF to(lens.x() + r * 2.15 * qCos(a), lens.y() + r * 2.15 * qSin(a));
    line(p, from + QPointF(0.6, 1.2), to + QPointF(0.6, 1.2), QColor(0, 0, 0, 60), r * 0.55);
    line(p, from, to, Dark.line, r * 0.55);
    line(p, from, to, Dark.light, r * 0.36);
    QPainterPath glass = circle(lens, r);
    QRadialGradient g(lens - QPointF(r * 0.35, r * 0.35), r * 1.3);
    g.setColorAt(0, QColor(255, 255, 255, 235));
    g.setColorAt(1, QColor(150, 200, 245, 200));
    p.save();
    p.setBrush(g);
    p.setPen(QPen(Steel.line, r * 0.3 + 1.2));
    p.drawPath(glass);
    p.setPen(QPen(Steel.light, r * 0.3));
    p.drawPath(glass);
    p.restore();
}

void clockFace(QPainter &p, const QPointF &c, qreal r)
{
    QPainterPath rim = circle(c, r);
    shadow(p, rim);
    fill(p, rim, Blue);
    QPainterPath face = circle(c, r * 0.8);
    QRadialGradient g(c - QPointF(r * 0.3, r * 0.3), r);
    g.setColorAt(0, Qt::white);
    g.setColorAt(1, QColor(0xe4, 0xec, 0xf4));
    p.save();
    p.setPen(QPen(Blue.line, 0.8));
    p.setBrush(g);
    p.drawPath(face);
    p.restore();
    for (int i = 0; i < 12; ++i) {
        const qreal a = i * M_PI / 6;
        const qreal r1 = r * (i % 3 == 0 ? 0.6 : 0.67), r2 = r * 0.74;
        line(p, c + QPointF(r1 * qCos(a), r1 * qSin(a)), c + QPointF(r2 * qCos(a), r2 * qSin(a)), Dark.dark, i % 3 == 0 ? 1.4 : 0.9);
    }
    line(p, c, c + QPointF(0, -r * 0.55), Dark.dark, 2.0);
    line(p, c, c + QPointF(r * 0.4, r * 0.1), Dark.dark, 2.0);
    fillFlat(p, circle(c, 1.6), Red.dark);
}

void calendar(QPainter &p, const QRectF &r)
{
    QPainterPath body = roundRect(r, 2.5);
    shadow(p, body);
    fill(p, body, Paper);
    const qreal hh = r.height() * 0.27;
    p.save();
    p.setClipPath(body);
    QPainterPath head;
    head.addRect(QRectF(r.left(), r.top(), r.width(), hh));
    fill(p, head, Red, 0);
    p.restore();
    p.save();
    p.setPen(QPen(Paper.line, 1));
    p.setBrush(Qt::NoBrush);
    p.drawPath(body);
    p.restore();
    // Rings.
    for (qreal x : {r.left() + r.width() * 0.28, r.right() - r.width() * 0.28}) {
        line(p, QPointF(x, r.top() - 2), QPointF(x, r.top() + hh * 0.55), Steel.line, 3.0);
        line(p, QPointF(x, r.top() - 2), QPointF(x, r.top() + hh * 0.55), Steel.light, 1.6);
    }
    // Days.
    const int cols = 4, rows = 3;
    const qreal gx = r.left() + r.width() * 0.12, gy = r.top() + hh + r.height() * 0.1;
    const qreal cw = r.width() * 0.76 / cols, ch = (r.bottom() - gy - r.height() * 0.08) / rows;
    for (int y = 0; y < rows; ++y)
        for (int x = 0; x < cols; ++x)
            fillFlat(p, roundRect(QRectF(gx + x * cw + 0.8, gy + y * ch + 0.8, cw - 1.6, ch - 1.6), 0.6), hex("#c5d0db"));
}

void star(QPainter &p, const QPointF &c, qreal r, const Tone &tone)
{
    QPolygonF poly;
    for (int i = 0; i < 10; ++i) {
        const qreal a = -M_PI / 2 + i * M_PI / 5;
        const qreal rad = i % 2 ? r * 0.45 : r;
        poly << QPointF(c.x() + rad * qCos(a), c.y() + rad * qSin(a));
    }
    QPainterPath s;
    s.addPolygon(poly);
    s.closeSubpath();
    shadow(p, s, 1.0);
    fill(p, s, tone);
    gloss(p, s, 0.5, 120);
}

void sparkle(QPainter &p, const QPointF &c, qreal r)
{
    QPainterPath s;
    s.moveTo(c.x(), c.y() - r);
    s.quadTo(c.x() + r * 0.12, c.y() - r * 0.12, c.x() + r, c.y());
    s.quadTo(c.x() + r * 0.12, c.y() + r * 0.12, c.x(), c.y() + r);
    s.quadTo(c.x() - r * 0.12, c.y() + r * 0.12, c.x() - r, c.y());
    s.quadTo(c.x() - r * 0.12, c.y() - r * 0.12, c.x(), c.y() - r);
    fill(p, s, Yellow, 0.8);
}

void disc(QPainter &p, const QPointF &c, qreal r)
{
    QPainterPath d = circle(c, r).subtracted(circle(c, r * 0.18));
    shadow(p, d);
    QConicalGradient g(c, 30);
    g.setColorAt(0.0, hex("#e8eef5"));
    g.setColorAt(0.15, hex("#b7f0ff"));
    g.setColorAt(0.3, hex("#f6d7ff"));
    g.setColorAt(0.45, hex("#fff6c4"));
    g.setColorAt(0.6, hex("#d6e2ee"));
    g.setColorAt(0.75, hex("#c4ffd8"));
    g.setColorAt(0.9, hex("#ffd9e6"));
    g.setColorAt(1.0, hex("#e8eef5"));
    p.save();
    p.setBrush(g);
    p.setPen(QPen(Steel.dark, 0.9));
    p.drawPath(d);
    p.setBrush(QColor(255, 255, 255, 120));
    p.setPen(QPen(Steel.light, 0.7));
    p.drawPath(circle(c, r * 0.36).subtracted(circle(c, r * 0.18)));
    p.restore();
}

void wifiArcs(QPainter &p, const QPointF &base, qreal size, int lit, const QColor &on, const QColor &off)
{
    // A dot and three arcs, from the bottom up.
    fillFlat(p, circle(base, size * 0.09), lit >= 1 ? on : off);
    for (int i = 1; i <= 3; ++i) {
        const qreal rad = size * (0.1 + 0.27 * i);
        QPainterPath arc;
        arc.arcMoveTo(QRectF(base.x() - rad, base.y() - rad, 2 * rad, 2 * rad), 45);
        arc.arcTo(QRectF(base.x() - rad, base.y() - rad, 2 * rad, 2 * rad), 45, 90);
        p.save();
        p.setBrush(Qt::NoBrush);
        p.setPen(QPen(lit > i ? on : off, size * 0.13, Qt::SolidLine, Qt::RoundCap));
        p.drawPath(arc);
        p.restore();
    }
}

void arrowCircle(QPainter &p, const QPointF &c, qreal r, qreal angleDeg, const Tone &tone)
{
    QPainterPath b = circle(c, r);
    shadow(p, b);
    fill(p, b, tone);
    gloss(p, b, 0.55, 120);
    // The arrow points right, then is turned.
    QPainterPath a;
    const qreal s = r * 0.62;
    a.moveTo(s, 0);
    a.lineTo(0, -s * 0.85);
    a.lineTo(0, -s * 0.36);
    a.lineTo(-s, -s * 0.36);
    a.lineTo(-s, s * 0.36);
    a.lineTo(0, s * 0.36);
    a.lineTo(0, s * 0.85);
    a.closeSubpath();
    QTransform t;
    t.translate(c.x(), c.y());
    t.rotate(angleDeg);
    fillFlat(p, t.map(a), Qt::white);
}

void curvedArrow(QPainter &p, const QPointF &c, qreal r, qreal startDeg, qreal spanDeg, const QColor &color, qreal width)
{
    const QRectF box(c.x() - r, c.y() - r, 2 * r, 2 * r);
    QPainterPath arc;
    arc.arcMoveTo(box, startDeg);
    arc.arcTo(box, startDeg, spanDeg);
    // The head at the end, along the arc's direction.
    const qreal end = qDegreesToRadians(startDeg + spanDeg);
    const QPointF tip(c.x() + r * qCos(end), c.y() - r * qSin(end));
    const qreal dir = spanDeg > 0 ? 1 : -1;
    // Tangent (Qt's angles go counter-clockwise with y down).
    const QPointF tangent(-qSin(end) * dir, -qCos(end) * dir);
    const QPointF normal(qCos(end), -qSin(end));
    const qreal hl = width * 1.5, hw = width * 1.25;
    QPainterPath head;
    head.moveTo(tip + tangent * hl);
    head.lineTo(tip + normal * hw);
    head.lineTo(tip - normal * hw);
    head.closeSubpath();
    p.save();
    p.setBrush(Qt::NoBrush);
    p.setPen(QPen(QColor(0, 0, 0, 50), width, Qt::SolidLine, Qt::FlatCap));
    p.drawPath(arc.translated(0.4, 1.2));
    p.setPen(QPen(color.darker(130), width + 1.4, Qt::SolidLine, Qt::FlatCap));
    p.drawPath(arc);
    p.setPen(QPen(color, width, Qt::SolidLine, Qt::FlatCap));
    p.drawPath(arc);
    p.setPen(QPen(color.darker(130), 1.0, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin));
    p.setBrush(color);
    p.drawPath(head);
    p.restore();
}

void floppy(QPainter &p, const QRectF &r)
{
    QPainterPath body;
    const qreal ch = r.width() * 0.14;
    body.moveTo(r.left() + 2, r.top());
    body.lineTo(r.right() - ch, r.top());
    body.lineTo(r.right(), r.top() + ch);
    body.lineTo(r.right(), r.bottom() - 2);
    body.quadTo(r.right(), r.bottom(), r.right() - 2, r.bottom());
    body.lineTo(r.left() + 2, r.bottom());
    body.quadTo(r.left(), r.bottom(), r.left(), r.bottom() - 2);
    body.lineTo(r.left(), r.top() + 2);
    body.quadTo(r.left(), r.top(), r.left() + 2, r.top());
    shadow(p, body);
    fill(p, body, Blue);
    // The label, and the metal shutter.
    QPainterPath label = roundRect(QRectF(r.left() + r.width() * 0.16, r.top() + r.height() * 0.06, r.width() * 0.62, r.height() * 0.4), 1);
    fill(p, label, Paper, 0.8);
    for (int i = 0; i < 3; ++i)
        line(p, QPointF(r.left() + r.width() * 0.24, r.top() + r.height() * (0.17 + i * 0.1)),
             QPointF(r.left() + r.width() * 0.7, r.top() + r.height() * (0.17 + i * 0.1)), hex("#a7b6c6"), 1.2);
    QPainterPath shutter = roundRect(QRectF(r.left() + r.width() * 0.24, r.top() + r.height() * 0.6, r.width() * 0.52, r.height() * 0.4 - 1), 1);
    fill(p, shutter, Steel, 0.8);
    fillFlat(p, roundRect(QRectF(r.left() + r.width() * 0.52, r.top() + r.height() * 0.66, r.width() * 0.12, r.height() * 0.26), 0.6),
             Blue.dark);
    gloss(p, body, 0.4, 70);
}

void pencil(QPainter &p, const QPointF &tip, qreal length, qreal angleDeg)
{
    p.save();
    p.translate(tip);
    p.rotate(angleDeg);
    const qreal w = length * 0.24;
    QPainterPath body;
    body.addRect(QRectF(length * 0.22, -w / 2, length * 0.6, w));
    QPainterPath point;
    point.moveTo(0, 0);
    point.lineTo(length * 0.22, -w / 2);
    point.lineTo(length * 0.22, w / 2);
    point.closeSubpath();
    QPainterPath end = roundRect(QRectF(length * 0.82, -w / 2, length * 0.18, w), 1);
    fill(p, point, Brown, 0.7);
    fillFlat(p, circle(QPointF(length * 0.04, 0), w * 0.14), Dark.dark);
    fill(p, body, Yellow, 0.8);
    fill(p, end, Pink, 0.8);
    p.restore();
}

void plug(QPainter &p, const QRectF &r, bool socket)
{
    // An RJ45 plug (or the jack it goes in), contacts up.
    QPainterPath body = roundRect(r, 1.5);
    shadow(p, body);
    fill(p, body, socket ? Steel : Gray);
    if (!socket)
        gloss(p, body, 0.5, 120);
    const int n = 4;
    const qreal cw = r.width() * 0.6 / n;
    for (int i = 0; i < n; ++i)
        fillFlat(p, QPainterPath([&] {
                     QPainterPath c;
                     c.addRect(QRectF(r.left() + r.width() * 0.2 + i * cw + cw * 0.2, r.top() + 1.2, cw * 0.6, r.height() * 0.3));
                     return c;
                 }()),
                 Gold.dark);
}

void pcb(QPainter &p, const QRectF &r)
{
    QPainterPath board = roundRect(QRectF(r.left(), r.top(), r.width(), r.height() * 0.82), 1.5);
    shadow(p, board);
    fill(p, board, Green);
    // Gold edge connector.
    for (qreal x = r.left() + 3; x < r.right() - r.width() * 0.3; x += 2.6)
        fillFlat(p, roundRect(QRectF(x, r.bottom() - r.height() * 0.2, 1.6, r.height() * 0.2), 0.4), Gold.dark);
    // A chip and traces.
    QPainterPath chip = roundRect(QRectF(r.left() + r.width() * 0.12, r.top() + r.height() * 0.14, r.width() * 0.32, r.height() * 0.42), 1);
    fill(p, chip, Dark, 0.6);
    for (int i = 0; i < 3; ++i)
        line(p, QPointF(r.left() + r.width() * 0.5, r.top() + r.height() * (0.2 + i * 0.16)),
             QPointF(r.left() + r.width() * 0.66, r.top() + r.height() * (0.2 + i * 0.16)), Gold.light, 1.0);
}

void speaker(QPainter &p, const QRectF &r, int waves)
{
    // The speaker's body, its cone, and sound waves to the right.
    const qreal h = r.height();
    QPainterPath sp;
    sp.moveTo(r.left(), r.top() + h * 0.34);
    sp.lineTo(r.left() + r.width() * 0.2, r.top() + h * 0.34);
    sp.lineTo(r.left() + r.width() * 0.46, r.top() + h * 0.08);
    sp.lineTo(r.left() + r.width() * 0.46, r.bottom() - h * 0.08);
    sp.lineTo(r.left() + r.width() * 0.2, r.bottom() - h * 0.34);
    sp.lineTo(r.left(), r.bottom() - h * 0.34);
    sp.closeSubpath();
    shadow(p, sp);
    fill(p, sp, Steel);
    gloss(p, sp, 0.5, 110);
    for (int i = 1; i <= waves; ++i) {
        const qreal rad = r.width() * (0.12 + 0.14 * i);
        const QPointF c(r.left() + r.width() * 0.44, r.center().y());
        QPainterPath arc;
        arc.arcMoveTo(QRectF(c.x() - rad, c.y() - rad, 2 * rad, 2 * rad), -45);
        arc.arcTo(QRectF(c.x() - rad, c.y() - rad, 2 * rad, 2 * rad), -45, 90);
        p.save();
        p.setBrush(Qt::NoBrush);
        p.setPen(QPen(Blue.dark, 2.6, Qt::SolidLine, Qt::RoundCap));
        p.drawPath(arc);
        p.restore();
    }
}

void key(QPainter &p, const QPointF &ring, qreal size, qreal angleDeg)
{
    p.save();
    p.translate(ring);
    p.rotate(angleDeg);
    const qreal rr = size * 0.24;
    QPainterPath k = circle(QPointF(0, 0), rr).subtracted(circle(QPointF(-rr * 0.35, 0), rr * 0.3));
    QPainterPath shaft;
    shaft.addRect(QRectF(rr * 0.8, -size * 0.06, size * 0.72, size * 0.12));
    QPainterPath bits;
    bits.addRect(QRectF(size * 0.62, size * 0.04, size * 0.08, size * 0.14));
    bits.addRect(QRectF(size * 0.78, size * 0.04, size * 0.08, size * 0.2));
    k = k.united(shaft).united(bits);
    shadow(p, k);
    fill(p, k, Gold);
    gloss(p, k, 0.5, 120);
    p.restore();
}

// ----------------------------------------------------------------- badges

void badge(QPainter &p, Badge b, const QPointF &c, qreal r)
{
    const auto disk = [&](const Tone &t) {
        fillFlat(p, circle(c, r + 1.6), QColor(255, 255, 255, 235));
        QPainterPath d = circle(c, r);
        shadow(p, d, 0.8, 40);
        fill(p, d, t);
        gloss(p, d, 0.55, 110);
    };
    const auto bar = [&](qreal angle) {
        p.save();
        p.translate(c);
        p.rotate(angle);
        fillFlat(p, roundRect(QRectF(-r * 0.6, -r * 0.17, r * 1.2, r * 0.34), r * 0.1), Qt::white);
        p.restore();
    };
    switch (b) {
    case Badge::Plus:
        disk(Green);
        bar(0);
        bar(90);
        break;
    case Badge::Minus:
        disk(Red);
        bar(0);
        break;
    case Badge::Cross:
    case Badge::Error:
        disk(Red);
        bar(45);
        bar(-45);
        break;
    case Badge::Check: {
        disk(Green);
        QPainterPath ck;
        ck.moveTo(c + QPointF(-r * 0.5, 0));
        ck.lineTo(c + QPointF(-r * 0.12, r * 0.4));
        ck.lineTo(c + QPointF(r * 0.52, -r * 0.38));
        p.save();
        p.setBrush(Qt::NoBrush);
        p.setPen(QPen(Qt::white, r * 0.3, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin));
        p.drawPath(ck);
        p.restore();
        break;
    }
    case Badge::Info:
        disk(Blue);
        fillFlat(p, circle(c + QPointF(0, -r * 0.45), r * 0.16), Qt::white);
        fillFlat(p, roundRect(QRectF(c.x() - r * 0.13, c.y() - r * 0.18, r * 0.26, r * 0.72), r * 0.08), Qt::white);
        break;
    case Badge::Warning: {
        QPainterPath t;
        t.moveTo(c + QPointF(0, -r * 1.05));
        t.lineTo(c + QPointF(r * 1.1, r * 0.85));
        t.lineTo(c + QPointF(-r * 1.1, r * 0.85));
        t.closeSubpath();
        p.save();
        p.setPen(QPen(QColor(255, 255, 255, 235), 3.2, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin));
        p.drawPath(t);
        p.restore();
        shadow(p, t, 0.8, 40);
        p.save();
        QLinearGradient g(t.boundingRect().topLeft(), t.boundingRect().bottomLeft());
        g.setColorAt(0, Yellow.light);
        g.setColorAt(1, Yellow.dark);
        p.setBrush(g);
        p.setPen(QPen(Yellow.line, 1.2, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin));
        p.drawPath(t);
        p.restore();
        fillFlat(p, roundRect(QRectF(c.x() - r * 0.12, c.y() - r * 0.45, r * 0.24, r * 0.72), r * 0.1), hex("#202020"));
        fillFlat(p, circle(c + QPointF(0, r * 0.52), r * 0.14), hex("#202020"));
        break;
    }
    case Badge::Gear:
        fillFlat(p, circle(c, r + 1.2), QColor(255, 255, 255, 200));
        gear(p, c, r, 8, Steel);
        break;
    case Badge::Lock:
        padlock(p, QRectF(c.x() - r * 0.75, c.y() - r, r * 1.5, r * 2), false);
        break;
    case Badge::Play: {
        disk(Green);
        QPainterPath t;
        t.moveTo(c + QPointF(-r * 0.3, -r * 0.5));
        t.lineTo(c + QPointF(r * 0.55, 0));
        t.lineTo(c + QPointF(-r * 0.3, r * 0.5));
        t.closeSubpath();
        fillFlat(p, t, Qt::white);
        break;
    }
    case Badge::Arrow:
        fillFlat(p, circle(c, r + 1.6), QColor(255, 255, 255, 235));
        arrowCircle(p, c, r, 180, Blue);
        break;
    case Badge::Shield:
        shield(p, QRectF(c.x() - r * 0.85, c.y() - r, r * 1.7, r * 2.05), Blue);
        break;
    case Badge::Terminal: {
        QPainterPath t = roundRect(QRectF(c.x() - r, c.y() - r * 0.8, r * 2, r * 1.6), 2);
        fillFlat(p, t.translated(0, 0), QColor(255, 255, 255, 235));
        QPainterPath in = roundRect(QRectF(c.x() - r + 1, c.y() - r * 0.8 + 1, r * 2 - 2, r * 1.6 - 2), 1.5);
        fill(p, in, Dark, 0.8);
        QPainterPath prompt;
        prompt.moveTo(c + QPointF(-r * 0.6, -r * 0.35));
        prompt.lineTo(c + QPointF(-r * 0.15, 0));
        prompt.lineTo(c + QPointF(-r * 0.6, r * 0.35));
        p.save();
        p.setBrush(Qt::NoBrush);
        p.setPen(QPen(hex("#7dff9a"), 1.6, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin));
        p.drawPath(prompt);
        p.restore();
        line(p, c + QPointF(0, r * 0.38), c + QPointF(r * 0.6, r * 0.38), Qt::white, 1.6);
        break;
    }
    case Badge::Pencil:
        pencil(p, c + QPointF(-r * 0.85, r * 0.85), r * 2.4, -45);
        break;
    case Badge::Star:
        star(p, c, r * 1.05, Yellow);
        break;
    }
}

} // namespace Paint
