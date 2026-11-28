#pragma once

#include "ui/Widgets.h"

class Context;
class QCheckBox;
class QLabel;
class QLineEdit;
class QSpinBox;
class QTabWidget;
class QTreeWidget;

/// IP > DHCP Client: the interfaces that take their address by DHCP.
class DhcpClientPage : public Ui::Page
{
    Q_OBJECT
public:
    explicit DhcpClientPage(Context *ctx, QWidget *parent = nullptr);
    void refresh() override;

private:
    void add();
    void remove();
    void renew();
    Context *m_ctx;
};

/// IP > DHCP Server: the servers, their leases, and static leases.
class DhcpServerPage : public Ui::Page
{
    Q_OBJECT
public:
    explicit DhcpServerPage(Context *ctx, QWidget *parent = nullptr);
    void refresh() override;

private:
    void addServer();
    void editServer();
    void removeItem();
    void toggleServer(bool disabled);
    void makeStatic();
    void addStatic();
    void setService(bool on);

    Context *m_ctx;
    QTabWidget *m_tabs = nullptr;
    QTreeWidget *m_leases = nullptr;
    QTreeWidget *m_static = nullptr;
    QLabel *m_service = nullptr;
};

/// IP > DNS: the DNS server/cache, its upstream servers, static names.
class DnsPage : public Ui::Page
{
    Q_OBJECT
public:
    explicit DnsPage(Context *ctx, QWidget *parent = nullptr);
    void refresh() override;

private:
    void apply();
    void addEntry();
    void removeEntry();

    Context *m_ctx;
    QCheckBox *m_enabled = nullptr, *m_remote = nullptr;
    QLineEdit *m_upstream = nullptr, *m_domain = nullptr;
    QSpinBox *m_cache = nullptr;
    QLabel *m_system = nullptr, *m_service = nullptr;
};
