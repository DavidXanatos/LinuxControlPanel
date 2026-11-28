#include "ui/FirewallPages.h"

#include "core/Firewall.h"
#include "core/Net.h"
#include "core/SafeMode.h"
#include "ui/Context.h"
#include "ui/RuleDialog.h"

#include <QAction>
#include <QApplication>
#include <QButtonGroup>
#include <QCheckBox>
#include <QComboBox>
#include <QGridLayout>
#include <QGroupBox>
#include <QHBoxLayout>
#include <QHeaderView>
#include <QLabel>
#include <QLineEdit>
#include <QPlainTextEdit>
#include <QPushButton>
#include <QRegularExpression>
#include <QSet>
#include <QRadioButton>
#include <QScrollArea>
#include <QSplitter>
#include <QTabWidget>
#include <QTimer>
#include <QToolBar>
#include <QTreeWidget>
#include <QVBoxLayout>

#include <algorithm>

namespace {

constexpr int KindRole = Qt::UserRole;
constexpr int IndexRole = Qt::UserRole + 1;
constexpr int FamilyRole = Qt::UserRole + 2;
constexpr int TableRole = Qt::UserRole + 3;
constexpr int ChainRole = Qt::UserRole + 4;
constexpr int HandleRole = Qt::UserRole + 5;
constexpr int KeyRole = Qt::UserRole + 99;

QString number(quint64 n)
{
    return QLocale().toString(qulonglong(n));
}

QStringList ownLists(const Firewall::Config &fw)
{
    QStringList out;
    for (const Firewall::AddressList &l : fw.lists)
        out << l.name;
    return out;
}

void fillRow(QTreeWidgetItem *it, const Rule &r, const QString &table, const QString &chain)
{
    it->setText(1, table);
    it->setText(2, chain);
    it->setText(3, r.actionText());
    it->setText(4, r.srcAddress.isEmpty() && !r.srcList.isEmpty() ? u'@' + r.srcList : r.srcAddress);
    it->setText(5, r.dstAddress.isEmpty() && !r.dstList.isEmpty() ? u'@' + r.dstList : r.dstAddress);
    it->setText(6, r.protocol);
    it->setText(7, r.srcPort);
    it->setText(8, r.dstPort);
    it->setText(9, r.inInterface);
    it->setText(10, r.outInterface);
    it->setText(11, r.counter ? Net::bytes(r.bytes) : QString());
    it->setText(12, r.counter ? number(r.packets) : QString());
    QString comment = r.comment;
    if (!r.connectionState.isEmpty())
        comment = QStringLiteral("[%1] ").arg(r.connectionState) + comment;
    if (!r.extra.isEmpty())
        comment += QStringLiteral(" {%1}").arg(r.extra);
    it->setText(13, comment.trimmed());
    it->setToolTip(13, comment.trimmed());
    const QString action = r.action;
    QColor c;
    if (action == QLatin1String("drop") || action == QLatin1String("reject"))
        c = QColor(0xc0, 0x30, 0x30);
    else if (action == QLatin1String("accept"))
        c = QColor(0x20, 0x8a, 0x20);
    if (c.isValid())
        it->setForeground(3, c);
}

} // namespace

// =============================================================== RulesPage

RulesPage::RulesPage(Context *ctx, Nft::Section section, QWidget *parent)
    : Ui::Page(Nft::sectionName(section), parent),
      m_ctx(ctx),
      m_section(section)
{
    addTool("list-add", QStringLiteral("Add"), [this] { add(); }, QStringLiteral("A new rule, at the end of its chain"));
    addTool("list-remove", QStringLiteral("Remove"), [this] { remove(); });
    addTool("dialog-ok-apply", QStringLiteral("Enable"), [this] { setDisabled(false); }, QStringLiteral("LinuxCP's rules only"));
    addTool("dialog-cancel", QStringLiteral("Disable"), [this] { setDisabled(true); },
            QStringLiteral("Keeps the rule but does not load it (LinuxCP's rules only)"));
    addTool("edit-copy", QStringLiteral("Copy"), [this] {
        if (QTreeWidgetItem *it = current()) {
            Rule r;
            if (it->data(0, KindRole).toInt() == Own)
                r = m_ctx->fw.rules.value(it->data(0, IndexRole).toInt()).rule;
            else if (const Nft::Chain *c = chainOf(it))
                for (const Nft::RuleRef &ref : c->rules)
                    if (ref.handle == it->data(0, HandleRole).toLongLong())
                        r = ref.rule;
            add(&r);
        }
    });
    addSeparator();
    addTool("go-up", QStringLiteral("Up"), [this] { move(-1); }, QStringLiteral("Earlier in the chain (LinuxCP's rules)"));
    addTool("go-down", QStringLiteral("Down"), [this] { move(1); });
    addTool("go-jump", QStringLiteral("Take Over"), [this] { takeOver(); },
            QStringLiteral("Move another table's rules into LinuxCP's own table, where they are kept and can be disabled"));
    addTool("edit-clear", QStringLiteral("Reset Counters"), [this] { resetCounters(); });
    addSeparator();
    m_tables = new QComboBox(this);
    m_tables->setToolTip(QStringLiteral("Which tables' rules to show"));
    m_tables->setMinimumContentsLength(18);
    m_bar->addWidget(new QLabel(QStringLiteral(" Table: "), this));
    m_bar->addWidget(m_tables);
    connect(m_tables, &QComboBox::activated, this, &RulesPage::refresh);

    addList({QStringLiteral("#"), QStringLiteral("Table"), QStringLiteral("Chain"), QStringLiteral("Action"), QStringLiteral("Src. Address"),
             QStringLiteral("Dst. Address"), QStringLiteral("Protocol"), QStringLiteral("Src. Port"), QStringLiteral("Dst. Port"),
             QStringLiteral("In. Interface"), QStringLiteral("Out. Interface"), QStringLiteral("Bytes"), QStringLiteral("Packets"),
             QStringLiteral("Comment")});
    m_list->setColumnWidth(0, 54);
    m_list->setColumnWidth(1, 120);
    m_list->setColumnWidth(3, 130);
    connect(m_list, &QTreeWidget::itemDoubleClicked, this, [this](QTreeWidgetItem *it) { edit(it); });
    connect(ctx, &Context::firewallChanged, this, [this] {
        if (isVisible())
            refresh();
    });
    m_timer = new QTimer(this);
    m_timer->setInterval(3000);
    connect(m_timer, &QTimer::timeout, this, [this] {
        // Counters: read again, unless a dialog is open.
        if (!QApplication::activeModalWidget()) {
            m_ctx->loadFirewall();
            refresh();
        }
    });
}

void RulesPage::onShown()
{
    m_ctx->loadFirewall();
    refresh();
    m_timer->start();
}

void RulesPage::onHidden()
{
    m_timer->stop();
}

const Nft::Chain *RulesPage::chainOf(QTreeWidgetItem *item) const
{
    const Nft::Table *t = m_ctx->ruleset.table(item->data(0, FamilyRole).toString(), item->data(0, TableRole).toString());
    if (!t)
        return nullptr;
    for (const Nft::Chain &c : t->chains)
        if (c.name == item->data(0, ChainRole).toString())
            return &c;
    return nullptr;
}

QList<int> RulesPage::selectedOwn() const
{
    QList<int> out;
    for (QTreeWidgetItem *it : selected())
        if (it->data(0, KindRole).toInt() == Own)
            out << it->data(0, IndexRole).toInt();
    std::sort(out.begin(), out.end());
    return out;
}

