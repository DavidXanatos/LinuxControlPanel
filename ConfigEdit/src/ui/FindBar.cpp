#include "ui/FindBar.h"

#include "ui/CodeEditor.h"

#include <QApplication>
#include <QCheckBox>
#include <QGridLayout>
#include <QHBoxLayout>
#include <QKeyEvent>
#include <QLabel>
#include <QLineEdit>
#include <QPushButton>
#include <QScrollBar>
#include <QStyle>
#include <QTextBlock>
#include <QTimer>
#include <QToolButton>

FindBar::FindBar(CodeEditor *editor, QWidget *parent)
    : QWidget(parent),
      m_editor(editor)
{
    m_find = new QLineEdit(this);
    m_find->setPlaceholderText(QStringLiteral("Find"));
    m_find->setClearButtonEnabled(true);
    m_replace = new QLineEdit(this);
    m_replace->setPlaceholderText(QStringLiteral("Replace with  (\\1 for a group with a regular expression)"));
    m_case = new QCheckBox(QStringLiteral("Match &case"), this);
    m_word = new QCheckBox(QStringLiteral("&Whole words"), this);
    m_regex = new QCheckBox(QStringLiteral("Regular e&xpression"), this);
    m_count = new QLabel(this);
    m_count->setMinimumWidth(110);

    auto *prev = new QPushButton(QIcon::fromTheme(QStringLiteral("go-up")), QStringLiteral("Previous"), this);
    auto *next = new QPushButton(QIcon::fromTheme(QStringLiteral("go-down")), QStringLiteral("Next"), this);
    auto *close = new QToolButton(this);
    close->setIcon(QIcon::fromTheme(QStringLiteral("dialog-close"), style()->standardIcon(QStyle::SP_TitleBarCloseButton)));
    close->setAutoRaise(true);
    close->setToolTip(QStringLiteral("Close (Esc)"));
    auto *replaceOneButton = new QPushButton(QStringLiteral("&Replace"), this);
    auto *replaceAllButton = new QPushButton(QStringLiteral("Replace &All"), this);

    auto *grid = new QGridLayout(this);
    grid->setContentsMargins(4, 4, 4, 4);
    grid->setHorizontalSpacing(6);
    grid->setVerticalSpacing(4);
    grid->addWidget(m_find, 0, 0);
    grid->addWidget(prev, 0, 1);
    grid->addWidget(next, 0, 2);
    grid->addWidget(m_count, 0, 3);
    grid->addWidget(m_case, 0, 4);
    grid->addWidget(m_word, 0, 5);
    grid->addWidget(m_regex, 0, 6);
    grid->addWidget(close, 0, 7);
    m_replaceRow = new QWidget(this);
    auto *rrow = new QHBoxLayout(m_replaceRow);
    rrow->setContentsMargins(0, 0, 0, 0);
    rrow->addWidget(m_replace, 1);
    rrow->addWidget(replaceOneButton);
    rrow->addWidget(replaceAllButton);
    rrow->addStretch(0);
    grid->addWidget(m_replaceRow, 1, 0, 1, 3);
    grid->setColumnStretch(0, 1);

    connect(m_find, &QLineEdit::textChanged, this, &FindBar::refresh);
    connect(m_find, &QLineEdit::returnPressed, this, [this] { findNext(QApplication::keyboardModifiers() & Qt::ShiftModifier); });
    connect(m_replace, &QLineEdit::returnPressed, this, &FindBar::replaceOne);
    for (QCheckBox *b : {m_case, m_word, m_regex})
        connect(b, &QCheckBox::toggled, this, &FindBar::refresh);
    connect(prev, &QPushButton::clicked, this, [this] { findNext(true); });
    connect(next, &QPushButton::clicked, this, [this] { findNext(false); });
    connect(close, &QToolButton::clicked, this, [this] {
        hide();
        m_editor->setSearchMarks(QRegularExpression());
        m_editor->setFocus();
    });
    connect(replaceOneButton, &QPushButton::clicked, this, &FindBar::replaceOne);
    connect(replaceAllButton, &QPushButton::clicked, this, &FindBar::replaceAll);
    // The marks follow edits, a moment after typing stops.
    auto *debounce = new QTimer(this);
    debounce->setSingleShot(true);
    debounce->setInterval(250);
    connect(debounce, &QTimer::timeout, this, &FindBar::refresh);
    connect(m_editor, &QPlainTextEdit::textChanged, debounce, [this, debounce] {
        if (isVisible())
            debounce->start();
    });
    connect(m_editor, &QPlainTextEdit::cursorPositionChanged, this, &FindBar::updateCount);
    hide();
}

QRegularExpression FindBar::expression() const
{
    const QString text = m_find->text();
    if (text.isEmpty())
        return QRegularExpression();
    QString pattern = m_regex->isChecked() ? text : QRegularExpression::escape(text);
    if (m_word->isChecked())
        pattern = QStringLiteral("\\b(?:%1)\\b").arg(pattern);
    QRegularExpression re(pattern, m_case->isChecked() ? QRegularExpression::NoPatternOption
                                                       : QRegularExpression::CaseInsensitiveOption);
    re.setPatternOptions(re.patternOptions() | QRegularExpression::MultilineOption);
    return re;
}

