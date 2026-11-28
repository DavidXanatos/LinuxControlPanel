#pragma once

#include <QList>
#include <QString>
#include <QStringList>

namespace Lcp {

//
// The tools of the suite, for the Control Panel: what each is called here and
// on Windows, its program, icon and category, and the words that find it.
//
struct Component
{
    QString program;        // "devicemanager", in the same folder as the Control Panel ("" for an applet)
    QString title;          // "Device Manager"
    QString windowsName;    // "devmgmt.msc"
    QString description;
    QString icon;           // theme icon name (ConfigEdit brings its own)
    QString category;       // one of categories()
    bool administrativeTool = false; // in the start menu's System section (else Settings)
    QStringList keywords;
    QString folder;         // a folders() id: shown inside that folder instead ("" = none)
    QString applet;         // built into the Control Panel ("appearance"): opened there, no program
};

//
// A folder groups tools the Control Panel would otherwise list one by one,
// as Windows groups its administrative tools under "Windows Tools". It shows
// in its category and in the icon views, once it holds a tool.
//
struct Folder
{
    QString id;             // what Component::folder names
    QString title;
    QString description;
    QString icon;
    QString category;
};

const QList<Component> &components();
const QList<Folder> &folders();
const Folder *folder(const QString &id);
/// The tools in folder \a id.
QList<const Component *> folderMembers(const QString &id);
/// Windows' Control Panel categories that the suite has tools for.
QStringList categories();
QString categoryDescription(const QString &category);
QString categoryIcon(const QString &category);

} // namespace Lcp
