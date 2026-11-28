#include "ui/MainWindow.h"

#include "core/Launcher.h"
#include "lcp/AppShell.h"
#include "lcp/Appearance.h"
#include "lcp/Elevation.h"
#include "lcp/RootRestart.h"

#include <QAction>
#include <QActionGroup>
#include <QApplication>
#include <QButtonGroup>
#include <QCheckBox>
#include <QGroupBox>
#include <QProgressBar>
#include <QPushButton>
#include <QRadioButton>
#include <QSlider>
#include <QTimer>
#include <QCloseEvent>
#include <QComboBox>
#include <QFileInfo>
#include <QGridLayout>
#include <QHBoxLayout>
#include <QKeyEvent>
#include <QLabel>
#include <QLineEdit>
#include <QListWidget>
#include <QMenu>
#include <QMenuBar>
#include <QMessageBox>
#include <QScrollArea>
#include <QSettings>
#include <QStackedWidget>
#include <QStatusBar>
#include <QToolBar>
#include <QVBoxLayout>

namespace {

constexpr int ProgramRole = Qt::UserRole;

QIcon componentIcon(const QString &name)
{
    QIcon icon = QIcon::fromTheme(name);
    if (icon.isNull() && QFileInfo::exists(QStringLiteral(":/icons/%1.svg").arg(name)))
        icon = QIcon(QStringLiteral(":/icons/%1.svg").arg(name));
    return icon.isNull() ? Lcp::themedIcon("preferences-other", QStyle::SP_DesktopIcon) : icon;
}

QIcon folderIcon(const Lcp::Folder &f)
{
    const QIcon icon = QIcon::fromTheme(f.icon);
    return icon.isNull() ? Lcp::themedIcon("folder", QStyle::SP_DirIcon) : icon;
}

/// What links and list items name a component by: its program, or for an
/// applet built in here "applet:<id>".
QString keyOf(const Lcp::Component &c)
{
    return c.applet.isEmpty() ? c.program : QStringLiteral("applet:") + c.applet;
}

const Lcp::Component *byKey(const QString &key)
{
    for (const Lcp::Component &c : Lcp::components())
        if (keyOf(c) == key)
            return &c;
    return nullptr;
}

QString headingColor()
{
    return QApplication::palette().color(QPalette::Base).lightness() < 128 ? QStringLiteral("#9ec5ff") : QStringLiteral("#1e3c78");
}

/// Folders that hold at least one tool: only those are shown.
QList<const Lcp::Folder *> usedFolders(const QString &category = QString())
{
    QList<const Lcp::Folder *> out;
    for (const Lcp::Folder &f : Lcp::folders())
        if ((category.isEmpty() || f.category == category) && !Lcp::folderMembers(f.id).isEmpty())
            out << &f;
    return out;
}

/// Shown at the top level: tools not in a folder that is shown.
bool topLevel(const Lcp::Component &c)
{
    const Lcp::Folder *f = c.folder.isEmpty() ? nullptr : Lcp::folder(c.folder);
    return !f;
}

/// A link as Windows' Control Panel draws them: no underline until hovered
/// (Qt cannot do hover in labels: none at all), in the link colour.
QString link(const QString &href, const QString &text, const QString &color, bool bold = false, int pt = 0)
{
    QString style = QStringLiteral("text-decoration:none;color:%1;").arg(color);
    if (bold)
        style += QStringLiteral("font-weight:600;");
    if (pt > 0)
        style += QStringLiteral("font-size:%1pt;").arg(pt);
    return QStringLiteral("<a href='%1' style='%2'>%3</a>").arg(href, style, text.toHtmlEscaped());
}

QString titleColor()
{
    // Windows' category titles are green; on a dark theme a lighter one.
    return QApplication::palette().color(QPalette::Base).lightness() < 128 ? QStringLiteral("#7fd17f") : QStringLiteral("#1d7f1d");
}

QString linkColor()
{
    return QApplication::palette().color(QPalette::Link).name();
}

QLabel *linkLabel(const QString &html, QWidget *parent)
{
    auto *l = new QLabel(html, parent);
    l->setTextFormat(Qt::RichText);
    l->setTextInteractionFlags(Qt::LinksAccessibleByMouse | Qt::LinksAccessibleByKeyboard);
    l->setCursor(Qt::PointingHandCursor);
    return l;
}

QLabel *iconLabel(const QIcon &icon, int size, QWidget *parent)
{
    auto *l = new QLabel(parent);
    l->setPixmap(icon.pixmap(size, size));
    l->setFixedSize(size + 8, size + 8);
    l->setAlignment(Qt::AlignTop | Qt::AlignHCenter);
    return l;
}

QScrollArea *page(QWidget *content, QWidget *parent)
{
    auto *area = new QScrollArea(parent);
    area->setWidgetResizable(true);
    area->setFrameShape(QFrame::NoFrame);
    content->setAutoFillBackground(true);
    content->setBackgroundRole(QPalette::Base);
    area->setWidget(content);
    return area;
}

} // namespace

