#include "ui/MainWindow.h"

#include "ui/CodeEditor.h"
#include "ui/FindBar.h"
#include "ui/Highlighter.h"
#include "lcp/RootRestart.h"
#include "lcp/AppShell.h"
#include "lcp/InfoBanner.h"

#include <QAction>
#include <QActionGroup>
#include <QApplication>
#include <QCheckBox>
#include <QClipboard>
#include <QCloseEvent>
#include <QCompleter>
#include <QDesktopServices>
#include <QDialog>
#include <QDialogButtonBox>
#include <QDir>
#include <QDockWidget>
#include <QFileDialog>
#include <QFileInfo>
#include <QFileSystemModel>
#include <QFileSystemWatcher>
#include <QFormLayout>
#include <QFrame>
#include <QHBoxLayout>
#include <QHeaderView>
#include <QInputDialog>
#include <QLabel>
#include <QLineEdit>
#include <QMenu>
#include <QMenuBar>
#include <QMessageBox>
#include <QMimeDatabase>
#include <QProcess>
#include <QPushButton>
#include <QScrollBar>
#include <QSettings>
#include <QSplitter>
#include <QStandardPaths>
#include <QStatusBar>
#include <QStyle>
#include <QTemporaryFile>
#include <QTextBlock>
#include <QTimer>
#include <QToolBar>
#include <QTreeWidget>
#include <QUrl>
#include <QVBoxLayout>
#include <QtConcurrent/QtConcurrentRun>

#include <algorithm>
#include <sys/stat.h>
#include <unistd.h>
#include <pwd.h>

namespace {

enum Role { PathRole = Qt::UserRole, KindRole, ReadableRole, StateRole };
enum Kind { ComputerKind, RootKind, DirKind, FileKind };

QIcon fileIcon(const QString &path)
{
    static QMimeDatabase db;
    static QHash<QString, QIcon> cache;
    const QMimeType mt = db.mimeTypeForFile(path, QMimeDatabase::MatchExtension);
    const QString name = mt.iconName();
    auto it = cache.find(name);
    if (it == cache.end()) {
        QIcon icon = QIcon::fromTheme(name);
        if (icon.isNull())
            icon = QIcon::fromTheme(mt.genericIconName());
        if (icon.isNull())
            icon = QIcon::fromTheme(QStringLiteral("text-plain"), QApplication::style()->standardIcon(QStyle::SP_FileIcon));
        it = cache.insert(name, icon);
    }
    return *it;
}

QIcon lockedIcon()
{
    return Lcp::themedIcon("object-locked", QStyle::SP_MessageBoxWarning);
}

/// Folders first, then by name ignoring a leading dot and case.
void sortTree(QTreeWidgetItem *item)
{
    QList<QTreeWidgetItem *> kids = item->takeChildren();
    std::sort(kids.begin(), kids.end(), [](QTreeWidgetItem *a, QTreeWidgetItem *b) {
        const bool da = a->data(0, KindRole).toInt() != FileKind, db = b->data(0, KindRole).toInt() != FileKind;
        if (da != db)
            return da;
        QString na = a->text(0), nb = b->text(0);
        if (na.startsWith(u'.'))
            na = na.mid(1);
        if (nb.startsWith(u'.'))
            nb = nb.mid(1);
        return na.compare(nb, Qt::CaseInsensitive) < 0;
    });
    item->addChildren(kids);
    for (QTreeWidgetItem *k : std::as_const(kids))
        if (k->childCount())
            sortTree(k);
}

QString ownerOf(const QString &path)
{
    struct stat st;
    if (::stat(QFile::encodeName(path).constData(), &st) != 0)
        return QString();
    const passwd *pw = ::getpwuid(st.st_uid);
    return pw ? QFile::decodeName(pw->pw_name) : QString::number(st.st_uid);
}

struct Hit
{
    QString path;
    int line;
    QString text;
};

} // namespace

MainWindow::MainWindow(QWidget *parent)
    : QMainWindow(parent),
      m_scanner(new QFutureWatcher<ScanOutput>(this)),
      m_watcher(new QFileSystemWatcher(this)),
      m_rootRestart(new RootRestart(this))
{
    setWindowIcon(QIcon(QStringLiteral(":/icons/configedit.svg")));
    createActions();
    createWidgets();
    createMenus();

    connect(m_scanner, &QFutureWatcher<ScanOutput>::finished, this, &MainWindow::onScanned);
    connect(m_watcher, &QFileSystemWatcher::fileChanged, this, &MainWindow::onFileChangedOnDisk);
    connect(m_rootRestart, &RootRestart::waiting, this, [this] {
        m_restartAsRootAction->setEnabled(false);
        statusBar()->showMessage(QStringLiteral("Waiting for authentication…"));
    });
    connect(m_rootRestart, &RootRestart::succeeded, this, [this] {
        m_editor->document()->setModified(false); // handed over to the root instance
        close();
    });
    connect(m_rootRestart, &RootRestart::failed, this, [this](const QString &why) {
        m_restartAsRootAction->setEnabled(RootRestart::possible());
        statusBar()->showMessage(QStringLiteral("Not restarted as root: %1").arg(why), 8000);
    });

    QSettings settings;
    restoreGeometry(settings.value(QStringLiteral("window/geometry")).toByteArray());
    restoreState(settings.value(QStringLiteral("window/state")).toByteArray());
    m_wrapAction->setChecked(settings.value(QStringLiteral("editor/wrap"), false).toBool());
    m_whitespaceAction->setChecked(settings.value(QStringLiteral("editor/whitespace"), false).toBool());
    const int zoom = settings.value(QStringLiteral("editor/pointSize"), 0).toInt();
    if (zoom > 0)
        m_editor->zoom(zoom - m_editor->font().pointSize());
    m_resultsDock->hide();

    updateTitle();
    updateBanner();
    rescan();
}

MainWindow::~MainWindow()
{
    m_cancelScan = true;
    if (m_scanner->isRunning())
        m_scanner->waitForFinished();
}

void MainWindow::closeEvent(QCloseEvent *event)
{
    if (!maybeSave()) {
        event->ignore();
        return;
    }
    QSettings settings;
    settings.setValue(QStringLiteral("window/geometry"), saveGeometry());
    settings.setValue(QStringLiteral("window/state"), saveState());
    settings.setValue(QStringLiteral("window/lastFile"), m_path);
    settings.setValue(QStringLiteral("editor/wrap"), m_wrapAction->isChecked());
    settings.setValue(QStringLiteral("editor/whitespace"), m_whitespaceAction->isChecked());
    settings.setValue(QStringLiteral("editor/pointSize"), m_editor->font().pointSize());
    QMainWindow::closeEvent(event);
}

// ------------------------------------------------------------------ setup

void MainWindow::createActions()
{
    m_saveAction = new QAction(Lcp::themedIcon("document-save", QStyle::SP_DialogSaveButton), QStringLiteral("&Save"), this);
    m_saveAction->setShortcut(QKeySequence::Save);
    connect(m_saveAction, &QAction::triggered, this, &MainWindow::save);
    m_revertAction = new QAction(Lcp::themedIcon("document-revert", QStyle::SP_BrowserReload), QStringLiteral("Re&vert to Saved"), this);
    connect(m_revertAction, &QAction::triggered, this, &MainWindow::revert);
    m_restartAsRootAction = new QAction(Lcp::themedIcon("security-high", QStyle::SP_VistaShield), QStringLiteral("Restart as &root"), this);
    m_restartAsRootAction->setEnabled(RootRestart::possible());
    connect(m_restartAsRootAction, &QAction::triggered, this, &MainWindow::restartAsRoot);
    m_wrapAction = new QAction(QStringLiteral("&Word Wrap"), this);
    m_wrapAction->setCheckable(true);
    m_whitespaceAction = new QAction(QStringLiteral("Show &Whitespace"), this);
    m_whitespaceAction->setCheckable(true);
}

