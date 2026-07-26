#include "ui/PropertiesDialog.h"

#include "core/Report.h"
#include "ui/IconProvider.h"
#include "ui/PropertyTable.h"
#include "ui/TextOutputPane.h"

#include <QApplication>
#include <QClipboard>
#include <QDialogButtonBox>
#include <QFileInfo>
#include <QFontDatabase>
#include <QFrame>
#include <QGridLayout>
#include <QHBoxLayout>
#include <QLabel>
#include <QPushButton>
#include <QScrollArea>
#include <QTabWidget>
#include <QTextBrowser>
#include <QVBoxLayout>

using Section = DeviceDetail::Section;

namespace {

// A read-only multi-line field that still allows selection and copying.
QLabel *valueLabel(const QString &text)
{
    auto *label = new QLabel(text.isEmpty() ? QStringLiteral("—") : text);
    label->setTextInteractionFlags(Qt::TextSelectableByMouse | Qt::TextSelectableByKeyboard);
    label->setWordWrap(true);
    return label;
}

QLabel *keyLabel(const QString &text)
{
    auto *label = new QLabel(text);
    QFont f = label->font();
    f.setBold(true);
    label->setFont(f);
    label->setAlignment(Qt::AlignRight | Qt::AlignTop);
    return label;
}

} // namespace

// --------------------------------------------------------------- construction

PropertiesDialog::PropertiesDialog(const DevicePtr &device,
                                   const DeviceScanner::Snapshot *snapshot, IconProvider *icons,
                                   QWidget *parent)
    : QDialog(parent), m_icons(icons)
{
    Q_ASSERT(device);
    const DeviceInfo &d = *device;

    const bool warning = d.status == DeviceStatus::NoDriver;
    const QIcon icon = icons ? icons->deviceIcon(d.category,
                                                 warning ? IconProvider::Overlay::Warning
                                                         : IconProvider::Overlay::None)
                             : QIcon();

    buildChrome(QStringLiteral("%1 — Properties").arg(d.displayName), d.subtitle(), icon);

    m_tabs->addTab(buildGeneralPage(d.displayName, d.classDescription, d.vendorName,
                                    d.locationText.isEmpty() ? d.sysPath : d.locationText,
                                    d.statusSummary(), warning, icon),
                   QStringLiteral("General"));

    addTablePage(QStringLiteral("Details"),
                 DeviceDetail::groups(d, Section::Identification, snapshot));
    addTablePage(QStringLiteral("Bus"), DeviceDetail::groups(d, Section::BusDetails, snapshot));
    addTablePage(QStringLiteral("Driver"), DeviceDetail::groups(d, Section::Driver, snapshot));
    addTablePage(QStringLiteral("Resources"),
                 DeviceDetail::groups(d, Section::Resources, snapshot));
    addTablePage(QStringLiteral("Power"), DeviceDetail::groups(d, Section::Power, snapshot));
    addTablePage(QStringLiteral("Topology"),
                 DeviceDetail::groups(d, Section::Topology, snapshot));

    // sysfs page combines the raw attributes with the uevent payload.
    QVector<PropertyGroup> raw = DeviceDetail::groups(d, Section::SysfsAttributes, snapshot);
    raw += DeviceDetail::groups(d, Section::Uevent, snapshot);
    addTablePage(QStringLiteral("sysfs"), raw);

    addToolsPage(deviceCommands(d));

    resize(860, 680);
}

