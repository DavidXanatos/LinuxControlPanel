#include "ui/PropertiesDialog.h"

#include "model/ServiceModel.h"

#include <QComboBox>
#include <QDialogButtonBox>
#include <QFontDatabase>
#include <QFormLayout>
#include <QGroupBox>
#include <QHBoxLayout>
#include <QHeaderView>
#include <QLabel>
#include <QLocale>
#include <QPlainTextEdit>
#include <QPushButton>
#include <QTabWidget>
#include <QTreeWidget>
#include <QVBoxLayout>
#include <QtConcurrent/QtConcurrentRun>

namespace {

const QStringList kProps = {
    QStringLiteral("Id"), QStringLiteral("Description"), QStringLiteral("FragmentPath"),
    QStringLiteral("SourcePath"), QStringLiteral("ExecStart"), QStringLiteral("User"), QStringLiteral("Group"),
    QStringLiteral("DynamicUser"), QStringLiteral("Type"), QStringLiteral("Restart"), QStringLiteral("MainPID"),
    QStringLiteral("ActiveEnterTimestamp"), QStringLiteral("InactiveEnterTimestamp"), QStringLiteral("MemoryCurrent"),
    QStringLiteral("CPUUsageNSec"), QStringLiteral("TasksCurrent"), QStringLiteral("Result"),
    QStringLiteral("ExecMainStatus"), QStringLiteral("CanReload"), QStringLiteral("CanStart"), QStringLiteral("CanStop"),
    QStringLiteral("Requires"), QStringLiteral("Wants"), QStringLiteral("Requisite"), QStringLiteral("BindsTo"),
    QStringLiteral("After"), QStringLiteral("Before"), QStringLiteral("WantedBy"), QStringLiteral("RequiredBy"),
    QStringLiteral("TriggeredBy"), QStringLiteral("Conflicts"), QStringLiteral("Documentation")};

QLabel *valueLabel(QWidget *parent)
{
    auto *l = new QLabel(parent);
    l->setTextInteractionFlags(Qt::TextSelectableByMouse);
    l->setWordWrap(true);
    return l;
}

// "[ path=/usr/sbin/sshd ; argv[]=/usr/sbin/sshd -D $SSHD_OPTS ; ... ]" -> the command line.
QString execCommand(const QString &raw)
{
    const qsizetype a = raw.indexOf(QLatin1String("argv[]="));
    if (a < 0)
        return raw;
    const qsizetype end = raw.indexOf(QLatin1String(" ;"), a);
    return raw.mid(a + 7, end < 0 ? -1 : end - a - 7).trimmed();
}

bool isUnset(const QString &v)
{
    // systemd's "no value" spellings for numbers.
    return v.isEmpty() || v == QLatin1String("[not set]") || v == QLatin1String("18446744073709551615")
        || v == QLatin1String("infinity");
}

} // namespace