void MainWindow::createWidgets()
{
    // Address bar, as regedit's: the path of what is open; type one to go there.
    QToolBar *bar = addToolBar(QStringLiteral("Address"));
    bar->setObjectName(QStringLiteral("addressBar"));
    bar->setMovable(false);
    bar->addAction(m_saveAction);
    bar->addSeparator();
    m_address = new QLineEdit(this);
    m_address->setPlaceholderText(QStringLiteral("Path of a file or folder — Enter goes there"));
    auto *fsModel = new QFileSystemModel(this);
    fsModel->setRootPath(QStringLiteral("/"));
    fsModel->setFilter(QDir::AllEntries | QDir::Hidden | QDir::NoDotAndDotDot);
    auto *completer = new QCompleter(fsModel, this);
    completer->setCompletionMode(QCompleter::PopupCompletion);
    m_address->setCompleter(completer);
    connect(m_address, &QLineEdit::returnPressed, this, [this] { openPath(m_address->text().trimmed()); });
    auto *addressLabel = new QLabel(QStringLiteral(" Computer\\ "), this);
    addressLabel->setStyleSheet(QStringLiteral("color: gray"));
    bar->addWidget(addressLabel);
    bar->addWidget(m_address);

    // The tree.
    auto *left = new QWidget(this);
    auto *leftLayout = new QVBoxLayout(left);
    leftLayout->setContentsMargins(0, 0, 0, 0);
    leftLayout->setSpacing(2);
    m_filter = new QLineEdit(left);
    m_filter->setPlaceholderText(QStringLiteral("Filter by name…"));
    m_filter->setClearButtonEnabled(true);
    auto *filterTimer = new QTimer(this);
    filterTimer->setSingleShot(true);
    filterTimer->setInterval(200);
    connect(m_filter, &QLineEdit::textChanged, filterTimer, qOverload<>(&QTimer::start));
    connect(filterTimer, &QTimer::timeout, this, [this] { applyFilter(m_filter->text()); });
    m_tree = new QTreeWidget(left);
    m_tree->setHeaderHidden(true);
    m_tree->setUniformRowHeights(true);
    m_tree->setContextMenuPolicy(Qt::CustomContextMenu);
    m_tree->setExpandsOnDoubleClick(true);
    connect(m_tree, &QTreeWidget::currentItemChanged, this, &MainWindow::onTreeCurrentChanged);
    connect(m_tree, &QTreeWidget::customContextMenuRequested, this, [this](const QPoint &pos) {
        QTreeWidgetItem *item = m_tree->itemAt(pos);
        if (!item)
            return;
        const QString path = item->data(0, PathRole).toString();
        const int kind = item->data(0, KindRole).toInt();
        QMenu menu(this);
        if (kind == FileKind)
            menu.addAction(QStringLiteral("Open"), this, [this, item] { m_tree->setCurrentItem(item); });
        else if (kind != ComputerKind)
            menu.addAction(item->isExpanded() ? QStringLiteral("Collapse") : QStringLiteral("Expand"), this,
                           [item] { item->setExpanded(!item->isExpanded()); });
        if (!path.isEmpty()) {
            menu.addAction(Lcp::themedIcon("edit-copy", QStyle::SP_FileIcon), QStringLiteral("Copy Path"), this,
                           [path] { QApplication::clipboard()->setText(path); });
            menu.addAction(Lcp::themedIcon("folder-open", QStyle::SP_DirOpenIcon), QStringLiteral("Open Containing Folder"), this, [path, kind] {
                QDesktopServices::openUrl(QUrl::fromLocalFile(kind == FileKind ? QFileInfo(path).absolutePath() : path));
            });
            menu.addSeparator();
            if (kind != FileKind)
                menu.addAction(Lcp::themedIcon("document-new", QStyle::SP_FileIcon), QStringLiteral("New File Here…"), this, &MainWindow::newFile);
            QStringList favs = QSettings().value(QStringLiteral("favorites")).toStringList();
            if (favs.contains(path))
                menu.addAction(QStringLiteral("Remove from Favorites"), this, [this, path] {
                    QStringList f = QSettings().value(QStringLiteral("favorites")).toStringList();
                    f.removeAll(path);
                    QSettings().setValue(QStringLiteral("favorites"), f);
                    rebuildFavorites();
                });
            else
                menu.addAction(Lcp::themedIcon("bookmark-new", QStyle::SP_DialogYesButton), QStringLiteral("Add to Favorites"), this, [this, path] {
                    QStringList f = QSettings().value(QStringLiteral("favorites")).toStringList();
                    f << path;
                    QSettings().setValue(QStringLiteral("favorites"), f);
                    rebuildFavorites();
                });
        }
        if (kind == RootKind && QSettings().value(QStringLiteral("roots")).toStringList().contains(path))
            menu.addAction(QStringLiteral("Remove Folder from Tree"), this, &MainWindow::removeRoot);
        menu.exec(m_tree->viewport()->mapToGlobal(pos));
    });
    leftLayout->addWidget(m_filter);
    leftLayout->addWidget(m_tree, 1);

    // The editor.
    auto *right = new QWidget(this);
    auto *rightLayout = new QVBoxLayout(right);
    rightLayout->setContentsMargins(0, 0, 0, 0);
    rightLayout->setSpacing(0);
    m_banner = new Lcp::InfoBanner(right, Lcp::InfoBanner::Kind::Locked);
    m_banner->setRootRestart(m_rootRestart, [this] { restartAsRoot(); });
    m_editor = new CodeEditor(right);
    m_highlighter = new Highlighter(m_editor->document());
    m_findBar = new FindBar(m_editor, right);
    rightLayout->addWidget(m_banner);
    rightLayout->addWidget(m_editor, 1);
    rightLayout->addWidget(m_findBar);
    connect(m_editor->document(), &QTextDocument::modificationChanged, this, [this] { updateTitle(); });
    connect(m_editor, &QPlainTextEdit::cursorPositionChanged, this, &MainWindow::updateCursorStatus);
    connect(m_editor, &CodeEditor::zoomChanged, this, [this](int pt) { statusBar()->showMessage(QStringLiteral("Font size %1 pt").arg(pt), 1500); });
    connect(m_wrapAction, &QAction::toggled, this, [this](bool on) {
        m_editor->setLineWrapMode(on ? QPlainTextEdit::WidgetWidth : QPlainTextEdit::NoWrap);
    });
    connect(m_whitespaceAction, &QAction::toggled, m_editor, &CodeEditor::setShowWhitespace);

    auto *split = new QSplitter(Qt::Horizontal, this);
    split->addWidget(left);
    split->addWidget(right);
    split->setStretchFactor(1, 1);
    split->setSizes({340, 1000});
    setCentralWidget(split);

    // Find in All Files results.
    m_results = new QTreeWidget(this);
    m_results->setHeaderLabels({QStringLiteral("Where"), QStringLiteral("Line")});
    m_results->header()->setStretchLastSection(true);
    m_results->header()->resizeSection(0, 420);
    m_results->setUniformRowHeights(true);
    m_resultsDock = new QDockWidget(QStringLiteral("Find in All Files"), this);
    m_resultsDock->setObjectName(QStringLiteral("resultsDock"));
    m_resultsDock->setWidget(m_results);
    addDockWidget(Qt::BottomDockWidgetArea, m_resultsDock);
    connect(m_results, &QTreeWidget::itemActivated, this, [this](QTreeWidgetItem *item) {
        const QString path = item->data(0, PathRole).toString();
        const int line = item->data(0, KindRole).toInt();
        if (!path.isEmpty())
            openPath(path, line);
        const QString term = m_results->property("term").toString();
        if (!term.isEmpty())
            m_findBar->setSearchText(term);
        if (line > 0)
            m_editor->goToLine(line);
    });

    m_posLabel = new QLabel(this);
    m_modeLabel = new QLabel(this);
    m_formatLabel = new QLabel(this);
    m_accessLabel = new QLabel(this);
    statusBar()->addPermanentWidget(m_accessLabel);
    statusBar()->addPermanentWidget(m_modeLabel);
    statusBar()->addPermanentWidget(m_formatLabel);
    statusBar()->addPermanentWidget(m_posLabel);
    resize(1400, 860);
}