void RulesPage::refresh()
{
    // The table choice: all, LinuxCP's, or one of the others.
    const QString chosen = m_tables->currentData().toString();
    m_tables->clear();
    m_tables->addItem(QStringLiteral("All tables"), QString());
    m_tables->addItem(QStringLiteral("LinuxCP (own)"), QStringLiteral("inet linuxcp"));
    for (const Nft::Table &t : m_ctx->ruleset.tables) {
        if (t.ours())
            continue;
        bool here = false;
        for (const Nft::Chain &c : t.chains)
            here |= c.section == m_section && c.base;
        if (here)
            m_tables->addItem(QStringLiteral("%1 %2 (%3)").arg(t.family, t.name, t.owner()), t.family + u' ' + t.name);
    }
    const int ci = m_tables->findData(chosen);
    m_tables->setCurrentIndex(ci >= 0 ? ci : 0);
    const QString filter = m_tables->currentData().toString();

    beginRefill();
    m_list->clear();
    int n = 0;
    const QFont italic = [this] {
        QFont f = m_list->font();
        f.setItalic(true);
        return f;
    }();
    // LinuxCP's: first what the defaults add (dynamic, "D"), then the rules.
    if (filter.isEmpty() || filter == QLatin1String("inet linuxcp")) {
        if (const Nft::Table *own = m_ctx->ruleset.table(QStringLiteral("inet"), QStringLiteral("linuxcp"))) {
            for (const Nft::Chain &c : own->chains) {
                if (c.section != m_section)
                    continue;
                for (const Nft::RuleRef &ref : c.rules) {
                    if (!Firewall::isAutoRule(ref.rule))
                        continue;
                    auto *it = new QTreeWidgetItem(m_list);
                    it->setText(0, QStringLiteral("%1 D").arg(n++));
                    fillRow(it, ref.rule, QStringLiteral("LinuxCP"), c.name);
                    it->setText(13, ref.rule.comment.mid(10));
                    it->setData(0, KindRole, Auto);
                    it->setData(0, KeyRole, QStringLiteral("auto:%1").arg(ref.handle));
                    for (int col = 0; col < 14; ++col)
                        it->setFont(col, italic);
                    it->setToolTip(0, QStringLiteral("Dynamic: added by the settings on Firewall > Overview"));
                }
            }
        }
        for (int i = 0; i < m_ctx->fw.rules.size(); ++i) {
            const Firewall::OwnRule &r = m_ctx->fw.rules.at(i);
            if (r.section != m_section)
                continue;
            auto *it = new QTreeWidgetItem(m_list);
            it->setText(0, r.rule.disabled ? QStringLiteral("%1 X").arg(n++) : QString::number(n++));
            fillRow(it, r.rule, QStringLiteral("LinuxCP"), r.rule.chain);
            it->setData(0, KindRole, Own);
            it->setData(0, IndexRole, i);
            it->setData(0, KeyRole, QStringLiteral("own:%1").arg(i));
            if (r.rule.disabled) {
                for (int col = 0; col < 14; ++col)
                    it->setForeground(col, m_list->palette().brush(QPalette::Disabled, QPalette::Text));
                it->setToolTip(0, QStringLiteral("Disabled: kept, not loaded"));
            }
        }
    }
    for (const Nft::Table &t : m_ctx->ruleset.tables) {
        if (t.ours() || (!filter.isEmpty() && filter != t.family + u' ' + t.name))
            continue;
        for (const Nft::Chain &c : t.chains) {
            if (c.section != m_section)
                continue;
            for (const Nft::RuleRef &ref : c.rules) {
                auto *it = new QTreeWidgetItem(m_list);
                it->setText(0, QString::number(n++));
                fillRow(it, ref.rule, QStringLiteral("%1 %2").arg(t.family, t.name), c.name);
                it->setData(0, KindRole, Foreign);
                it->setData(0, FamilyRole, t.family);
                it->setData(0, TableRole, t.name);
                it->setData(0, ChainRole, c.name);
                it->setData(0, HandleRole, ref.handle);
                it->setData(0, KeyRole, QStringLiteral("%1 %2 %3 %4").arg(t.family, t.name, c.name).arg(ref.handle));
                it->setToolTip(1, QStringLiteral("Made by %1; changes go to that table directly.\n%2").arg(t.owner(), ref.text));
            }
        }
    }
    endRefill();
    QString status = QStringLiteral("%1 rules").arg(m_list->topLevelItemCount());
    if (!m_ctx->ruleset.error.isEmpty())
        status = QStringLiteral("The rules cannot be read: %1").arg(m_ctx->ruleset.error);
    else if (!m_ctx->fw.enabled)
        status += QStringLiteral(" — LinuxCP's firewall is off (Firewall > Overview): its rules are kept, not loaded");
    setStatus(status);
}

void RulesPage::add(const Rule *copyOf)
{
    QList<RuleDialog::Target> targets;
    RuleDialog::Target own;
    own.label = QStringLiteral("LinuxCP (own table)");
    own.chains = Firewall::chainsOf(m_section);
    for (const Firewall::OwnRule &r : m_ctx->fw.rules)
        if (r.section == m_section && !own.chains.contains(r.rule.chain))
            own.chains << r.rule.chain;
    own.lists = ownLists(m_ctx->fw);
    const Firewall::Config fw = m_ctx->fw;
    own.setFamily = [fw](const QString &name) {
        const Firewall::AddressList *l = fw.list(name);
        return l ? l->family : QStringLiteral("ipv4");
    };
    targets << own;
    QList<const Nft::Table *> foreign;
    for (const Nft::Table &t : m_ctx->ruleset.tables) {
        if (t.ours())
            continue;
        RuleDialog::Target tg;
        tg.own = false;
        tg.family = t.family;
        tg.table = t.name;
        tg.label = QStringLiteral("%1 %2 (%3)").arg(t.family, t.name, t.owner());
        for (const Nft::Chain &c : t.chains)
            if (c.section == m_section || !c.base)
                tg.chains << c.name;
        bool base = false;
        for (const Nft::Chain &c : t.chains)
            base |= c.section == m_section && c.base;
        if (!base)
            continue;
        QHash<QString, QString> fams;
        for (const Nft::Set &s : t.sets) {
            tg.lists << s.name;
            fams.insert(s.name, s.addressFamily());
        }
        tg.setFamily = [fams](const QString &name) { return fams.value(name); };
        targets << tg;
    }
    Rule r;
    if (copyOf) {
        r = *copyOf;
        r.packets = r.bytes = 0;
    } else {
        r.chain = own.chains.value(0);
        r.action = m_section == Nft::Section::Nat ? QStringLiteral("masquerade")
                   : m_section == Nft::Section::Raw ? QStringLiteral("notrack")
                   : m_section == Nft::Section::Mangle ? QStringLiteral("mark")
                                                       : QStringLiteral("accept");
        if (m_section == Nft::Section::Nat)
            r.chain = QStringLiteral("srcnat");
    }
    RuleDialog dlg(m_section, r, targets, m_ctx->interfaceNames(true), this);
    if (dlg.exec() != QDialog::Accepted)
        return;
    const Rule nr = dlg.rule();
    const RuleDialog::Target &tg = targets.at(qMax(0, dlg.target()));
    if (tg.own) {
        // After the selected rule of LinuxCP's, else at the end.
        int at = int(m_ctx->fw.rules.size());
        const QList<int> sel = selectedOwn();
        if (!sel.isEmpty())
            at = sel.last() + 1;
        m_ctx->fw.rules.insert(at, Firewall::OwnRule{m_section, nr});
        if (!m_ctx->fw.enabled && !m_ctx->fw.rules.isEmpty()
            && Ui::confirm(this, QStringLiteral("Firewall"),
                           QStringLiteral("LinuxCP's firewall is off, so the rule would be kept but not loaded. Turn the firewall on?"),
                           QStringLiteral("Turn On"))) {
            m_ctx->fw.enabled = true;
        }
        m_ctx->applyFirewall();
    } else {
        Nft::Chain c;
        c.family = tg.family;
        c.table = tg.table;
        c.name = nr.chain;
        const QString text = nr.toText(tg.family, tg.setFamily);
        m_ctx->changeRuleset([c, text] { return Nft::insertRule(c, text); }, QStringLiteral("Add rule"));
    }
}

