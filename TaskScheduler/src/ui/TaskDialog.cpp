#include "ui/TaskDialog.h"

#include "core/CronSchedule.h"

#include <QButtonGroup>
#include <QCheckBox>
#include <QComboBox>
#include <QDialogButtonBox>
#include <QFileDialog>
#include <QFormLayout>
#include <QGroupBox>
#include <QHBoxLayout>
#include <QLabel>
#include <QLineEdit>
#include <QPushButton>
#include <QRadioButton>
#include <QRegularExpression>
#include <QSpinBox>
#include <QStackedWidget>
#include <QTimeEdit>
#include <QTimer>
#include <QVBoxLayout>

namespace {

const char *const kDayShort[7] = {"Mon", "Tue", "Wed", "Thu", "Fri", "Sat", "Sun"};
const char *const kDayLong[7] = {"Monday", "Tuesday", "Wednesday", "Thursday", "Friday", "Saturday", "Sunday"};

QTimeEdit *timeEdit(QWidget *parent)
{
    auto *t = new QTimeEdit(QTime(3, 0), parent);
    t->setDisplayFormat(QStringLiteral("HH:mm"));
    return t;
}

QWidget *row(QWidget *parent, std::initializer_list<QWidget *> widgets)
{
    auto *w = new QWidget(parent);
    auto *l = new QHBoxLayout(w);
    l->setContentsMargins(0, 0, 0, 0);
    for (QWidget *x : widgets)
        l->addWidget(x);
    l->addStretch();
    return w;
}

} // namespace

