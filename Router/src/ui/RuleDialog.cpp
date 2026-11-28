#include "ui/RuleDialog.h"

#include "core/Firewall.h"
#include "ui/Widgets.h"

#include <QCheckBox>
#include <QComboBox>
#include <QDialogButtonBox>
#include <QFormLayout>
#include <QGridLayout>
#include <QGroupBox>
#include <QLabel>
#include <QLineEdit>
#include <QTabWidget>
#include <QVBoxLayout>

namespace {

const char *const kStates[5] = {"new", "established", "related", "invalid", "untracked"};

struct ActionDef
{
    const char *key;
    const char *text;
};

QList<ActionDef> actionsFor(Nft::Section s)
{
    switch (s) {
    case Nft::Section::Filter:
        return {{"accept", "accept"}, {"drop", "drop"}, {"reject", "reject"}, {"jump", "jump"}, {"goto", "goto"},
                {"return", "return"}, {"", "passthrough (count, log)"}};
    case Nft::Section::Nat:
        return {{"masquerade", "masquerade"}, {"dnat", "dst-nat"}, {"snat", "src-nat"}, {"redirect", "redirect"},
                {"accept", "accept (no NAT)"}, {"return", "return"}, {"jump", "jump"}, {"", "passthrough (count, log)"}};
    case Nft::Section::Mangle:
        return {{"mark", "mark packet"}, {"accept", "accept"}, {"drop", "drop"}, {"return", "return"}, {"jump", "jump"},
                {"", "passthrough (count, log)"}};
    case Nft::Section::Raw:
        return {{"notrack", "notrack (no connection tracking)"}, {"drop", "drop"}, {"accept", "accept"}, {"return", "return"},
                {"jump", "jump"}, {"", "passthrough (count, log)"}};
    }
    return {};
}

void setCombo(QComboBox *c, const QString &text)
{
    const int i = c->findText(text);
    if (i >= 0)
        c->setCurrentIndex(i);
    else
        c->setEditText(text);
}

} // namespace

