#include "ui/MainWindow.h"

#include "core/Launcher.h"
#include "lcp/AppShell.h"

#include <QApplication>
#include <QCommandLineParser>
#include <QTextStream>

int main(int argc, char *argv[])
{
    QApplication app(argc, argv);
    Lcp::setupApplication(QStringLiteral("Control Panel"), QStringLiteral("controlpanel"));

    QCommandLineParser parser;
    parser.setApplicationDescription(
        QStringLiteral("The LinuxCP tools in one window, as Windows' Control Panel.\n\n"
                       "Given a tool's Windows name (services.msc, regedit, ncpa.cpl, ...) or title, it starts "
                       "that tool instead, as Windows' \"control\" does."));
    parser.addHelpOption();
    parser.addVersionOption();
    parser.addPositionalArgument(QStringLiteral("tool"), QStringLiteral("A tool to start instead of the window."), QStringLiteral("[tool]"));
    Lcp::addElevatedReadyOption(parser);
    parser.process(app);

    if (!parser.positionalArguments().isEmpty()) {
        const QString command = parser.positionalArguments().join(u' ');
        if (const Lcp::Component *c = Launcher::byCommand(command)) {
            QString error;
            if (Launcher::start(*c, &error))
                return 0;
            QTextStream(stderr) << error << Qt::endl;
            return 1;
        }
        QTextStream(stderr) << "No tool is called \"" << command << "\"; opening the Control Panel." << Qt::endl;
    }

    MainWindow window;
    window.show();
    Lcp::signalReadyIfAsked(parser, &window);
    return QApplication::exec();
}
