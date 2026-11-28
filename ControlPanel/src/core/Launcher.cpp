#include "core/Launcher.h"

#include "lcp/Elevation.h"

#include <QCoreApplication>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QIcon>
#include <QProcess>
#include <QSaveFile>
#include <QRegularExpression>
#include <QStandardPaths>

#include <algorithm>
#include <sys/stat.h>
#include <unistd.h>

namespace {

QString iconsFolder()
{
    return Lcp::desktopHome() + QStringLiteral("/.local/share/icons/hicolor/scalable/apps");
}

QString entryName(const QString &program)
{
    return QStringLiteral("linuxcp-%1.desktop").arg(program);
}

/// As root in the desktop user's home: give back what we made.
void giveToDesktopUser(const QString &path)
{
    if (!Lcp::isRoot())
        return;
    struct stat home;
    if (::stat(QFile::encodeName(Lcp::desktopHome()).constData(), &home) == 0)
        if (::chown(QFile::encodeName(path).constData(), home.st_uid, home.st_gid) != 0)
            return;
}

bool mkpathFor(const QString &dir)
{
    // Each folder made, from the home down, belongs to its user.
    QStringList made;
    for (QString d = dir; !QFileInfo::exists(d) && d.startsWith(Lcp::desktopHome() + u'/'); d = QFileInfo(d).absolutePath())
        made.prepend(d);
    if (!QDir().mkpath(dir))
        return false;
    for (const QString &d : made)
        giveToDesktopUser(d);
    return true;
}

bool writeFile(const QString &path, const QByteArray &data, QString *error)
{
    QSaveFile f(path);
    if (!f.open(QIODevice::WriteOnly)) {
        *error = QStringLiteral("%1: %2").arg(path, f.errorString());
        return false;
    }
    f.write(data);
    if (!f.commit()) {
        *error = QStringLiteral("%1: %2").arg(path, f.errorString());
        return false;
    }
    giveToDesktopUser(path);
    return true;
}

QByteArray desktopEntry(const QString &name, const QString &generic, const QString &comment, const QString &exec,
                        const QString &icon, const QStringList &keywords, const QString &categories)
{
    QString s = QStringLiteral("[Desktop Entry]\nType=Application\nVersion=1.0\nName=%1\n").arg(name);
    if (!generic.isEmpty())
        s += QStringLiteral("GenericName=%1\n").arg(generic);
    s += QStringLiteral("Comment=%1\nExec=%2\nIcon=%3\nTerminal=false\nCategories=%4\nKeywords=%5;\nStartupNotify=true\n"
                        "# Put here by the LinuxCP Control Panel (File > Add to Start Menu); it also takes it out again.\n"
                        "X-LinuxCP=true\n")
             .arg(comment, exec, icon, categories, keywords.join(u';'));
    return s.toUtf8();
}

QString quoteExec(const QString &path)
{
    // Desktop Entry Exec quoting: spaces and the like in double quotes.
    if (!path.contains(QRegularExpression(QStringLiteral("[\\s\"'\\\\$`]"))))
        return path;
    QString q = path;
    q.replace(u'\\', QStringLiteral("\\\\")).replace(u'"', QStringLiteral("\\\"")).replace(u'$', QStringLiteral("\\$")).replace(u'`', QStringLiteral("\\`"));
    return u'"' + q + u'"';
}

} // namespace

QString Launcher::programPath(const Lcp::Component &component)
{
    const QString here = QDir(QCoreApplication::applicationDirPath()).filePath(component.program);
    if (QFileInfo(here).isExecutable())
        return here;
    return QStandardPaths::findExecutable(component.program);
}

bool Launcher::start(const Lcp::Component &component, QString *error)
{
    const QString path = programPath(component);
    if (path.isEmpty()) {
        *error = QStringLiteral("%1 (%2) is not installed next to the Control Panel or on the PATH.")
                     .arg(component.title, component.program);
        return false;
    }
    if (!QProcess::startDetached(path, {})) {
        *error = QStringLiteral("%1 could not be started.").arg(path);
        return false;
    }
    return true;
}

const Lcp::Component *Launcher::byCommand(const QString &text)
{
    QString t = text.trimmed().toLower();
    if (t.endsWith(QLatin1String(".exe")))
        t.chop(4);
    if (t.isEmpty())
        return nullptr;
    for (const Lcp::Component &c : Lcp::components()) {
        QString win = c.windowsName.toLower();
        if (t == win || t == win.section(u'.', 0, 0) || t == c.title.toLower() || t == c.program)
            return &c;
        for (const QString &k : c.keywords)
            if (t == k.toLower() && (k.contains(u'.') || k == QLatin1String("regedit") || k == QLatin1String("regedt32")
                                     || k == QLatin1String("hdwwiz") || k == QLatin1String("netplwiz")))
                return &c; // the Windows commands among the keywords
    }
    return nullptr;
}