PropertiesDialog::PropertiesDialog(Systemctl::Scope scope, const Service &service, QWidget *parent)
    : QDialog(parent),
      m_scope(scope),
      m_service(service),
      m_watcher(new QFutureWatcher<Details>(this))
{
    setWindowTitle(QStringLiteral("%1 Properties").arg(service.shortName()));
    resize(720, 600);

    // --- General
    auto *general = new QWidget(this);
    m_name = valueLabel(general);
    m_description = valueLabel(general);
    m_path = valueLabel(general);
    m_exec = valueLabel(general);
    m_runAs = valueLabel(general);
    m_type = valueLabel(general);

    m_startup = new QComboBox(general);
    for (Service::StartupType t : {Service::StartupType::Automatic, Service::StartupType::Manual,
                                   Service::StartupType::Disabled}) {
        m_startup->addItem(Service::startupTypeName(t), int(t));
        m_startup->setItemData(m_startup->count() - 1, Service::startupTypeExplanation(t), Qt::ToolTipRole);
    }
    m_applyStartup = new QPushButton(QStringLiteral("Apply"), general);
    connect(m_applyStartup, &QPushButton::clicked, this, [this] {
        emit startupTypeRequested(Service::StartupType(m_startup->currentData().toInt()));
    });
    connect(m_startup, &QComboBox::currentIndexChanged, this, &PropertiesDialog::updateButtons);
    auto *startupRow = new QHBoxLayout;
    startupRow->addWidget(m_startup, 1);
    startupRow->addWidget(m_applyStartup);

    m_status = valueLabel(general);
    m_pid = valueLabel(general);
    m_since = valueLabel(general);
    m_memory = valueLabel(general);
    m_cpu = valueLabel(general);
    m_tasks = valueLabel(general);

    m_startButton = new QPushButton(ServiceModel::statusIcon(Service::Status::Running), QStringLiteral("&Start"), general);
    m_stopButton = new QPushButton(ServiceModel::statusIcon(Service::Status::Stopped), QStringLiteral("S&top"), general);
    m_restartButton = new QPushButton(ServiceModel::statusIcon(Service::Status::Starting), QStringLiteral("&Restart"), general);
    m_reloadButton = new QPushButton(QStringLiteral("Re&load"), general);
    m_reloadButton->setToolTip(QStringLiteral("Ask the service to reread its configuration without stopping"));
    connect(m_startButton, &QPushButton::clicked, this, [this] { emit actionRequested(QStringLiteral("start")); });
    connect(m_stopButton, &QPushButton::clicked, this, [this] { emit actionRequested(QStringLiteral("stop")); });
    connect(m_restartButton, &QPushButton::clicked, this, [this] { emit actionRequested(QStringLiteral("restart")); });
    connect(m_reloadButton, &QPushButton::clicked, this, [this] { emit actionRequested(QStringLiteral("reload")); });
    auto *buttons = new QHBoxLayout;
    for (QPushButton *b : {m_startButton, m_stopButton, m_restartButton, m_reloadButton})
        buttons->addWidget(b);
    buttons->addStretch();

    auto *what = new QGroupBox(QStringLiteral("Service"), general);
    auto *whatForm = new QFormLayout(what);
    whatForm->addRow(QStringLiteral("Service name:"), m_name);
    whatForm->addRow(QStringLiteral("Description:"), m_description);
    whatForm->addRow(QStringLiteral("Unit file:"), m_path);
    whatForm->addRow(QStringLiteral("Command:"), m_exec);
    whatForm->addRow(QStringLiteral("Runs as:"), m_runAs);
    whatForm->addRow(QStringLiteral("Type / restart:"), m_type);
    whatForm->addRow(QStringLiteral("Startup type:"), startupRow);

    auto *state = new QGroupBox(QStringLiteral("Status"), general);
    auto *stateForm = new QFormLayout(state);
    stateForm->addRow(QStringLiteral("Service status:"), m_status);
    stateForm->addRow(QStringLiteral("Main PID:"), m_pid);
    stateForm->addRow(QStringLiteral("Since:"), m_since);
    stateForm->addRow(QStringLiteral("Memory:"), m_memory);
    stateForm->addRow(QStringLiteral("CPU time:"), m_cpu);
    stateForm->addRow(QStringLiteral("Tasks:"), m_tasks);
    stateForm->addRow(buttons);

    auto *generalLayout = new QVBoxLayout(general);
    generalLayout->addWidget(what);
    generalLayout->addWidget(state);
    generalLayout->addStretch();

    // --- Dependencies
    m_deps = new QTreeWidget(this);
    m_deps->setHeaderLabels({QStringLiteral("Unit")});
    m_deps->setHeaderHidden(true);

    // --- Log and unit file
    const QFont mono = QFontDatabase::systemFont(QFontDatabase::FixedFont);
    m_log = new QPlainTextEdit(this);
    m_log->setReadOnly(true);
    m_log->setLineWrapMode(QPlainTextEdit::NoWrap);
    m_log->setFont(mono);
    m_unitFile = new QPlainTextEdit(this);
    m_unitFile->setReadOnly(true);
    m_unitFile->setLineWrapMode(QPlainTextEdit::NoWrap);
    m_unitFile->setFont(mono);

    auto *tabs = new QTabWidget(this);
    tabs->addTab(general, QStringLiteral("General"));
    tabs->addTab(m_deps, QStringLiteral("Dependencies"));
    tabs->addTab(m_log, QStringLiteral("Log"));
    tabs->addTab(m_unitFile, QStringLiteral("Unit File"));

    auto *box = new QDialogButtonBox(QDialogButtonBox::Close, this);
    QPushButton *refresh = box->addButton(QStringLiteral("Re&fresh"), QDialogButtonBox::ActionRole);
    connect(refresh, &QPushButton::clicked, this, &PropertiesDialog::startLoading);
    connect(box, &QDialogButtonBox::rejected, this, &QDialog::reject);

    auto *layout = new QVBoxLayout(this);
    layout->addWidget(tabs);
    layout->addWidget(box);

    connect(m_watcher, &QFutureWatcher<Details>::finished, this, [this] { showDetails(m_watcher->result()); });
    reload(service);
}

PropertiesDialog::~PropertiesDialog()
{
    if (m_watcher->isRunning())
        m_watcher->waitForFinished();
}

void PropertiesDialog::reload(const Service &service)
{
    m_service = service;
    m_name->setText(service.name);
    m_description->setText(service.description);
    m_status->setText(Service::statusName(service.status())
                      + QStringLiteral("  (%1 · %2)").arg(service.active, service.sub));
    // The combo shows the current type; Static is not something to choose.
    const Service::StartupType t = service.startupType();
    const int i = m_startup->findData(int(t));
    if (t == Service::StartupType::Static) {
        if (m_startup->findData(int(t)) < 0)
            m_startup->addItem(Service::startupTypeName(t), int(t));
        m_startup->setCurrentIndex(m_startup->findData(int(t)));
    } else if (i >= 0) {
        m_startup->setCurrentIndex(i);
    }
    m_startup->setToolTip(Service::startupTypeExplanation(t));
    updateButtons();
    startLoading();
}

