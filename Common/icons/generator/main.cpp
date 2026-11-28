#include "Icons.h"

#include <QCommandLineParser>
#include <QDir>
#include <QFont>
#include <QGuiApplication>
#include <QImage>
#include <QPainter>
#include <QTextStream>

//
// Draws the suite's built-in icons: one 50x50 PNG per icon name into the
// given folder (Common/icons/linuxcp/50x50), and with --sheet a contact
// sheet of all of them at 50, 32 and 16 pixels, to look them over.
//
namespace {

QImage render(const IconDef &icon, int size)
{
    QImage img(50, 50, QImage::Format_ARGB32_Premultiplied);
    img.fill(Qt::transparent);
    {
        QPainter p(&img);
        p.setRenderHints(QPainter::Antialiasing | QPainter::TextAntialiasing | QPainter::SmoothPixmapTransform);
        icon.draw(p);
    }
    return size == 50 ? img : img.scaled(size, size, Qt::KeepAspectRatio, Qt::SmoothTransformation);
}

QImage sheet(const QList<IconDef> &list, const QColor &background)
{
    const int cols = 8, cellW = 150, cellH = 96;
    const int rows = int((list.size() + cols - 1) / cols);
    QImage img(cols * cellW, rows * cellH, QImage::Format_ARGB32_Premultiplied);
    img.fill(background);
    QPainter p(&img);
    p.setRenderHint(QPainter::Antialiasing);
    QFont f(QStringLiteral("DejaVu Sans"));
    f.setPixelSize(10);
    p.setFont(f);
    p.setPen(background.lightness() < 128 ? Qt::white : Qt::black);
    for (int i = 0; i < list.size(); ++i) {
        const int x = (i % cols) * cellW, y = (i / cols) * cellH;
        p.drawImage(x + 8, y + 8, render(list.at(i), 50));
        p.drawImage(x + 66, y + 8, render(list.at(i), 32));
        p.drawImage(x + 106, y + 8, render(list.at(i), 16));
        p.drawImage(x + 126, y + 8, render(list.at(i), 22));
        p.drawText(QRect(x + 2, y + 62, cellW - 4, 30), Qt::AlignHCenter | Qt::TextWordWrap, QLatin1String(list.at(i).name));
    }
    return img;
}

} // namespace

int main(int argc, char *argv[])
{
    QGuiApplication app(argc, argv);
    QCommandLineParser parser;
    parser.setApplicationDescription(QStringLiteral("Draws the LinuxCP built-in icons as 50x50 PNGs."));
    parser.addHelpOption();
    parser.addPositionalArgument(QStringLiteral("folder"), QStringLiteral("Where to write <name>.png."));
    QCommandLineOption sheetOption(QStringLiteral("sheet"), QStringLiteral("Also write a contact sheet to <file> (and <file>-dark)."),
                                   QStringLiteral("file"));
    parser.addOption(sheetOption);
    parser.process(app);
    if (parser.positionalArguments().size() != 1)
        parser.showHelp(1);

    const QDir out(parser.positionalArguments().first());
    if (!QDir().mkpath(out.path())) {
        QTextStream(stderr) << "cannot create " << out.path() << Qt::endl;
        return 1;
    }
    const QList<IconDef> &list = icons();
    for (const IconDef &icon : list) {
        if (!render(icon, 50).save(out.filePath(QLatin1String(icon.name) + QStringLiteral(".png")), "PNG", 9)) {
            QTextStream(stderr) << "cannot write " << icon.name << Qt::endl;
            return 1;
        }
    }
    QTextStream(stdout) << list.size() << " icons in " << out.path() << Qt::endl;
    if (parser.isSet(sheetOption)) {
        const QString file = parser.value(sheetOption);
        sheet(list, Qt::white).save(file);
        QString dark = file;
        dark.insert(dark.lastIndexOf(u'.'), QStringLiteral("-dark"));
        sheet(list, QColor(0x20, 0x22, 0x25)).save(dark);
    }
    return 0;
}