void RulesPage::edit(QTreeWidgetItem *it)
{
    if (!it)
        return;
    const int kind = it->data(0, KindRole).toInt();
    if (kind == Auto) {
        Ui::error(this, QStringLiteral("Rule"), QStringLiteral("This rule comes from the settings on Firewall > Overview; change it there."));
        return;
    }
    if (kind == Own) {
        const int i = it->data(0, IndexRole).toInt();
        RuleDialog::Target own;
        own.label = QStringLiteral("LinuxCP (own table)");
        own.chains = Firewall::chainsOf(m_section);
        own.lists = ownLists(m_ctx->fw);
        const Firewall::Config fw = m_ctx->fw;
        own.setFamily = [fw](const QString &name) {
            const Firewall::AddressList *l = fw.list(name);
            return l ? l->family : QStringLiteral("ipv4");
        };
        RuleDialog dlg(m_section, m_ctx->fw.rules.at(i).rule, {own}, m_ctx->interfaceNames(true), this);
        if (dlg.exec() != QDialog::Accepted)
            return;
        const Rule nr = dlg.rule();
        if (nr == m_ctx->fw.rules.at(i).rule)
            return;
        m_ctx->fw.rules[i].rule = nr;
        m_ctx->applyFirewall();
        return;
    }
    const Nft::Chain *c = chainOf(it);
    if (!c)
        return;
    const qint64 handle = it->data(0, HandleRole).toLongLong();
    Rule old;
    for (const Nft::RuleRef &ref : c->rules)
        if (ref.handle == handle)
            old = ref.rule;
    const Nft::Table *t = m_ctx->ruleset.table(c->family, c->table);
    RuleDialog::Target tg;
    tg.own = false;
    tg.family = c->family;
    tg.table = c->table;
    tg.label = QStringLiteral("%1 %2 (%3)").arg(c->family, c->table, t ? t->owner() : QString());
    QHash<QString, QString> fams;
    if (t) {
        for (const Nft::Chain &ch : t->chains)
            if (ch.section == m_section || !ch.base)
                tg.chains << ch.name;
        for (const Nft::Set &s : t->sets) {
            tg.lists << s.name;
            fams.insert(s.name, s.addressFamily());
        }
    }
    tg.setFamily = [fams](const QString &name) { return fams.value(name); };
    RuleDialog dlg(m_section, old, {tg}, m_ctx->interfaceNames(true), this);
    if (dlg.exec() != QDialog::Accepted)
        return;
    Rule nr = dlg.rule();
    nr.packets = old.packets;
    nr.bytes = old.bytes;
    if (nr == old)
        return;
    const QString text = nr.toText(c->family, tg.setFamily);
    const Nft::Chain chain = *c;
    if (nr.chain == c->name) {
        m_ctx->changeRuleset([chain, handle, text] { return Nft::replaceRule(chain, handle, text); }, QStringLiteral("Change rule"));
    } else {
        // Into another chain: added there, taken out here, in one go.
        Nft::Chain to = chain;
        to.name = nr.chain;
        const QString script = QStringLiteral("add rule %1 %2\ndelete rule %3 handle %4\n").arg(Nft::chainSpec(to), text, Nft::chainSpec(chain)).arg(handle);
        m_ctx->changeRuleset([script] { return Nft::run(script); }, QStringLiteral("Move rule"));
    }
}

void RulesPage::remove()
{
    const auto items = selected();
    if (items.isEmpty())
        return;
    QList<int> own = selectedOwn();
    QStringList foreign;
    for (QTreeWidgetItem *it : items)
        if (it->data(0, KindRole).toInt() == Foreign)
            if (const Nft::Chain *c = chainOf(it))
                foreign << QStringLiteral("delete rule %1 handle %2").arg(Nft::chainSpec(*c)).arg(it->data(0, HandleRole).toLongLong());
    if (own.isEmpty() && foreign.isEmpty())
        return;
    if (!Ui::confirm(this, QStringLiteral("Remove"),
                     QStringLiteral("Remove %1 rule(s)?%2").arg(own.size() + foreign.size())
                         .arg(foreign.isEmpty() ? QString()
                                                : QStringLiteral("\n\nRules of other tables are removed from the running firewall; "
                                                                 "the program that made them may add them again when it restarts.")),
                     QStringLiteral("Remove")))
        return;
    if (!foreign.isEmpty()) {
        const QString script = foreign.join(u'\n');
        m_ctx->changeRuleset([script] { return Nft::run(script); }, QStringLiteral("Remove rules"));
    }
    if (!own.isEmpty()) {
        for (int k = int(own.size()) - 1; k >= 0; --k)
            m_ctx->fw.rules.removeAt(own.at(k));
        m_ctx->applyFirewall();
    }
}

void RulesPage::setDisabled(bool disabled)
{
    const QList<int> own = selectedOwn();
    if (own.isEmpty()) {
        if (!selected().isEmpty())
            Ui::error(this, QStringLiteral("Rule"), QStringLiteral("Only LinuxCP's own rules can be disabled (nftables itself has no "
                                                                   "disabled rules). Take the rule over first, or remove it."));
        return;
    }
    for (int i : own)
        m_ctx->fw.rules[i].rule.disabled = disabled;
    m_ctx->applyFirewall();
}

void RulesPage::move(int delta)
{
    const QList<int> own = selectedOwn();
    if (own.size() != 1)
        return;
    const int i = own.first();
    // The next rule of this section, up or down.
    int j = i + delta;
    while (j >= 0 && j < m_ctx->fw.rules.size() && m_ctx->fw.rules.at(j).section != m_section)
        j += delta;
    if (j < 0 || j >= m_ctx->fw.rules.size())
        return;
    m_ctx->fw.rules.swapItemsAt(i, j);
    if (m_ctx->applyFirewall()) {
        for (int r = 0; r < m_list->topLevelItemCount(); ++r) {
            QTreeWidgetItem *it = m_list->topLevelItem(r);
            it->setSelected(it->data(0, KindRole).toInt() == Own && it->data(0, IndexRole).toInt() == j);
        }
    }
}

void RulesPage::takeOver()
{
    QList<QTreeWidgetItem *> items;
    for (QTreeWidgetItem *it : selected())
        if (it->data(0, KindRole).toInt() == Foreign)
            items << it;
    if (items.isEmpty())
        return;
    if (!Ui::confirm(this, QStringLiteral("Take Over"),
                     QStringLiteral("Move %1 rule(s) into LinuxCP's own table? They are removed from their table and kept by LinuxCP "
                                    "from now on (in its own chains, which run alongside the other table's).")
                         .arg(items.size()),
                     QStringLiteral("Take Over")))
        return;
    QStringList deletes;
    for (QTreeWidgetItem *it : items) {
        const Nft::Chain *c = chainOf(it);
        if (!c)
            continue;
        for (const Nft::RuleRef &ref : c->rules) {
            if (ref.handle != it->data(0, HandleRole).toLongLong())
                continue;
            Rule r = ref.rule;
            // Into the matching chain of LinuxCP's, by hook.
            r.chain = c->base ? c->hook : c->name;
            if (m_section == Nft::Section::Nat)
                r.chain = c->hook == QLatin1String("prerouting") ? QStringLiteral("dstnat")
                          : c->hook == QLatin1String("postrouting") ? QStringLiteral("srcnat") : r.chain;
            r.counter = true;
            m_ctx->fw.rules << Firewall::OwnRule{m_section, r};
            deletes << QStringLiteral("delete rule %1 handle %2").arg(Nft::chainSpec(*c)).arg(ref.handle);
        }
    }
    m_ctx->fw.enabled = true;
    if (m_ctx->applyFirewall()) {
        const QString script = deletes.join(u'\n');
        m_ctx->changeRuleset([script] { return Nft::run(script); }, QStringLiteral("Take over rules"));
    }
}

