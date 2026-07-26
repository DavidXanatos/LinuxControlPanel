#pragma once

#include "core/DeviceInfo.h"
#include "core/SystemProfile.h"

#include <QWidget>

class IconProvider;
class QLabel;
class QPushButton;
class QTextBrowser;

// The side panel that summarises whatever is selected, so the common questions
// ("what driver is that?", "where is it?") are answered without opening the
// property sheet.
class DeviceSummaryPane : public QWidget
{
    Q_OBJECT

public:
    explicit DeviceSummaryPane(IconProvider *icons, QWidget *parent = nullptr);

    void showDevice(const DevicePtr &device);
    void showSystem(const SystemProfile &profile);
    void showNothing(const QString &message = {});

signals:
    void propertiesRequested();

private:
    void setHeader(const QString &title, const QString &subtitle, const QIcon &icon);

    IconProvider *m_icons;
    QLabel *m_iconLabel;
    QLabel *m_titleLabel;
    QLabel *m_subtitleLabel;
    QTextBrowser *m_body;
    QPushButton *m_propertiesButton;
};