void FindBar::showFind()
{
    m_replaceRow->hide();
    show();
    const QString sel = m_editor->textCursor().selectedText();
    if (!sel.isEmpty() && !sel.contains(QChar::ParagraphSeparator))
        m_find->setText(sel);
    m_find->setFocus();
    m_find->selectAll();
    refresh();
}

void FindBar::showReplace()
{
    showFind();
    m_replaceRow->show();
    if (!m_find->text().isEmpty())
        m_replace->setFocus();
}

void FindBar::setSearchText(const QString &text)
{
    m_find->setText(text);
    m_replaceRow->hide();
    show();
    refresh();
}

void FindBar::refresh()
{
    const QRegularExpression re = expression();
    if (!re.isValid()) {
        m_count->setText(QStringLiteral("<span style='color:#c00'>invalid expression</span>"));
        m_editor->setSearchMarks(QRegularExpression());
        return;
    }
    m_editor->setSearchMarks(isVisible() ? re : QRegularExpression());
    updateCount();
}

void FindBar::updateCount()
{
    if (!isVisible() || m_find->text().isEmpty()) {
        m_count->clear();
        return;
    }
    const int n = m_editor->searchMarkCount();
    const int i = m_editor->currentMarkIndex();
    m_count->setText(n == 0 ? QStringLiteral("<span style='color:#c00'>no match</span>")
                     : i ? QStringLiteral("%1 of %2").arg(i).arg(n)
                         : QStringLiteral("%1 match%2").arg(n).arg(n == 1 ? QString() : QStringLiteral("es")));
}

void FindBar::findNext(bool backwards)
{
    const QRegularExpression re = expression();
    if (!re.isValid() || re.pattern().isEmpty()) {
        showFind();
        return;
    }
    const QString text = m_editor->toPlainText();
    QTextCursor c = m_editor->textCursor();
    QRegularExpressionMatch m;
    if (!backwards) {
        m = re.match(text, c.selectionEnd());
        if (!m.hasMatch() || m.capturedLength() == 0)
            m = re.match(text, 0); // wrap around
    } else {
        // The last match before the selection, else the last of all.
        QRegularExpressionMatch last, lastAll;
        auto it = re.globalMatch(text);
        while (it.hasNext()) {
            const auto x = it.next();
            if (x.capturedLength() == 0)
                continue;
            if (x.capturedStart() < c.selectionStart())
                last = x;
            lastAll = x;
        }
        m = last.hasMatch() ? last : lastAll;
    }
    if (!m.hasMatch() || m.capturedLength() == 0) {
        updateCount();
        return;
    }
    c.setPosition(int(m.capturedStart()));
    c.setPosition(int(m.capturedEnd()), QTextCursor::KeepAnchor);
    m_editor->setTextCursor(c);
    m_editor->centerCursor();
    updateCount();
}

void FindBar::replaceOne()
{
    const QRegularExpression re = expression();
    if (!re.isValid() || re.pattern().isEmpty() || m_editor->isReadOnly())
        return;
    QTextCursor c = m_editor->textCursor();
    const QString sel = c.selectedText();
    const auto m = re.match(sel);
    if (c.hasSelection() && m.hasMatch() && m.capturedStart() == 0 && m.capturedLength() == sel.size()) {
        QString replacement = m_replace->text();
        if (m_regex->isChecked()) {
            for (int g = m.lastCapturedIndex(); g >= 0; --g)
                replacement.replace(QStringLiteral("\\%1").arg(g), m.captured(g));
        }
        c.insertText(replacement);
    }
    findNext(false);
}

void FindBar::replaceAll()
{
    const QRegularExpression re = expression();
    if (!re.isValid() || re.pattern().isEmpty() || m_editor->isReadOnly())
        return;
    const QString text = m_editor->toPlainText();
    QString out;
    qsizetype last = 0;
    int n = 0;
    auto it = re.globalMatch(text);
    while (it.hasNext()) {
        const auto m = it.next();
        if (m.capturedLength() == 0)
            continue;
        QString replacement = m_replace->text();
        if (m_regex->isChecked()) {
            for (int g = m.lastCapturedIndex(); g >= 0; --g)
                replacement.replace(QStringLiteral("\\%1").arg(g), m.captured(g));
        }
        out += QStringView(text).mid(last, m.capturedStart() - last);
        out += replacement;
        last = m.capturedEnd();
        ++n;
    }
    if (n == 0)
        return;
    out += QStringView(text).mid(last);
    // One edit, one undo step; the view stays where it was.
    const int scroll = m_editor->verticalScrollBar()->value();
    const int pos = m_editor->textCursor().position();
    QTextCursor c(m_editor->document());
    c.beginEditBlock();
    c.select(QTextCursor::Document);
    c.insertText(out);
    c.endEditBlock();
    c.setPosition(qMin(pos, int(out.size())));
    m_editor->setTextCursor(c);
    m_editor->verticalScrollBar()->setValue(scroll);
    m_count->setText(QStringLiteral("%1 replaced").arg(n));
}

void FindBar::keyPressEvent(QKeyEvent *event)
{
    if (event->key() == Qt::Key_Escape) {
        hide();
        m_editor->setSearchMarks(QRegularExpression());
        m_editor->setFocus();
        return;
    }
    QWidget::keyPressEvent(event);
}