void RulesPage::resetCounters()
{
    QStringList script;
    for (const Nft::Table &t : m_ctx->ruleset.tables)
        script << QStringLiteral("reset rules %1 %2").arg(t.family, Nft::quoteName(t.name));
    if (script.isEmpty())
        return;
    const Cmd::Result r = Nft::run(script.join(u'\n'));
    m_ctx->check(r, QStringLiteral("Reset counters"));
    m_ctx->loadFirewall();
    refresh();
}

// ======================================================== AddressListsPage

AddressListsPage::AddressListsPage(Context *ctx, QWidget *parent)
    : Ui::Page(QStringLiteral("Address Lists"), parent),
      m_ctx(ctx)
{
    addTool("list-add", QStringLiteral("New List"), [this] { newList(); });
    addTool("list-add", QStringLiteral("Add Address"), [this] { addEntry(); });
    addTool("list-remove", QStringLiteral("Remove"), [this] { remove(); });
    addList({QStringLiteral("List / Address"), QStringLiteral("Table"), QStringLiteral("Type"), QStringLiteral("Timeout"),
             QStringLiteral("Expires"), QStringLiteral("Comment")});
    m_list->setRootIsDecorated(true);
    m_list->setColumnWidth(0, 240);
    connect(ctx, &Context::firewallChanged, this, [this] {
        if (isVisible())
            refresh();
    });
}

void AddressListsPage::refresh()
{
    beginRefill();
    m_list->clear();
    const Nft::Table *ownLive = m_ctx->ruleset.table(QStringLiteral("inet"), QStringLiteral("linuxcp"));
    for (const Firewall::AddressList &l : m_ctx->fw.lists) {
        auto *top = new QTreeWidgetItem(m_list, {l.name, QStringLiteral("LinuxCP"), l.family, l.timeouts ? QStringLiteral("yes") : QString()});
        top->setData(0, KindRole, 0);
        top->setData(0, TableRole, QStringLiteral("inet linuxcp"));
        top->setData(0, KeyRole, QStringLiteral("own:") + l.name);
        QSet<QString> listed;
        for (const Firewall::ListEntry &e : l.entries) {
            auto *it = new QTreeWidgetItem(top, {e.address, QString(), QString(), e.timeout, QString(), e.comment});
            it->setData(0, KindRole, 1);
            it->setData(0, KeyRole, QStringLiteral("own:%1:%2").arg(l.name, e.address));
            listed.insert(e.address);
        }
        // What rules added to it while running ("add @list"): dynamic.
        if (const Nft::Set *s = ownLive ? ownLive->set(l.name) : nullptr) {
            for (const Nft::Element &e : s->elements) {
                if (listed.contains(e.value))
                    continue;
                auto *it = new QTreeWidgetItem(top, {e.value, QStringLiteral("dynamic"), QString(), e.timeout, e.expires, e.comment});
                it->setData(0, KindRole, 2);
                it->setData(0, KeyRole, QStringLiteral("dyn:%1:%2").arg(l.name, e.value));
                QFont f = it->font(0);
                f.setItalic(true);
                it->setFont(0, f);
            }
        }
        top->setText(4, QStringLiteral("%1 entries").arg(top->childCount()));
        top->setExpanded(true);
    }
    for (const Nft::Table &t : m_ctx->ruleset.tables) {
        if (t.ours())
            continue;
        for (const Nft::Set &s : t.sets) {
            auto *top = new QTreeWidgetItem(m_list, {s.name, QStringLiteral("%1 %2").arg(t.family, t.name), s.type + (s.map ? QStringLiteral(" (map)") : QString()),
                                                     s.timeout, QStringLiteral("%1 entries").arg(s.elements.size())});
            top->setData(0, KindRole, 3);
            top->setData(0, FamilyRole, t.family);
            top->setData(0, TableRole, t.name);
            top->setData(0, KeyRole, QStringLiteral("set:%1 %2 %3").arg(t.family, t.name, s.name));
            for (const Nft::Element &e : s.elements) {
                auto *it = new QTreeWidgetItem(top, {e.value, QString(), QString(), e.timeout, e.expires, e.comment});
                it->setData(0, KindRole, 4);
                it->setData(0, KeyRole, QStringLiteral("set:%1 %2 %3:%4").arg(t.family, t.name, s.name, e.value));
            }
        }
    }
    endRefill();
    setStatus(m_ctx->ruleset.error.isEmpty() ? QStringLiteral("%1 lists").arg(m_list->topLevelItemCount())
                                             : QStringLiteral("The firewall cannot be read: %1").arg(m_ctx->ruleset.error));
}

void AddressListsPage::newList()
{
    Ui::Form f(QStringLiteral("New Address List"), this);
    f.line(QStringLiteral("name"), QStringLiteral("Name:"), QString(), QStringLiteral("blocked, trusted, ..."));
    f.combo(QStringLiteral("family"), QStringLiteral("Addresses:"), {QStringLiteral("ipv4"), QStringLiteral("ipv6")});
    f.check(QStringLiteral("timeouts"), QStringLiteral("Entries can expire (a timeout per entry)"));
    f.note(QStringLiteral("A list in LinuxCP's own table. Rules use it as Src./Dst. Address List."));
    f.setValidator([&f, this] {
        const QString n = f.value(QStringLiteral("name"));
        if (!QRegularExpression(QStringLiteral("^[A-Za-z_][A-Za-z0-9_.-]*$")).match(n).hasMatch())
            return QStringLiteral("A name of letters, digits, _ . - (starting with a letter).");
        if (m_ctx->fw.list(n))
            return QStringLiteral("There is a list of that name.");
        return QString();
    });
    if (f.exec() != QDialog::Accepted)
        return;
    Firewall::AddressList l;
    l.name = f.value(QStringLiteral("name"));
    l.family = f.value(QStringLiteral("family"));
    l.timeouts = f.isChecked(QStringLiteral("timeouts"));
    m_ctx->fw.lists << l;
    if (!m_ctx->fw.enabled)
        m_ctx->fw.enabled = true;
    m_ctx->applyFirewall();
}

void AddressListsPage::addEntry()
{
    QTreeWidgetItem *it = current();
    if (!it) {
        Ui::error(this, QStringLiteral("Address Lists"), QStringLiteral("Select the list to add to."));
        return;
    }
    QTreeWidgetItem *top = it->parent() ? it->parent() : it;
    const int kind = top->data(0, KindRole).toInt();
    Ui::Form f(QStringLiteral("Add to %1").arg(top->text(0)), this);
    f.line(QStringLiteral("address"), QStringLiteral("Address:"), QString(), QStringLiteral("10.0.0.5, 10.0.0.0/8, 10.0.0.1-10.0.0.9"));
    f.line(QStringLiteral("timeout"), QStringLiteral("Timeout:"), QString(), QStringLiteral("e.g. 1h, 30m, 1d (empty: for good)"));
    f.line(QStringLiteral("comment"), QStringLiteral("Comment:"));
    if (f.exec() != QDialog::Accepted || f.value(QStringLiteral("address")).isEmpty())
        return;
    if (kind == 0) {
        for (Firewall::AddressList &l : m_ctx->fw.lists) {
            if (l.name != top->text(0))
                continue;
            if (!f.value(QStringLiteral("timeout")).isEmpty())
                l.timeouts = true;
            l.entries << Firewall::ListEntry{f.value(QStringLiteral("address")), f.value(QStringLiteral("timeout")), f.value(QStringLiteral("comment"))};
        }
        m_ctx->applyFirewall();
    } else {
        const Nft::Table *t = m_ctx->ruleset.table(top->data(0, FamilyRole).toString(), top->data(0, TableRole).toString());
        const Nft::Set *s = t ? t->set(top->text(0)) : nullptr;
        if (!s)
            return;
        const Nft::Set set = *s;
        const Nft::Element e{f.value(QStringLiteral("address")), f.value(QStringLiteral("timeout")), QString(), f.value(QStringLiteral("comment"))};
        m_ctx->changeRuleset([set, e] { return Nft::addElement(set, e); }, QStringLiteral("Add address"));
    }
}