void MainWindow::createMenus()
{
    QMenu *file = menuBar()->addMenu(QStringLiteral("&File"));
    file->addAction(m_saveAction);
    file->addAction(m_revertAction);
    file->addSeparator();
    file->addAction(Lcp::themedIcon("document-new", QStyle::SP_FileIcon), QStringLiteral("&New File in Folder…"), this, &MainWindow::newFile);
    file->addAction(Lcp::themedIcon("folder-open", QStyle::SP_DirOpenIcon), QStringLiteral("&Open File…"), QKeySequence::Open, this, [this] {
        const QString f = QFileDialog::getOpenFileName(this, QStringLiteral("Open"), currentFolder(), QString(), nullptr,
                                                       QFileDialog::DontUseNativeDialog);
        if (!f.isEmpty())
            openPath(f);
    });
    file->addSeparator();
    file->addAction(Lcp::themedIcon("folder-new", QStyle::SP_FileDialogNewFolder), QStringLiteral("&Add Folder to Tree…"), this, &MainWindow::addRoot);
    file->addAction(QStringLiteral("Re&move Folder from Tree"), this, &MainWindow::removeRoot);
    file->addSeparator();
    file->addAction(m_restartAsRootAction);
    file->addSeparator();
    file->addAction(QStringLiteral("&Quit"), QKeySequence::Quit, this, &QWidget::close);

    QMenu *edit = menuBar()->addMenu(QStringLiteral("&Edit"));
    edit->addAction(Lcp::themedIcon("edit-undo", QStyle::SP_ArrowBack), QStringLiteral("&Undo"), QKeySequence::Undo, m_editor, &QPlainTextEdit::undo);
    edit->addAction(Lcp::themedIcon("edit-redo", QStyle::SP_ArrowForward), QStringLiteral("&Redo"), QKeySequence::Redo, m_editor, &QPlainTextEdit::redo);
    edit->addSeparator();
    edit->addAction(Lcp::themedIcon("edit-cut", QStyle::SP_FileIcon), QStringLiteral("Cu&t"), QKeySequence::Cut, m_editor, &QPlainTextEdit::cut);
    edit->addAction(Lcp::themedIcon("edit-copy", QStyle::SP_FileIcon), QStringLiteral("&Copy"), QKeySequence::Copy, m_editor, &QPlainTextEdit::copy);
    edit->addAction(Lcp::themedIcon("edit-paste", QStyle::SP_FileIcon), QStringLiteral("&Paste"), QKeySequence::Paste, m_editor, &QPlainTextEdit::paste);
    edit->addAction(QStringLiteral("Select &All"), QKeySequence::SelectAll, m_editor, &QPlainTextEdit::selectAll);
    edit->addSeparator();
    edit->addAction(Lcp::themedIcon("edit-find", QStyle::SP_FileDialogContentsView), QStringLiteral("&Find…"), QKeySequence::Find, m_findBar, &FindBar::showFind);
    edit->addAction(QStringLiteral("Find &Next"), QKeySequence(Qt::Key_F3), this, [this] { m_findBar->findNext(false); });
    edit->addAction(QStringLiteral("Find Pre&vious"), QKeySequence(Qt::SHIFT | Qt::Key_F3), this, [this] { m_findBar->findNext(true); });
    edit->addAction(Lcp::themedIcon("edit-find-replace", QStyle::SP_FileDialogContentsView), QStringLiteral("R&eplace…"),
                    QKeySequence(Qt::CTRL | Qt::Key_H), m_findBar, &FindBar::showReplace);
    edit->addAction(Lcp::themedIcon("edit-find", QStyle::SP_FileDialogContentsView), QStringLiteral("Find in All F&iles…"),
                    QKeySequence(Qt::CTRL | Qt::SHIFT | Qt::Key_F), this, &MainWindow::findInFiles);
    edit->addSeparator();
    edit->addAction(QStringLiteral("&Go to Line…"), QKeySequence(Qt::CTRL | Qt::Key_G), this, [this] {
        bool ok = false;
        const int line = QInputDialog::getInt(this, QStringLiteral("Go to Line"),
                                              QStringLiteral("Line (1 – %1):").arg(m_editor->blockCount()),
                                              m_editor->textCursor().blockNumber() + 1, 1, m_editor->blockCount(), 1, &ok);
        if (ok)
            m_editor->goToLine(line);
    });
    edit->addAction(QStringLiteral("Toggle &Comment"), QKeySequence(Qt::CTRL | Qt::Key_Slash), m_editor, &CodeEditor::toggleComment);
    edit->addAction(QStringLiteral("Copy &Path"), QKeySequence(Qt::CTRL | Qt::SHIFT | Qt::Key_C), this, [this] {
        if (!m_path.isEmpty()) {
            QApplication::clipboard()->setText(m_path);
            statusBar()->showMessage(QStringLiteral("Copied %1").arg(m_path), 3000);
        }
    });

    QMenu *view = menuBar()->addMenu(QStringLiteral("&View"));
    view->addAction(m_wrapAction);
    view->addAction(m_whitespaceAction);
    view->addSeparator();
    // Which files the tree shows: how sure "configuration" has to be.
    auto *modeGroup = new QActionGroup(this);
    QAction *sure = view->addAction(QStringLiteral("Configuration Files (&Package Lists)"));
    sure->setToolTip(QStringLiteral("What the package manager declares as configuration, files in /etc no package owns, "
                                    "~/.config, and names that leave no doubt"));
    QAction *broad = view->addAction(QStringLiteral("All &Likely Configuration Files (Broad Search)"));
    broad->setToolTip(QStringLiteral("Every text file in /etc and ~/.config, and everything whose name suggests "
                                     "configuration — finds more, including some that are not"));
    for (QAction *a : {sure, broad}) {
        a->setCheckable(true);
        modeGroup->addAction(a);
    }
    m_mode = QSettings().value(QStringLiteral("view/mode")).toString() == QLatin1String("broad") ? ConfigScan::Mode::Broad
                                                                                               : ConfigScan::Mode::Packages;
    (m_mode == ConfigScan::Mode::Broad ? broad : sure)->setChecked(true);
    connect(modeGroup, &QActionGroup::triggered, this, [this, broad](QAction *a) {
        m_mode = a == broad ? ConfigScan::Mode::Broad : ConfigScan::Mode::Packages;
        QSettings().setValue(QStringLiteral("view/mode"), a == broad ? QStringLiteral("broad") : QStringLiteral("packages"));
        rescan();
    });
    m_changedOnlyAction = view->addAction(QStringLiteral("Only &Customized System Files"));
    m_changedOnlyAction->setCheckable(true);
    m_changedOnlyAction->setShortcut(QKeySequence(Qt::CTRL | Qt::Key_M));
    m_changedOnlyAction->setToolTip(QStringLiteral("Package configuration changed since it was installed, and files in /etc "
                                                   "no package owns: what was customized on this machine (home folders "
                                                   "have no package to compare with)"));
    m_changedOnlyAction->setChecked(QSettings().value(QStringLiteral("view/changedOnly"), false).toBool());
    connect(m_changedOnlyAction, &QAction::toggled, this, [this](bool on) {
        QSettings().setValue(QStringLiteral("view/changedOnly"), on);
        applyFilter(m_filter->text());
    });
    QMenu *tabs = view->addMenu(QStringLiteral("&Tab Width"));
    auto *tabGroup = new QActionGroup(this);
    for (int w : {2, 4, 8}) {
        QAction *a = tabs->addAction(QStringLiteral("%1 spaces").arg(w), this, [this, w] { m_editor->setTabWidth(w); });
        a->setCheckable(true);
        a->setChecked(w == 8);
        tabGroup->addAction(a);
    }
    m_syntaxMenu = view->addMenu(QStringLiteral("&Syntax"));
    m_syntaxGroup = new QActionGroup(this);
    for (Highlighter::Mode mode : Highlighter::modes()) {
        QAction *a = m_syntaxMenu->addAction(Highlighter::modeName(mode), this, [this, mode] {
            m_highlighter->setMode(mode);
            m_editor->setLineComment(Highlighter::lineComment(mode));
            m_modeLabel->setText(Highlighter::modeName(mode));
        });
        a->setCheckable(true);
        a->setData(int(mode));
        m_syntaxGroup->addAction(a);
    }
    view->addSeparator();
    view->addAction(Lcp::themedIcon("zoom-in", QStyle::SP_ArrowUp), QStringLiteral("Zoom &In"), QKeySequence::ZoomIn, this, [this] { m_editor->zoom(1); });
    view->addAction(Lcp::themedIcon("zoom-out", QStyle::SP_ArrowDown), QStringLiteral("Zoom &Out"), QKeySequence::ZoomOut, this, [this] { m_editor->zoom(-1); });
    view->addAction(Lcp::themedIcon("zoom-original", QStyle::SP_ArrowRight), QStringLiteral("&Reset Zoom"), QKeySequence(Qt::CTRL | Qt::Key_0), m_editor, &CodeEditor::resetZoom);
    view->addSeparator();
    view->addAction(m_resultsDock->toggleViewAction());
    view->addAction(Lcp::themedIcon("view-refresh", QStyle::SP_BrowserReload), QStringLiteral("Re&fresh Tree"), QKeySequence::Refresh, this, &MainWindow::rescan);

    m_favoritesMenu = menuBar()->addMenu(QStringLiteral("F&avorites"));
    rebuildFavorites();

    Lcp::addHelpMenu(this, QStringLiteral("ConfigEdit"), [this] { showAbout(); });
}

