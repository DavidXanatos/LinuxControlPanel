#pragma once

#include "core/DeviceInfo.h"
#include "core/DeviceScanner.h"
#include "core/SystemProfile.h"
#include "core/ToolRunner.h"

#include <QDialog>
#include <QVector>

class IconProvider;
class PropertyTable;
class TextOutputPane;
class QTabWidget;

// The per-device property sheet: the "open a window with tabs" part of the
// request. Two flavours share the layout — one for a device, one for the machine
// as a whole (the root node).
class PropertiesDialog : public QDialog
{
    Q_OBJECT

public:
    PropertiesDialog(const DevicePtr &device, const DeviceScanner::Snapshot *snapshot,
                     IconProvider *icons, QWidget *parent = nullptr);

    PropertiesDialog(const SystemProfile &profile, const DeviceScanner::Snapshot *snapshot,
                     IconProvider *icons, QWidget *parent = nullptr);

private slots:
    void onTabChanged(int index);
    void copyEverything();

private:
    void buildChrome(const QString &title, const QString &subtitle, const QIcon &icon);
    void addTablePage(const QString &title, const QVector<PropertyGroup> &groups);
    void addToolsPage(const QVector<ToolRunner::Command> &commands);
    QWidget *buildGeneralPage(const QString &heading, const QString &deviceType,
                              const QString &manufacturer, const QString &location,
                              const QString &status, bool warning, const QIcon &icon);

    // Device-scoped inspection commands, chosen from what the bus supports.
    QVector<ToolRunner::Command> deviceCommands(const DeviceInfo &device) const;
    static QVector<ToolRunner::Command> systemCommands();

    QTabWidget *m_tabs = nullptr;
    TextOutputPane *m_toolsPane = nullptr;
    int m_toolsTabIndex = -1;
    QVector<PropertyTable *> m_tables;
    IconProvider *m_icons = nullptr;
};