void AddressListsPage::remove()
{
    QTreeWidgetItem *it = current();
    if (!it)
        return;
    const int kind = it->data(0, KindRole).toInt();
    const QString what = it->parent() ? QStringLiteral("%1 from %2").arg(it->text(0), it->parent()->text(0)) : QStringLiteral("the list %1").arg(it->text(0));
    if (!Ui::confirm(this, QStringLiteral("Remove"), QStringLiteral("Remove %1?").arg(what), QStringLiteral("Remove")))
        return;
    switch (kind) {
    case 0: // own list
        for (int i = 0; i < m_ctx->fw.lists.size(); ++i)
            if (m_ctx->fw.lists.at(i).name == it->text(0))
                m_ctx->fw.lists.removeAt(i);
        m_ctx->applyFirewall();
        break;
    case 1: // own entry
        for (Firewall::AddressList &l : m_ctx->fw.lists)
            if (l.name == it->parent()->text(0))
                for (int i = 0; i < l.entries.size(); ++i)
                    if (l.entries.at(i).address == it->text(0))
                        l.entries.removeAt(i--);
        m_ctx->applyFirewall();
        break;
    case 2: { // dynamic entry of an own list: live only
        if (const Nft::Table *t = m_ctx->ruleset.table(QStringLiteral("inet"), QStringLiteral("linuxcp")))
            if (const Nft::Set *s = t->set(it->parent()->text(0))) {
                const Nft::Set set = *s;
                const QString v = it->text(0);
                m_ctx->changeRuleset([set, v] { return Nft::deleteElement(set, v); }, QStringLiteral("Remove address"));
            }
        break;
    }
    case 3:
    case 4: {
        QTreeWidgetItem *top = it->parent() ? it->parent() : it;
        const Nft::Table *t = m_ctx->ruleset.table(top->data(0, FamilyRole).toString(), top->data(0, TableRole).toString());
        const Nft::Set *s = t ? t->set(top->text(0)) : nullptr;
        if (!s)
            return;
        const Nft::Set set = *s;
        const QString v = it->text(0);
        if (kind == 3)
            m_ctx->changeRuleset([set] { return Nft::deleteSet(set); }, QStringLiteral("Remove list"));
        else
            m_ctx->changeRuleset([set, v] { return Nft::deleteElement(set, v); }, QStringLiteral("Remove address"));
        break;
    }
    default: break;
    }
}

// ========================================================= ConnectionsPage

ConnectionsPage::ConnectionsPage(Context *ctx, QWidget *parent)
    : Ui::Page(QStringLiteral("Connections"), parent),
      m_ctx(ctx)
{
    addTool("list-remove", QStringLiteral("Remove"), [this] { remove(); },
            QStringLiteral("Forget the connection: its next packet is judged by the rules again, as a new connection"));
    addTool("view-refresh", QStringLiteral("Refresh"), [this] { refresh(); });
    addList({QStringLiteral("Protocol"), QStringLiteral("Src. Address"), QStringLiteral("Dst. Address"), QStringLiteral("Reply Src. Address"),
             QStringLiteral("Reply Dst. Address"), QStringLiteral("TCP State"), QStringLiteral("Timeout"), QStringLiteral("Orig. Bytes"),
             QStringLiteral("Repl. Bytes"), QStringLiteral("Flags")});
    m_list->setColumnWidth(1, 200);
    m_list->setColumnWidth(2, 200);
    m_list->setColumnWidth(3, 200);
    m_list->setColumnWidth(4, 200);
    m_timer = new QTimer(this);
    m_timer->setInterval(2000);
    connect(m_timer, &QTimer::timeout, this, &ConnectionsPage::refresh);
}

void ConnectionsPage::onShown()
{
    refresh();
    m_timer->start();
}

void ConnectionsPage::onHidden()
{
    m_timer->stop();
}

void ConnectionsPage::refresh()
{
    const Conntrack::Table t = Conntrack::dump();
    m_entries = t.entries;
    const auto addr = [](const QString &a, quint16 port) {
        if (!port)
            return a;
        return a.contains(u':') ? QStringLiteral("[%1]:%2").arg(a).arg(port) : QStringLiteral("%1:%2").arg(a).arg(port);
    };
    beginRefill();
    m_list->clear();
    for (int i = 0; i < m_entries.size(); ++i) {
        const Conntrack::Entry &e = m_entries.at(i);
        QString flags;
        if (e.assured())
            flags += u'A';
        if (e.seenReply())
            flags += u'R';
        if (e.srcNat())
            flags += QStringLiteral(" src-nat");
        if (e.dstNat())
            flags += QStringLiteral(" dst-nat");
        auto *it = new QTreeWidgetItem(m_list, {e.protocolName(), addr(e.orig.src, e.orig.sport), addr(e.orig.dst, e.orig.dport),
                                                addr(e.reply.src, e.reply.sport), addr(e.reply.dst, e.reply.dport), e.tcpState,
                                                QStringLiteral("%1 s").arg(e.timeout),
                                                // Counted only with net.netfilter.nf_conntrack_acct=1.
                                                e.origPackets ? Net::bytes(e.origBytes) : QString(),
                                                e.replyPackets ? Net::bytes(e.replyBytes) : QString(),
                                                flags.trimmed()});
        it->setData(0, IndexRole, i);
        it->setData(0, KeyRole, QStringLiteral("%1 %2 %3").arg(e.protocol).arg(it->text(1), it->text(2)));
        it->setToolTip(9, QStringLiteral("A assured (seen both ways, kept under pressure), R reply seen"));
    }
    endRefill();
    setStatus(t.error.isEmpty() ? QStringLiteral("%1 connections (refreshed every 2 s)").arg(m_entries.size()) : t.error);
}

void ConnectionsPage::remove()
{
    QString error;
    int n = 0;
    for (QTreeWidgetItem *it : selected()) {
        const int i = it->data(0, IndexRole).toInt();
        if (i < m_entries.size() && Conntrack::remove(m_entries.at(i), &error))
            ++n;
    }
    if (!error.isEmpty())
        Ui::error(this, QStringLiteral("Connections"), error);
    Cmd::LogEntry e;
    e.when = QDateTime::currentDateTime();
    e.command = QStringLiteral("conntrack: remove %1 connection(s)").arg(n);
    e.ok = error.isEmpty();
    e.output = error;
    Cmd::Log::instance()->add(e);
    refresh();
}

// ============================================================== TablesPage