void MainWindow::rebuildFavorites()
{
    m_favoritesMenu->clear();
    m_favoritesMenu->addAction(Lcp::themedIcon("bookmark-new", QStyle::SP_DialogYesButton), QStringLiteral("&Add to Favorites"),
                               QKeySequence(Qt::CTRL | Qt::Key_D), this, [this] {
                                   if (m_path.isEmpty())
                                       return;
                                   QStringList f = QSettings().value(QStringLiteral("favorites")).toStringList();
                                   if (!f.contains(m_path))
                                       f << m_path;
                                   QSettings().setValue(QStringLiteral("favorites"), f);
                                   rebuildFavorites();
                               });
    QMenu *remove = m_favoritesMenu->addMenu(QStringLiteral("&Remove Favorite"));
    m_favoritesMenu->addSeparator();
    const QStringList favs = QSettings().value(QStringLiteral("favorites")).toStringList();
    remove->setEnabled(!favs.isEmpty());
    for (const QString &f : favs) {
        m_favoritesMenu->addAction(fileIcon(f), f, this, [this, f] { openPath(f); });
        remove->addAction(f, this, [this, f] {
            QStringList list = QSettings().value(QStringLiteral("favorites")).toStringList();
            list.removeAll(f);
            QSettings().setValue(QStringLiteral("favorites"), list);
            rebuildFavorites();
        });
    }
    if (favs.isEmpty())
        m_favoritesMenu->addAction(QStringLiteral("(none yet — Ctrl+D adds the open file)"))->setEnabled(false);
}

// ---------------------------------------------------------------- the tree

QList<ConfigScan::Root> MainWindow::roots() const
{
    QList<ConfigScan::Root> list = ConfigScan::defaultRoots(m_mode);
    for (const QString &p : QSettings().value(QStringLiteral("roots")).toStringList())
        list << ConfigScan::Root::make(p, p, true, false);
    return list;
}

void MainWindow::rescan()
{
    if (m_scanner->isRunning())
        return;
    statusBar()->showMessage(QStringLiteral("Looking for configuration files…"));
    m_cancelScan = false;
    const QList<ConfigScan::Root> list = roots();
    std::atomic_bool *cancel = &m_cancelScan;
    const ConfigScan::Mode mode = m_mode;
    m_scanner->setFuture(QtConcurrent::run([list, cancel, mode] {
        ScanOutput out;
        out.db = PackageDb::load();
        for (const ConfigScan::Root &r : list)
            out.results << ConfigScan::scan(r, mode, &out.db, cancel);
        return out;
    }));
}

void MainWindow::onScanned()
{
    const ScanOutput output = m_scanner->result();
    m_scan = output.results;
    m_db = output.db;
    // What was open and expanded comes back after the rebuild.
    QStringList expanded;
    for (QTreeWidgetItemIterator it(m_tree); *it; ++it)
        if ((*it)->isExpanded())
            expanded << (*it)->data(0, PathRole).toString();
    const bool first = m_tree->topLevelItemCount() == 0;

    m_ignoreTree = true;
    m_tree->clear();
    m_allFiles.clear();
    auto *computer = new QTreeWidgetItem(m_tree, {QStringLiteral("Computer")});
    computer->setIcon(0, Lcp::themedIcon("computer", QStyle::SP_ComputerIcon));
    computer->setData(0, KindRole, ComputerKind);
    const QIcon folder = Lcp::themedIcon("folder", QStyle::SP_DirIcon);
    int total = 0;
    QHash<QString, QTreeWidgetItem *> groups;
    QFont italic = m_tree->font();
    italic.setItalic(true);
    for (const ConfigScan::Result &res : std::as_const(m_scan)) {
        if (res.root.optional && res.files.isEmpty())
            continue; // nothing there: not shown, like any empty folder
        QTreeWidgetItem *parentNode = computer;
        if (!res.root.group.isEmpty()) {
            QTreeWidgetItem *&g = groups[res.root.group];
            if (!g) {
                g = new QTreeWidgetItem(computer, {res.root.group});
                g->setIcon(0, res.root.group == QLatin1String("Users") ? Lcp::themedIcon("system-users", QStyle::SP_DirHomeIcon)
                                                                         : Lcp::themedIcon("computer", QStyle::SP_ComputerIcon));
                g->setData(0, KindRole, RootKind);
            }
            parentNode = g;
        }
        auto *root = new QTreeWidgetItem(parentNode, {res.root.label});
        root->setData(0, PathRole, res.root.path);
        root->setData(0, KindRole, RootKind);
        root->setIcon(0, res.root.readOnly                     ? Lcp::themedIcon("package-x-generic", QStyle::SP_DriveCDIcon)
                         : res.root.path == QLatin1String("/etc") ? Lcp::themedIcon("folder-root", QStyle::SP_DirIcon)
                         : res.root.hiddenOnly                    ? Lcp::themedIcon("user-home", QStyle::SP_DirHomeIcon)
                                                                  : folder);
        root->setToolTip(0, QStringLiteral("%1 configuration files%2").arg(res.files.size())
                                .arg(res.truncated ? QStringLiteral(" (stopped early: too many entries)") : QString()));
        QHash<QString, QTreeWidgetItem *> dirs;
        const QString base = res.root.path.endsWith(u'/') ? res.root.path : res.root.path + u'/';
        dirs.insert(QString(), root);
        for (const ConfigScan::Entry &e : res.files) {
            const QString rel = e.path.mid(base.size());
            const QStringList parts = rel.split(u'/', Qt::SkipEmptyParts);
            if (parts.isEmpty())
                continue;
            QString key;
            QTreeWidgetItem *parent = root;
            for (int i = 0; i < parts.size() - 1; ++i) {
                key += (key.isEmpty() ? QString() : QStringLiteral("/")) + parts.at(i);
                QTreeWidgetItem *&d = dirs[key];
                if (!d) {
                    d = new QTreeWidgetItem(parent, {parts.at(i)});
                    d->setData(0, PathRole, base + key);
                    d->setData(0, KindRole, DirKind);
                    d->setIcon(0, folder);
                }
                parent = d;
            }
            auto *item = new QTreeWidgetItem(parent, {parts.last()});
            item->setData(0, PathRole, e.path);
            item->setData(0, KindRole, e.dir ? DirKind : FileKind);
            item->setData(0, ReadableRole, e.readable);
            if (!e.readable) {
                item->setIcon(0, lockedIcon());
                item->setToolTip(0, e.dir ? QStringLiteral("A folder only its owner can open (owner: %1) — restart as root to look inside")
                                                .arg(ownerOf(e.path))
                                          : QStringLiteral("Readable only by %1 — restart as root").arg(ownerOf(e.path)));
                item->setForeground(0, m_tree->palette().brush(QPalette::Disabled, QPalette::Text));
            } else {
                item->setIcon(0, fileIcon(e.path));
                m_allFiles << e.path;
                QStringList tips;
                if (QFileInfo(e.path).isSymLink())
                    tips << QStringLiteral("→ %1").arg(QFileInfo(e.path).symLinkTarget());
                if (!e.related.isEmpty() && res.root.readOnly) {
                    // A package default someone has customized or switched on.
                    QStringList copies, links;
                    for (const QString &r : e.related.split(QStringLiteral(", ")))
                        (QFileInfo(r).isSymLink() ? links : copies) << r;
                    if (!copies.isEmpty()) {
                        tips << QStringLiteral("Customized in %1 — that file is what counts").arg(copies.join(QStringLiteral(", ")));
                        item->setFont(0, italic);
                    }
                    if (!links.isEmpty())
                        tips << QStringLiteral("Switched on by the link %1").arg(links.join(QStringLiteral(", ")));
                } else if (!e.related.isEmpty()) {
                    tips << (QFileInfo(e.path).isSymLink() ? QStringLiteral("Switches on the package default %1")
                                                           : QStringLiteral("Customizes the package default %1"))
                                .arg(e.related);
                }
                if (res.root.readOnly)
                    tips << QStringLiteral("A package's own file: read-only, an update replaces it");
                // What the package manager says: changed and home-made files stand out.
                item->setData(0, StateRole, int(e.state));
                const QString said = PackageDb::describe(e.state, e.package, false, PackageDb::isGenerated(m_db, e.path));
                if (!said.isEmpty())
                    tips << said;
                if (e.state == PackageDb::State::Changed || e.state == PackageDb::State::Local) {
                    QFont bold = item->font(0);
                    bold.setBold(true);
                    item->setFont(0, bold);
                } else if (e.state == PackageDb::State::PackageFile) {
                    item->setForeground(0, m_tree->palette().brush(QPalette::Disabled, QPalette::Text));
                }
                item->setToolTip(0, tips.join(u'\n'));
            }
            ++total;
        }
        sortTree(root);
    }
    computer->setExpanded(true);
    for (QTreeWidgetItemIterator it(m_tree); *it; ++it)
        if (expanded.contains((*it)->data(0, PathRole).toString()))
            (*it)->setExpanded(true);
    m_ignoreTree = false;

    if (!m_path.isEmpty()) {
        if (QTreeWidgetItem *i = itemForPath(m_path)) {
            m_ignoreTree = true;
            m_tree->setCurrentItem(i);
            m_tree->scrollToItem(i);
            m_ignoreTree = false;
        }
    } else if (first) {
        // Like regedit: the hives under Computer, Current User opened one level.
        if (computer->childCount())
            computer->child(0)->setExpanded(true);
        const QString last = QSettings().value(QStringLiteral("window/lastFile")).toString();
        if (!last.isEmpty() && QFileInfo::exists(last))
            openPath(last);
    }
    if (!m_filter->text().isEmpty() || m_changedOnlyAction->isChecked())
        applyFilter(m_filter->text());
    updateBanner(); // the package database is here now
    statusBar()->showMessage(QStringLiteral("%1 configuration files — %2").arg(total).arg(
                                 m_mode == ConfigScan::Mode::Broad ? QStringLiteral("broad search")
                                 : m_db.available()                 ? QStringLiteral("package lists (%1) and sure rules").arg(m_db.name())
                                                                    : QStringLiteral("sure rules (no package database found)")),
                             6000);
}

