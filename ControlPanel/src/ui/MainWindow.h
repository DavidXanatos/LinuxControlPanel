#pragma once

#include "lcp/Components.h"

#include <QMainWindow>
#include <QStringList>

class RootRestart;

class QAction;
class QActionGroup;
class QComboBox;
class QLabel;
class QLineEdit;
class QListWidget;
class QScrollArea;
class QStackedWidget;
class QWidget;

//
// The Control Panel: the suite's tools by category, as large or small icons,
// or found by searching -- also by their Windows names (services.msc,
// regedit, ncpa.cpl). Back and Forward walk the places visited, the address
// bar shows where one is.
//
class MainWindow : public QMainWindow
{
    Q_OBJECT

public:
    explicit MainWindow(QWidget *parent = nullptr);

    /// "home", "category:<name>", "all", "folder:<id>", "search:<text>",
    /// "applet:<id>" (one built in: Appearance).
    void navigate(const QString &place, bool remember = true);
    /// Runs \a command as Win+R would: a Windows name or a tool's title.
    bool runCommand(const QString &command);

protected:
    void closeEvent(QCloseEvent *event) override;

private:
    enum class View { Category, LargeIcons, SmallIcons };

    void createActions();
    void createWidgets();
    void createMenus();
    QWidget *buildHome();
    QWidget *buildCategoryPage(const QString &category);
    QWidget *buildNav(const QString &current, QWidget *parent);
    QWidget *buildAppearanceApplet();
    /// After the style or the icons changed: everything drawn again.
    void refreshLook();
    void applyIcons();
    void fillList(const QList<const Lcp::Component *> &items, bool withFolders);
    void launch(const Lcp::Component &component);
    void onLink(const QString &link);
    void setView(View view);
    void updateNavigation();
    void updateMenuActions();
    QString placeTitle(const QString &place) const;
    void showAbout();

    QStackedWidget *m_stack = nullptr;
    QScrollArea *m_home = nullptr;
    QScrollArea *m_categoryPage = nullptr;
    QListWidget *m_list = nullptr;
    QLabel *m_listHeading = nullptr;
    QWidget *m_listPage = nullptr;
    QLineEdit *m_address = nullptr;
    QLineEdit *m_search = nullptr;
    QComboBox *m_viewCombo = nullptr;
    QLabel *m_statusLabel = nullptr;

    QAction *m_backAction = nullptr;
    QAction *m_forwardAction = nullptr;
    QAction *m_upAction = nullptr;
    QAction *m_addMenuAction = nullptr;
    QAction *m_removeMenuAction = nullptr;
    QAction *m_restartAsRootAction = nullptr;
    QActionGroup *m_viewGroup = nullptr;

    View m_view = View::Category;
    QString m_place;
    QStringList m_back, m_forward;
    RootRestart *m_rootRestart = nullptr;
};