PropertiesDialog::PropertiesDialog(const SystemProfile &profile,
                                   const DeviceScanner::Snapshot *snapshot, IconProvider *icons,
                                   QWidget *parent)
    : QDialog(parent), m_icons(icons)
{
    Q_UNUSED(snapshot);
    const QIcon icon = icons ? icons->categoryIcon(Category::Computer) : QIcon();

    buildChrome(QStringLiteral("%1 — Properties").arg(profile.hostname),
                QStringLiteral("%1  •  %2  •  %3")
                    .arg(profile.distribution, profile.kernelRelease, profile.architecture),
                icon);

    QString status = QStringLiteral("%1 devices enumerated from sysfs.")
                         .arg(profile.deviceCount);
    if (profile.problemCount > 0) {
        status += QStringLiteral("\n%1 device(s) have no driver bound and are flagged in the tree.")
                      .arg(profile.problemCount);
    } else {
        status += QStringLiteral("\nEvery enumerated device has a driver bound.");
    }

    m_tabs->addTab(buildGeneralPage(profile.prettyName,
                                    profile.chassisType.isEmpty()
                                        ? QStringLiteral("Computer")
                                        : profile.chassisType,
                                    profile.systemVendor, profile.boardName, status,
                                    profile.problemCount > 0, icon),
                   QStringLiteral("General"));

    addTablePage(QStringLiteral("Details"), profile.propertyGroups());
    addToolsPage(systemCommands());

    resize(860, 680);
}

void PropertiesDialog::buildChrome(const QString &title, const QString &subtitle,
                                   const QIcon &icon)
{
    setWindowTitle(title);
    setAttribute(Qt::WA_DeleteOnClose);
    setWindowFlag(Qt::Window);
    if (!icon.isNull())
        setWindowIcon(icon);

    m_tabs = new QTabWidget(this);
    m_tabs->setDocumentMode(true);

    auto *buttons = new QDialogButtonBox(QDialogButtonBox::Close, this);
    auto *copyAll = buttons->addButton(QStringLiteral("Copy all"),
                                       QDialogButtonBox::ActionRole);
    connect(copyAll, &QPushButton::clicked, this, &PropertiesDialog::copyEverything);
    connect(buttons, &QDialogButtonBox::rejected, this, &QDialog::close);

    auto *header = new QLabel(subtitle, this);
    header->setWordWrap(true);
    header->setStyleSheet(QStringLiteral("color: palette(mid); padding: 2px 4px;"));

    auto *layout = new QVBoxLayout(this);
    layout->addWidget(header);
    layout->addWidget(m_tabs, 1);
    layout->addWidget(buttons);

    connect(m_tabs, &QTabWidget::currentChanged, this, &PropertiesDialog::onTabChanged);
}

QWidget *PropertiesDialog::buildGeneralPage(const QString &heading, const QString &deviceType,
                                           const QString &manufacturer, const QString &location,
                                           const QString &status, bool warning,
                                           const QIcon &icon)
{
    auto *page = new QWidget;
    auto *layout = new QVBoxLayout(page);
    layout->setContentsMargins(12, 12, 12, 12);
    layout->setSpacing(12);

    // Icon + name banner, like the Windows General tab.
    auto *banner = new QHBoxLayout;
    auto *iconLabel = new QLabel;
    iconLabel->setPixmap(icon.pixmap(48, 48));
    iconLabel->setFixedSize(56, 56);
    iconLabel->setAlignment(Qt::AlignCenter);

    auto *nameLabel = new QLabel(heading);
    QFont nameFont = nameLabel->font();
    nameFont.setPointSizeF(nameFont.pointSizeF() * 1.25);
    nameFont.setBold(true);
    nameLabel->setFont(nameFont);
    nameLabel->setWordWrap(true);
    nameLabel->setTextInteractionFlags(Qt::TextSelectableByMouse);

    banner->addWidget(iconLabel);
    banner->addWidget(nameLabel, 1);
    layout->addLayout(banner);

    auto *line = new QFrame;
    line->setFrameShape(QFrame::HLine);
    line->setFrameShadow(QFrame::Sunken);
    layout->addWidget(line);

    auto *grid = new QGridLayout;
    grid->setColumnStretch(1, 1);
    grid->setHorizontalSpacing(14);
    grid->setVerticalSpacing(8);
    int row = 0;
    grid->addWidget(keyLabel(QStringLiteral("Device type:")), row, 0);
    grid->addWidget(valueLabel(deviceType), row++, 1);
    grid->addWidget(keyLabel(QStringLiteral("Manufacturer:")), row, 0);
    grid->addWidget(valueLabel(manufacturer), row++, 1);
    grid->addWidget(keyLabel(QStringLiteral("Location:")), row, 0);
    grid->addWidget(valueLabel(location), row++, 1);
    layout->addLayout(grid);

    auto *statusTitle = new QLabel(QStringLiteral("Device status"));
    QFont statusFont = statusTitle->font();
    statusFont.setBold(true);
    statusTitle->setFont(statusFont);
    layout->addWidget(statusTitle);

    auto *statusBox = new QTextBrowser;
    statusBox->setPlainText(status);
    statusBox->setMinimumHeight(120);
    if (warning) {
        statusBox->setStyleSheet(
            QStringLiteral("QTextBrowser { border: 1px solid #c08a00; }"));
    }
    layout->addWidget(statusBox, 1);

    return page;
}