QTreeWidgetItem *MainWindow::itemForPath(const QString &path) const
{
    for (QTreeWidgetItemIterator it(m_tree); *it; ++it)
        if ((*it)->data(0, PathRole).toString() == path && (*it)->data(0, KindRole).toInt() != ComputerKind)
            return *it;
    return nullptr;
}

void MainWindow::applyFilter(const QString &text)
{
    const QString needle = text.trimmed();
    const bool changedOnly = m_changedOnlyAction && m_changedOnlyAction->isChecked();
    const bool filtering = !needle.isEmpty() || changedOnly;
    // A file shows when its name (or a folder's above it) matches and, with
    // "only changed", the package manager calls it changed or home-made; a
    // folder shows when something under it does.
    std::function<bool(QTreeWidgetItem *, bool)> visit = [&](QTreeWidgetItem *item, bool parentMatches) {
        const int kind = item->data(0, KindRole).toInt();
        const bool nameMatch = !needle.isEmpty() && item->text(0).contains(needle, Qt::CaseInsensitive);
        if (kind == FileKind || (kind == DirKind && item->childCount() == 0)) {
            const auto state = PackageDb::State(item->data(0, StateRole).toInt());
            const bool ok = (needle.isEmpty() || parentMatches || nameMatch)
                            && (!changedOnly || state == PackageDb::State::Changed || state == PackageDb::State::Local);
            item->setHidden(!ok);
            return ok;
        }
        bool any = false;
        for (int i = 0; i < item->childCount(); ++i)
            any |= visit(item->child(i), parentMatches || (nameMatch && kind == DirKind));
        item->setHidden(!(any || kind <= RootKind || !filtering));
        if (filtering && any)
            item->setExpanded(true);
        return any;
    };
    for (int i = 0; i < m_tree->topLevelItemCount(); ++i)
        visit(m_tree->topLevelItem(i), false);
}

void MainWindow::onTreeCurrentChanged(QTreeWidgetItem *current, QTreeWidgetItem *previous)
{
    if (m_ignoreTree || !current)
        return;
    const QString path = current->data(0, PathRole).toString();
    const int kind = current->data(0, KindRole).toInt();
    if (kind != FileKind) {
        if (!path.isEmpty() && m_path.isEmpty())
            m_address->setText(path);
        return;
    }
    if (path == m_path)
        return;
    if (!maybeSave()) {
        m_ignoreTree = true;
        m_tree->setCurrentItem(previous);
        m_ignoreTree = false;
        return;
    }
    loadFile(path);
}

QString MainWindow::currentFolder() const
{
    if (QTreeWidgetItem *i = m_tree->currentItem()) {
        const QString p = i->data(0, PathRole).toString();
        if (!p.isEmpty())
            return i->data(0, KindRole).toInt() == FileKind ? QFileInfo(p).absolutePath() : p;
    }
    return m_path.isEmpty() ? QStringLiteral("/etc") : QFileInfo(m_path).absolutePath();
}

void MainWindow::addRoot()
{
    const QString dir = QFileDialog::getExistingDirectory(this, QStringLiteral("Add Folder to Tree"), QStringLiteral("/"),
                                                          QFileDialog::ShowDirsOnly | QFileDialog::DontUseNativeDialog);
    if (dir.isEmpty())
        return;
    QStringList list = QSettings().value(QStringLiteral("roots")).toStringList();
    if (!list.contains(dir))
        list << dir;
    QSettings().setValue(QStringLiteral("roots"), list);
    rescan();
}

void MainWindow::removeRoot()
{
    QStringList list = QSettings().value(QStringLiteral("roots")).toStringList();
    if (list.isEmpty()) {
        statusBar()->showMessage(QStringLiteral("No added folders; /etc and the home folder are always there."), 4000);
        return;
    }
    QString pick;
    if (QTreeWidgetItem *i = m_tree->currentItem())
        if (i->data(0, KindRole).toInt() == RootKind && list.contains(i->data(0, PathRole).toString()))
            pick = i->data(0, PathRole).toString();
    if (pick.isEmpty()) {
        bool ok = false;
        pick = QInputDialog::getItem(this, QStringLiteral("Remove Folder from Tree"), QStringLiteral("Folder:"), list, 0, false, &ok);
        if (!ok)
            return;
    }
    list.removeAll(pick);
    QSettings().setValue(QStringLiteral("roots"), list);
    rescan();
}

// ---------------------------------------------------------------- files

void MainWindow::openPath(const QString &input, int line, const QString &restoreText, bool restore)
{
    QString path = input;
    if (path.startsWith(QLatin1String("~/")) || path == QLatin1String("~"))
        path = ConfigScan::desktopHome() + path.mid(1);
    if (path.startsWith(QLatin1String("Computer\\")))
        path = path.mid(9);
    const QFileInfo fi(path);
    if (!fi.exists()) {
        statusBar()->showMessage(QStringLiteral("%1 does not exist").arg(path), 5000);
        return;
    }
    if (fi.isDir()) {
        if (QTreeWidgetItem *i = itemForPath(fi.absoluteFilePath())) {
            m_tree->setCurrentItem(i);
            i->setExpanded(true);
            m_tree->scrollToItem(i);
        } else {
            statusBar()->showMessage(QStringLiteral("No configuration files in %1 are in the tree — File → Add Folder to Tree adds it.").arg(path), 6000);
        }
        return;
    }
    if (path != m_path && !maybeSave())
        return;
    if (path != m_path || restore)
        if (!loadFile(fi.absoluteFilePath()))
            return;
    if (restore) {
        // Unsaved edits handed over by the instance that restarted as root.
        QTextCursor c(m_editor->document());
        c.select(QTextCursor::Document);
        c.insertText(restoreText);
        m_editor->document()->setModified(true);
    }
    if (line > 0)
        m_editor->goToLine(line);
}

bool MainWindow::loadFile(const QString &path)
{
    const ConfigFile::Loaded l = ConfigFile::load(path);
    if (!l.ok) {
        QMessageBox::warning(this, QStringLiteral("ConfigEdit"), QStringLiteral("%1 cannot be opened:\n\n%2%3")
                                                                     .arg(path, l.error,
                                                                          RootRestart::possible() && !l.binary
                                                                              ? QStringLiteral("\n\nFile → Restart as root opens it with full access.")
                                                                              : QString()));
        return false;
    }
    if (!m_watcher->files().isEmpty())
        m_watcher->removePaths(m_watcher->files());
    m_path = path;
    m_loaded = l;
    m_watcher->addPath(l.target.isEmpty() ? path : l.target);

    const Highlighter::Mode mode = Highlighter::detect(path, l.text);
    m_highlighter->setMode(mode);
    m_editor->setLineComment(Highlighter::lineComment(mode));
    m_editor->setPlainText(l.text);
    m_vendor = ConfigScan::isVendorDefault(l.target.isEmpty() ? path : l.target);
    m_editor->setReadOnly(!l.writable || m_vendor);
    m_editor->document()->setModified(false);
    for (QAction *a : m_syntaxGroup->actions())
        a->setChecked(a->data().toInt() == int(mode));
    m_modeLabel->setText(Highlighter::modeName(mode));
    m_formatLabel->setText(QStringLiteral("%1%2  %3").arg(l.utf8 ? QStringLiteral("UTF-8") : QStringLiteral("Latin-1"),
                                                         l.bom ? QStringLiteral(" BOM") : QString(),
                                                         l.crlf ? QStringLiteral("CRLF") : QStringLiteral("LF")));
    m_address->setText(path);
    m_findBar->refresh();

    if (QTreeWidgetItem *i = itemForPath(path)) {
        m_ignoreTree = true;
        m_tree->setCurrentItem(i);
        m_tree->scrollToItem(i);
        m_ignoreTree = false;
    }
    updateTitle();
    updateBanner();
    updateCursorStatus();
    return true;
}

