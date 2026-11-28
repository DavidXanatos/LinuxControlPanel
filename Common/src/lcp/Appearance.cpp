#include "lcp/Appearance.h"

#include "lcp/Elevation.h"

#include <QApplication>
#include <QDir>
#include <QFileInfo>
#include <QIcon>
#include <QSettings>
#include <QStyle>
#include <QStyleFactory>

namespace {

const char *const kThemeName = "linuxcp";
const char *const kThemeRoot = ":/lcp/icons";

QString s_nativeStyle;
QString s_desktopTheme; // what the desktop set, "" or "hicolor" when nothing
QString s_systemTheme;  // that, or an installed one taken in its place
bool s_captured = false;

bool themeInstalled(const QString &name)
{
    for (const QString &dir : QIcon::themeSearchPaths())
        if (QFileInfo::exists(dir + u'/' + name + QStringLiteral("/index.theme")))
            return true;
    return QFileInfo::exists(QStringLiteral("/usr/share/icons/%1/index.theme").arg(name));
}

void capture()
{
    if (s_captured)
        return;
    s_captured = true;
    s_nativeStyle = QApplication::style() ? QApplication::style()->name() : QString();
    s_desktopTheme = QIcon::themeName();
    s_systemTheme = s_desktopTheme;
    // Without a desktop's platform theme (a root window, a bare X server) Qt
    // knows no icon theme and draws almost none: take an installed one.
    if (s_systemTheme.isEmpty() || s_systemTheme == QLatin1String("hicolor")) {
        s_systemTheme.clear();
        for (const char *candidate : {"breeze", "Adwaita", "oxygen"}) {
            if (themeInstalled(QLatin1String(candidate))) {
                s_systemTheme = QLatin1String(candidate);
                break;
            }
        }
    }
}

void useBuiltInIcons()
{
    QStringList paths = QIcon::themeSearchPaths();
    if (!paths.contains(QLatin1String(kThemeRoot))) {
        paths.prepend(QLatin1String(kThemeRoot));
        QIcon::setThemeSearchPaths(paths);
    }
    // What the suite does not draw itself comes from the system's theme.
    QIcon::setFallbackThemeName(s_systemTheme.isEmpty() ? QStringLiteral("hicolor") : s_systemTheme);
    QIcon::setThemeName(QLatin1String(kThemeName));
}

QString key(Lcp::Appearance::Style s)
{
    return s == Lcp::Appearance::Style::Fusion ? QStringLiteral("fusion") : QStringLiteral("native");
}

QString key(Lcp::Appearance::Icons i)
{
    return i == Lcp::Appearance::Icons::BuiltIn ? QStringLiteral("builtin") : QStringLiteral("system");
}

} // namespace

QString Lcp::appearanceFile()
{
    return desktopHome() + QStringLiteral("/.config/LinuxControlPanel/Appearance.conf");
}

Lcp::Appearance Lcp::loadAppearance()
{
    Appearance a;
    const QSettings s(appearanceFile(), QSettings::IniFormat);
    if (s.value(QStringLiteral("Appearance/style")).toString() == QLatin1String("fusion"))
        a.style = Appearance::Style::Fusion;
    if (s.value(QStringLiteral("Appearance/icons")).toString() == QLatin1String("builtin"))
        a.icons = Appearance::Icons::BuiltIn;
    return a;
}

bool Lcp::saveAppearance(const Appearance &appearance, QString *error)
{
    const QString file = appearanceFile();
    if (!makePathForDesktopUser(QFileInfo(file).absolutePath())) {
        if (error)
            *error = QStringLiteral("%1 could not be created.").arg(QFileInfo(file).absolutePath());
        return false;
    }
    {
        QSettings s(file, QSettings::IniFormat);
        s.setValue(QStringLiteral("Appearance/style"), key(appearance.style));
        s.setValue(QStringLiteral("Appearance/icons"), key(appearance.icons));
        s.sync();
        if (s.status() != QSettings::NoError) {
            if (error)
                *error = QStringLiteral("%1 could not be written.").arg(file);
            return false;
        }
    }
    giveToDesktopUser(file); // as root: still the user's file
    return true;
}

void Lcp::applyAppearance(const Appearance &appearance)
{
    if (!qobject_cast<QApplication *>(QCoreApplication::instance()))
        return;
    capture();

    // Style: only changed when it differs, so "native" at start leaves the
    // desktop's choice (and -style, QT_STYLE_OVERRIDE) exactly as it is.
    const QString current = QApplication::style() ? QApplication::style()->name() : QString();
    const QString wanted = appearance.style == Appearance::Style::Fusion ? QStringLiteral("fusion") : s_nativeStyle.toLower();
    if (!wanted.isEmpty() && current.compare(wanted, Qt::CaseInsensitive) != 0) {
        if (QStyle *style = QStyleFactory::create(wanted))
            QApplication::setStyle(style);
    }

    // Icons. The desktop's theme is left to the desktop (KDE draws its icons
    // through its own engine) unless it gave none.
    if (appearance.icons == Appearance::Icons::BuiltIn || s_systemTheme.isEmpty()) {
        useBuiltInIcons();
    } else if (QIcon::themeName() != s_systemTheme) {
        QIcon::setThemeName(s_systemTheme);
    }
}

QString Lcp::nativeStyleName()
{
    capture();
    return s_nativeStyle;
}

QString Lcp::systemIconThemeName()
{
    capture();
    return s_systemTheme;
}

QString Lcp::builtInIconThemeName()
{
    return QLatin1String(kThemeName);
}

QString Lcp::builtInIconPath(const QString &icon)
{
    return QStringLiteral("%1/%2/50x50/%3.png").arg(QLatin1String(kThemeRoot), QLatin1String(kThemeName), icon);
}
