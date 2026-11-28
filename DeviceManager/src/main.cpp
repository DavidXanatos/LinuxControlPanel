#include "ui/MainWindow.h"

#include "lcp/AppShell.h"

#include <QApplication>
#include <QCommandLineParser>
#include <QGuiApplication>
#include <QTextStream>
#include <QTimer>

#include <memory>

#include "core/Classifier.h"
#include "core/DeviceScanner.h"
#include "core/Report.h"
#include "core/SystemProfile.h"

namespace {

// Headless report generation, useful for diffing a machine's hardware over time
// or attaching to a bug report without opening the GUI.
int runHeadlessReport(bool html, bool includeHidden)
{
    const DeviceScanner::Snapshot snapshot = DeviceScanner::scan();
    SystemProfile profile = SystemProfile::gather();
    profile.deviceCount = snapshot.devices.size();
    // Count only what the report will actually list.
    for (const DevicePtr &d : snapshot.devices) {
        if (d->status != DeviceStatus::NoDriver)
            continue;
        if (!includeHidden && Classifier::isPlumbing(*d))
            continue;
        ++profile.problemCount;
    }

    Report::Options options;
    options.includeHidden = includeHidden;

    QTextStream out(stdout);
    out << (html ? Report::toHtml(snapshot, profile, options)
                 : Report::toPlainText(snapshot, profile, options))
        << Qt::endl;
    return 0;
}

} // namespace

int main(int argc, char *argv[])
{
    //
    // The report path touches nothing from QtGui, and a QApplication aborts
    // when it cannot open a display. Since a scripted report is most often run
    // exactly there - over ssh, in a container, on a headless Pi - decide which
    // application object to build before creating one.
    //
    bool wantsReport = false;
    for (int i = 1; i < argc; ++i) {
        const QString arg = QString::fromLocal8Bit(argv[i]);
        if (arg == QLatin1String("-r") || arg == QLatin1String("--report"))
            wantsReport = true;
    }

    std::unique_ptr<QCoreApplication> app;
    if (wantsReport)
        app = std::make_unique<QCoreApplication>(argc, argv);
    else
        app = std::make_unique<QApplication>(argc, argv);

    // Its settings have always been under ~/.config/DeviceManager/: kept there.
    Lcp::setupApplication(QStringLiteral("Device Manager"), QStringLiteral("devicemanager"), QStringLiteral("DeviceManager"));

    QCommandLineParser parser;
    parser.setApplicationDescription(
        QStringLiteral("Windows-style Device Manager for Linux.\n\n"
                       "Builds a single hierarchical view of the machine from /sys/devices, "
                       "naming devices with the distribution's pci.ids/usb.ids/pnp.ids tables. "
                       "lspci, lsusb, udevadm, dmidecode and friends are invoked on demand for "
                       "the deep-detail panes."));
    parser.addHelpOption();
    parser.addVersionOption();

    const QCommandLineOption reportOption(
        {QStringLiteral("r"), QStringLiteral("report")},
        QStringLiteral("Print a full device report to stdout and exit."));
    const QCommandLineOption htmlOption(
        QStringLiteral("html"),
        QStringLiteral("With --report, emit HTML instead of plain text."));
    const QCommandLineOption hiddenOption(
        QStringLiteral("all"),
        QStringLiteral("Include hidden kernel plumbing devices."));


    parser.addOption(reportOption);
    parser.addOption(htmlOption);
    parser.addOption(hiddenOption);
    Lcp::addElevatedReadyOption(parser);
    parser.process(*app);

    if (parser.isSet(reportOption))
        return runHeadlessReport(parser.isSet(htmlOption), parser.isSet(hiddenOption));

    MainWindow window;
    window.show();
    Lcp::signalReadyIfAsked(parser, &window);
    return QCoreApplication::exec();
}