RuleDialog::RuleDialog(Nft::Section section, const Rule &rule, const QList<Target> &targets, const QStringList &interfaces,
                       QWidget *parent)
    : QDialog(parent),
      m_section(section),
      m_targets(targets),
      m_base(rule)
{
    setWindowTitle(QStringLiteral("%1 Rule").arg(Nft::sectionName(section)));
    auto *v = new QVBoxLayout(this);

    auto *top = new QFormLayout;
    m_target = new QComboBox(this);
    for (const Target &t : m_targets)
        m_target->addItem(t.label);
    m_target->setEnabled(m_targets.size() > 1);
    m_target->setToolTip(QStringLiteral("The table the rule goes into. New rules belong in LinuxCP's own table; "
                                        "the others are other programs' tables, changed in place."));
    top->addRow(QStringLiteral("Table:"), m_target);
    v->addLayout(top);

    m_tabs = new QTabWidget(this);
    // ---- General
    auto *general = new QWidget(this);
    auto *g = new QFormLayout(general);
    m_chain = new QComboBox(general);
    m_chain->setEditable(true);
    m_chain->setToolTip(QStringLiteral("A base chain, or a name of your own for a chain to jump to."));
    g->addRow(QStringLiteral("Chain:"), m_chain);
    const QString addrTip = QStringLiteral("An address or network (10.0.0.0/8), a range (10.0.0.1-10.0.0.9), several separated by commas; "
                                           "! before it means not.");
    m_src = new QLineEdit(general);
    m_src->setToolTip(addrTip);
    g->addRow(QStringLiteral("Src. Address:"), m_src);
    m_dst = new QLineEdit(general);
    m_dst->setToolTip(addrTip);
    g->addRow(QStringLiteral("Dst. Address:"), m_dst);
    m_proto = new QComboBox(general);
    m_proto->setEditable(true);
    m_proto->addItems({QString(), QStringLiteral("tcp"), QStringLiteral("udp"), QStringLiteral("tcp,udp"), QStringLiteral("icmp"),
                       QStringLiteral("icmpv6"), QStringLiteral("gre"), QStringLiteral("esp"), QStringLiteral("ah"), QStringLiteral("sctp"),
                       QStringLiteral("igmp"), QStringLiteral("ospf")});
    g->addRow(QStringLiteral("Protocol:"), m_proto);
    const QString portTip = QStringLiteral("A port (22), a range (1000-2000), several separated by commas (80,443); ! before it means not.");
    m_srcPort = new QLineEdit(general);
    m_srcPort->setToolTip(portTip);
    g->addRow(QStringLiteral("Src. Port:"), m_srcPort);
    m_dstPort = new QLineEdit(general);
    m_dstPort->setToolTip(portTip);
    g->addRow(QStringLiteral("Dst. Port:"), m_dstPort);
    QStringList ifs{QString()};
    ifs << interfaces;
    m_in = new QComboBox(general);
    m_in->setEditable(true);
    m_in->addItems(ifs);
    m_in->setToolTip(QStringLiteral("The interface the packet came in on; wildcards like eth* work; ! before it means not."));
    g->addRow(QStringLiteral("In. Interface:"), m_in);
    m_out = new QComboBox(general);
    m_out->setEditable(true);
    m_out->addItems(ifs);
    m_out->setToolTip(QStringLiteral("The interface the packet leaves through."));
    g->addRow(QStringLiteral("Out. Interface:"), m_out);
    auto *states = new QWidget(general);
    auto *sl = new QHBoxLayout(states);
    sl->setContentsMargins(0, 0, 0, 0);
    m_stateNot = new QCheckBox(QStringLiteral("not"), states);
    sl->addWidget(m_stateNot);
    for (int i = 0; i < 5; ++i) {
        m_states[i] = new QCheckBox(QLatin1String(kStates[i]), states);
        sl->addWidget(m_states[i]);
    }
    sl->addStretch(1);
    g->addRow(QStringLiteral("Connection State:"), states);
    m_comment = new QLineEdit(general);
    g->addRow(QStringLiteral("Comment:"), m_comment);
    m_tabs->addTab(general, QStringLiteral("General"));

    // ---- Advanced
    auto *adv = new QWidget(this);
    auto *a = new QFormLayout(adv);
    m_srcList = new QComboBox(adv);
    m_srcList->setEditable(true);
    m_srcList->setToolTip(QStringLiteral("An address list (Firewall > Address Lists); ! before it means not in it."));
    a->addRow(QStringLiteral("Src. Address List:"), m_srcList);
    m_dstList = new QComboBox(adv);
    m_dstList->setEditable(true);
    a->addRow(QStringLiteral("Dst. Address List:"), m_dstList);
    m_family = new QComboBox(adv);
    m_family->addItems({QStringLiteral("IPv4 and IPv6"), QStringLiteral("ipv4"), QStringLiteral("ipv6")});
    a->addRow(QStringLiteral("Family:"), m_family);
    m_limit = new QLineEdit(adv);
    m_limit->setPlaceholderText(QStringLiteral("e.g. 10/second burst 20 packets, over 1 mbytes/second"));
    a->addRow(QStringLiteral("Limit:"), m_limit);
    m_extra = new QLineEdit(adv);
    m_extra->setPlaceholderText(QStringLiteral("other nft matches, e.g. tcp flags syn / ip ttl < 5 / icmp type echo-request"));
    a->addRow(QStringLiteral("More (nft):"), m_extra);
    m_counter = new QCheckBox(QStringLiteral("Count packets and bytes"), adv);
    a->addRow(QString(), m_counter);
    m_tabs->addTab(adv, QStringLiteral("Advanced"));

    // ---- Action
    auto *act = new QWidget(this);
    auto *ac = new QFormLayout(act);
    m_action = new QComboBox(act);
    ac->addRow(QStringLiteral("Action:"), m_action);
    m_argLabel = new QLabel(QStringLiteral("To Addresses:"), act);
    m_arg = new QLineEdit(act);
    ac->addRow(m_argLabel, m_arg);
    m_portsLabel = new QLabel(QStringLiteral("To Ports:"), act);
    m_ports = new QLineEdit(act);
    ac->addRow(m_portsLabel, m_ports);
    m_rejectLabel = new QLabel(QStringLiteral("Reject With:"), act);
    m_rejectWith = new QComboBox(act);
    m_rejectWith->setEditable(true);
    m_rejectWith->addItems({QString(), QStringLiteral("icmpx port-unreachable"), QStringLiteral("icmpx admin-prohibited"),
                            QStringLiteral("icmpx host-unreachable"), QStringLiteral("icmpx no-route"), QStringLiteral("tcp reset")});
    ac->addRow(m_rejectLabel, m_rejectWith);
    m_log = new QCheckBox(QStringLiteral("Log (to the kernel log: Event Viewer > Kernel)"), act);
    ac->addRow(QString(), m_log);
    m_logPrefix = new QLineEdit(act);
    ac->addRow(QStringLiteral("Log Prefix:"), m_logPrefix);
    m_tabs->addTab(act, QStringLiteral("Action"));
    v->addWidget(m_tabs, 1);

    auto *textBox = new QGroupBox(QStringLiteral("As nftables rule"), this);
    auto *tl = new QVBoxLayout(textBox);
    m_text = new QLineEdit(textBox);
    m_text->setReadOnly(true);
    QFont mono(QStringLiteral("monospace"));
    mono.setStyleHint(QFont::Monospace);
    m_text->setFont(mono);
    tl->addWidget(m_text);
    m_editText = new QCheckBox(QStringLiteral("Edit the rule as text"), textBox);
    tl->addWidget(m_editText);
    v->addWidget(textBox);

    auto *buttons = new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Cancel, this);
    connect(buttons, &QDialogButtonBox::accepted, this, &RuleDialog::accept);
    connect(buttons, &QDialogButtonBox::rejected, this, &QDialog::reject);
    v->addWidget(buttons);

    fillActions();
    updateTarget();
    load(rule);

    // Anything changed: the text again.
    for (QLineEdit *e : {m_src, m_dst, m_srcPort, m_dstPort, m_limit, m_extra, m_arg, m_ports, m_logPrefix, m_comment})
        connect(e, &QLineEdit::textChanged, this, &RuleDialog::updatePreview);
    for (QComboBox *c : {m_chain, m_proto, m_in, m_out, m_srcList, m_dstList, m_rejectWith})
        connect(c, &QComboBox::currentTextChanged, this, &RuleDialog::updatePreview);
    connect(m_family, &QComboBox::currentIndexChanged, this, &RuleDialog::updatePreview);
    for (QCheckBox *c : {m_stateNot, m_states[0], m_states[1], m_states[2], m_states[3], m_states[4], m_counter, m_log})
        connect(c, &QCheckBox::toggled, this, &RuleDialog::updatePreview);
    connect(m_action, &QComboBox::currentIndexChanged, this, [this] {
        updateAction();
        updatePreview();
    });
    connect(m_target, &QComboBox::currentIndexChanged, this, [this] {
        updateTarget();
        updatePreview();
    });
    connect(m_editText, &QCheckBox::toggled, this, [this](bool on) {
        m_text->setReadOnly(!on);
        m_tabs->setEnabled(!on);
        if (!on)
            load(Rule::parse(m_text->text()));
    });
    updateAction();
    updatePreview();
    resize(560, sizeHint().height());
}

