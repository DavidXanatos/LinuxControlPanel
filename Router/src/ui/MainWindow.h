#pragma once

#include <QHash>
#include <QMainWindow>

namespace Lcp {
class InfoBanner;
}
namespace Ui {
class Page;
}

class Context;
class RootRestart;
class QAction;
class QLabel;
class QStackedWidget;
class QTreeWidget;
class QTreeWidgetItem;

//
// Router and Firewall: WinBox's menu on the left -- Interfaces, IP
// (Addresses, Routes, ARP, DHCP Client/Server, DNS, Settings), Firewall
// (Overview, Filter Rules, NAT, Mangle, Raw, Address Lists, Connections,
// Tables), Queues, Tools, Log -- the chosen page on the right, and Safe Mode
// in the toolbar.
//
class MainWindow : public QMainWindow
{
    Q_OBJECT

public:
    explicit MainWindow(QWidget *parent = nullptr);
    /// Opens the page of that name ("Filter Rules", "DHCP Server").
    void showPage(const QString &title);

protected:
    void closeEvent(QCloseEvent *event) override;

private:
    void buildMenu();
    void createActions();
    void addPage(QTreeWidgetItem *parent, const QString &title, const char *icon, Ui::Page *page);
    void onPage(QTreeWidgetItem *item);
    void updateSafeMode();
    void refreshAll();
    void showAbout();

    Context *m_ctx = nullptr;
    QTreeWidget *m_nav = nullptr;
    QStackedWidget *m_stack = nullptr;
    QHash<QTreeWidgetItem *, Ui::Page *> m_pages;
    Ui::Page *m_current = nullptr;
    Lcp::InfoBanner *m_banner = nullptr;
    Lcp::InfoBanner *m_safeBanner = nullptr;
    QAction *m_safeAction = nullptr;
    QAction *m_keepAction = nullptr;
    QAction *m_undoAction = nullptr;
    QAction *m_restartAsRootAction = nullptr;
    QLabel *m_safeLabel = nullptr;
    RootRestart *m_rootRestart = nullptr;
};