MainWindow::MainWindow(QWidget *parent)
    : QMainWindow(parent),
      m_rootRestart(new RootRestart(this))
{
    setWindowTitle(Lcp::isRoot() ? QStringLiteral("Control Panel (root)") : QStringLiteral("Control Panel"));
    createActions();
    createWidgets();
    createMenus();
    applyIcons();

    connect(m_rootRestart, &RootRestart::waiting, this, [this] {
        m_restartAsRootAction->setEnabled(false);
        statusBar()->showMessage(QStringLiteral("Waiting for authentication…"));
    });
    connect(m_rootRestart, &RootRestart::succeeded, this, &QWidget::close);
    connect(m_rootRestart, &RootRestart::failed, this, [this](const QString &why) {
        m_restartAsRootAction->setEnabled(RootRestart::possible());
        statusBar()->showMessage(QStringLiteral("Not restarted as root: %1").arg(why), 8000);
    });

    QSettings settings;
    restoreGeometry(settings.value(QStringLiteral("window/geometry")).toByteArray());
    const QString view = settings.value(QStringLiteral("view/mode")).toString();
    m_view = view == QLatin1String("large") ? View::LargeIcons : view == QLatin1String("small") ? View::SmallIcons : View::Category;
    for (QAction *a : m_viewGroup->actions())
        a->setChecked(a->data().toInt() == int(m_view));
    m_viewCombo->setCurrentIndex(int(m_view));
    navigate(m_view == View::Category ? QStringLiteral("home") : QStringLiteral("all"), false);
    updateMenuActions();
}

void MainWindow::closeEvent(QCloseEvent *event)
{
    QSettings settings;
    settings.setValue(QStringLiteral("window/geometry"), saveGeometry());
    settings.setValue(QStringLiteral("view/mode"), m_view == View::LargeIcons   ? QStringLiteral("large")
                                                   : m_view == View::SmallIcons ? QStringLiteral("small")
                                                                                : QStringLiteral("category"));
    QMainWindow::closeEvent(event);
}

// ------------------------------------------------------------------ setup

void MainWindow::createActions()
{
    m_backAction = new QAction(QStringLiteral("&Back"), this);
    m_backAction->setShortcut(QKeySequence::Back);
    connect(m_backAction, &QAction::triggered, this, [this] {
        if (m_back.isEmpty())
            return;
        m_forward.prepend(m_place);
        navigate(m_back.takeLast(), false);
    });
    m_forwardAction = new QAction(QStringLiteral("&Forward"), this);
    m_forwardAction->setShortcut(QKeySequence::Forward);
    connect(m_forwardAction, &QAction::triggered, this, [this] {
        if (m_forward.isEmpty())
            return;
        m_back << m_place;
        navigate(m_forward.takeFirst(), false);
    });
    m_upAction = new QAction(QStringLiteral("&Up"), this);
    m_upAction->setShortcut(QKeySequence(Qt::ALT | Qt::Key_Up));
    connect(m_upAction, &QAction::triggered, this, [this] {
        if (m_place.startsWith(QLatin1String("category:")) || m_place == QLatin1String("all") || m_place.startsWith(QLatin1String("search:")))
            navigate(m_view == View::Category ? QStringLiteral("home") : QStringLiteral("all"));
        else if (m_place.startsWith(QLatin1String("applet:"))) {
            const Lcp::Component *c = byKey(m_place);
            navigate(m_view == View::Category && c ? QStringLiteral("category:") + c->category : QStringLiteral("all"));
        } else if (m_place.startsWith(QLatin1String("folder:"))) {
            const Lcp::Folder *f = Lcp::folder(m_place.mid(7));
            navigate(m_view == View::Category && f ? QStringLiteral("category:") + f->category : QStringLiteral("all"));
        }
    });

    m_addMenuAction = new QAction(QStringLiteral("&Add Tools to Start Menu"), this);
    connect(m_addMenuAction, &QAction::triggered, this, [this] {
        QString error;
        if (!Launcher::addToStartMenu(&error)) {
            QMessageBox::warning(this, QStringLiteral("Start Menu"), error);
            return;
        }
        updateMenuActions();
        QMessageBox::information(this, QStringLiteral("Start Menu"),
                                 QStringLiteral("The Control Panel and its %1 tools are in the start menu now "
                                                "(System / Settings), and its search finds them — also as "
                                                "\"services.msc\", \"regedit\" and the like.\n\nThe entries are in %2.")
                                     .arg(Launcher::menuEntries().size() - 1)
                                     .arg(Launcher::applicationsFolder()));
    });
    m_removeMenuAction = new QAction(QStringLiteral("&Remove Tools from Start Menu"), this);
    connect(m_removeMenuAction, &QAction::triggered, this, [this] {
        QString error;
        if (!Launcher::removeFromStartMenu(&error))
            QMessageBox::warning(this, QStringLiteral("Start Menu"), error);
        else
            statusBar()->showMessage(QStringLiteral("The tools are out of the start menu"), 5000);
        updateMenuActions();
    });
    m_restartAsRootAction = new QAction(QStringLiteral("Restart as &root"), this);
    m_restartAsRootAction->setStatusTip(QStringLiteral("Open the Control Panel as root: the tools it starts are root too"));
    m_restartAsRootAction->setEnabled(RootRestart::possible());
    connect(m_restartAsRootAction, &QAction::triggered, m_rootRestart, [this] { m_rootRestart->start(); });

    m_viewGroup = new QActionGroup(this);
    for (auto [view, text] : {std::pair{View::Category, "&Category"}, std::pair{View::LargeIcons, "&Large icons"},
                              std::pair{View::SmallIcons, "&Small icons"}}) {
        QAction *a = new QAction(QLatin1String(text), this);
        a->setCheckable(true);
        a->setData(int(view));
        m_viewGroup->addAction(a);
    }
    connect(m_viewGroup, &QActionGroup::triggered, this, [this](QAction *a) { setView(View(a->data().toInt())); });
}