TaskDialog::TaskDialog(const Task *task, QWidget *parent)
    : QDialog(parent),
      m_new(task == nullptr)
{
    setWindowTitle(m_new ? QStringLiteral("Create Task") : QStringLiteral("%1 Properties").arg(task->name));
    resize(640, 600);
    const bool root = Tasks::isRoot();

    m_name = new QLineEdit(task ? task->name : QString(), this);
    m_name->setPlaceholderText(QStringLiteral("e.g. Back up photos"));
    m_description = new QLineEdit(task ? task->description : QString(), this);

    m_cron = new QRadioButton(QStringLiteral("&Cron job (crontab)"), this);
    m_timer = new QRadioButton(QStringLiteral("systemd &timer"), this);
    m_cron->setToolTip(QStringLiteral("The classic: a line in a crontab. Runs only while the machine is on."));
    m_timer->setToolTip(QStringLiteral("Logs every run in the journal, can catch up a run missed while the machine was off."));
    auto *kindGroup = new QButtonGroup(this);
    kindGroup->addButton(m_cron);
    kindGroup->addButton(m_timer);
    const bool timer = task ? task->kind == Task::Kind::Timer : false;
    (timer ? m_timer : m_cron)->setChecked(true);
    m_cron->setEnabled(m_new);
    m_timer->setEnabled(m_new);

    m_mine = new QRadioButton(root ? QStringLiteral("For &root") : QStringLiteral("For &me"), this);
    m_system = new QRadioButton(QStringLiteral("For the &system"), this);
    auto *scopeGroup = new QButtonGroup(this);
    scopeGroup->addButton(m_mine);
    scopeGroup->addButton(m_system);
    const bool system = task && (task->kind == Task::Kind::Timer ? task->timerScope == Timers::Scope::System
                                                                 : !task->cronFile.isEmpty());
    (system ? m_system : m_mine)->setChecked(true);
    m_mine->setEnabled(m_new);
    m_system->setEnabled(m_new && root);
    if (!root)
        m_system->setToolTip(QStringLiteral("System tasks need root: File → Restart as root"));
    m_runAs = new QLineEdit(task && system ? task->runAs : QStringLiteral("root"), this);
    m_runAs->setPlaceholderText(QStringLiteral("root"));

    // --- the trigger
    m_preset = new QComboBox(this);
    m_preset->addItem(QStringLiteral("Every few minutes"), EveryMinutes);
    m_preset->addItem(QStringLiteral("Hourly"), Hourly);
    m_preset->addItem(QStringLiteral("Daily"), Daily);
    m_preset->addItem(QStringLiteral("Weekly"), Weekly);
    m_preset->addItem(QStringLiteral("Monthly"), Monthly);
    m_preset->addItem(QStringLiteral("At boot"), AtBoot);
    m_preset->addItem(QStringLiteral("Custom expression"), Custom);

    m_params = new QStackedWidget(this);
    m_everyMinutes = new QSpinBox(this);
    m_everyMinutes->setRange(1, 59);
    m_everyMinutes->setValue(15);
    m_everyMinutes->setPrefix(QStringLiteral("every "));
    m_everyMinutes->setSuffix(QStringLiteral(" minutes"));
    m_params->addWidget(row(this, {m_everyMinutes}));
    m_hourlyMinute = new QSpinBox(this);
    m_hourlyMinute->setRange(0, 59);
    m_hourlyMinute->setPrefix(QStringLiteral("at minute "));
    m_params->addWidget(row(this, {m_hourlyMinute}));
    m_dailyTime = timeEdit(this);
    m_params->addWidget(row(this, {new QLabel(QStringLiteral("at"), this), m_dailyTime}));
    m_weeklyTime = timeEdit(this);
    auto *weekly = new QWidget(this);
    auto *weeklyLayout = new QVBoxLayout(weekly);
    weeklyLayout->setContentsMargins(0, 0, 0, 0);
    auto *daysRow = new QHBoxLayout;
    for (int i = 0; i < 7; ++i) {
        m_days[i] = new QCheckBox(QLatin1String(kDayShort[i]), this);
        m_days[i]->setToolTip(QLatin1String(kDayLong[i]));
        m_days[i]->setChecked(i == 0);
        daysRow->addWidget(m_days[i]);
        connect(m_days[i], &QCheckBox::toggled, this, [this] { m_previewDelay->start(); });
    }
    daysRow->addStretch();
    weeklyLayout->addLayout(daysRow);
    weeklyLayout->addWidget(row(this, {new QLabel(QStringLiteral("at"), this), m_weeklyTime}));
    m_params->addWidget(weekly);
    m_monthDay = new QSpinBox(this);
    m_monthDay->setRange(1, 31);
    m_monthDay->setPrefix(QStringLiteral("on day "));
    m_monthlyTime = timeEdit(this);
    m_params->addWidget(row(this, {m_monthDay, new QLabel(QStringLiteral("at"), this), m_monthlyTime}));
    m_params->addWidget(row(this, {new QLabel(QStringLiteral("once the machine has started (cron: @reboot; timer: a "
                                                             "minute after boot)"),
                                              this)}));
    auto *custom = new QWidget(this);
    auto *customLayout = new QVBoxLayout(custom);
    customLayout->setContentsMargins(0, 0, 0, 0);
    m_custom = new QLineEdit(this);
    m_customHint = new QLabel(this);
    m_customHint->setWordWrap(true);
    m_customHint->setEnabled(false);
    customLayout->addWidget(m_custom);
    customLayout->addWidget(m_customHint);
    m_params->addWidget(custom);

    m_preview = new QLabel(this);
    m_preview->setWordWrap(true);
    m_preview->setTextInteractionFlags(Qt::TextSelectableByMouse);

    m_persistent = new QCheckBox(QStringLiteral("Run a missed run as soon as possible (when the machine was off)"), this);
    m_persistent->setChecked(task ? task->timer.persistent : true);

    // --- the action
    m_command = new QLineEdit(task ? task->command : QString(), this);
    m_command->setPlaceholderText(QStringLiteral("a command line, run by /bin/sh"));
    auto *browse = new QPushButton(QStringLiteral("&Browse…"), this);
    connect(browse, &QPushButton::clicked, this, [this] {
        const QString f = QFileDialog::getOpenFileName(this, QStringLiteral("Program or Script"));
        if (!f.isEmpty())
            m_command->setText(f.contains(u' ') ? u'"' + f + u'"' : f);
    });
    auto *commandRow = new QHBoxLayout;
    commandRow->addWidget(m_command, 1);
    commandRow->addWidget(browse);

    auto *general = new QGroupBox(QStringLiteral("General"), this);
    auto *generalForm = new QFormLayout(general);
    generalForm->addRow(QStringLiteral("&Name:"), m_name);
    generalForm->addRow(QStringLiteral("&Description:"), m_description);
    generalForm->addRow(QStringLiteral("Kind:"), row(this, {m_cron, m_timer}));
    generalForm->addRow(QStringLiteral("Whose:"), row(this, {m_mine, m_system}));
    generalForm->addRow(QStringLiteral("R&un as:"), m_runAs);

    auto *trigger = new QGroupBox(QStringLiteral("Trigger"), this);
    auto *triggerForm = new QFormLayout(trigger);
    triggerForm->addRow(QStringLiteral("&Begin the task:"), m_preset);
    triggerForm->addRow(QString(), m_params);
    triggerForm->addRow(QString(), m_persistent);
    triggerForm->addRow(QStringLiteral("Next runs:"), m_preview);

    auto *action = new QGroupBox(QStringLiteral("Action"), this);
    auto *actionForm = new QFormLayout(action);
    actionForm->addRow(QStringLiteral("Command:"), commandRow);

    m_problem = new QLabel(this);
    m_problem->setStyleSheet(QStringLiteral("color: #b91c1c"));
    m_problem->setWordWrap(true);
    auto *buttons = new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Cancel, this);
    connect(buttons, &QDialogButtonBox::accepted, this, &QDialog::accept);
    connect(buttons, &QDialogButtonBox::rejected, this, &QDialog::reject);

    auto *layout = new QVBoxLayout(this);
    layout->addWidget(general);
    layout->addWidget(trigger);
    layout->addWidget(action);
    layout->addStretch();
    layout->addWidget(m_problem);
    layout->addWidget(buttons);

    // A timer preview asks systemd-analyze: not on every keystroke.
    m_previewDelay = new QTimer(this);
    m_previewDelay->setSingleShot(true);
    m_previewDelay->setInterval(250);
    connect(m_previewDelay, &QTimer::timeout, this, &TaskDialog::updatePreview);
    const auto changed = [this] { m_previewDelay->start(); };
    connect(m_preset, &QComboBox::currentIndexChanged, this, [this, changed] {
        m_params->setCurrentIndex(m_preset->currentIndex());
        updateVisibility();
        changed();
    });
    for (QSpinBox *s : {m_everyMinutes, m_hourlyMinute, m_monthDay})
        connect(s, &QSpinBox::valueChanged, this, changed);
    for (QTimeEdit *t : {m_dailyTime, m_weeklyTime, m_monthlyTime})
        connect(t, &QTimeEdit::timeChanged, this, changed);
    connect(m_custom, &QLineEdit::textChanged, this, changed);
    connect(m_timer, &QRadioButton::toggled, this, [this, changed] {
        updateVisibility();
        changed();
    });
    connect(m_system, &QRadioButton::toggled, this, &TaskDialog::updateVisibility);

    if (task)
        loadSchedule(task->kind == Task::Kind::Timer ? task->timer.onCalendar.value(0) : task->schedule,
                     task->kind == Task::Kind::Timer);
    else
        m_preset->setCurrentIndex(Daily);
    if (task && task->kind == Task::Kind::Timer && task->timer.onCalendar.isEmpty())
        m_preset->setCurrentIndex(AtBoot);
    m_params->setCurrentIndex(m_preset->currentIndex());
    updateVisibility();
    updatePreview();
}

