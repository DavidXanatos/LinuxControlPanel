#include "ui/MainWindow.h"
#include "lcp/AppShell.h"

#include <QApplication>
#include <QCommandLineParser>
#include <QFile>
#include <QFileInfo>
#include <QTimer>

int main(int argc, char *argv[])
{
    QApplication app(argc, argv);
    Lcp::setupApplication(QStringLiteral("ConfigEdit"), QStringLiteral("configedit"));
    QApplication::setWindowIcon(QIcon(QStringLiteral(":/icons/configedit.svg")));

    QCommandLineParser parser;
    parser.setApplicationDescription(
        QStringLiteral("A registry editor for Linux: every configuration file in a tree, and an editor for them."));
    parser.addHelpOption();
    parser.addVersionOption();
    parser.addPositionalArgument(QStringLiteral("file"), QStringLiteral("A file to open."), QStringLiteral("[file]"));
    QCommandLineOption line(QStringLiteral("line"), QStringLiteral("Go to this line."), QStringLiteral("n"));
    parser.addOption(line);
    Lcp::addElevatedReadyOption(parser);
    QCommandLineOption restore(QStringLiteral("restore"), QStringLiteral("(internal) unsaved edits"), QStringLiteral("file"));
    restore.setFlags(QCommandLineOption::HiddenFromHelp);
    parser.addOption(restore);
    parser.process(app);

    MainWindow window;
    window.show();
    if (!parser.positionalArguments().isEmpty()) {
        const QString file = QFileInfo(parser.positionalArguments().constFirst()).absoluteFilePath();
        QString edits;
        bool haveEdits = false;
        if (parser.isSet(restore)) {
            // The edits the other instance had not saved; the file is ours to remove.
            const QString path = parser.value(restore);
            QFile f(path);
            if (QFileInfo(path).fileName().startsWith(QLatin1String("configedit-")) && f.open(QIODevice::ReadOnly)) {
                edits = QString::fromUtf8(f.readAll());
                haveEdits = true;
                f.close();
                f.remove();
            }
        }
        const int n = parser.value(line).toInt();
        QTimer::singleShot(0, &window, [&window, file, n, edits, haveEdits] { window.openPath(file, n, edits, haveEdits); });
    }
    Lcp::signalReadyIfAsked(parser, &window);
    return QApplication::exec();
}