void MainWindow::createWidgets()
{
    // Toolbar: Back, Forward, Up, the address, the search box.
    QToolBar *bar = addToolBar(QStringLiteral("Navigation"));
    bar->setObjectName(QStringLiteral("navigationBar"));
    bar->setMovable(false);
    bar->addAction(m_backAction);
    bar->addAction(m_forwardAction);
    bar->addAction(m_upAction);
    m_address = new QLineEdit(this);
    m_address->setToolTip(QStringLiteral("Where you are. Type a tool's Windows name (services.msc, regedit, ncpa.cpl…) and press Enter to open it."));
    connect(m_address, &QLineEdit::returnPressed, this, [this] {
        const QString text = m_address->text().trimmed();
        if (!runCommand(text.section(u'\\', -1).section(u'>', -1).trimmed()))
            updateNavigation(); // not a command: show where we are again
    });
    bar->addWidget(m_address);
    m_search = new QLineEdit(this);
    m_search->setPlaceholderText(QStringLiteral("Search Control Panel"));
    m_search->setClearButtonEnabled(true);
    m_search->setFixedWidth(240);
    connect(m_search, &QLineEdit::textChanged, this, [this](const QString &text) {
        if (text.trimmed().isEmpty()) {
            if (m_place.startsWith(QLatin1String("search:")))
                navigate(m_view == View::Category ? QStringLiteral("home") : QStringLiteral("all"), false);
            return;
        }
        // Typing refines one search: it is one place in the history.
        navigate(QStringLiteral("search:") + text.trimmed(), !m_place.startsWith(QLatin1String("search:")));
    });
    connect(m_search, &QLineEdit::returnPressed, this, [this] {
        const QString text = m_search->text().trimmed();
        if (runCommand(text))
            return;
        const auto found = Launcher::search(text);
        if (found.size() == 1)
            launch(*found.first());
    });
    bar->addSeparator();
    bar->addWidget(m_search);

    m_stack = new QStackedWidget(this);
    m_home = page(buildHome(), this);
    m_categoryPage = new QScrollArea(this);
    m_categoryPage->setWidgetResizable(true);
    m_categoryPage->setFrameShape(QFrame::NoFrame);

    m_listPage = new QWidget(this);
    m_listPage->setAutoFillBackground(true);
    m_listPage->setBackgroundRole(QPalette::Base);
    auto *listLayout = new QVBoxLayout(m_listPage);
    listLayout->setContentsMargins(24, 16, 24, 8);
    auto *listTop = new QHBoxLayout;
    m_listHeading = new QLabel(m_listPage);
    QFont hf = m_listHeading->font();
    hf.setPointSizeF(hf.pointSizeF() * 1.5);
    m_listHeading->setFont(hf);
    m_listHeading->setStyleSheet(QStringLiteral("color: %1").arg(headingColor()));
    listTop->addWidget(m_listHeading, 1);
    listTop->addWidget(new QLabel(QStringLiteral("View by:"), m_listPage));
    m_viewCombo = new QComboBox(m_listPage);
    m_viewCombo->addItems({QStringLiteral("Category"), QStringLiteral("Large icons"), QStringLiteral("Small icons")});
    connect(m_viewCombo, &QComboBox::activated, this, [this](int i) { setView(View(i)); });
    listTop->addWidget(m_viewCombo);
    listLayout->addLayout(listTop);
    m_list = new QListWidget(m_listPage);
    m_list->setFrameShape(QFrame::NoFrame);
    m_list->setSelectionMode(QAbstractItemView::SingleSelection);
    m_list->setMovement(QListView::Static);
    m_list->setResizeMode(QListView::Adjust);
    m_list->setWordWrap(true);
    m_list->setTextElideMode(Qt::ElideNone); // names wrap under the icon, as on Windows
    connect(m_list, &QListWidget::itemActivated, this, [this](QListWidgetItem *item) {
        const QString program = item->data(ProgramRole).toString();
        if (program.startsWith(u':')) {
            navigate(QStringLiteral("folder:") + program.mid(1));
            return;
        }
        if (const Lcp::Component *c = byKey(program))
            launch(*c);
    });
    listLayout->addWidget(m_list, 1);

    m_stack->addWidget(m_home);
    m_stack->addWidget(m_categoryPage);
    m_stack->addWidget(m_listPage);
    setCentralWidget(m_stack);

    m_statusLabel = new QLabel(this);
    statusBar()->addWidget(m_statusLabel, 1);
    resize(1000, 680);
}