void PropertiesDialog::addTablePage(const QString &title, const QVector<PropertyGroup> &groups)
{
    // Skip pages that would be entirely empty rather than showing a blank tab.
    bool any = false;
    for (const PropertyGroup &g : groups) {
        if (!g.isEmpty()) {
            any = true;
            break;
        }
    }
    if (!any)
        return;

    auto *table = new PropertyTable;
    table->setGroups(groups);
    m_tables.append(table);
    m_tabs->addTab(table, title);
}

void PropertiesDialog::addToolsPage(const QVector<ToolRunner::Command> &commands)
{
    if (commands.isEmpty())
        return;
    m_toolsPane = new TextOutputPane;
    m_toolsPane->setCommands(commands);
    m_toolsTabIndex = m_tabs->addTab(m_toolsPane, QStringLiteral("Tools"));
}

void PropertiesDialog::onTabChanged(int index)
{
    // Run the first command only once the user actually opens the Tools tab, so
    // opening a property sheet never spawns a process.
    if (index == m_toolsTabIndex && m_toolsPane && !m_toolsPane->hasRun())
        m_toolsPane->runCurrent();
}

void PropertiesDialog::copyEverything()
{
    QStringList parts;
    parts << windowTitle() << QString();
    for (PropertyTable *table : m_tables) {
        const QString text = table->toPlainText();
        if (!text.trimmed().isEmpty())
            parts << text;
    }
    if (m_toolsPane && !m_toolsPane->currentOutput().trimmed().isEmpty())
        parts << QStringLiteral("[Tool output]") << m_toolsPane->currentOutput();
    QApplication::clipboard()->setText(parts.join(QLatin1Char('\n')));
}

// ------------------------------------------------------------------- commands