bool TaskDialog::isTimer() const
{
    return m_timer->isChecked();
}

void TaskDialog::updateVisibility()
{
    m_runAs->setEnabled(m_system->isChecked() && m_new ? true : m_system->isChecked());
    m_persistent->setVisible(isTimer() && m_preset->currentData().toInt() != AtBoot);
    m_custom->setPlaceholderText(isTimer() ? QStringLiteral("e.g. Mon..Fri *-*-* 07:30:00") : QStringLiteral("e.g. 30 7 * * 1-5"));
    m_customHint->setText(isTimer()
                              ? QStringLiteral("A systemd calendar expression (man systemd.time): weekday, date, time.")
                              : QStringLiteral("Five fields: minute hour day-of-month month weekday; *, lists, ranges, "
                                               "*/step, names; or @daily, @weekly, @reboot …"));
}

QString TaskDialog::cronExpression() const
{
    const QTime d = m_dailyTime->time(), w = m_weeklyTime->time(), m = m_monthlyTime->time();
    switch (m_preset->currentData().toInt()) {
    case EveryMinutes: return QStringLiteral("*/%1 * * * *").arg(m_everyMinutes->value());
    case Hourly:       return QStringLiteral("%1 * * * *").arg(m_hourlyMinute->value());
    case Daily:        return QStringLiteral("%1 %2 * * *").arg(d.minute()).arg(d.hour());
    case Weekly: {
        QStringList days;
        for (int i = 0; i < 7; ++i) {
            if (m_days[i]->isChecked())
                days << QString::number((i + 1) % 7); // cron: Sunday 0, Monday 1
        }
        return QStringLiteral("%1 %2 * * %3").arg(w.minute()).arg(w.hour()).arg(days.isEmpty() ? QStringLiteral("*") : days.join(u','));
    }
    case Monthly:      return QStringLiteral("%1 %2 %3 * *").arg(m.minute()).arg(m.hour()).arg(m_monthDay->value());
    case AtBoot:       return QStringLiteral("@reboot");
    }
    return m_custom->text().simplified();
}