TablesPage::TablesPage(Context *ctx, QWidget *parent)
    : Ui::Page(QStringLiteral("Tables"), parent),
      m_ctx(ctx)
{
    addTool("document-save", QStringLiteral("Keep at Boot"), [this] { adopt(true); },
            QStringLiteral("Take the table over: LinuxCP saves it as it is now and loads it at boot"));
    addTool("document-revert", QStringLiteral("Release"), [this] { adopt(false); },
            QStringLiteral("LinuxCP no longer saves this table; its owner manages it again"));
    addTool("edit-delete", QStringLiteral("Delete Table"), [this] { deleteTable(); });
    addTool("document-properties", QStringLiteral("Chain Policy…"), [this] { setPolicy(); },
            QStringLiteral("What a base chain does with packets no rule decides on"));
    addList({QStringLiteral("Table"), QStringLiteral("Made By"), QStringLiteral("Chains"), QStringLiteral("Rules"), QStringLiteral("Sets"),
             QStringLiteral("At Boot")});
    m_list->setSelectionMode(QAbstractItemView::SingleSelection);
    m_list->setColumnWidth(0, 200);
    m_list->setColumnWidth(1, 130);

    auto *tabs = new QTabWidget(this);
    m_chains = Ui::makeTree({QStringLiteral("Chain"), QStringLiteral("Type"), QStringLiteral("Hook"), QStringLiteral("Priority"),
                             QStringLiteral("Policy"), QStringLiteral("Rules"), QStringLiteral("Shown Under")},
                            tabs);
    m_chains->setSelectionMode(QAbstractItemView::SingleSelection);
    tabs->addTab(m_chains, QStringLiteral("Chains"));
    m_text = new QPlainTextEdit(tabs);
    m_text->setReadOnly(true);
    QFont mono(QStringLiteral("monospace"));
    mono.setStyleHint(QFont::Monospace);
    m_text->setFont(mono);
    tabs->addTab(m_text, QStringLiteral("As Text"));
    // The list above, the details below.
    m_layout->removeWidget(m_list);
    auto *split = new QSplitter(Qt::Vertical, this);
    split->addWidget(m_list);
    split->addWidget(tabs);
    split->setStretchFactor(0, 1);
    split->setStretchFactor(1, 2);
    m_layout->insertWidget(1, split, 1);
    connect(m_list, &QTreeWidget::currentItemChanged, this, &TablesPage::showTable);
    connect(m_chains, &QTreeWidget::itemDoubleClicked, this, [this] { setPolicy(); });
    connect(ctx, &Context::firewallChanged, this, [this] {
        if (isVisible())
            refresh();
    });
}

const Nft::Table *TablesPage::currentTable() const
{
    QTreeWidgetItem *it = m_list->currentItem();
    if (!it || it->data(0, KindRole).toInt() == 1)
        return nullptr;
    return m_ctx->ruleset.table(it->data(0, FamilyRole).toString(), it->data(0, TableRole).toString());
}

void TablesPage::refresh()
{
    m_ctx->loadFirewall();
    beginRefill();
    m_list->clear();
    for (const Nft::Table &t : m_ctx->ruleset.tables) {
        int rules = 0;
        for (const Nft::Chain &c : t.chains)
            rules += int(c.rules.size());
        bool adopted = false;
        for (const auto &a : m_ctx->fw.adopted)
            adopted |= a.first == t.family && a.second == t.name;
        auto *it = new QTreeWidgetItem(m_list, {QStringLiteral("%1 %2").arg(t.family, t.name), t.owner(), QString::number(t.chains.size()),
                                                QString::number(rules), QString::number(t.sets.size()),
                                                t.ours() ? (m_ctx->fw.enabled ? QStringLiteral("LinuxCP") : QStringLiteral("off"))
                                                : adopted ? QStringLiteral("kept by LinuxCP")
                                                          : QStringLiteral("its owner's")});
        it->setData(0, FamilyRole, t.family);
        it->setData(0, TableRole, t.name);
        it->setData(0, KeyRole, t.family + u' ' + t.name);
    }
    const QString legacy = Nft::legacyIptables();
    if (!legacy.isEmpty()) {
        auto *it = new QTreeWidgetItem(m_list, {QStringLiteral("iptables (legacy)"), QStringLiteral("iptables-legacy"), QString(), QString(),
                                                QString(), QStringLiteral("read only")});
        it->setData(0, KindRole, 1);
        it->setData(0, Qt::UserRole + 50, legacy);
        it->setData(0, KeyRole, QStringLiteral("legacy"));
    }
    endRefill();
    if (!m_list->currentItem() && m_list->topLevelItemCount())
        m_list->setCurrentItem(m_list->topLevelItem(0));
    showTable();
    setStatus(m_ctx->ruleset.error.isEmpty()
                  ? QStringLiteral("%1 tables. Packets pass through every table's chains of a hook, by priority: each table can drop them.")
                        .arg(m_ctx->ruleset.tables.size())
                  : QStringLiteral("The firewall cannot be read: %1").arg(m_ctx->ruleset.error));
}

void TablesPage::showTable()
{
    m_chains->clear();
    QTreeWidgetItem *it = m_list->currentItem();
    if (it && it->data(0, KindRole).toInt() == 1) {
        m_text->setPlainText(it->data(0, Qt::UserRole + 50).toString());
        return;
    }
    const Nft::Table *t = currentTable();
    if (!t) {
        m_text->clear();
        return;
    }
    for (const Nft::Chain &c : t->chains) {
        auto *ci = new QTreeWidgetItem(m_chains, {c.name, c.type, c.hook, c.base ? QString::number(c.priority) : QString(),
                                                  c.policy, QString::number(c.rules.size()), Nft::sectionName(c.section)});
        if (c.policy == QLatin1String("drop"))
            ci->setForeground(4, QColor(0xc0, 0x30, 0x30));
    }
    m_text->setPlainText(QString::fromUtf8(Nft::dumpTable(t->family, t->name)));
}

void TablesPage::adopt(bool take)
{
    const Nft::Table *t = currentTable();
    if (!t || t->ours())
        return;
    const auto key = qMakePair(t->family, t->name);
    if (take && !m_ctx->fw.adopted.contains(key)) {
        if (!Ui::confirm(this, QStringLiteral("Keep at Boot"),
                         QStringLiteral("LinuxCP will save %1 %2 as it is now, and with every change made here, and load it at boot "
                                        "(after nftables.service, replacing what that loads under this name).\n\n"
                                        "If %3 also makes this table, the two may disagree; Release gives it back.")
                             .arg(t->family, t->name, t->owner()),
                         QStringLiteral("Keep at Boot")))
            return;
        m_ctx->fw.adopted << key;
    } else if (!take) {
        m_ctx->fw.adopted.removeAll(key);
    }
    m_ctx->applyFirewall();
}

void TablesPage::deleteTable()
{
    const Nft::Table *t = currentTable();
    if (!t)
        return;
    if (t->ours()) {
        Ui::error(this, QStringLiteral("Delete Table"), QStringLiteral("LinuxCP's table is turned off on Firewall > Overview."));
        return;
    }
    if (!Ui::confirm(this, QStringLiteral("Delete Table"),
                     QStringLiteral("Delete the table %1 %2 with all its chains, rules and sets from the running firewall?\n\n"
                                    "%3 may make it again at its next start.")
                         .arg(t->family, t->name, t->owner()),
                     QStringLiteral("Delete")))
        return;
    const QString family = t->family, name = t->name;
    m_ctx->fw.adopted.removeAll(qMakePair(family, name));
    m_ctx->changeRuleset([family, name] { return Nft::deleteTable(family, name); }, QStringLiteral("Delete table"));
    if (!m_ctx->fw.adopted.isEmpty() || m_ctx->fw.enabled)
        m_ctx->applyFirewall();
}

void TablesPage::setPolicy()
{
    const Nft::Table *t = currentTable();
    QTreeWidgetItem *ci = m_chains->currentItem();
    if (!t || !ci) {
        Ui::error(this, QStringLiteral("Chain Policy"), QStringLiteral("Select a base chain (one with a hook) below."));
        return;
    }
    const Nft::Chain *chain = nullptr;
    for (const Nft::Chain &c : t->chains)
        if (c.name == ci->text(0))
            chain = &c;
    if (!chain || !chain->base) {
        Ui::error(this, QStringLiteral("Chain Policy"), QStringLiteral("Only base chains (with a hook) have a policy."));
        return;
    }
    if (t->ours()) {
        Ui::error(this, QStringLiteral("Chain Policy"),
                  QStringLiteral("LinuxCP's policies are set on Firewall > Overview (Block incoming, forwarded, outgoing)."));
        return;
    }
    Ui::Form f(QStringLiteral("Policy of %1").arg(chain->name), this);
    f.combo(QStringLiteral("policy"), QStringLiteral("Packets no rule decides on:"), {QStringLiteral("accept"), QStringLiteral("drop")},
            chain->policy);
    f.note(QStringLiteral("drop on an input or forward chain blocks everything its rules do not accept — including the connection you "
                          "are using, if it is remote. Safe Mode can undo it."));
    if (f.exec() != QDialog::Accepted || f.value(QStringLiteral("policy")) == chain->policy)
        return;
    const Nft::Chain c = *chain;
    const QString p = f.value(QStringLiteral("policy"));
    m_ctx->changeRuleset([c, p] { return Nft::setPolicy(c, p); }, QStringLiteral("Chain policy"));
}