QVector<ToolRunner::Command> PropertiesDialog::deviceCommands(const DeviceInfo &d) const
{
    QVector<ToolRunner::Command> cmds;

    switch (d.bus) {
    case BusType::Pci:
        cmds.append({QStringLiteral("lspci — verbose, this device"),
                     QStringLiteral("lspci"),
                     {QStringLiteral("-vvv"), QStringLiteral("-nn"), QStringLiteral("-s"),
                      d.pciSlot},
                     QStringLiteral("Capability decoding is more complete when run as root."),
                     false});
        cmds.append({QStringLiteral("lspci — kernel drivers and modules"),
                     QStringLiteral("lspci"),
                     {QStringLiteral("-k"), QStringLiteral("-nn"), QStringLiteral("-s"), d.pciSlot},
                     {},
                     false});
        cmds.append({QStringLiteral("lspci — bus tree"),
                     QStringLiteral("lspci"),
                     {QStringLiteral("-tvnn")},
                     {},
                     false});
        break;

    case BusType::Usb: {
        const QString bus = d.attr(QStringLiteral("busnum"));
        const QString dev = d.attr(QStringLiteral("devnum"));
        if (!bus.isEmpty() && !dev.isEmpty()) {
            // lsusb -s wants zero-padded bus:device.
            const QString spec = QStringLiteral("%1:%2")
                                     .arg(bus.toInt(), 3, 10, QLatin1Char('0'))
                                     .arg(dev.toInt(), 3, 10, QLatin1Char('0'));
            cmds.append({QStringLiteral("lsusb — verbose, this device"),
                         QStringLiteral("lsusb"),
                         {QStringLiteral("-v"), QStringLiteral("-s"), spec},
                         QStringLiteral("Full descriptor dumps generally require root."),
                         false});
        }
        cmds.append({QStringLiteral("lsusb — device by ID"),
                     QStringLiteral("lsusb"),
                     {QStringLiteral("-v"), QStringLiteral("-d"),
                      QStringLiteral("%1:%2")
                          .arg(d.usbVendorId, 4, 16, QLatin1Char('0'))
                          .arg(d.usbProductId, 4, 16, QLatin1Char('0'))},
                     {},
                     false});
        cmds.append({QStringLiteral("lsusb — topology tree"),
                     QStringLiteral("lsusb"),
                     {QStringLiteral("-t")},
                     {},
                     false});
        break;
    }

    case BusType::Block: {
        const QString node = d.devNodes.isEmpty() ? QString() : d.devNodes.first();
        if (!node.isEmpty()) {
            cmds.append({QStringLiteral("lsblk — all columns"),
                         QStringLiteral("lsblk"),
                         {QStringLiteral("-O"), node},
                         {},
                         false});
            cmds.append({QStringLiteral("hdparm — identify device"),
                         QStringLiteral("hdparm"),
                         {QStringLiteral("-I"), node},
                         QStringLiteral("Reads the ATA IDENTIFY page; needs root."),
                         true});
            cmds.append({QStringLiteral("smartctl — SMART health"),
                         QStringLiteral("smartctl"),
                         {QStringLiteral("-a"), node},
                         QStringLiteral("From smartmontools; needs root."),
                         true});
        }
        break;
    }

    case BusType::Net:
        cmds.append({QStringLiteral("ip — interface detail"),
                     QStringLiteral("ip"),
                     {QStringLiteral("-d"), QStringLiteral("addr"), QStringLiteral("show"),
                      QStringLiteral("dev"), d.kernelName},
                     {},
                     false});
        cmds.append({QStringLiteral("ethtool — link settings"),
                     QStringLiteral("ethtool"),
                     {d.kernelName},
                     {},
                     false});
        cmds.append({QStringLiteral("ethtool — driver information"),
                     QStringLiteral("ethtool"),
                     {QStringLiteral("-i"), d.kernelName},
                     {},
                     false});
        cmds.append({QStringLiteral("ethtool — statistics"),
                     QStringLiteral("ethtool"),
                     {QStringLiteral("-S"), d.kernelName},
                     {},
                     false});
        break;

    case BusType::I2c: {
        cmds.append({QStringLiteral("i2cdetect — list adapters"),
                     QStringLiteral("i2cdetect"),
                     {QStringLiteral("-l")},
                     QStringLiteral("Part of the i2c-tools package."),
                     false});
        // "i2c-3" -> bus number 3
        const QString number = d.kernelName.startsWith(QLatin1String("i2c-"))
                                   ? d.kernelName.mid(4)
                                   : QString();
        if (!number.isEmpty()) {
            cmds.append({QStringLiteral("i2cdetect — scan this bus"),
                         QStringLiteral("i2cdetect"),
                         {QStringLiteral("-y"), number},
                         QStringLiteral("Probes every address on the bus. Needs root, and can "
                                        "disturb devices that dislike being probed."),
                         true});
        }
        break;
    }

    case BusType::Input:
        cmds.append({QStringLiteral("evtest — device capabilities"),
                     QStringLiteral("evtest"),
                     {QStringLiteral("--query"), d.devNodes.isEmpty() ? QString()
                                                                      : d.devNodes.first(),
                      QStringLiteral("EV_KEY"), QStringLiteral("0")},
                     QStringLiteral("Needs read access to the event device."),
                     true});
        break;

    case BusType::Drm:
        cmds.append({QStringLiteral("modetest — KMS state"),
                     QStringLiteral("modetest"),
                     {},
                     QStringLiteral("From libdrm-tests; requires DRM master or root."),
                     true});
        break;

    default:
        break;
    }

    // udevadm works for every sysfs device and is the single most informative
    // command available, so it is always offered.
    cmds.append({QStringLiteral("udevadm — all properties"),
                 QStringLiteral("udevadm"),
                 {QStringLiteral("info"), QStringLiteral("--query=all"),
                  QStringLiteral("--path=") + d.sysPath},
                 {},
                 false});
    cmds.append({QStringLiteral("udevadm — attribute walk (parents too)"),
                 QStringLiteral("udevadm"),
                 {QStringLiteral("info"), QStringLiteral("--attribute-walk"),
                  QStringLiteral("--path=") + d.sysPath},
                 QStringLiteral("Shows this device and every parent, with the attributes udev "
                                "rules can match on."),
                 false});

    if (!d.moduleName.isEmpty()) {
        cmds.append({QStringLiteral("modinfo — module details"),
                     QStringLiteral("modinfo"),
                     {d.moduleName},
                     {},
                     false});
    }

    cmds.append({QStringLiteral("dmesg — kernel messages mentioning this device"),
                 QStringLiteral("dmesg"),
                 {QStringLiteral("--color=never")},
                 QStringLiteral("Unfiltered kernel log; use the find box below to search for "
                                "the driver or device name. Often restricted to root."),
                 true});

    return cmds;
}