bool MainWindow::maybeSave()
{
    if (m_path.isEmpty() || !m_editor->document()->isModified())
        return true;
    const auto answer = QMessageBox::warning(this, QStringLiteral("ConfigEdit"),
                                             QStringLiteral("%1 has unsaved changes.").arg(m_path),
                                             QMessageBox::Save | QMessageBox::Discard | QMessageBox::Cancel, QMessageBox::Save);
    if (answer == QMessageBox::Cancel)
        return false;
    if (answer == QMessageBox::Save)
        return save();
    m_editor->document()->setModified(false);
    return true;
}

bool MainWindow::save()
{
    if (m_path.isEmpty())
        return true;
    if (m_vendor) {
        const QString target = ConfigScan::customizeTarget(m_loaded.target.isEmpty() ? m_path : m_loaded.target);
        QMessageBox::information(this, QStringLiteral("ConfigEdit"),
                                 QStringLiteral("%1 is a package's own file: the next update of the package replaces it, "
                                                "and your change would be gone.\n\n%2")
                                     .arg(m_path, target.isEmpty() ? QStringLiteral("It has no place for an override.")
                                                                   : QStringLiteral("Use \"Customize\" (in the bar above the text): it "
                                                                                    "copies the file to %1, which overrides it.").arg(target)));
        return false;
    }
    if (m_editor->isReadOnly()) {
        QMessageBox::information(this, QStringLiteral("ConfigEdit"),
                                 QStringLiteral("%1 belongs to %2 and cannot be changed by this user.\n\nRestart as root (File menu) "
                                                "keeps your changes and lets you save them.")
                                     .arg(m_path, ownerOf(m_path)));
        return false;
    }
    const QString text = m_editor->toPlainText();
    const ConfigFile::Check check = ConfigFile::validate(m_path, text);
    if (check.verdict == ConfigFile::Check::Verdict::Refuse) {
        QMessageBox::critical(this, QStringLiteral("Not saved"),
                              QStringLiteral("%1 says this would not work:\n\n%2\n\nA broken %3 can lock everyone out of "
                                             "administrator rights, so it is not saved. Fix the error and save again.")
                                  .arg(check.what, check.message, QFileInfo(m_path).fileName()));
        return false;
    }
    if (check.verdict == ConfigFile::Check::Verdict::Warn
        && QMessageBox::warning(this, QStringLiteral("Check before saving"),
                                QStringLiteral("%1 found a problem:\n\n%2\n\nSave anyway?").arg(check.what, check.message),
                                QMessageBox::Save | QMessageBox::Cancel, QMessageBox::Cancel)
               != QMessageBox::Save)
        return false;

    const QString watched = m_loaded.target.isEmpty() ? m_path : m_loaded.target;
    m_watcher->removePath(watched);
    QString error;
    const bool ok = ConfigFile::save(m_path, text, m_loaded, &error);
    m_watcher->addPath(watched);
    if (!ok) {
        QMessageBox::critical(this, QStringLiteral("Not saved"), QStringLiteral("%1 could not be saved:\n\n%2").arg(m_path, error));
        return false;
    }
    m_loaded.modified = QFileInfo(watched).lastModified();
    m_editor->document()->setModified(false);
    offerReload(m_path);
    statusBar()->showMessage(QStringLiteral("Saved %1%2").arg(m_path, check.what.isEmpty() || check.verdict != ConfigFile::Check::Verdict::Fine
                                                                         ? QString()
                                                                         : QStringLiteral(" (%1: OK)").arg(check.what)),
                             5000);
    return true;
}

void MainWindow::revert()
{
    if (m_path.isEmpty())
        return;
    if (m_editor->document()->isModified()
        && QMessageBox::question(this, QStringLiteral("Revert"), QStringLiteral("Throw away the changes to %1?").arg(m_path))
               != QMessageBox::Yes)
        return;
    const int line = m_editor->textCursor().blockNumber() + 1;
    m_editor->document()->setModified(false);
    const QString path = m_path;
    m_path.clear();
    if (loadFile(path))
        m_editor->goToLine(line);
}

void MainWindow::onFileChangedOnDisk(const QString &path)
{
    const QString watched = m_loaded.target.isEmpty() ? m_path : m_loaded.target;
    if (path != watched)
        return;
    // Replaced files drop out of the watch: take it up again.
    QTimer::singleShot(200, this, [this, watched] {
        if (!m_watcher->files().contains(watched) && QFileInfo::exists(watched))
            m_watcher->addPath(watched);
        const ConfigFile::Loaded now = ConfigFile::load(m_path);
        if (!now.ok || now.text == m_editor->toPlainText())
            return;
        if (!m_editor->document()->isModified()) {
            const int line = m_editor->textCursor().blockNumber() + 1;
            const int scroll = m_editor->verticalScrollBar()->value();
            const QString p = m_path;
            m_path.clear();
            loadFile(p);
            m_editor->goToLine(line);
            m_editor->verticalScrollBar()->setValue(scroll);
            statusBar()->showMessage(QStringLiteral("%1 was changed by another program and reloaded").arg(p), 6000);
        } else if (QMessageBox::question(this, QStringLiteral("Changed on disk"),
                                         QStringLiteral("%1 was changed by another program, and you have unsaved changes.\n\n"
                                                        "Load the version on disk (your changes are lost)?").arg(m_path))
                   == QMessageBox::Yes) {
            m_editor->document()->setModified(false);
            const QString p = m_path;
            m_path.clear();
            loadFile(p);
        }
    });
}

void MainWindow::newFile()
{
    const QString folder = currentFolder();
    bool ok = false;
    const QString name = QInputDialog::getText(this, QStringLiteral("New File"),
                                               QStringLiteral("A new file in %1:\n(for a drop-in folder like sysctl.d, the name usually ends in .conf)")
                                                   .arg(folder),
                                               QLineEdit::Normal, QStringLiteral("99-local.conf"), &ok)
                             .trimmed();
    if (!ok || name.isEmpty())
        return;
    if (name.contains(u'/')) {
        QMessageBox::warning(this, QStringLiteral("New File"), QStringLiteral("Give a name, not a path."));
        return;
    }
    if (!maybeSave())
        return;
    const QString path = folder + u'/' + name;
    QString error;
    if (!ConfigFile::create(path, &error) && !QFileInfo::exists(path)) {
        QMessageBox::warning(this, QStringLiteral("New File"),
                             QStringLiteral("%1 could not be created:\n\n%2%3").arg(path, error,
                                                                                    RootRestart::possible()
                                                                                        ? QStringLiteral("\n\nSystem folders need root: File → Restart as root.")
                                                                                        : QString()));
        return;
    }
    if (!error.isEmpty())
        statusBar()->showMessage(error, 6000);
    m_path.clear();
    loadFile(path);
    rescan();
}