void MainWindow::createMenus()
{
    QMenu *file = menuBar()->addMenu(QStringLiteral("&File"));
    file->addAction(m_addMenuAction);
    file->addAction(m_removeMenuAction);
    file->addSeparator();
    file->addAction(m_restartAsRootAction);
    file->addSeparator();
    file->addAction(QStringLiteral("&Quit"), QKeySequence::Quit, this, &QWidget::close);

    QMenu *view = menuBar()->addMenu(QStringLiteral("&View"));
    view->addActions(m_viewGroup->actions());
    view->addSeparator();
    view->addAction(m_backAction);
    view->addAction(m_forwardAction);
    view->addAction(m_upAction);
    view->addSeparator();
    QAction *find = view->addAction(QStringLiteral("&Search"), this, [this] {
        m_search->setFocus();
        m_search->selectAll();
    });
    find->setShortcuts({QKeySequence::Find, QKeySequence(Qt::Key_F3)});
    QAction *run = view->addAction(QStringLiteral("&Run…"), this, [this] {
        m_address->setFocus();
        m_address->clear();
        m_address->setPlaceholderText(QStringLiteral("e.g. services.msc, regedit, ncpa.cpl — Enter opens it"));
    });
    run->setShortcut(QKeySequence(Qt::CTRL | Qt::Key_L));

    Lcp::addHelpMenu(this, QStringLiteral("Control Panel"), [this] { showAbout(); });
}

// ---------------------------------------------------------------- pages

QWidget *MainWindow::buildHome()
{
    auto *w = new QWidget(this);
    auto *outer = new QVBoxLayout(w);
    outer->setContentsMargins(32, 20, 32, 20);
    auto *top = new QHBoxLayout;
    auto *heading = new QLabel(QStringLiteral("Adjust your computer's settings"), w);
    QFont hf = heading->font();
    hf.setPointSizeF(hf.pointSizeF() * 1.6);
    heading->setFont(hf);
    heading->setStyleSheet(QStringLiteral("color: %1").arg(headingColor()));
    top->addWidget(heading, 1);
    top->addWidget(new QLabel(QStringLiteral("View by:"), w));
    auto *combo = new QComboBox(w);
    combo->addItems({QStringLiteral("Category"), QStringLiteral("Large icons"), QStringLiteral("Small icons")});
    connect(combo, &QComboBox::activated, this, [this, combo](int i) {
        combo->setCurrentIndex(0);
        setView(View(i));
    });
    top->addWidget(combo);
    outer->addLayout(top);
    outer->addSpacing(18);

    // Two columns of categories, as Windows lays them out.
    auto *grid = new QGridLayout;
    grid->setHorizontalSpacing(48);
    grid->setVerticalSpacing(28);
    const QStringList cats = Lcp::categories();
    for (int i = 0; i < cats.size(); ++i) {
        const QString &cat = cats.at(i);
        auto *block = new QHBoxLayout;
        block->setSpacing(10);
        block->addWidget(iconLabel(Lcp::themedIcon(qPrintable(Lcp::categoryIcon(cat)), QStyle::SP_DirIcon), 48, w), 0, Qt::AlignTop);
        auto *text = new QVBoxLayout;
        text->setSpacing(3);
        auto *title = linkLabel(link(QStringLiteral("category:") + cat, cat, titleColor(), true, 13), w);
        connect(title, &QLabel::linkActivated, this, &MainWindow::onLink);
        text->addWidget(title);
        QStringList links;
        for (const Lcp::Component &c : Lcp::components())
            if (c.category == cat && topLevel(c))
                links << link(QStringLiteral("tool:") + keyOf(c), c.title, linkColor());
        for (const Lcp::Folder *f : usedFolders(cat))
            links << link(QStringLiteral("folder:") + f->id, f->title, linkColor());
        auto *sub = linkLabel(links.join(QStringLiteral("<br>")), w);
        sub->setToolTip(Lcp::categoryDescription(cat));
        connect(sub, &QLabel::linkActivated, this, &MainWindow::onLink);
        text->addWidget(sub);
        text->addStretch(1);
        block->addLayout(text, 1);
        grid->addLayout(block, i / 2, i % 2);
    }
    grid->setColumnStretch(0, 1);
    grid->setColumnStretch(1, 1);
    outer->addLayout(grid);
    outer->addStretch(1);
    return w;
}