QVector<ToolRunner::Command> PropertiesDialog::systemCommands()
{
    QVector<ToolRunner::Command> cmds;
    cmds.append({QStringLiteral("lspci — everything, verbose"),
                 QStringLiteral("lspci"),
                 {QStringLiteral("-vvv"), QStringLiteral("-nn")},
                 {},
                 false});
    cmds.append({QStringLiteral("lspci — bus tree"),
                 QStringLiteral("lspci"),
                 {QStringLiteral("-tvnn")},
                 {},
                 false});
    cmds.append({QStringLiteral("lsusb — everything, verbose"),
                 QStringLiteral("lsusb"),
                 {QStringLiteral("-v")},
                 {},
                 false});
    cmds.append({QStringLiteral("lsusb — topology tree"),
                 QStringLiteral("lsusb"),
                 {QStringLiteral("-t")},
                 {},
                 false});
    cmds.append({QStringLiteral("lsblk — all columns"),
                 QStringLiteral("lsblk"),
                 {QStringLiteral("-O")},
                 {},
                 false});
    cmds.append({QStringLiteral("lscpu — processor topology"),
                 QStringLiteral("lscpu"),
                 {},
                 {},
                 false});
    cmds.append({QStringLiteral("lsmod — loaded modules"),
                 QStringLiteral("lsmod"),
                 {},
                 {},
                 false});
    cmds.append({QStringLiteral("i2cdetect — I2C/SMBus adapters"),
                 QStringLiteral("i2cdetect"),
                 {QStringLiteral("-l")},
                 QStringLiteral("Part of the i2c-tools package."),
                 false});
    cmds.append({QStringLiteral("dmidecode — SMBIOS/DMI tables"),
                 QStringLiteral("dmidecode"),
                 {},
                 QStringLiteral("The only way to see per-DIMM memory detail, slot population "
                                "and full board data. Requires root."),
                 true});
    cmds.append({QStringLiteral("ip — network interfaces"),
                 QStringLiteral("ip"),
                 {QStringLiteral("-d"), QStringLiteral("addr")},
                 {},
                 false});
    cmds.append({QStringLiteral("/proc/interrupts"),
                 QStringLiteral("cat"),
                 {QStringLiteral("/proc/interrupts")},
                 {},
                 false});
    cmds.append({QStringLiteral("/proc/ioports"),
                 QStringLiteral("cat"),
                 {QStringLiteral("/proc/ioports")},
                 QStringLiteral("Addresses are shown as zero unless read as root."),
                 false});
    cmds.append({QStringLiteral("/proc/iomem"),
                 QStringLiteral("cat"),
                 {QStringLiteral("/proc/iomem")},
                 QStringLiteral("Addresses are shown as zero unless read as root."),
                 false});
    cmds.append({QStringLiteral("dmesg — kernel log"),
                 QStringLiteral("dmesg"),
                 {QStringLiteral("--color=never")},
                 QStringLiteral("Often restricted to root by kernel.dmesg_restrict."),
                 true});
    return cmds;
}
