#include "ui/IconProvider.h"

#include <QLinearGradient>
#include <QPainter>
#include <QPainterPath>
#include <QPixmap>

namespace {

constexpr int kIconSize = 32;

QColor mix(const QColor &a, const QColor &b, double t)
{
    return QColor::fromRgbF(a.redF() * (1 - t) + b.redF() * t,
                            a.greenF() * (1 - t) + b.greenF() * t,
                            a.blueF() * (1 - t) + b.blueF() * t);
}

} // namespace

IconProvider::IconProvider()
{
    // A theme is usable if it can resolve a couple of very common names.
    m_hasTheme = !QIcon::fromTheme(QStringLiteral("computer")).isNull()
                 || !QIcon::fromTheme(QStringLiteral("drive-harddisk")).isNull();
}

QIcon IconProvider::lookupTheme(const QString &names) const
{
    if (!m_hasTheme)
        return {};
    const auto candidates = names.split(QLatin1Char(';'), Qt::SkipEmptyParts);
    for (const QString &name : candidates) {
        QIcon icon = QIcon::fromTheme(name.trimmed());
        if (!icon.isNull() && !icon.availableSizes().isEmpty())
            return icon;
    }
    return {};
}

QIcon IconProvider::paintBadge(const QString &accent, QChar glyph) const
{
    QIcon icon;
    // Two sizes keep it crisp at both list and dialog scales.
    for (int size : {16, 32, 64}) {
        QPixmap pm(size, size);
        pm.fill(Qt::transparent);

        QPainter p(&pm);
        p.setRenderHints(QPainter::Antialiasing | QPainter::TextAntialiasing);

        const QColor base(accent);
        const qreal inset = size * 0.06;
        const QRectF rect(inset, inset, size - 2 * inset, size - 2 * inset);
        const qreal radius = size * 0.22;

        QLinearGradient grad(rect.topLeft(), rect.bottomRight());
        grad.setColorAt(0.0, mix(base, Qt::white, 0.22));
        grad.setColorAt(1.0, mix(base, Qt::black, 0.18));

        QPainterPath path;
        path.addRoundedRect(rect, radius, radius);
        p.fillPath(path, grad);

        p.setPen(QPen(mix(base, Qt::black, 0.35), qMax(1.0, size / 32.0)));
        p.drawPath(path);

        QFont f = p.font();
        f.setPixelSize(int(size * 0.58));
        f.setBold(true);
        p.setFont(f);
        p.setPen(QColor(255, 255, 255, 235));
        p.drawText(rect, Qt::AlignCenter, QString(glyph));
        p.end();

        icon.addPixmap(pm);
    }
    return icon;
}

QIcon IconProvider::applyOverlay(const QIcon &base, Overlay overlay) const
{
    if (overlay == Overlay::None || base.isNull())
        return base;

    QIcon result;
    for (int size : {16, 32, 64}) {
        QPixmap pm = base.pixmap(size, size);
        if (pm.isNull())
            continue;

        if (overlay == Overlay::Disabled) {
            QPixmap faded(pm.size());
            faded.fill(Qt::transparent);
            QPainter p(&faded);
            p.setOpacity(0.45);
            p.drawPixmap(0, 0, pm);
            p.end();
            result.addPixmap(faded);
            continue;
        }

        // Warning: a yellow triangle with an exclamation mark, bottom-right,
        // mirroring the Device Manager convention.
        QPainter p(&pm);
        p.setRenderHints(QPainter::Antialiasing | QPainter::TextAntialiasing);

        const qreal s = pm.width();
        const qreal badge = s * 0.62;
        const QPointF origin(s - badge, s - badge);

        QPolygonF triangle;
        triangle << QPointF(origin.x() + badge / 2, origin.y() + badge * 0.06)
                 << QPointF(origin.x() + badge * 0.97, origin.y() + badge * 0.94)
                 << QPointF(origin.x() + badge * 0.03, origin.y() + badge * 0.94);

        p.setPen(QPen(QColor(0x7a, 0x53, 0x00), qMax(1.0, s / 32.0)));
        p.setBrush(QColor(0xf7, 0xc4, 0x1f));
        p.drawPolygon(triangle);

        if (s >= 24) {
            QFont f = p.font();
            f.setPixelSize(int(badge * 0.62));
            f.setBold(true);
            p.setFont(f);
            p.setPen(QColor(0x40, 0x2b, 0x00));
            p.drawText(QRectF(origin.x(), origin.y() + badge * 0.18, badge, badge * 0.82),
                       Qt::AlignCenter, QStringLiteral("!"));
        }
        p.end();
        result.addPixmap(pm);
    }
    return result.isNull() ? base : result;
}

QIcon IconProvider::categoryIcon(Category category)
{
    const int key = static_cast<int>(category);
    if (const auto it = m_categoryCache.constFind(key); it != m_categoryCache.constEnd())
        return *it;

    const CategoryMeta &meta = categoryMeta(category);
    QIcon icon = lookupTheme(meta.themeIcons);
    if (icon.isNull())
        icon = paintBadge(meta.accent, meta.glyph);

    m_categoryCache.insert(key, icon);
    return icon;
}

QIcon IconProvider::deviceIcon(Category category, Overlay overlay)
{
    const int key = (static_cast<int>(category) << 4) | static_cast<int>(overlay);
    if (const auto it = m_overlayCache.constFind(key); it != m_overlayCache.constEnd())
        return *it;

    const QIcon icon = applyOverlay(categoryIcon(category), overlay);
    m_overlayCache.insert(key, icon);
    return icon;
}

QIcon IconProvider::actionIcon(const QString &themeNames, QChar glyph, const QString &accent)
{
    const QString key = themeNames + QLatin1Char('#') + glyph;
    if (const auto it = m_actionCache.constFind(key); it != m_actionCache.constEnd())
        return *it;

    QIcon icon = lookupTheme(themeNames);
    if (icon.isNull())
        icon = paintBadge(accent, glyph);
    m_actionCache.insert(key, icon);
    return icon;
}