QWidget *MainWindow::buildCategoryPage(const QString &category)
{
    auto *w = new QWidget;
    w->setAutoFillBackground(true);
    w->setBackgroundRole(QPalette::Base);
    auto *row = new QHBoxLayout(w);
    row->setContentsMargins(0, 0, 0, 0);
    row->setSpacing(0);

    row->addWidget(buildNav(category, w));

    // Right: the category's tools, each with what it does.
    auto *content = new QWidget(w);
    auto *col = new QVBoxLayout(content);
    col->setContentsMargins(28, 20, 28, 20);
    col->setSpacing(18);
    const auto addTool = [&](const QIcon &icon, const QString &href, const QString &title, const QString &desc, const QString &hint) {
        auto *r = new QHBoxLayout;
        r->setSpacing(10);
        r->addWidget(iconLabel(icon, 48, content), 0, Qt::AlignTop);
        auto *t = new QVBoxLayout;
        t->setSpacing(2);
        auto *l = linkLabel(link(href, title, titleColor(), true, 12), content);
        connect(l, &QLabel::linkActivated, this, &MainWindow::onLink);
        t->addWidget(l);
        auto *d = new QLabel(desc + (hint.isEmpty() ? QString() : QStringLiteral("  <span style='color:gray'>(%1)</span>").arg(hint.toHtmlEscaped())),
                             content);
        d->setWordWrap(true);
        t->addWidget(d);
        r->addLayout(t, 1);
        col->addLayout(r);
    };
    for (const Lcp::Component &c : Lcp::components())
        if (c.category == category && topLevel(c))
            addTool(componentIcon(c.icon), QStringLiteral("tool:") + keyOf(c), c.title, c.description, c.windowsName);
    for (const Lcp::Folder *f : usedFolders(category))
        addTool(folderIcon(*f), QStringLiteral("folder:") + f->id, f->title, f->description, QString());
    col->addStretch(1);
    row->addWidget(content, 1);
    return w;
}

QWidget *MainWindow::buildNav(const QString &current, QWidget *parent)
{
    // Control Panel Home and the categories, as Windows' left pane.
    auto *nav = new QWidget(parent);
    nav->setObjectName(QStringLiteral("categoryNav"));
    nav->setAttribute(Qt::WA_StyledBackground, true);
    nav->setStyleSheet(QStringLiteral("#categoryNav { background: %1; }")
                           .arg(QApplication::palette().color(QPalette::Base).lightness() < 128
                                    ? QApplication::palette().color(QPalette::Base).lighter(130).name()
                                    : QStringLiteral("#eef3fa")));
    nav->setFixedWidth(250);
    auto *navLayout = new QVBoxLayout(nav);
    navLayout->setContentsMargins(18, 20, 12, 12);
    navLayout->setSpacing(8);
    QStringList navLinks{link(QStringLiteral("home"), QStringLiteral("Control Panel Home"), linkColor())};
    for (const QString &c : Lcp::categories())
        navLinks << (c == current ? QStringLiteral("<b>%1</b>").arg(c.toHtmlEscaped()) : link(QStringLiteral("category:") + c, c, linkColor()));
    auto *navLabel = linkLabel(navLinks.join(QStringLiteral("<br><br>")), nav);
    connect(navLabel, &QLabel::linkActivated, this, &MainWindow::onLink);
    navLayout->addWidget(navLabel);
    navLayout->addStretch(1);
    return nav;
}