QList<const Lcp::Component *> Launcher::search(const QString &text)
{
    const QString t = text.trimmed();
    QList<QPair<int, const Lcp::Component *>> scored;
    for (const Lcp::Component &c : Lcp::components()) {
        int score = 0;
        if (c.title.startsWith(t, Qt::CaseInsensitive))
            score = 100;
        else if (c.title.contains(t, Qt::CaseInsensitive))
            score = 80;
        else if (c.windowsName.startsWith(t, Qt::CaseInsensitive))
            score = 70;
        else if (c.windowsName.contains(t, Qt::CaseInsensitive))
            score = 60; // "msc" finds every .msc
        else if (std::any_of(c.keywords.begin(), c.keywords.end(), [&](const QString &k) { return k.startsWith(t, Qt::CaseInsensitive); }))
            score = 50;
        else if (std::any_of(c.keywords.begin(), c.keywords.end(), [&](const QString &k) { return k.contains(t, Qt::CaseInsensitive); }))
            score = 40;
        else if (c.description.contains(t, Qt::CaseInsensitive) || c.category.contains(t, Qt::CaseInsensitive))
            score = 30;
        if (score)
            scored << qMakePair(score, &c);
    }
    std::stable_sort(scored.begin(), scored.end(), [](const auto &a, const auto &b) { return a.first > b.first; });
    QList<const Lcp::Component *> out;
    for (const auto &s : scored)
        out << s.second;
    return out;
}

QString Launcher::applicationsFolder()
{
    return Lcp::desktopHome() + QStringLiteral("/.local/share/applications");
}

QStringList Launcher::menuEntries()
{
    QStringList out{entryName(QStringLiteral("controlpanel"))};
    for (const Lcp::Component &c : Lcp::components())
        if (!programPath(c).isEmpty())
            out << entryName(c.program);
    return out;
}

bool Launcher::inStartMenu()
{
    return QFileInfo::exists(applicationsFolder() + u'/' + entryName(QStringLiteral("controlpanel")));
}

bool Launcher::addToStartMenu(QString *error)
{
    const QString apps = applicationsFolder();
    if (!mkpathFor(apps)) {
        *error = QStringLiteral("%1 could not be created.").arg(apps);
        return false;
    }
    const QString self = QCoreApplication::applicationFilePath();
    if (!writeFile(apps + u'/' + entryName(QStringLiteral("controlpanel")),
                   desktopEntry(QStringLiteral("Control Panel"), QStringLiteral("System Settings"),
                                QStringLiteral("Adjust your computer's settings: the LinuxCP tools"), quoteExec(self),
                                QStringLiteral("preferences-system"),
                                {QStringLiteral("control"), QStringLiteral("control panel"), QStringLiteral("settings"),
                                 QStringLiteral("LinuxCP")},
                                QStringLiteral("Settings;Qt;")),
                   error))
        return false;
    for (const Lcp::Component &c : Lcp::components()) {
        const QString path = programPath(c);
        if (path.isEmpty())
            continue;
        // An icon the theme does not have (ConfigEdit's) comes from our resources.
        QString icon = c.icon;
        if (!QIcon::hasThemeIcon(c.icon) && QFileInfo::exists(QStringLiteral(":/icons/%1.svg").arg(c.icon))) {
            if (!mkpathFor(iconsFolder()))
                return false;
            QFile res(QStringLiteral(":/icons/%1.svg").arg(c.icon));
            res.open(QIODevice::ReadOnly);
            if (!writeFile(iconsFolder() + QStringLiteral("/linuxcp-%1.svg").arg(c.icon), res.readAll(), error))
                return false;
            icon = QStringLiteral("linuxcp-%1").arg(c.icon);
        }
        QStringList keywords = c.keywords;
        keywords.prepend(c.windowsName);
        keywords.removeDuplicates();
        if (!writeFile(apps + u'/' + entryName(c.program),
                       desktopEntry(c.title, QString(), c.description, quoteExec(path), icon, keywords,
                                    // One main category each, or the menu shows it twice.
                                    c.administrativeTool ? QStringLiteral("System;Qt;") : QStringLiteral("Settings;Qt;")),
                       error))
            return false;
    }
    return true;
}

bool Launcher::removeFromStartMenu(QString *error)
{
    // Only what carries our mark.
    const QDir apps(applicationsFolder());
    for (const QString &f : apps.entryList({QStringLiteral("linuxcp-*.desktop")}, QDir::Files)) {
        QFile file(apps.filePath(f));
        if (file.open(QIODevice::ReadOnly) && file.readAll().contains("\nX-LinuxCP=true")) {
            file.close();
            if (!file.remove()) {
                *error = QStringLiteral("%1: %2").arg(file.fileName(), file.errorString());
                return false;
            }
        }
    }
    const QDir icons(iconsFolder());
    for (const QString &f : icons.entryList({QStringLiteral("linuxcp-*.svg")}, QDir::Files))
        QFile::remove(icons.filePath(f));
    return true;
}
