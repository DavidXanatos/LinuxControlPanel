#include "ui/MainWindow.h"
#include "lcp/AppShell.h"

#include <QApplication>
#include <QCommandLineParser>
#include <QTimer>

int main(int argc, char *argv[])
{
    QApplication app(argc, argv);
    Lcp::setupApplication(QStringLiteral("Event Viewer"), QStringLiteral("eventviewer"));

    QCommandLineParser parser;
    parser.setApplicationDescription(
        QStringLiteral("Windows-style Event Viewer for Linux: the systemd journal and /var/log."));
    parser.addHelpOption();
    parser.addVersionOption();
    Lcp::addElevatedReadyOption(parser);
    parser.process(app);

    MainWindow window;
    window.show();
    Lcp::signalReadyIfAsked(parser, &window);
    return QApplication::exec();
}
