#pragma once

#include "core/Net.h"
#include "ui/Widgets.h"

#include <QElapsedTimer>
#include <QHash>

class Context;
class QCheckBox;
class QTabWidget;
class QTimer;
class QTreeWidget;

/// Interfaces: every link with its traffic, and the virtual ones WinBox
/// makes (VLAN, bridge, bond, dummy, WireGuard), through NetworkManager.
class InterfacesPage : public Ui::Page
{
    Q_OBJECT
public:
    explicit InterfacesPage(Context *ctx, QWidget *parent = nullptr);
    void refresh() override;
    void onShown() override;
    void onHidden() override;

private:
    void addVirtual(const QString &kind);
    void addPort();
    void setEnabled(bool up);
    void remove();
    void editMtu();
    void updateRates();

    Context *m_ctx;
    QTimer *m_timer = nullptr;
    QHash<QString, QPair<quint64, quint64>> m_last; // name -> rx, tx bytes
    QElapsedTimer m_clock;
};

/// IP > Addresses.
class AddressesPage : public Ui::Page
{
    Q_OBJECT
public:
    explicit AddressesPage(Context *ctx, QWidget *parent = nullptr);
    void refresh() override;

private:
    void add();
    void remove();
    Context *m_ctx;
};

/// IP > Routes, with the policy rules ("ip rule") on a second tab.
class RoutesPage : public Ui::Page
{
    Q_OBJECT
public:
    explicit RoutesPage(Context *ctx, QWidget *parent = nullptr);
    void refresh() override;

private:
    void add();
    void remove();
    void addRule();
    void removeRule();
    Context *m_ctx;
    QTabWidget *m_tabs = nullptr;
    QTreeWidget *m_rules = nullptr;
    QList<Net::Route> m_routes;
    QList<Net::PolicyRule> m_policy;
};

/// IP > ARP / Neighbors.
class NeighborsPage : public Ui::Page
{
    Q_OBJECT
public:
    explicit NeighborsPage(Context *ctx, QWidget *parent = nullptr);
    void refresh() override;

private:
    void add();
    void remove();
    Context *m_ctx;
};

/// IP > Settings: forwarding and the other router sysctls.
class IpSettingsPage : public Ui::Page
{
    Q_OBJECT
public:
    explicit IpSettingsPage(Context *ctx, QWidget *parent = nullptr);
    void refresh() override;

private:
    void edit();
    Context *m_ctx;
    QCheckBox *m_persist = nullptr;
};

/// Queues: a bandwidth limit per interface (tc), kept by NetworkManager.
class QueuesPage : public Ui::Page
{
    Q_OBJECT
public:
    explicit QueuesPage(Context *ctx, QWidget *parent = nullptr);
    void refresh() override;

private:
    void setLimit();
    void removeLimit();
    Context *m_ctx;
};
