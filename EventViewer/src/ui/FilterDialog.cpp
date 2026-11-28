#include "ui/FilterDialog.h"

#include "model/EventModel.h"

#include <QCheckBox>
#include <QComboBox>
#include <QCompleter>
#include <QDateTimeEdit>
#include <QDialogButtonBox>
#include <QFormLayout>
#include <QGroupBox>
#include <QHBoxLayout>
#include <QLabel>
#include <QLineEdit>
#include <QPushButton>
#include <QVBoxLayout>

namespace {

// Event Viewer's five levels, each standing for syslog priorities.
struct LevelDef
{
    JournalEntry::Level level;
    QList<int> priorities;
};
const LevelDef kLevels[5] = {
    {JournalEntry::Level::Critical, {0, 1, 2}},
    {JournalEntry::Level::Error, {3}},
    {JournalEntry::Level::Warning, {4}},
    {JournalEntry::Level::Information, {5, 6}},
    {JournalEntry::Level::Verbose, {7}},
};

QComboBox *valueCombo(const QStringList &values, const QStringList &current, QWidget *parent)
{
    auto *combo = new QComboBox(parent);
    combo->setEditable(true);
    combo->addItem(QString());
    combo->addItems(values);
    combo->setCurrentText(current.join(QStringLiteral(", ")));
    combo->lineEdit()->setPlaceholderText(QStringLiteral("<all>  (several: comma-separated)"));
    combo->completer()->setCaseSensitivity(Qt::CaseInsensitive);
    combo->completer()->setFilterMode(Qt::MatchContains);
    combo->setMinimumContentsLength(28);
    return combo;
}

QStringList splitValues(const QString &text)
{
    QStringList out;
    for (const QString &part : text.split(u',', Qt::SkipEmptyParts)) {
        const QString v = part.trimmed();
        if (!v.isEmpty())
            out << v;
    }
    return out;
}

} // namespace

FilterDialog::FilterDialog(const JournalQuery &query, const QStringList &identifiers, const QStringList &units,
                           const QList<Journal::Boot> &boots, QWidget *parent)
    : QDialog(parent)
{
    setWindowTitle(QStringLiteral("Filter Current Log"));

    auto *levelsBox = new QGroupBox(QStringLiteral("Event level"), this);
    auto *levelsRow = new QHBoxLayout(levelsBox);
    for (int i = 0; i < 5; ++i) {
        m_levels[i] = new QCheckBox(JournalEntry::levelName(kLevels[i].level), levelsBox);
        m_levels[i]->setIcon(EventModel::levelIcon(kLevels[i].level));
        bool on = query.priorities.isEmpty() ? false : true;
        for (int p : kLevels[i].priorities)
            on = on && query.priorities.contains(p);
        m_levels[i]->setChecked(on);
        levelsRow->addWidget(m_levels[i]);
    }
    levelsRow->addStretch();

    m_source = valueCombo(identifiers, query.identifiers, this);
    m_unit = valueCombo(units, query.units, this);

    const QDateTime now = QDateTime::currentDateTime();
    m_useSince = new QCheckBox(QStringLiteral("From"), this);
    m_useUntil = new QCheckBox(QStringLiteral("To"), this);
    m_since = new QDateTimeEdit(query.since.isValid() ? query.since : now.addSecs(-3600), this);
    m_until = new QDateTimeEdit(query.until.isValid() ? query.until : now, this);
    for (QDateTimeEdit *e : {m_since, m_until}) {
        e->setCalendarPopup(true);
        e->setDisplayFormat(QStringLiteral("yyyy-MM-dd HH:mm:ss"));
    }
    m_useSince->setChecked(query.since.isValid());
    m_useUntil->setChecked(query.until.isValid());
    m_since->setEnabled(m_useSince->isChecked());
    m_until->setEnabled(m_useUntil->isChecked());
    connect(m_useSince, &QCheckBox::toggled, m_since, &QWidget::setEnabled);
    connect(m_useUntil, &QCheckBox::toggled, m_until, &QWidget::setEnabled);
    auto *timeRow = new QHBoxLayout;
    timeRow->addWidget(m_useSince);
    timeRow->addWidget(m_since);
    timeRow->addSpacing(12);
    timeRow->addWidget(m_useUntil);
    timeRow->addWidget(m_until);
    timeRow->addStretch();

    m_text = new QLineEdit(query.text, this);
    m_text->setPlaceholderText(QStringLiteral("text the message contains (not case-sensitive)"));

    m_boot = new QComboBox(this);
    m_boot->addItem(QStringLiteral("All boots"), QString());
    m_boot->addItem(QStringLiteral("Current boot"), QStringLiteral("0"));
    for (const Journal::Boot &b : boots) {
        if (b.index == 0)
            continue;
        m_boot->addItem(QStringLiteral("Boot %1: %2 – %3")
                            .arg(b.index)
                            .arg(b.first.toString(QStringLiteral("yyyy-MM-dd HH:mm")),
                                 b.last.toString(QStringLiteral("yyyy-MM-dd HH:mm"))),
                        b.id);
    }
    const int bootIndex = m_boot->findData(query.bootId);
    m_boot->setCurrentIndex(bootIndex >= 0 ? bootIndex : 0);

    auto *form = new QFormLayout;
    form->addRow(levelsBox);
    form->addRow(QStringLiteral("&Source (program):"), m_source);
    form->addRow(QStringLiteral("&Unit:"), m_unit);
    form->addRow(QStringLiteral("Logged:"), timeRow);
    form->addRow(QStringLiteral("&Text:"), m_text);
    form->addRow(QStringLiteral("&Boot:"), m_boot);

    auto *hint = new QLabel(QStringLiteral("No level checked shows every level. Source and unit offer what this "
                                           "user can see in the journal."),
                            this);
    hint->setWordWrap(true);
    hint->setEnabled(false);

    auto *buttons = new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Cancel, this);
    QPushButton *clear = buttons->addButton(QStringLiteral("C&lear"), QDialogButtonBox::ResetRole);
    connect(clear, &QPushButton::clicked, this, &FilterDialog::clearAll);
    connect(buttons, &QDialogButtonBox::accepted, this, &QDialog::accept);
    connect(buttons, &QDialogButtonBox::rejected, this, &QDialog::reject);

    auto *layout = new QVBoxLayout(this);
    layout->addLayout(form);
    layout->addWidget(hint);
    layout->addWidget(buttons);
}

void FilterDialog::clearAll()
{
    for (QCheckBox *c : m_levels)
        c->setChecked(false);
    m_source->setCurrentText(QString());
    m_unit->setCurrentText(QString());
    m_useSince->setChecked(false);
    m_useUntil->setChecked(false);
    m_text->clear();
    m_boot->setCurrentIndex(0);
}

JournalQuery FilterDialog::result(const JournalQuery &base) const
{
    JournalQuery q = base;
    q.priorities.clear();
    for (int i = 0; i < 5; ++i) {
        if (m_levels[i]->isChecked()) {
            for (int p : kLevels[i].priorities)
                q.priorities.insert(p);
        }
    }
    q.identifiers = splitValues(m_source->currentText());
    q.units = splitValues(m_unit->currentText());
    q.since = m_useSince->isChecked() ? m_since->dateTime() : QDateTime();
    q.until = m_useUntil->isChecked() ? m_until->dateTime() : QDateTime();
    q.text = m_text->text();
    q.bootId = m_boot->currentData().toString();
    return q;
}
