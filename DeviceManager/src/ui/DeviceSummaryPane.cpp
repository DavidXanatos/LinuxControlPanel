#include "ui/DeviceSummaryPane.h"

#include "core/SysfsUtil.h"
#include "ui/IconProvider.h"

#include <QFrame>
#include <QHBoxLayout>
#include <QLabel>
#include <QPushButton>
#include <QTextBrowser>
#include <QVBoxLayout>

namespace {

// Emits a row with the value escaped. Use rawRow() when the value is markup.
QString rawRow(const QString &key, const QString &valueHtml)
{
    if (valueHtml.isEmpty())
        return {};
    return QStringLiteral("<tr><th align='left' valign='top'>%1</th><td valign='top'>%2</td></tr>")
        .arg(key.toHtmlEscaped(), valueHtml);
}

QString row(const QString &key, const QString &value, bool mono = false)
{
    if (value.isEmpty())
        return {};
    const QString cell = mono
                             ? QStringLiteral("<code>%1</code>").arg(value.toHtmlEscaped())
                             : value.toHtmlEscaped();
    return rawRow(key, cell);
}

QString table(const QString &caption, const QStringList &rows)
{
    QStringList kept = rows;
    kept.removeAll(QString());
    if (kept.isEmpty())
        return {};
    return QStringLiteral("<h4>%1</h4><table width='100%%' cellspacing='0' cellpadding='2'>%2"
                          "</table>")
        .arg(caption.toHtmlEscaped(), kept.join(QString()));
}

const char *kStyle =
    "<style>"
    "h4{margin:10px 0 2px;font-size:1em}"
    "th{width:38%;font-weight:600;padding-right:6px}"
    "code{font-family:ui-monospace,monospace}"
    ".warn{color:#b06000;font-weight:600}"
    ".ok{color:#3a7a3a}"
    "</style>";

} // namespace

DeviceSummaryPane::DeviceSummaryPane(IconProvider *icons, QWidget *parent)
    : QWidget(parent),
      m_icons(icons),
      m_iconLabel(new QLabel(this)),
      m_titleLabel(new QLabel(this)),
      m_subtitleLabel(new QLabel(this)),
      m_body(new QTextBrowser(this)),
      m_propertiesButton(new QPushButton(QStringLiteral("Properties…"), this))
{
    m_iconLabel->setFixedSize(40, 40);
    m_iconLabel->setAlignment(Qt::AlignCenter);

    QFont titleFont = m_titleLabel->font();
    titleFont.setBold(true);
    m_titleLabel->setFont(titleFont);
    m_titleLabel->setWordWrap(true);
    m_titleLabel->setTextInteractionFlags(Qt::TextSelectableByMouse);

    m_subtitleLabel->setWordWrap(true);
    m_subtitleLabel->setStyleSheet(QStringLiteral("color: palette(mid);"));

    m_body->setOpenExternalLinks(false);
    m_body->setFrameShape(QFrame::NoFrame);

    auto *titleColumn = new QVBoxLayout;
    titleColumn->setSpacing(1);
    titleColumn->addWidget(m_titleLabel);
    titleColumn->addWidget(m_subtitleLabel);

    auto *header = new QHBoxLayout;
    header->addWidget(m_iconLabel);
    header->addLayout(titleColumn, 1);

    auto *layout = new QVBoxLayout(this);
    layout->setContentsMargins(8, 8, 8, 8);
    layout->addLayout(header);
    layout->addWidget(m_body, 1);
    layout->addWidget(m_propertiesButton);

    connect(m_propertiesButton, &QPushButton::clicked, this,
            &DeviceSummaryPane::propertiesRequested);

    showNothing();
}

void DeviceSummaryPane::setHeader(const QString &title, const QString &subtitle,
                                  const QIcon &icon)
{
    m_titleLabel->setText(title);
    m_subtitleLabel->setText(subtitle);
    m_iconLabel->setPixmap(icon.pixmap(32, 32));
}

void DeviceSummaryPane::showNothing(const QString &message)
{
    setHeader(QStringLiteral("No selection"), QString(), QIcon());
    m_body->setHtml(QStringLiteral("%1<p style='color:palette(mid)'>%2</p>")
                        .arg(QLatin1String(kStyle),
                             message.isEmpty()
                                 ? QStringLiteral("Select a device in the tree to see a summary "
                                                  "here. Double-click for the full property "
                                                  "sheet.")
                                 : message.toHtmlEscaped()));
    m_propertiesButton->setEnabled(false);
}