void RuleDialog::fillActions()
{
    for (const ActionDef &a : actionsFor(m_section))
        m_action->addItem(QLatin1String(a.text), QLatin1String(a.key));
}

void RuleDialog::updateTarget()
{
    const int t = qMax(0, m_target->currentIndex());
    if (t >= m_targets.size())
        return;
    const QString chain = m_chain->currentText();
    m_chain->clear();
    m_chain->addItems(m_targets.at(t).chains);
    setCombo(m_chain, chain.isEmpty() && !m_targets.at(t).chains.isEmpty() ? m_targets.at(t).chains.first() : chain);
    for (QComboBox *c : {m_srcList, m_dstList}) {
        const QString cur = c->currentText();
        c->clear();
        c->addItem(QString());
        c->addItems(m_targets.at(t).lists);
        setCombo(c, cur);
    }
}

void RuleDialog::updateAction()
{
    const QString a = m_action->currentData().toString();
    const bool nat = a == QLatin1String("dnat") || a == QLatin1String("snat");
    const bool jump = a == QLatin1String("jump") || a == QLatin1String("goto");
    const bool mark = a == QLatin1String("mark");
    m_argLabel->setText(jump ? QStringLiteral("Jump Target:") : mark ? QStringLiteral("New Mark:") : QStringLiteral("To Address:"));
    m_arg->setPlaceholderText(nat    ? QStringLiteral("10.0.0.5, 10.0.0.5:8080, 10.0.0.5-10.0.0.9")
                              : jump ? QStringLiteral("a chain of this table")
                              : mark ? QStringLiteral("0x1")
                                     : QString());
    m_argLabel->setVisible(nat || jump || mark);
    m_arg->setVisible(nat || jump || mark);
    const bool ports = a == QLatin1String("masquerade") || a == QLatin1String("redirect");
    m_portsLabel->setVisible(ports);
    m_ports->setVisible(ports);
    m_ports->setPlaceholderText(a == QLatin1String("redirect") ? QStringLiteral("8080 (on this machine)") : QStringLiteral("1024-65535 (optional)"));
    const bool reject = a == QLatin1String("reject");
    m_rejectLabel->setVisible(reject);
    m_rejectWith->setVisible(reject);
}

