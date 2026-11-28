#include "ui/MainWindow.h"
#include "lcp/AppShell.h"

#include <QApplication>
#include <QCommandLineParser>
#include <QTimer>

int main(int argc, char *argv[])
{
    QApplication app(argc, argv);
    Lcp::setupApplication(QStringLiteral("Network Settings"), QStringLiteral("networksettings"));

    QCommandLineParser parser;
    parser.setApplicationDescription(
        QStringLiteral("Windows-style Network Connections for Linux: NetworkManager adapters and connections."));
    parser.addHelpOption();
    parser.addVersionOption();
    Lcp::addElevatedReadyOption(parser);
    parser.process(app);

    MainWindow window;
    window.show();
    Lcp::signalReadyIfAsked(parser, &window);
    return QApplication::exec();
}