void MainWindow::findInFiles()
{
    QDialog dialog(this);
    dialog.setWindowTitle(QStringLiteral("Find in All Files"));
    auto *text = new QLineEdit(m_editor->textCursor().selectedText(), &dialog);
    auto *caseBox = new QCheckBox(QStringLiteral("Match case"), &dialog);
    auto *regexBox = new QCheckBox(QStringLiteral("Regular expression"), &dialog);
    auto *buttons = new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Cancel, &dialog);
    connect(buttons, &QDialogButtonBox::accepted, &dialog, &QDialog::accept);
    connect(buttons, &QDialogButtonBox::rejected, &dialog, &QDialog::reject);
    auto *form = new QFormLayout(&dialog);
    form->addRow(QStringLiteral("Find:"), text);
    form->addRow(QString(), caseBox);
    form->addRow(QString(), regexBox);
    form->addRow(new QLabel(QStringLiteral("In the %1 readable files of the tree.").arg(m_allFiles.size()), &dialog));
    form->addRow(buttons);
    dialog.resize(460, dialog.sizeHint().height());
    if (dialog.exec() != QDialog::Accepted || text->text().isEmpty())
        return;
    QRegularExpression re(regexBox->isChecked() ? text->text() : QRegularExpression::escape(text->text()),
                          caseBox->isChecked() ? QRegularExpression::NoPatternOption : QRegularExpression::CaseInsensitiveOption);
    if (!re.isValid()) {
        QMessageBox::warning(this, QStringLiteral("Find in All Files"), re.errorString());
        return;
    }
    m_results->clear();
    m_results->setProperty("term", regexBox->isChecked() ? QString() : text->text());
    m_resultsDock->show();
    m_resultsDock->setWindowTitle(QStringLiteral("Find in All Files — searching…"));
    const QStringList files = m_allFiles;
    auto *watcher = new QFutureWatcher<QList<Hit>>(this);
    connect(watcher, &QFutureWatcher<QList<Hit>>::finished, this, [this, watcher, term = text->text()] {
        const QList<Hit> hits = watcher->result();
        watcher->deleteLater();
        QTreeWidgetItem *fileItem = nullptr;
        int files = 0;
        for (const Hit &h : hits) {
            if (!fileItem || fileItem->data(0, PathRole).toString() != h.path) {
                fileItem = new QTreeWidgetItem(m_results, {h.path});
                fileItem->setData(0, PathRole, h.path);
                fileItem->setIcon(0, fileIcon(h.path));
                fileItem->setExpanded(true);
                ++files;
            }
            auto *i = new QTreeWidgetItem(fileItem, {QStringLiteral("line %1").arg(h.line), h.text.trimmed().left(300)});
            i->setData(0, PathRole, h.path);
            i->setData(0, KindRole, h.line);
            fileItem->setText(1, QStringLiteral("%1 match%2").arg(fileItem->childCount()).arg(fileItem->childCount() == 1 ? "" : "es"));
        }
        m_resultsDock->setWindowTitle(QStringLiteral("Find in All Files — \"%1\": %2 matches in %3 files%4")
                                          .arg(term).arg(hits.size()).arg(files)
                                          .arg(hits.size() >= 5000 ? QStringLiteral(" (first 5000)") : QString()));
    });
    watcher->setFuture(QtConcurrent::run([files, re] {
        QList<Hit> hits;
        for (const QString &f : files) {
            QFile file(f);
            if (!file.open(QIODevice::ReadOnly))
                continue;
            int n = 0;
            while (!file.atEnd()) {
                const QString line = QString::fromUtf8(file.readLine());
                ++n;
                if (re.match(line).hasMatch()) {
                    hits << Hit{f, n, line};
                    if (hits.size() >= 5000)
                        return hits;
                }
            }
        }
        return hits;
    }));
}

// ---------------------------------------------------------------- status

void MainWindow::updateTitle()
{
    setWindowTitle(QStringLiteral("%1[*]%2 — ConfigEdit%3")
                       .arg(m_path.isEmpty() ? QStringLiteral("Configuration files") : m_path,
                            m_path.isEmpty() || !m_editor->isReadOnly() ? QString() : QStringLiteral(" (read-only)"),
                            ConfigScan::isRoot() ? QStringLiteral(" (root)") : QString()));
    setWindowModified(m_editor->document()->isModified());
    m_saveAction->setEnabled(!m_path.isEmpty() && m_editor->document()->isModified());
    m_revertAction->setEnabled(!m_path.isEmpty() && m_editor->document()->isModified());
}

void MainWindow::updateBanner()
{
    m_banner->clearButtons();
    if (m_path.isEmpty()) {
        m_banner->hide();
        m_accessLabel->clear();
        return;
    }
    const QString real = m_loaded.target.isEmpty() ? m_path : m_loaded.target;
    QStringList notes;
    bool offerRoot = !m_loaded.writable && !m_vendor;
    if (!m_loaded.target.isEmpty())
        notes << QStringLiteral("A link to <b>%1</b>%2.").arg(real.toHtmlEscaped(), m_vendor ? QString() : QStringLiteral(" — saving changes that file"));
    if (m_vendor) {
        const QString target = ConfigScan::customizeTarget(real);
        const QString dropIn = ConfigScan::unitDropIn(real);
        const QStringList custom = ConfigScan::customizationsOf(real);
        QStringList copies;
        for (const QString &c : custom)
            if (!QFileInfo(c).isSymLink())
                copies << c;
        notes << QStringLiteral("<b>Package default</b> — read-only: an update of its package replaces it.");
        if (!copies.isEmpty()) {
            notes << QStringLiteral("Customized in <b>%1</b>.").arg(copies.join(QStringLiteral(", ")).toHtmlEscaped());
            for (const QString &c : copies)
                m_banner->addButton(QStringLiteral("Open %1").arg(QFileInfo(c).fileName()), [this, c] { openPath(c); });
        } else if (target.isEmpty() && dropIn.isEmpty()) {
            notes << QStringLiteral("It has no override place of its own.");
        }
        if (!dropIn.isEmpty() && !QFileInfo::exists(dropIn))
            m_banner->addButton(QStringLiteral("Add Drop-in Override"), [this, real] { addDropIn(real); });
        if (!target.isEmpty() && !QFileInfo::exists(target))
            m_banner->addButton(target.startsWith(QLatin1String("/etc/")) ? QStringLiteral("Customize in /etc")
                                                                      : QStringLiteral("Customize for me"),
                            [this, real] { customizeCopy(real); });
    } else {
        QString package;
        const PackageDb::State state = PackageDb::stateOf(m_db, real, &package);
        const QString said = PackageDb::describe(state, package, true, PackageDb::isGenerated(m_db, real));
        if (!said.isEmpty())
            notes << said + u'.';
        const QString vendor = ConfigScan::vendorFor(m_path);
        if (!vendor.isEmpty()) {
            notes << QStringLiteral("Overrides the package default <b>%1</b>.").arg(vendor.toHtmlEscaped());
            m_banner->addButton(QStringLiteral("Open Package Default"), [this, vendor] { openPath(vendor); });
        }
        if (real == QLatin1String("/boot/grub/grub.cfg")) {
            notes << QStringLiteral("<b>Generated</b> by update-grub from /etc/default/grub and /etc/grub.d — changes here are overwritten.");
            m_banner->addButton(QStringLiteral("Open /etc/default/grub"), [this] { openPath(QStringLiteral("/etc/default/grub")); });
        } else if (real.startsWith(QLatin1String("/var/spool/cron/"))) {
            notes << QStringLiteral("A crontab: <b>crontab -e</b> or the Task Scheduler change it the way cron expects.");
        }
    }
    if (!m_loaded.writable && !m_vendor) {
        notes << QStringLiteral("<b>Read-only:</b> %1 belongs to <b>%2</b>.").arg(QFileInfo(m_path).fileName().toHtmlEscaped(), ownerOf(m_path));
        if (RootRestart::possible())
            notes << QStringLiteral("Restart as root to change it — what you typed comes along.");
    }
    m_banner->setText(notes.join(u' '));
    m_banner->setRootButtonVisible(offerRoot);
    m_banner->setVisible(!notes.isEmpty());
    m_accessLabel->setText(m_vendor ? QStringLiteral("package default") : m_loaded.writable ? QStringLiteral("writable") : QStringLiteral("read-only"));
}