void PropertiesDialog::setBusy(bool busy)
{
    m_busy = busy;
    updateButtons();
}

void PropertiesDialog::updateButtons()
{
    const bool running = m_service.isRunning();
    const bool masked = m_service.isMasked();
    m_startButton->setEnabled(!m_busy && !running && !masked);
    m_stopButton->setEnabled(!m_busy && running);
    m_restartButton->setEnabled(!m_busy && !masked);
    m_reloadButton->setEnabled(!m_busy && running);
    const auto chosen = Service::StartupType(m_startup->currentData().toInt());
    m_applyStartup->setEnabled(!m_busy && chosen != m_service.startupType() && chosen != Service::StartupType::Static);
}

void PropertiesDialog::startLoading()
{
    if (m_watcher->isRunning())
        return;
    const Systemctl::Scope scope = m_scope;
    const QString unit = m_service.name;
    m_watcher->setFuture(QtConcurrent::run([scope, unit] {
        Details d;
        d.props = Systemctl::show(scope, unit, kProps);
        d.unitFile = Systemctl::cat(scope, unit, &d.unitFileError);
        d.log = Systemctl::journal(scope, unit, 300, &d.logError);
        return d;
    }));
}

void PropertiesDialog::showDetails(const Details &d)
{
    const auto p = [&d](const char *name) { return d.props.value(QLatin1String(name)); };
    const QLocale loc;

    m_path->setText(p("FragmentPath").isEmpty() ? QStringLiteral("(none: generated or transient)") : p("FragmentPath"));
    m_exec->setText(execCommand(p("ExecStart")));
    QString runAs = p("User").isEmpty() ? (m_scope == Systemctl::Scope::User ? QStringLiteral("you") : QStringLiteral("root"))
                                        : p("User");
    if (p("DynamicUser") == QLatin1String("yes"))
        runAs += QStringLiteral(" (a dynamic user)");
    if (!p("Group").isEmpty())
        runAs += QStringLiteral(", group %1").arg(p("Group"));
    m_runAs->setText(runAs);
    m_type->setText(QStringLiteral("%1, restart: %2").arg(p("Type"), p("Restart")));

    m_pid->setText(p("MainPID").toInt() > 0 ? p("MainPID") : QStringLiteral("—"));
    m_since->setText(m_service.isRunning() ? p("ActiveEnterTimestamp")
                                           : (p("InactiveEnterTimestamp").isEmpty() ? QStringLiteral("—")
                                                                                    : QStringLiteral("stopped %1").arg(p("InactiveEnterTimestamp"))));
    m_memory->setText(isUnset(p("MemoryCurrent")) ? QStringLiteral("—") : loc.formattedDataSize(p("MemoryCurrent").toLongLong()));
    if (isUnset(p("CPUUsageNSec")))
        m_cpu->setText(QStringLiteral("—"));
    else
        m_cpu->setText(QStringLiteral("%1 s").arg(loc.toString(p("CPUUsageNSec").toDouble() / 1e9, 'f', 2)));
    m_tasks->setText(isUnset(p("TasksCurrent")) ? QStringLiteral("—") : p("TasksCurrent"));
    if (m_service.status() == Service::Status::Failed && !p("Result").isEmpty())
        m_status->setText(m_status->text() + QStringLiteral(" — result: %1, exit status %2").arg(p("Result"), p("ExecMainStatus")));
    m_reloadButton->setVisible(p("CanReload") != QLatin1String("no"));

    // Dependencies: what this one needs, and what needs it.
    m_deps->clear();
    const struct
    {
        const char *prop;
        const char *label;
    } groups[] = {
        {"Requires", "Requires (fails without)"},
        {"Requisite", "Requisite (must already run)"},
        {"BindsTo", "Bound to"},
        {"Wants", "Wants (starts along, may fail)"},
        {"After", "Starts after"},
        {"Before", "Starts before"},
        {"Conflicts", "Conflicts with"},
        {"WantedBy", "Wanted by"},
        {"RequiredBy", "Required by"},
        {"TriggeredBy", "Triggered by (socket, timer, path)"},
    };
    for (const auto &g : groups) {
        const QStringList units = p(g.prop).split(u' ', Qt::SkipEmptyParts);
        if (units.isEmpty())
            continue;
        auto *top = new QTreeWidgetItem(m_deps, {QStringLiteral("%1 (%2)").arg(QLatin1String(g.label)).arg(units.size())});
        for (const QString &u : units)
            new QTreeWidgetItem(top, {u});
        top->setExpanded(units.size() <= 12);
    }

    m_log->setPlainText(d.log.isEmpty() ? (d.logError.isEmpty() ? QStringLiteral("(no journal entries)") : d.logError)
                                        : d.log);
    m_log->moveCursor(QTextCursor::End);
    m_unitFile->setPlainText(d.unitFile.isEmpty() ? d.unitFileError : d.unitFile);
}
