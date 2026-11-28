#include "ui/MainWindow.h"
#include "lcp/AppShell.h"

#include <QApplication>
#include <QCommandLineParser>
#include <QTimer>

int main(int argc, char *argv[])
{
    QApplication app(argc, argv);
    Lcp::setupApplication(QStringLiteral("Task Scheduler"), QStringLiteral("taskscheduler"));

    QCommandLineParser parser;
    parser.setApplicationDescription(
        QStringLiteral("Windows-style Task Scheduler for Linux: systemd timers, cron and anacron."));
    parser.addHelpOption();
    parser.addVersionOption();
    Lcp::addElevatedReadyOption(parser);
    parser.process(app);

    MainWindow window;
    window.show();
    Lcp::signalReadyIfAsked(parser, &window);
    return QApplication::exec();
}