void MainWindow::createAndOpen(const QString &path, const QString &text, const QString &what)
{
    if (QFileInfo::exists(path)) {
        openPath(path);
        return;
    }
    const QString dir = QFileInfo(path).absolutePath();
    const bool mine = path.startsWith(ConfigScan::desktopHome() + u'/');
    if (!QDir().mkpath(dir) || ::access(QFile::encodeName(dir).constData(), W_OK) != 0) {
        if (RootRestart::possible()
            && QMessageBox::question(this, what,
                                     QStringLiteral("%1 can only be created by root.\n\nRestart as root? The file opens there again, "
                                                    "and the button creates it.").arg(path))
                   == QMessageBox::Yes)
            restartAsRoot();
        else if (!RootRestart::possible())
            QMessageBox::warning(this, what, QStringLiteral("%1 could not be created.").arg(path));
        return;
    }
    QString error;
    if (!ConfigFile::create(path, &error) && !QFileInfo::exists(path)) {
        QMessageBox::warning(this, what, QStringLiteral("%1 could not be created:\n\n%2").arg(path, error));
        return;
    }
    ConfigFile::Loaded like;
    if (!ConfigFile::save(path, text, like, &error)) {
        QMessageBox::warning(this, what, QStringLiteral("%1 could not be written:\n\n%2").arg(path, error));
        return;
    }
    // As root in the user's home: theirs (create() gave the file; the folders too).
    if (mine && ConfigScan::isRoot()) {
        struct stat home;
        if (::stat(QFile::encodeName(ConfigScan::desktopHome()).constData(), &home) == 0) {
            for (QString d = dir; d.startsWith(ConfigScan::desktopHome() + u'/'); d = QFileInfo(d).absolutePath())
                if (::chown(QFile::encodeName(d).constData(), home.st_uid, home.st_gid) != 0)
                    break;
            if (::chown(QFile::encodeName(path).constData(), home.st_uid, home.st_gid) != 0)
                statusBar()->showMessage(QStringLiteral("Created, but not given to its user"), 5000);
        }
    }
    if (!maybeSave())
        return;
    m_path.clear();
    loadFile(path);
    statusBar()->showMessage(QStringLiteral("%1: %2 — save your changes there").arg(what, path), 8000);
    rescan();
}

void MainWindow::customizeCopy(const QString &vendorPath)
{
    const QString target = ConfigScan::customizeTarget(vendorPath);
    if (target.isEmpty())
        return;
    const ConfigFile::Loaded l = ConfigFile::load(vendorPath);
    if (!l.ok) {
        QMessageBox::warning(this, QStringLiteral("Customize"), l.error);
        return;
    }
    if (target.startsWith(QLatin1String("/etc/systemd/"))
        && QMessageBox::question(this, QStringLiteral("Customize"),
                                 QStringLiteral("A full copy in %1 replaces the package's unit entirely — later package fixes to it "
                                                "no longer apply.\n\nA drop-in override changes only the settings you write into it "
                                                "and is usually the better way.\n\nMake the full copy anyway?").arg(target))
               != QMessageBox::Yes)
        return;
    createAndOpen(target, l.text, QStringLiteral("Customized copy"));
}

void MainWindow::addDropIn(const QString &vendorPath)
{
    const QString dropIn = ConfigScan::unitDropIn(vendorPath);
    if (dropIn.isEmpty())
        return;
    const ConfigFile::Loaded l = ConfigFile::load(vendorPath);
    // As systemctl edit does: the unit's own text below, commented, to copy from.
    QString text = QStringLiteral("# Drop-in override for %1\n"
                                  "# Settings here replace the unit's, and are kept when the package updates it.\n"
                                  "# Write the section header ([Service], [Unit], ...) above the settings. A list\n"
                                  "# setting such as ExecStart= is cleared with an empty line \"ExecStart=\" first.\n"
                                  "# After saving, systemd needs: systemctl daemon-reload\n\n\n\n"
                                  "# ---- %2 ----\n").arg(QFileInfo(vendorPath).fileName(), vendorPath);
    for (const QString &line : l.text.split(u'\n'))
        text += (line.isEmpty() ? QStringLiteral("#") : QStringLiteral("# ") + line) + u'\n';
    createAndOpen(dropIn, text, QStringLiteral("Drop-in override"));
    m_editor->goToLine(6);
}

void MainWindow::offerReload(const QString &path)
{
    // What reads the file again only when told to.
    QStringList cmd;
    QString what;
    if (path.startsWith(QLatin1String("/etc/systemd/system")) || path.startsWith(QLatin1String("/etc/systemd/user"))) {
        cmd = {QStringLiteral("systemctl"), QStringLiteral("daemon-reload")};
        what = QStringLiteral("systemd reads units again after \"systemctl daemon-reload\".");
    } else if (path.startsWith(ConfigScan::desktopHome() + QStringLiteral("/.config/systemd/user"))) {
        cmd = {QStringLiteral("systemctl"), QStringLiteral("--user"), QStringLiteral("daemon-reload")};
        what = QStringLiteral("Your systemd reads user units again after \"systemctl --user daemon-reload\".");
        if (ConfigScan::isRoot())
            cmd.clear(); // root's systemctl --user is not the user's
    } else if (path.startsWith(QLatin1String("/etc/udev/rules.d/"))) {
        cmd = {QStringLiteral("udevadm"), QStringLiteral("control"), QStringLiteral("--reload")};
        what = QStringLiteral("udev reads rules again after \"udevadm control --reload\" (devices see them when added again).");
    } else if (path.startsWith(QLatin1String("/etc/sysctl.d/")) || path == QLatin1String("/etc/sysctl.conf")) {
        cmd = {QStringLiteral("sysctl"), QStringLiteral("--system")};
        what = QStringLiteral("The kernel takes these settings with \"sysctl --system\" (or at the next boot).");
    } else if (path == QLatin1String("/etc/default/grub") || path.startsWith(QLatin1String("/etc/grub.d/"))) {
        cmd = {QStringLiteral("update-grub")};
        what = QStringLiteral("The boot menu is built from this by \"update-grub\".");
    } else {
        return;
    }
    if (cmd.isEmpty()) {
        statusBar()->showMessage(what, 8000);
        return;
    }
    if (QMessageBox::question(this, QStringLiteral("Saved"), QStringLiteral("%1\n\nRun it now?").arg(what)) != QMessageBox::Yes)
        return;
    statusBar()->showMessage(QStringLiteral("Running %1…").arg(cmd.join(u' ')));
    auto *watcher = new QFutureWatcher<QPair<int, QString>>(this);
    connect(watcher, &QFutureWatcher<QPair<int, QString>>::finished, this, [this, watcher, cmd] {
        const auto r = watcher->result();
        watcher->deleteLater();
        if (r.first == 0)
            statusBar()->showMessage(QStringLiteral("%1: done").arg(cmd.join(u' ')), 5000);
        else
            QMessageBox::warning(this, cmd.join(u' '), r.second.isEmpty() ? QStringLiteral("It failed.") : r.second);
    });
    watcher->setFuture(QtConcurrent::run([cmd] {
        QProcess p;
        p.setProcessChannelMode(QProcess::MergedChannels);
        p.start(cmd.first(), cmd.mid(1));
        p.waitForFinished(300000);
        return qMakePair(p.exitStatus() == QProcess::NormalExit ? p.exitCode() : -1, QString::fromLocal8Bit(p.readAll()).trimmed());
    }));
}

void MainWindow::updateCursorStatus()
{
    const QTextCursor c = m_editor->textCursor();
    QString text = QStringLiteral("Ln %1, Col %2").arg(c.blockNumber() + 1).arg(c.positionInBlock() + 1);
    if (c.hasSelection())
        text += QStringLiteral("  (%1 selected)").arg(c.selectionEnd() - c.selectionStart());
    m_posLabel->setText(text);
}

// ---------------------------------------------------------------- root

void MainWindow::restartAsRoot()
{
    QStringList args;
    if (!m_path.isEmpty()) {
        args << m_path << QStringLiteral("--line") << QString::number(m_editor->textCursor().blockNumber() + 1);
        if (m_editor->document()->isModified()) {
            // The edits travel in a file only this user (and root) can read.
            QString dir = QStandardPaths::writableLocation(QStandardPaths::RuntimeLocation);
            if (dir.isEmpty())
                dir = QDir::tempPath();
            QTemporaryFile tmp(dir + QStringLiteral("/configedit-XXXXXX"));
            tmp.setAutoRemove(false);
            if (tmp.open()) {
                tmp.write(m_editor->toPlainText().toUtf8());
                tmp.close();
                args << QStringLiteral("--restore") << tmp.fileName();
            }
        }
    }
    m_rootRestart->start(args);
}

void MainWindow::showAbout()
{
    QMessageBox about(this);
    about.setWindowTitle(QStringLiteral("About ConfigEdit"));
    about.setIconPixmap(QIcon(QStringLiteral(":/icons/configedit.svg")).pixmap(64, 64));
    about.setText(QStringLiteral(
        "<h3>ConfigEdit</h3>"
        "<p>The registry editor Linux never had — because Linux keeps its settings in files. The tree leads to every "
        "configuration file under /etc and in the home folder's hidden places (and folders you add), and only to "
        "them; the editor highlights, finds, replaces and saves carefully: links are followed, owner, permissions, "
        "encoding and line endings are kept, and sudoers is checked by visudo before it is written.</p>"
        "<p>Part of the LinuxControlPanel suite. <a href='https://xanasoft.com'>xanasoft.com</a></p>"));
    about.exec();
}
