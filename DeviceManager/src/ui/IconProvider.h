#pragma once

#include "core/Category.h"

#include <QHash>
#include <QIcon>
#include <QString>

// Supplies icons without shipping any asset files.
//
// Freedesktop theme icons are used when the running desktop provides them;
// otherwise a tinted glyph badge is painted on the fly. Either way every
// category always has a usable icon, including on bare window managers.
class IconProvider
{
public:
    enum class Overlay {
        None,
        Warning,  // the Device Manager "!" for a device with no driver
        Disabled, // greyed out
    };

    IconProvider();

    QIcon categoryIcon(Category category);
    QIcon deviceIcon(Category category, Overlay overlay = Overlay::None);

    // Toolbar/menu icon: first available of themeNames, else a painted glyph.
    QIcon actionIcon(const QString &themeNames, QChar glyph,
                     const QString &accent = QStringLiteral("#4a5568"));

    // True when the desktop supplied a real icon theme; the UI uses this to
    // decide whether to show icons in menus.
    bool hasThemeIcons() const { return m_hasTheme; }

private:
    QIcon lookupTheme(const QString &names) const;
    QIcon paintBadge(const QString &accent, QChar glyph) const;
    QIcon applyOverlay(const QIcon &base, Overlay overlay) const;

    QHash<int, QIcon> m_categoryCache;
    QHash<int, QIcon> m_overlayCache; // category << 4 | overlay
    QHash<QString, QIcon> m_actionCache;
    bool m_hasTheme = false;
};
