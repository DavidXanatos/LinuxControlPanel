#include "ui/DetailsPane.h"

#include "model/EventModel.h"

#include <QHeaderView>
#include <QTableWidget>
#include <QTextBrowser>

namespace {

QString esc(const QString &s)
{
    return s.toHtmlEscaped();
}

// What a field is, for the Details tab: the trusted ones journald adds itself
// cannot be forged by the program that logged.
QString fieldKind(const QString &name)
{
    if (name.startsWith(QLatin1String("__")))
        return QStringLiteral("journal");
    if (name.startsWith(u'_'))
        return QStringLiteral("trusted");
    return QStringLiteral("from the program");
}

} // namespace

DetailsPane::DetailsPane(QWidget *parent)
    : QTabWidget(parent),
      m_general(new QTextBrowser(this)),
      m_fields(new QTableWidget(this))
{
    m_general->setOpenLinks(false);
    m_general->setLineWrapMode(QTextEdit::WidgetWidth);

    m_fields->setColumnCount(3);
    m_fields->setHorizontalHeaderLabels({QStringLiteral("Field"), QStringLiteral("Value"), QStringLiteral("Kind")});
    m_fields->verticalHeader()->setVisible(false);
    m_fields->setEditTriggers(QAbstractItemView::NoEditTriggers);
    m_fields->setSelectionBehavior(QAbstractItemView::SelectRows);
    m_fields->setAlternatingRowColors(true);
    m_fields->setWordWrap(false);
    m_fields->horizontalHeader()->setSectionResizeMode(0, QHeaderView::ResizeToContents);
    m_fields->horizontalHeader()->setSectionResizeMode(1, QHeaderView::Stretch);
    m_fields->horizontalHeader()->setSectionResizeMode(2, QHeaderView::ResizeToContents);

    addTab(m_general, QStringLiteral("General"));
    addTab(m_fields, QStringLiteral("Details"));
    clearEntry();
}

void DetailsPane::clearEntry()
{
    m_general->setHtml(QStringLiteral("<p style='color:gray'>Select an event to see its details.</p>"));
    m_fields->setRowCount(0);
}

void DetailsPane::showEntry(const JournalEntry &e)
{
    const auto row = [](const QString &name, const QString &value) {
        if (value.isEmpty())
            return QString();
        return QStringLiteral("<tr><td style='padding-right:14px;color:gray'>%1</td><td>%2</td></tr>")
            .arg(esc(name), esc(value));
    };
    const auto field = [&e](const char *name) { return e.fields.value(QLatin1String(name)); };

    QString user = field("_UID");
    if (!user.isEmpty() && !field("_AUDIT_LOGINUID").isEmpty() && field("_AUDIT_LOGINUID") != user)
        user += QStringLiteral(" (login uid %1)").arg(field("_AUDIT_LOGINUID"));

    QString html = QStringLiteral("<pre style='white-space:pre-wrap;font-family:monospace'>%1</pre>")
                       .arg(esc(e.message));
    html += QStringLiteral("<table>");
    html += row(QStringLiteral("Level"), QStringLiteral("%1 (priority %2, %3)")
                                             .arg(JournalEntry::levelName(e.level()))
                                             .arg(e.priority)
                                             .arg(JournalEntry::priorityName(e.priority)));
    html += row(QStringLiteral("Logged"), e.time().toString(QStringLiteral("yyyy-MM-dd HH:mm:ss.zzz t")));
    html += row(QStringLiteral("Source"), e.source);
    html += row(QStringLiteral("Process"), field("_COMM").isEmpty() ? QString()
                                                                    : QStringLiteral("%1 (PID %2)").arg(field("_COMM"), e.pid));
    html += row(QStringLiteral("Command line"), field("_CMDLINE"));
    html += row(QStringLiteral("Executable"), field("_EXE"));
    html += row(QStringLiteral("Unit"), e.unit);
    html += row(QStringLiteral("User ID"), user);
    html += row(QStringLiteral("Transport"), field("_TRANSPORT"));
    html += row(QStringLiteral("Kernel device"), field("_KERNEL_DEVICE").isEmpty()
                                                     ? QString()
                                                     : field("_KERNEL_DEVICE") + QStringLiteral(" (") + field("_KERNEL_SUBSYSTEM") + u')');
    html += row(QStringLiteral("Message ID"), field("MESSAGE_ID"));
    html += row(QStringLiteral("Code"), field("CODE_FILE").isEmpty()
                                            ? QString()
                                            : QStringLiteral("%1:%2 %3").arg(field("CODE_FILE"), field("CODE_LINE"), field("CODE_FUNC")));
    html += row(QStringLiteral("Boot"), e.bootId);
    html += row(QStringLiteral("Computer"), field("_HOSTNAME"));
    html += QStringLiteral("</table>");
    m_general->setHtml(html);

    m_fields->setRowCount(int(e.fields.size()));
    int r = 0;
    for (auto it = e.fields.cbegin(); it != e.fields.cend(); ++it, ++r) {
        QString value = it.value();
        value.replace(u'\n', QStringLiteral(" ⏎ "));
        auto *name = new QTableWidgetItem(it.key());
        auto *val = new QTableWidgetItem(value);
        val->setToolTip(it.value().size() > 4000 ? it.value().left(4000) + QStringLiteral(" …") : it.value());
        m_fields->setItem(r, 0, name);
        m_fields->setItem(r, 1, val);
        m_fields->setItem(r, 2, new QTableWidgetItem(fieldKind(it.key())));
    }
}