void RuleDialog::load(const Rule &r)
{
    m_loading = true;
    setCombo(m_chain, r.chain);
    m_src->setText(r.srcAddress);
    m_dst->setText(r.dstAddress);
    setCombo(m_proto, r.protocol);
    m_srcPort->setText(r.srcPort);
    m_dstPort->setText(r.dstPort);
    setCombo(m_in, r.inInterface);
    setCombo(m_out, r.outInterface);
    QString states = r.connectionState;
    m_stateNot->setChecked(states.startsWith(u'!'));
    if (states.startsWith(u'!'))
        states = states.mid(1);
    const QStringList st = states.split(u',', Qt::SkipEmptyParts);
    for (int i = 0; i < 5; ++i)
        m_states[i]->setChecked(st.contains(QLatin1String(kStates[i])));
    setCombo(m_srcList, r.srcList);
    setCombo(m_dstList, r.dstList);
    m_family->setCurrentIndex(r.family == QLatin1String("ipv4") ? 1 : r.family == QLatin1String("ipv6") ? 2 : 0);
    m_limit->setText(r.limit);
    m_extra->setText(r.extra);
    m_counter->setChecked(r.counter);
    int ai = m_action->findData(r.action);
    if (ai < 0) {
        // An action of another section (a rule moved over): keep it as written.
        m_action->addItem(r.action, r.action);
        ai = m_action->count() - 1;
    }
    m_action->setCurrentIndex(ai);
    if (r.action == QLatin1String("reject"))
        setCombo(m_rejectWith, r.actionArg);
    else
        m_arg->setText(r.actionArg);
    m_ports->setText(r.toPorts);
    m_log->setChecked(r.log);
    m_logPrefix->setText(r.logPrefix);
    m_comment->setText(r.comment);
    m_loading = false;
    updateAction();
    updatePreview();
}

