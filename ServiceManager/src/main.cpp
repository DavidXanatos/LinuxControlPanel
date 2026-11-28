#include "ui/MainWindow.h"
#include "lcp/AppShell.h"

#include <QApplication>
#include <QCommandLineParser>
#include <QTimer>

int main(int argc, char *argv[])
{
    QApplication app(argc, argv);
    Lcp::setupApplication(QStringLiteral("Services"), QStringLiteral("servicemanager"));

    QCommandLineParser parser;
    parser.setApplicationDescription(
        QStringLiteral("Windows-style Services manager for Linux: systemd services to start, stop and configure."));
    parser.addHelpOption();
    parser.addVersionOption();
    Lcp::addElevatedReadyOption(parser);
    parser.process(app);

    MainWindow window;
    window.show();
    Lcp::signalReadyIfAsked(parser, &window);
    return QApplication::exec();
}