QString TaskDialog::onCalendar() const
{
    const auto hm = [](const QTime &t) { return t.toString(QStringLiteral("HH:mm")); };
    switch (m_preset->currentData().toInt()) {
    case EveryMinutes: return QStringLiteral("*:0/%1").arg(m_everyMinutes->value());
    case Hourly:       return QStringLiteral("*-*-* *:%1:00").arg(m_hourlyMinute->value(), 2, 10, QLatin1Char('0'));
    case Daily:        return QStringLiteral("*-*-* %1:00").arg(hm(m_dailyTime->time()));
    case Weekly: {
        QStringList days;
        for (int i = 0; i < 7; ++i) {
            if (m_days[i]->isChecked())
                days << QLatin1String(kDayShort[i]);
        }
        return (days.isEmpty() ? QString() : days.join(u',') + u' ') + QStringLiteral("*-*-* %1:00").arg(hm(m_weeklyTime->time()));
    }
    case Monthly:      return QStringLiteral("*-*-%1 %2:00").arg(m_monthDay->value(), 2, 10, QLatin1Char('0')).arg(hm(m_monthlyTime->time()));
    case AtBoot:       return QString();
    }
    return m_custom->text().simplified();
}

void TaskDialog::loadSchedule(const QString &expr, bool timer)
{
    const QString e = expr.simplified();
    QRegularExpressionMatch m;
    const auto match = [&](const char *pattern) {
        m = QRegularExpression(QLatin1String(pattern)).match(e);
        return m.hasMatch();
    };
    const auto cap = [&](int i) { return m.captured(i).toInt(); };
    if (!timer) {
        if (e == QLatin1String("@reboot")) { m_preset->setCurrentIndex(AtBoot); return; }
        if (match("^\\*/(\\d+) \\* \\* \\* \\*$")) { m_preset->setCurrentIndex(EveryMinutes); m_everyMinutes->setValue(cap(1)); return; }
        if (match("^(\\d+) \\* \\* \\* \\*$")) { m_preset->setCurrentIndex(Hourly); m_hourlyMinute->setValue(cap(1)); return; }
        if (match("^(\\d+) (\\d+) \\* \\* \\*$")) { m_preset->setCurrentIndex(Daily); m_dailyTime->setTime(QTime(cap(2), cap(1))); return; }
        if (match("^(\\d+) (\\d+) \\* \\* ([0-7](,[0-7])*)$")) {
            m_preset->setCurrentIndex(Weekly);
            m_weeklyTime->setTime(QTime(cap(2), cap(1)));
            for (QCheckBox *c : m_days)
                c->setChecked(false);
            for (const QString &d : m.captured(3).split(u','))
                m_days[(d.toInt() + 6) % 7]->setChecked(true); // cron 1 = Monday = index 0; 0 and 7 = Sunday
            return;
        }
        if (match("^(\\d+) (\\d+) (\\d+) \\* \\*$")) { m_preset->setCurrentIndex(Monthly); m_monthlyTime->setTime(QTime(cap(2), cap(1))); m_monthDay->setValue(cap(3)); return; }
    } else {
        if (match("^\\*:0/(\\d+)$")) { m_preset->setCurrentIndex(EveryMinutes); m_everyMinutes->setValue(cap(1)); return; }
        if (match("^\\*-\\*-\\* \\*:(\\d{2}):00$")) { m_preset->setCurrentIndex(Hourly); m_hourlyMinute->setValue(cap(1)); return; }
        if (match("^\\*-\\*-\\* (\\d{2}):(\\d{2}):00$")) { m_preset->setCurrentIndex(Daily); m_dailyTime->setTime(QTime(cap(1), cap(2))); return; }
        if (match("^((Mon|Tue|Wed|Thu|Fri|Sat|Sun)(,(Mon|Tue|Wed|Thu|Fri|Sat|Sun))*) \\*-\\*-\\* (\\d{2}):(\\d{2}):00$")) {
            m_preset->setCurrentIndex(Weekly);
            m_weeklyTime->setTime(QTime(cap(5), cap(6)));
            const QStringList days = m.captured(1).split(u',');
            for (int i = 0; i < 7; ++i)
                m_days[i]->setChecked(days.contains(QLatin1String(kDayShort[i])));
            return;
        }
        if (match("^\\*-\\*-(\\d{2}) (\\d{2}):(\\d{2}):00$")) { m_preset->setCurrentIndex(Monthly); m_monthDay->setValue(cap(1)); m_monthlyTime->setTime(QTime(cap(2), cap(3))); return; }
    }
    m_preset->setCurrentIndex(Custom);
    m_custom->setText(e);
}