QWidget *MainWindow::buildAppearanceApplet()
{
    const Lcp::Component *self = byKey(QStringLiteral("applet:appearance"));
    auto *w = new QWidget;
    w->setAutoFillBackground(true);
    w->setBackgroundRole(QPalette::Base);
    auto *row = new QHBoxLayout(w);
    row->setContentsMargins(0, 0, 0, 0);
    row->setSpacing(0);
    row->addWidget(buildNav(self ? self->category : QString(), w));

    auto *content = new QWidget(w);
    auto *col = new QVBoxLayout(content);
    col->setContentsMargins(28, 20, 28, 20);
    col->setSpacing(10);

    auto *heading = new QLabel(QStringLiteral("Change the look of the LinuxCP tools"), content);
    QFont hf = heading->font();
    hf.setPointSizeF(hf.pointSizeF() * 1.5);
    heading->setFont(hf);
    heading->setStyleSheet(QStringLiteral("color: %1").arg(headingColor()));
    col->addWidget(heading);
    auto *intro = new QLabel(QStringLiteral("How the Control Panel and its tools draw their windows and icons. The Control "
                                            "Panel changes at once, each tool the next time it starts."),
                             content);
    intro->setWordWrap(true);
    col->addWidget(intro);

    const Lcp::Appearance current = Lcp::loadAppearance();
    const auto section = [&](const QString &title) {
        col->addSpacing(12);
        auto *t = new QLabel(QStringLiteral("<span style='color:%1;font-weight:600;font-size:12pt'>%2</span>")
                                 .arg(titleColor(), title.toHtmlEscaped()),
                             content);
        col->addWidget(t);
    };
    const auto indented = [&](QWidget *child) {
        auto *r = new QHBoxLayout;
        r->setContentsMargins(18, 0, 0, 0);
        r->addWidget(child);
        r->addStretch(1);
        col->addLayout(r);
    };
    const auto save = [this](const Lcp::Appearance &a) {
        QString error;
        if (!Lcp::saveAppearance(a, &error))
            QMessageBox::warning(this, QStringLiteral("Appearance"), error);
        Lcp::applyAppearance(a);
        // After this slot: it redraws the applet, the sender among it.
        QTimer::singleShot(0, this, &MainWindow::refreshLook);
    };

    // Windows and buttons, as Windows XP's Appearance tab called it.
    section(QStringLiteral("Windows and buttons"));
    const QString native = Lcp::nativeStyleName();
    auto *nativeStyle = new QRadioButton(QStringLiteral("Native: the desktop's own style%1")
                                             .arg(native.isEmpty() || native.compare(QLatin1String("fusion"), Qt::CaseInsensitive) == 0
                                                      ? QString() : QStringLiteral(" (%1)").arg(native)),
                                         content);
    auto *fusionStyle = new QRadioButton(QStringLiteral("Fusion: Qt's own style, the same on every desktop and distribution"), content);
    nativeStyle->setChecked(current.style == Lcp::Appearance::Style::Native);
    fusionStyle->setChecked(current.style == Lcp::Appearance::Style::Fusion);
    auto *styles = new QButtonGroup(content);
    styles->addButton(nativeStyle);
    styles->addButton(fusionStyle);
    indented(nativeStyle);
    indented(fusionStyle);
    connect(styles, &QButtonGroup::buttonToggled, this, [save, fusionStyle](QAbstractButton *b, bool on) {
        if (!on)
            return;
        Lcp::Appearance a = Lcp::loadAppearance();
        a.style = b == fusionStyle ? Lcp::Appearance::Style::Fusion : Lcp::Appearance::Style::Native;
        save(a);
    });
    // What the style draws, as it is now.
    auto *sample = new QGroupBox(QStringLiteral("Preview"), content);
    auto *sl = new QHBoxLayout(sample);
    sl->addWidget(new QPushButton(QStringLiteral("Button"), sample));
    auto *check = new QCheckBox(QStringLiteral("Check box"), sample);
    check->setChecked(true);
    sl->addWidget(check);
    auto *combo = new QComboBox(sample);
    combo->addItems({QStringLiteral("Drop-down list"), QStringLiteral("Second item")});
    sl->addWidget(combo);
    auto *slider = new QSlider(Qt::Horizontal, sample);
    slider->setValue(40);
    slider->setFixedWidth(110);
    sl->addWidget(slider);
    auto *progress = new QProgressBar(sample);
    progress->setValue(60);
    progress->setFixedWidth(130);
    sl->addWidget(progress);
    sample->setFixedWidth(sample->sizeHint().width() + 24);
    indented(sample);

    section(QStringLiteral("Icons"));
    const QString theme = Lcp::systemIconThemeName();
    auto *systemIcons = new QRadioButton(theme.isEmpty() ? QStringLiteral("System icons: none is installed, so the tools' own are used")
                                                         : QStringLiteral("System icons: the desktop's icon theme (%1)").arg(theme),
                                         content);
    systemIcons->setEnabled(!theme.isEmpty());
    auto *ownIcons = new QRadioButton(QStringLiteral("LinuxCP icons: the tools' own, drawn in the Windows look"), content);
    systemIcons->setChecked(current.icons == Lcp::Appearance::Icons::System);
    ownIcons->setChecked(current.icons == Lcp::Appearance::Icons::BuiltIn);
    auto *icons = new QButtonGroup(content);
    icons->addButton(systemIcons);
    icons->addButton(ownIcons);
    indented(systemIcons);
    indented(ownIcons);
    connect(icons, &QButtonGroup::buttonToggled, this, [save, ownIcons](QAbstractButton *b, bool on) {
        if (!on)
            return;
        Lcp::Appearance a = Lcp::loadAppearance();
        a.icons = b == ownIcons ? Lcp::Appearance::Icons::BuiltIn : Lcp::Appearance::Icons::System;
        save(a);
    });
    auto *iconRow = new QGroupBox(QStringLiteral("Preview"), content);
    auto *il = new QHBoxLayout(iconRow);
    il->setSpacing(10);
    for (const char *name : {"computer", "drive-harddisk", "folder", "network-wired", "system-users", "preferences-system-services",
                             "utilities-log-viewer", "chronometer", "security-high", "dialog-warning", "edit-find", "document-save"}) {
        auto *l = new QLabel(iconRow);
        l->setPixmap(QIcon::fromTheme(QLatin1String(name)).pixmap(32, 32));
        l->setToolTip(QLatin1String(name));
        il->addWidget(l);
    }
    iconRow->setFixedWidth(iconRow->sizeHint().width() + 24);
    indented(iconRow);

    col->addSpacing(16);
    auto *where = new QLabel(QStringLiteral("<span style='color:gray'>Kept in %1%2, for all of the tools.</span>")
                                 .arg(Lcp::appearanceFile().toHtmlEscaped(),
                                      Lcp::isRoot() ? QStringLiteral(" (%1's, also as root)").arg(Lcp::desktopUserName().toHtmlEscaped())
                                                    : QString()),
                             content);
    where->setWordWrap(true);
    col->addWidget(where);
    col->addStretch(1);
    row->addWidget(content, 1);
    return w;
}