// ===================================================== FirewallOverviewPage

FirewallOverviewPage::FirewallOverviewPage(Context *ctx, QWidget *parent)
    : Ui::Page(QStringLiteral("Firewall"), parent),
      m_ctx(ctx)
{
    m_bar->hide();
    auto *area = new QScrollArea(this);
    area->setWidgetResizable(true);
    area->setFrameShape(QFrame::NoFrame);
    auto *w = new QWidget(area);
    auto *v = new QVBoxLayout(w);
    v->setContentsMargins(20, 14, 20, 14);
    v->setSpacing(12);

    auto *head = new QHBoxLayout;
    auto *shield = new QLabel(w);
    shield->setPixmap(Ui::icon("security-high").pixmap(48, 48));
    head->addWidget(shield);
    m_state = new QLabel(w);
    m_state->setWordWrap(true);
    head->addWidget(m_state, 1);
    m_toggle = new QPushButton(w);
    connect(m_toggle, &QPushButton::clicked, this, [this] {
        if (!m_ctx->fw.enabled && m_ctx->fw.blockIncoming && !SafeMode::instance()->isActive()
            && !Ui::confirm(this, QStringLiteral("Firewall"),
                            QStringLiteral("Incoming connections are set to be blocked unless a rule allows them. If you are connected "
                                           "remotely (SSH, VNC), allow that first, or turn Safe Mode on. Turn the firewall on?"),
                            QStringLiteral("Turn On")))
            return;
        m_ctx->fw.enabled = !m_ctx->fw.enabled;
        m_ctx->applyFirewall();
    });
    head->addWidget(m_toggle, 0, Qt::AlignTop);
    v->addLayout(head);

    const auto group = [&](const QString &title, const QString &text, QRadioButton **allow, QRadioButton **block, int which) {
        auto *g = new QGroupBox(title, w);
        auto *gl = new QVBoxLayout(g);
        auto *t = new QLabel(text, g);
        t->setWordWrap(true);
        gl->addWidget(t);
        *allow = new QRadioButton(QStringLiteral("Allow all"), g);
        *block = new QRadioButton(QStringLiteral("Block all that no rule allows (replies to allowed connections still pass)"), g);
        gl->addWidget(*allow);
        gl->addWidget(*block);
        auto *bg = new QButtonGroup(g);
        bg->addButton(*allow);
        bg->addButton(*block);
        connect(*block, &QRadioButton::toggled, this, [this, which](bool on) {
            if (!m_filling)
                setBlocking(which, on);
        });
        v->addWidget(g);
        return gl;
    };
    QVBoxLayout *in = group(QStringLiteral("Incoming connections"), QStringLiteral("Connections from elsewhere to this machine."), &m_inAllow,
                            &m_inBlock, 0);
    m_ping = new QCheckBox(QStringLiteral("Still answer ping, and let ICMP errors and IPv6 neighbour discovery through"), this);
    connect(m_ping, &QCheckBox::toggled, this, [this](bool on) {
        if (m_filling)
            return;
        m_ctx->fw.allowPing = on;
        m_ctx->applyFirewall();
    });
    in->addWidget(m_ping);
    group(QStringLiteral("Routed traffic"), QStringLiteral("Packets passing through this machine from one network to another, when it routes."),
          &m_fwdAllow, &m_fwdBlock, 1);
    group(QStringLiteral("Outgoing connections"), QStringLiteral("Connections this machine makes."), &m_outAllow, &m_outBlock, 2);

    // Routing and sharing.
    auto *route = new QGroupBox(QStringLiteral("Routing and internet sharing"), w);
    auto *rl = new QVBoxLayout(route);
    m_fwd4 = new QCheckBox(QStringLiteral("Route IPv4 between interfaces (net.ipv4.ip_forward)"), route);
    m_fwd6 = new QCheckBox(QStringLiteral("Route IPv6 between interfaces (net.ipv6.conf.all.forwarding)"), route);
    for (auto [box, key] : {std::pair{m_fwd4, "net.ipv4.ip_forward"}, std::pair{m_fwd6, "net.ipv6.conf.all.forwarding"}}) {
        rl->addWidget(box);
        const QString k = QLatin1String(key);
        connect(box, &QCheckBox::toggled, this, [this, k](bool on) {
            if (m_filling)
                return;
            const QString old = Net::sysctl(k);
            SafeMode::instance()->backupFile(Net::sysctlFile());
            m_ctx->change([k, on] { return Net::setSysctl(k, on ? QStringLiteral("1") : QStringLiteral("0"), true); },
                          QStringLiteral("Routing"), QStringLiteral("sysctl"), {QStringLiteral("-w"), QStringLiteral("%1=%2").arg(k, old)});
            refresh();
        });
    }
    auto *shareText = new QLabel(QStringLiteral("Share an internet connection: computers on the other networks reach the internet "
                                                "through this machine, under its address (masquerade, Windows' Internet Connection Sharing)."),
                                 route);
    shareText->setWordWrap(true);
    rl->addWidget(shareText);
    m_shares = Ui::makeTree({QStringLiteral("Shared Through"), QStringLiteral("From"), QStringLiteral("Rule")}, route);
    m_shares->setMaximumHeight(110);
    rl->addWidget(m_shares);
    auto *shareRow = new QHBoxLayout;
    m_shareIf = new QComboBox(route);
    m_shareIf->setMinimumContentsLength(14);
    shareRow->addWidget(new QLabel(QStringLiteral("Internet connection:"), route));
    shareRow->addWidget(m_shareIf);
    auto *shareBtn = new QPushButton(QStringLiteral("Share"), route);
    connect(shareBtn, &QPushButton::clicked, this, &FirewallOverviewPage::share);
    shareRow->addWidget(shareBtn);
    auto *stopBtn = new QPushButton(QStringLiteral("Stop Sharing"), route);
    connect(stopBtn, &QPushButton::clicked, this, &FirewallOverviewPage::stopSharing);
    shareRow->addWidget(stopBtn);
    shareRow->addStretch(1);
    rl->addLayout(shareRow);
    v->addWidget(route);

    // Allow a port: Windows' "Allow an app through the firewall".
    auto *allow = new QGroupBox(QStringLiteral("Allow incoming connections to a port"), w);
    auto *al = new QHBoxLayout(allow);
    m_allowProto = new QComboBox(allow);
    m_allowProto->addItems({QStringLiteral("tcp"), QStringLiteral("udp"), QStringLiteral("tcp,udp")});
    al->addWidget(m_allowProto);
    m_allowPort = new QLineEdit(allow);
    m_allowPort->setPlaceholderText(QStringLiteral("port(s): 22, 80,443, 6000-6010"));
    al->addWidget(m_allowPort, 1);
    m_allowFrom = new QLineEdit(allow);
    m_allowFrom->setPlaceholderText(QStringLiteral("from (optional): 192.168.1.0/24"));
    al->addWidget(m_allowFrom, 1);
    m_allowComment = new QLineEdit(allow);
    m_allowComment->setPlaceholderText(QStringLiteral("what for: SSH, web server"));
    al->addWidget(m_allowComment, 1);
    auto *allowBtn = new QPushButton(QStringLiteral("Allow"), allow);
    connect(allowBtn, &QPushButton::clicked, this, &FirewallOverviewPage::allowPort);
    al->addWidget(allowBtn);
    v->addWidget(allow);

    m_others = new QLabel(w);
    m_others->setWordWrap(true);
    m_others->setTextFormat(Qt::RichText);
    v->addWidget(m_others);
    v->addStretch(1);
    area->setWidget(w);
    m_layout->addWidget(area, 1);
    connect(ctx, &Context::firewallChanged, this, [this] {
        if (isVisible())
            refresh();
    });
}

