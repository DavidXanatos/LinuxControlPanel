#include "lcp/AppShell.h"
#include "ui/MainWindow.h"

#include <QApplication>
#include <QCommandLineParser>

int main(int argc, char *argv[])
{
    QApplication app(argc, argv);
    Lcp::setupApplication(QStringLiteral("Router and Firewall"), QStringLiteral("router"));

    QCommandLineParser parser;
    parser.setApplicationDescription(
        QStringLiteral("WinBox for Linux: firewall (nftables), NAT, interfaces, addresses, routes, DHCP, DNS and queues.\n\n"
                       "LCP_ROUTER_ROOT=<folder> starts it in test mode: its files go below that folder and systemctl and "
                       "nmcli are not run -- for trying it in a network namespace (unshare -n)."));
    parser.addHelpOption();
    parser.addVersionOption();
    QCommandLineOption page(QStringLiteral("page"), QStringLiteral("The page to open (\"Filter Rules\", \"DHCP Server\", ...)."),
                            QStringLiteral("title"));
    parser.addOption(page);
    Lcp::addElevatedReadyOption(parser);
    parser.process(app);

    MainWindow window;
    if (parser.isSet(page))
        window.showPage(parser.value(page));
    window.show();
    Lcp::signalReadyIfAsked(parser, &window);
    return QApplication::exec();
}
