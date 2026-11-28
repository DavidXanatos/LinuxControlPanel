#include "ui/MainWindow.h"
#include "lcp/AppShell.h"

#include <QApplication>
#include <QCommandLineParser>
#include <QTimer>

int main(int argc, char *argv[])
{
    QApplication app(argc, argv);
    Lcp::setupApplication(QStringLiteral("Users and Groups"), QStringLiteral("usermanager"));

    QCommandLineParser parser;
    parser.setApplicationDescription(
        QStringLiteral("Windows-style Users and Groups for Linux: the systemd journal and /var/log."));
    parser.addHelpOption();
    parser.addVersionOption();
    Lcp::addElevatedReadyOption(parser);
    parser.process(app);

    MainWindow window;
    window.show();
    Lcp::signalReadyIfAsked(parser, &window);
    return QApplication::exec();
}
