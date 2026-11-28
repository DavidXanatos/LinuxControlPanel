#pragma once

#include "core/Conntrack.h"
#include "core/Nft.h"
#include "ui/Widgets.h"

#include <QList>

class Context;
class QButtonGroup;
class QCheckBox;
class QComboBox;
class QLabel;
class QLineEdit;
class QPlainTextEdit;
class QPushButton;
class QRadioButton;
class QTimer;
class QTreeWidget;
class QTreeWidgetItem;

/// Firewall > Filter Rules, NAT, Mangle, Raw: the rules of every table.
class RulesPage : public Ui::Page
{
    Q_OBJECT
public:
    RulesPage(Context *ctx, Nft::Section section, QWidget *parent = nullptr);
    void refresh() override;
    void onShown() override;
    void onHidden() override;

private:
    enum Kind { Own, Foreign, Auto };
    void add(const Rule *copyOf = nullptr);
    void edit(QTreeWidgetItem *item);
    void remove();
    void setDisabled(bool disabled);
    void move(int delta);
    void takeOver();
    void resetCounters();
    const Nft::Chain *chainOf(QTreeWidgetItem *item) const;
    QList<int> selectedOwn() const;

    Context *m_ctx;
    Nft::Section m_section;
    QComboBox *m_tables = nullptr;
    QTimer *m_timer = nullptr;
};

/// Firewall > Address Lists: the sets of every table.
class AddressListsPage : public Ui::Page
{
    Q_OBJECT
public:
    explicit AddressListsPage(Context *ctx, QWidget *parent = nullptr);
    void refresh() override;

private:
    void newList();
    void addEntry();
    void remove();

    Context *m_ctx;
};

/// Firewall > Connections: the connection tracking table, live.
class ConnectionsPage : public Ui::Page
{
    Q_OBJECT
public:
    explicit ConnectionsPage(Context *ctx, QWidget *parent = nullptr);
    void refresh() override;
    void onShown() override;
    void onHidden() override;

private:
    void remove();

    Context *m_ctx;
    QTimer *m_timer = nullptr;
    QList<Conntrack::Entry> m_entries;
};

/// Firewall > Tables: every table, who made it, its chains and policies, as
/// text; taking one over, deleting it; iptables-legacy rules.
class TablesPage : public Ui::Page
{
    Q_OBJECT
public:
    explicit TablesPage(Context *ctx, QWidget *parent = nullptr);
    void refresh() override;

private:
    void showTable();
    const Nft::Table *currentTable() const;
    void adopt(bool take);
    void deleteTable();
    void setPolicy();

    Context *m_ctx;
    QTreeWidget *m_chains = nullptr;
    QPlainTextEdit *m_text = nullptr;
};

/// Firewall > Overview: Windows Defender Firewall's front page.
class FirewallOverviewPage : public Ui::Page
{
    Q_OBJECT
public:
    explicit FirewallOverviewPage(Context *ctx, QWidget *parent = nullptr);
    void refresh() override;

private:
    void setBlocking(int which, bool block);
    void share();
    void stopSharing();
    void allowPort();

    Context *m_ctx;
    bool m_filling = false;
    QLabel *m_state = nullptr;
    QPushButton *m_toggle = nullptr;
    QRadioButton *m_inAllow = nullptr, *m_inBlock = nullptr, *m_fwdAllow = nullptr, *m_fwdBlock = nullptr, *m_outAllow = nullptr,
                 *m_outBlock = nullptr;
    QCheckBox *m_ping = nullptr, *m_fwd4 = nullptr, *m_fwd6 = nullptr;
    QTreeWidget *m_shares = nullptr;
    QComboBox *m_shareIf = nullptr;
    QComboBox *m_allowProto = nullptr;
    QLineEdit *m_allowPort = nullptr, *m_allowFrom = nullptr, *m_allowComment = nullptr;
    QLabel *m_others = nullptr;
};