void FirewallOverviewPage::refresh()
{
    m_filling = true;
    const Firewall::Config &fw = m_ctx->fw;
    const bool live = m_ctx->ruleset.table(QStringLiteral("inet"), QStringLiteral("linuxcp")) != nullptr;
    int own = 0, disabled = 0;
    for (const Firewall::OwnRule &r : fw.rules) {
        ++own;
        disabled += r.rule.disabled;
    }
    QString state;
    if (!m_ctx->ruleset.error.isEmpty())
        state = QStringLiteral("<b>The firewall cannot be read.</b><br>%1").arg(m_ctx->ruleset.error.toHtmlEscaped());
    else if (fw.enabled)
        state = QStringLiteral("<span style='font-size:13pt'><b>LinuxCP's firewall is on.</b></span><br>%1 rules of its own%2, %3 address lists; "
                               "%4 at boot.%5")
                    .arg(own)
                    .arg(disabled ? QStringLiteral(" (%1 disabled)").arg(disabled) : QString())
                    .arg(fw.lists.size())
                    .arg(Firewall::bootEnabled() ? QStringLiteral("loaded") : QStringLiteral("<b>not</b> loaded"))
                    .arg(live ? QString() : QStringLiteral("<br><b>Its table is not in the kernel right now.</b>"));
    else
        state = QStringLiteral("<span style='font-size:13pt'><b>LinuxCP's firewall is off.</b></span><br>"
                               "Its rules (%1) are kept but not loaded. Other programs' tables, below, work regardless.")
                    .arg(own);
    m_state->setText(state);
    m_toggle->setText(fw.enabled ? QStringLiteral("Turn Off") : QStringLiteral("Turn On"));
    m_toggle->setEnabled(m_ctx->ruleset.error.isEmpty());
    m_inBlock->setChecked(fw.blockIncoming);
    m_inAllow->setChecked(!fw.blockIncoming);
    m_fwdBlock->setChecked(fw.blockForward);
    m_fwdAllow->setChecked(!fw.blockForward);
    m_outBlock->setChecked(fw.blockOutgoing);
    m_outAllow->setChecked(!fw.blockOutgoing);
    m_ping->setChecked(fw.allowPing);
    m_fwd4->setChecked(Net::sysctl(QStringLiteral("net.ipv4.ip_forward")) == QLatin1String("1"));
    m_fwd6->setChecked(Net::sysctl(QStringLiteral("net.ipv6.conf.all.forwarding")) == QLatin1String("1"));

    m_shares->clear();
    for (int i = 0; i < fw.rules.size(); ++i) {
        const Firewall::OwnRule &r = fw.rules.at(i);
        if (r.section == Nft::Section::Nat && r.rule.action == QLatin1String("masquerade")) {
            auto *it = new QTreeWidgetItem(m_shares, {r.rule.outInterface.isEmpty() ? QStringLiteral("(any)") : r.rule.outInterface,
                                                      r.rule.srcAddress.isEmpty() ? QStringLiteral("all networks") : r.rule.srcAddress,
                                                      r.rule.disabled ? QStringLiteral("disabled") : r.rule.comment});
            it->setData(0, IndexRole, i);
        }
    }
    const QString cur = m_shareIf->currentText();
    m_shareIf->clear();
    m_shareIf->addItems(m_ctx->interfaceNames());
    if (!cur.isEmpty())
        m_shareIf->setCurrentText(cur);

    QStringList others;
    for (const Nft::Table &t : m_ctx->ruleset.tables) {
        if (t.ours())
            continue;
        int rules = 0;
        QStringList drops;
        for (const Nft::Chain &c : t.chains) {
            rules += int(c.rules.size());
            if (c.policy == QLatin1String("drop"))
                drops << c.name;
        }
        others << QStringLiteral("<b>%1 %2</b> (%3): %4 rules%5")
                      .arg(t.family, t.name.toHtmlEscaped(), t.owner())
                      .arg(rules)
                      .arg(drops.isEmpty() ? QString() : QStringLiteral(", <span style='color:#c03030'>policy drop in %1</span>").arg(drops.join(QStringLiteral(", "))));
    }
    m_others->setText(others.isEmpty() ? QStringLiteral("No other program has firewall rules.")
                                       : QStringLiteral("Other firewall tables (Firewall &gt; Tables), each applied too:<br>%1").arg(others.join(QStringLiteral("<br>"))));
    m_filling = false;
}

void FirewallOverviewPage::setBlocking(int which, bool block)
{
    if (block && which != 1 && m_ctx->fw.enabled && !SafeMode::instance()->isActive()
        && !Ui::confirm(this, QStringLiteral("Firewall"),
                        QStringLiteral("Blocking cuts off every connection no rule allows — a remote session (SSH, VNC) too, unless a rule "
                                       "allows it. Safe Mode would undo it if the connection is lost. Block now?"),
                        QStringLiteral("Block"))) {
        refresh();
        return;
    }
    (which == 0 ? m_ctx->fw.blockIncoming : which == 1 ? m_ctx->fw.blockForward : m_ctx->fw.blockOutgoing) = block;
    m_ctx->applyFirewall();
}

void FirewallOverviewPage::share()
{
    const QString iface = m_shareIf->currentText();
    if (iface.isEmpty())
        return;
    Rule r;
    r.chain = QStringLiteral("srcnat");
    r.outInterface = iface;
    r.action = QStringLiteral("masquerade");
    r.comment = QStringLiteral("Internet sharing through %1").arg(iface);
    m_ctx->fw.rules << Firewall::OwnRule{Nft::Section::Nat, r};
    m_ctx->fw.enabled = true;
    if (!m_ctx->applyFirewall())
        return;
    // Sharing needs routing.
    if (Net::sysctl(QStringLiteral("net.ipv4.ip_forward")) != QLatin1String("1")) {
        SafeMode::instance()->backupFile(Net::sysctlFile());
        m_ctx->change([] { return Net::setSysctl(QStringLiteral("net.ipv4.ip_forward"), QStringLiteral("1"), true); }, QStringLiteral("Routing"),
                      QStringLiteral("sysctl"), {QStringLiteral("-w"), QStringLiteral("net.ipv4.ip_forward=0")});
    }
    refresh();
}

void FirewallOverviewPage::stopSharing()
{
    QTreeWidgetItem *it = m_shares->currentItem();
    if (!it)
        return;
    m_ctx->fw.rules.removeAt(it->data(0, IndexRole).toInt());
    m_ctx->applyFirewall();
}

void FirewallOverviewPage::allowPort()
{
    const QString port = m_allowPort->text().trimmed();
    if (port.isEmpty())
        return;
    Rule r;
    r.chain = QStringLiteral("input");
    r.protocol = m_allowProto->currentText();
    r.dstPort = port;
    r.srcAddress = m_allowFrom->text().trimmed();
    r.action = QStringLiteral("accept");
    r.comment = m_allowComment->text().trimmed();
    if (r.protocol == QLatin1String("tcp,udp"))
        r.protocol.clear(); // ports alone: TCP and UDP
    r.connectionState.clear();
    m_ctx->fw.rules << Firewall::OwnRule{Nft::Section::Filter, r};
    m_ctx->applyFirewall();
    m_allowPort->clear();
    m_allowFrom->clear();
    m_allowComment->clear();
}