void MainWindow::applyIcons()
{
    setWindowIcon(Lcp::themedIcon("preferences-system", QStyle::SP_ComputerIcon));
    m_backAction->setIcon(Lcp::themedIcon("go-previous", QStyle::SP_ArrowBack));
    m_forwardAction->setIcon(Lcp::themedIcon("go-next", QStyle::SP_ArrowForward));
    m_upAction->setIcon(Lcp::themedIcon("go-up", QStyle::SP_ArrowUp));
    m_addMenuAction->setIcon(Lcp::themedIcon("list-add", QStyle::SP_FileDialogNewFolder));
    m_removeMenuAction->setIcon(Lcp::themedIcon("list-remove", QStyle::SP_TrashIcon));
    m_restartAsRootAction->setIcon(Lcp::themedIcon("security-high", QStyle::SP_VistaShield));
}

void MainWindow::refreshLook()
{
    applyIcons();
    m_listHeading->setStyleSheet(QStringLiteral("color: %1").arg(headingColor()));
    if (QWidget *old = m_home->takeWidget())
        old->deleteLater();
    QWidget *home = buildHome();
    home->setAutoFillBackground(true);
    home->setBackgroundRole(QPalette::Base);
    m_home->setWidget(home);
    navigate(m_place, false);
}

void MainWindow::fillList(const QList<const Lcp::Component *> &items, bool withFolders)
{
    m_list->clear();
    const bool large = m_view != View::SmallIcons;
    m_list->setViewMode(large ? QListView::IconMode : QListView::ListMode);
    m_list->setFlow(QListView::LeftToRight); // rows, as Windows fills them
    m_list->setWrapping(true);
    m_list->setIconSize(large ? QSize(48, 48) : QSize(16, 16));
    m_list->setGridSize(large ? QSize(150, 96) : QSize(240, 26));
    m_list->setSpacing(large ? 6 : 0);
    if (withFolders) {
        for (const Lcp::Folder *f : usedFolders()) {
            auto *i = new QListWidgetItem(folderIcon(*f), f->title, m_list);
            i->setData(ProgramRole, u':' + f->id);
            i->setToolTip(f->description);
        }
    }
    for (const Lcp::Component *c : items) {
        auto *i = new QListWidgetItem(componentIcon(c->icon), c->title, m_list);
        i->setData(ProgramRole, keyOf(*c));
        i->setToolTip(QStringLiteral("%1\n(%2)%3").arg(c->description, c->windowsName,
                                                       Launcher::programPath(*c).isEmpty() ? QStringLiteral("\nNot installed") : QString()));
        if (Launcher::programPath(*c).isEmpty())
            i->setForeground(m_list->palette().brush(QPalette::Disabled, QPalette::Text));
    }
    m_statusLabel->setText(QStringLiteral("%1 items").arg(m_list->count()));
}

// ---------------------------------------------------------------- navigation

QString MainWindow::placeTitle(const QString &place) const
{
    if (place.startsWith(QLatin1String("category:")))
        return QStringLiteral("Control Panel > %1").arg(place.mid(9));
    if (place == QLatin1String("all"))
        return QStringLiteral("Control Panel > All Control Panel Items");
    if (place.startsWith(QLatin1String("folder:"))) {
        const Lcp::Folder *f = Lcp::folder(place.mid(7));
        return f ? QStringLiteral("Control Panel > %1 > %2").arg(f->category, f->title) : QStringLiteral("Control Panel");
    }
    if (place.startsWith(QLatin1String("search:")))
        return QStringLiteral("Search Results in Control Panel");
    if (place.startsWith(QLatin1String("applet:"))) {
        const Lcp::Component *c = byKey(place);
        return c ? QStringLiteral("Control Panel > %1 > %2").arg(c->category, c->title) : QStringLiteral("Control Panel");
    }
    return QStringLiteral("Control Panel");
}

