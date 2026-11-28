#pragma once

#include <QString>

//
// How the suite's windows look, for all of its tools at once: the widget
// style -- the desktop's own, or Qt's Fusion, which is the same everywhere --
// and the icons -- the desktop's icon theme, or the suite's built-in ones,
// drawn in the Windows look.
//
// Kept in the desktop user's ~/.config/LinuxControlPanel/Appearance.conf, so
// a root window (pkexec, sudo) looks as the user chose too. Each tool applies
// it at start (setupApplication); the Control Panel's Appearance applet also
// applies it to itself at once.
//
namespace Lcp {

struct Appearance
{
    enum class Style { Native, Fusion };
    enum class Icons { System, BuiltIn };

    Style style = Style::Native;
    Icons icons = Icons::System;

    bool operator==(const Appearance &o) const { return style == o.style && icons == o.icons; }
    bool operator!=(const Appearance &o) const { return !(*this == o); }
};

QString appearanceFile();
Appearance loadAppearance();
bool saveAppearance(const Appearance &appearance, QString *error = nullptr);

/// Makes the running application look as \a appearance says. The first call
/// remembers the desktop's own style and icon theme to come back to.
void applyAppearance(const Appearance &appearance);

/// What "native" means here: the style and icon theme the desktop gave (or
/// the installed theme taken where it gave none).
QString nativeStyleName();
QString systemIconThemeName();
/// The built-in icon theme's name and folder (in the resources).
QString builtInIconThemeName();
QString builtInIconPath(const QString &icon);

} // namespace Lcp