void DeviceSummaryPane::showSystem(const SystemProfile &profile)
{
    setHeader(profile.hostname,
              profile.productName.isEmpty() ? profile.distribution
                                            : QStringLiteral("%1 %2").arg(profile.systemVendor,
                                                                          profile.productName),
              m_icons ? m_icons->categoryIcon(Category::Computer) : QIcon());

    QStringList html;
    html << QLatin1String(kStyle);
    html << table(QStringLiteral("System"),
                  {row(QStringLiteral("Manufacturer"), profile.systemVendor),
                   row(QStringLiteral("Product"), profile.productName),
                   row(QStringLiteral("Chassis"), profile.chassisType),
                   row(QStringLiteral("Mainboard"),
                       QStringLiteral("%1 %2").arg(profile.boardVendor, profile.boardName).trimmed()),
                   row(QStringLiteral("Firmware"),
                       QStringLiteral("%1 %2").arg(profile.biosVendor, profile.biosVersion).trimmed()),
                   row(QStringLiteral("Virtualisation"), profile.virtualization)});
    html << table(QStringLiteral("Operating system"),
                  {row(QStringLiteral("Distribution"), profile.distribution),
                   row(QStringLiteral("Kernel"), profile.kernelRelease, true),
                   row(QStringLiteral("Architecture"), profile.architecture),
                   row(QStringLiteral("Uptime"), profile.uptime)});
    html << table(QStringLiteral("Processor and memory"),
                  {row(QStringLiteral("CPU"), profile.cpuModel),
                   row(QStringLiteral("Logical CPUs"),
                       profile.cpuLogicalCount ? QString::number(profile.cpuLogicalCount)
                                               : QString()),
                   row(QStringLiteral("Memory"),
                       profile.memTotalBytes ? Sysfs::formatBytes(profile.memTotalBytes)
                                             : QString())});
    html << table(QStringLiteral("Inventory"),
                  {row(QStringLiteral("Devices"), QString::number(profile.deviceCount)),
                   rawRow(QStringLiteral("Needing attention"),
                          profile.problemCount > 0
                              ? QStringLiteral("<span class='warn'>%1</span>")
                                    .arg(profile.problemCount)
                              : QStringLiteral("<span class='ok'>none</span>"))});

    m_body->setHtml(html.join(QString()));
    m_propertiesButton->setEnabled(true);
}

void DeviceSummaryPane::showDevice(const DevicePtr &device)
{
    if (!device) {
        showNothing();
        return;
    }
    const DeviceInfo &d = *device;

    const bool warning = d.status == DeviceStatus::NoDriver;
    setHeader(d.displayName, categoryTitle(d.category),
              m_icons ? m_icons->deviceIcon(d.category, warning ? IconProvider::Overlay::Warning
                                                                : IconProvider::Overlay::None)
                      : QIcon());

    QStringList html;
    html << QLatin1String(kStyle);

    const QString statusHtml =
        warning ? QStringLiteral("<span class='warn'>%1</span>").arg(deviceStatusName(d.status))
                : QStringLiteral("<span class='ok'>%1</span>").arg(deviceStatusName(d.status));

    html << table(QStringLiteral("Overview"),
                  {row(QStringLiteral("Class"), d.classDescription),
                   row(QStringLiteral("Manufacturer"), d.vendorName),
                   row(QStringLiteral("Model"), d.modelName),
                   row(QStringLiteral("Bus"), busTypeName(d.bus)),
                   row(QStringLiteral("Location"), d.locationText),
                   rawRow(QStringLiteral("Status"), statusHtml)});

    html << table(QStringLiteral("Driver"),
                  {row(QStringLiteral("Driver"),
                       d.hasDriver ? d.driver : QStringLiteral("none bound")),
                   row(QStringLiteral("Module"), d.moduleName),
                   row(QStringLiteral("Modalias"), d.modalias, true)});

    QStringList kernelRows;
    kernelRows << row(QStringLiteral("Kernel name"), d.kernelName, true);
    kernelRows << row(QStringLiteral("Subsystem"), d.subsystem);
    kernelRows << row(QStringLiteral("Device nodes"),
                      d.devNodes.join(QStringLiteral(", ")), true);
    kernelRows << row(QStringLiteral("sysfs"), d.sysPath, true);
    if (!d.serial.isEmpty())
        kernelRows << row(QStringLiteral("Serial"), d.serial, true);
    html << table(QStringLiteral("Kernel"), kernelRows);

    if (!d.resources.isEmpty()) {
        QStringList resourceRows;
        int shown = 0;
        for (const DeviceResource &r : d.resources) {
            if (shown++ >= 6) {
                resourceRows << row(QStringLiteral("…"),
                                    QStringLiteral("%1 more (see Resources tab)")
                                        .arg(d.resources.size() - 6));
                break;
            }
            resourceRows << row(r.kindName(), r.rangeText(), true);
        }
        html << table(QStringLiteral("Resources"), resourceRows);
    }

    m_body->setHtml(html.join(QString()));
    m_propertiesButton->setEnabled(true);
}