Rule RuleDialog::rule() const
{
    if (m_editText->isChecked()) {
        Rule r = Rule::parse(m_text->text());
        r.chain = m_chain->currentText().trimmed();
        r.disabled = m_base.disabled;
        return r;
    }
    Rule r;
    r.chain = m_chain->currentText().trimmed();
    r.disabled = m_base.disabled;
    r.srcAddress = m_src->text().trimmed();
    r.dstAddress = m_dst->text().trimmed();
    r.protocol = m_proto->currentText().trimmed();
    r.srcPort = m_srcPort->text().trimmed();
    r.dstPort = m_dstPort->text().trimmed();
    r.inInterface = m_in->currentText().trimmed();
    r.outInterface = m_out->currentText().trimmed();
    QStringList st;
    for (int i = 0; i < 5; ++i)
        if (m_states[i]->isChecked())
            st << QLatin1String(kStates[i]);
    if (!st.isEmpty())
        r.connectionState = (m_stateNot->isChecked() ? QStringLiteral("!") : QString()) + st.join(u',');
    r.srcList = m_srcList->currentText().trimmed();
    r.dstList = m_dstList->currentText().trimmed();
    r.family = m_family->currentIndex() == 1 ? QStringLiteral("ipv4") : m_family->currentIndex() == 2 ? QStringLiteral("ipv6") : QString();
    r.limit = m_limit->text().trimmed();
    r.extra = m_extra->text().trimmed();
    r.counter = m_counter->isChecked();
    r.action = m_action->currentData().toString();
    const QString a = r.action;
    if (a == QLatin1String("reject"))
        r.actionArg = m_rejectWith->currentText().trimmed();
    else if (a == QLatin1String("dnat") || a == QLatin1String("snat") || a == QLatin1String("jump") || a == QLatin1String("goto")
             || a == QLatin1String("mark"))
        r.actionArg = m_arg->text().trimmed();
    else if ((a == QLatin1String("masquerade") || a == QLatin1String("redirect")) && m_base.action == a)
        r.actionArg = m_base.actionArg; // its flags (random, persistent)
    if (a == QLatin1String("masquerade") || a == QLatin1String("redirect"))
        r.toPorts = m_ports->text().trimmed();
    r.log = m_log->isChecked();
    r.logPrefix = r.log ? m_logPrefix->text() : QString();
    r.comment = m_comment->text().trimmed();
    return r;
}

int RuleDialog::target() const
{
    return m_target->currentIndex();
}

void RuleDialog::updatePreview()
{
    if (m_loading || m_editText->isChecked())
        return;
    const int t = qMax(0, m_target->currentIndex());
    const Target &tg = m_targets.value(t);
    m_text->setText(rule().toText(tg.family, tg.setFamily));
}

void RuleDialog::accept()
{
    const Rule r = rule();
    if (r.chain.isEmpty()) {
        Ui::error(this, windowTitle(), QStringLiteral("The rule needs a chain."));
        return;
    }
    const QString a = r.action;
    if ((a == QLatin1String("dnat") || a == QLatin1String("snat")) && r.actionArg.isEmpty()) {
        Ui::error(this, windowTitle(), QStringLiteral("%1 needs the address to translate to.").arg(m_action->currentText()));
        return;
    }
    if ((a == QLatin1String("jump") || a == QLatin1String("goto")) && r.actionArg.isEmpty()) {
        Ui::error(this, windowTitle(), QStringLiteral("Which chain to jump to?"));
        return;
    }
    if (a == QLatin1String("redirect") && r.toPorts.isEmpty()) {
        Ui::error(this, windowTitle(), QStringLiteral("Redirect needs the port on this machine."));
        return;
    }
    if ((!r.srcPort.isEmpty() || !r.dstPort.isEmpty()) && !r.protocol.isEmpty()) {
        const QString p = r.protocol.startsWith(u'!') ? r.protocol.mid(1) : r.protocol;
        for (const QString &one : p.split(u',')) {
            if (one != QLatin1String("tcp") && one != QLatin1String("udp") && one != QLatin1String("sctp") && one != QLatin1String("udplite")) {
                Ui::error(this, windowTitle(), QStringLiteral("Ports need tcp, udp or sctp as protocol."));
                return;
            }
        }
    }
    QDialog::accept();
}