void TaskDialog::updatePreview()
{
    const QDateTime now = QDateTime::currentDateTime();
    QStringList runs;
    QString why;
    QString words;
    if (m_preset->currentData().toInt() == AtBoot) {
        m_preview->setText(QStringLiteral("At every boot"));
        m_scheduleValid = true;
        return;
    }
    if (isTimer()) {
        const QString expr = onCalendar();
        for (const QDateTime &t : Timers::nextElapses(expr, 5, &why))
            runs << t.toString(QStringLiteral("ddd yyyy-MM-dd HH:mm"));
        words = Timers::describeCalendar(expr);
    } else {
        CronSchedule s;
        if (s.parse(cronExpression(), &why)) {
            words = s.describe();
            for (const QDateTime &t : s.nextRuns(now, 5))
                runs << t.toString(QStringLiteral("ddd yyyy-MM-dd HH:mm"));
            if (runs.isEmpty())
                why = QStringLiteral("it never runs (that date does not exist)");
        }
    }
    m_scheduleValid = why.isEmpty() && !runs.isEmpty();
    if (!m_scheduleValid) {
        m_preview->setText(QStringLiteral("<span style='color:#b91c1c'>Not a valid schedule: %1</span>").arg(why.toHtmlEscaped()));
        return;
    }
    m_preview->setText(QStringLiteral("<b>%1</b><br>%2").arg(words.toHtmlEscaped(), runs.join(QStringLiteral("<br>"))));
}

void TaskDialog::accept()
{
    updatePreview();
    if (m_name->text().trimmed().isEmpty()) {
        m_problem->setText(QStringLiteral("Give the task a name."));
        return;
    }
    if (m_command->text().trimmed().isEmpty()) {
        m_problem->setText(QStringLiteral("Enter the command to run."));
        return;
    }
    if (!m_scheduleValid) {
        m_problem->setText(QStringLiteral("The trigger is not a valid schedule."));
        return;
    }
    QDialog::accept();
}

Tasks::Spec TaskDialog::spec() const
{
    Tasks::Spec s;
    s.type = isTimer() ? Tasks::Spec::Type::Timer : Tasks::Spec::Type::Cron;
    s.system = m_system->isChecked();
    s.name = m_name->text().trimmed();
    s.description = m_description->text().trimmed();
    s.command = m_command->text().trimmed();
    s.cronExpression = cronExpression();
    s.onCalendar = onCalendar();
    s.atBoot = m_preset->currentData().toInt() == AtBoot;
    s.persistent = m_persistent->isChecked();
    s.runAs = m_runAs->text().trimmed();
    return s;
}