void MainWindow::navigate(const QString &place, bool remember)
{
    if (remember && !m_place.isEmpty() && m_place != place) {
        m_back << m_place;
        m_forward.clear();
    }
    m_place = place;
    if (place == QLatin1String("home")) {
        m_stack->setCurrentWidget(m_home);
        m_statusLabel->setText(QStringLiteral("%1 categories").arg(Lcp::categories().size()));
    } else if (place.startsWith(QLatin1String("applet:"))) {
        // Later, not now: the applet may be what asked for this (a choice
        // made in it redraws everything, it too).
        if (QWidget *old = m_categoryPage->takeWidget())
            old->deleteLater();
        m_categoryPage->setWidget(buildAppearanceApplet());
        m_stack->setCurrentWidget(m_categoryPage);
        m_statusLabel->clear();
    } else if (place.startsWith(QLatin1String("category:"))) {
        if (QWidget *old = m_categoryPage->takeWidget())
            old->deleteLater();
        m_categoryPage->setWidget(buildCategoryPage(place.mid(9)));
        m_stack->setCurrentWidget(m_categoryPage);
        int n = 0;
        for (const Lcp::Component &c : Lcp::components())
            n += c.category == place.mid(9);
        m_statusLabel->setText(QStringLiteral("%1 items").arg(n));
    } else {
        QList<const Lcp::Component *> items;
        bool folder = false;
        if (place.startsWith(QLatin1String("folder:"))) {
            items = Lcp::folderMembers(place.mid(7));
            const Lcp::Folder *f = Lcp::folder(place.mid(7));
            m_listHeading->setText(f ? f->title : QString());
        } else if (place.startsWith(QLatin1String("search:"))) {
            items = Launcher::search(place.mid(7));
            m_listHeading->setText(items.isEmpty() ? QStringLiteral("No items match your search.")
                                                   : QStringLiteral("Results for \"%1\"").arg(place.mid(7)));
        } else {
            for (const Lcp::Component &c : Lcp::components())
                if (topLevel(c))
                    items << &c;
            std::sort(items.begin(), items.end(), [](const Lcp::Component *a, const Lcp::Component *b) {
                return a->title.compare(b->title, Qt::CaseInsensitive) < 0;
            });
            folder = true;
            m_listHeading->setText(QStringLiteral("Adjust your computer's settings"));
        }
        fillList(items, folder);
        m_viewCombo->setCurrentIndex(int(m_view));
        m_stack->setCurrentWidget(m_listPage);
    }
    updateNavigation();
}

void MainWindow::updateNavigation()
{
    m_address->setText(placeTitle(m_place));
    m_address->setPlaceholderText(QString());
    m_backAction->setEnabled(!m_back.isEmpty());
    m_forwardAction->setEnabled(!m_forward.isEmpty());
    m_upAction->setEnabled(m_place != QLatin1String("home") && !(m_place == QLatin1String("all") && m_view != View::Category));
    if (!m_place.startsWith(QLatin1String("search:")) && !m_search->text().isEmpty()) {
        const QSignalBlocker block(m_search);
        m_search->clear();
    }
}

void MainWindow::setView(View view)
{
    m_view = view;
    for (QAction *a : m_viewGroup->actions())
        a->setChecked(a->data().toInt() == int(view));
    if (m_place.startsWith(QLatin1String("search:")) || m_place.startsWith(QLatin1String("folder:"))) {
        navigate(m_place, false); // the same results, drawn the new way
        return;
    }
    navigate(view == View::Category ? QStringLiteral("home") : QStringLiteral("all"));
}

void MainWindow::onLink(const QString &target)
{
    if (target.startsWith(QLatin1String("tool:"))) {
        if (const Lcp::Component *c = byKey(target.mid(5)))
            launch(*c);
        return;
    }
    navigate(target);
}

void MainWindow::launch(const Lcp::Component &component)
{
    if (!component.applet.isEmpty()) {
        navigate(keyOf(component));
        return;
    }
    QString error;
    if (!Launcher::start(component, &error)) {
        QMessageBox::warning(this, component.title, error);
        return;
    }
    statusBar()->showMessage(QStringLiteral("Starting %1…").arg(component.title), 4000);
}

bool MainWindow::runCommand(const QString &command)
{
    if (const Lcp::Component *c = Launcher::byCommand(command)) {
        launch(*c);
        return true;
    }
    if (command.compare(QLatin1String("control"), Qt::CaseInsensitive) == 0) {
        navigate(QStringLiteral("home"));
        return true;
    }
    return false;
}

void MainWindow::updateMenuActions()
{
    const bool in = Launcher::inStartMenu();
    m_addMenuAction->setText(in ? QStringLiteral("&Update Tools in Start Menu") : QStringLiteral("&Add Tools to Start Menu"));
    m_removeMenuAction->setEnabled(in);
}

void MainWindow::showAbout()
{
    QMessageBox::about(this, QStringLiteral("About Control Panel"),
                       QStringLiteral("<h3>Control Panel for Linux</h3>"
                                      "<p>The LinuxCP tools in one window, as Windows' Control Panel: by category, as "
                                      "icons, or found by searching — their Windows names work too, in the search box "
                                      "and the address bar (services.msc, eventvwr.msc, devmgmt.msc, lusrmgr.msc, "
                                      "taskschd.msc, ncpa.cpl, wf.msc, regedit).</p>"
                                      "<p>File → Add Tools to Start Menu puts them into the desktop's menu.</p>")
                           + Lcp::aboutFooter());
}
