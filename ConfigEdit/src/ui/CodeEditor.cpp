#include "ui/CodeEditor.h"

#include <QFontDatabase>
#include <QPainter>
#include <QTextBlock>

#include <algorithm>

namespace {

class LineNumberArea : public QWidget
{
public:
    explicit LineNumberArea(CodeEditor *editor)
        : QWidget(editor),
          m_editor(editor)
    {
    }
    QSize sizeHint() const override { return QSize(m_editor->lineNumberAreaWidth(), 0); }

protected:
    void paintEvent(QPaintEvent *event) override { m_editor->paintLineNumbers(event); }

private:
    CodeEditor *m_editor;
};

bool dark(const QPalette &p)
{
    return p.color(QPalette::Base).lightness() < 128;
}

} // namespace

CodeEditor::CodeEditor(QWidget *parent)
    : QPlainTextEdit(parent),
      m_lineNumbers(new LineNumberArea(this))
{
    QFont font = QFontDatabase::systemFont(QFontDatabase::FixedFont);
    font.setPointSize(qMax(font.pointSize(), 10));
    setFont(font);
    m_basePointSize = font.pointSize();
    setLineWrapMode(QPlainTextEdit::NoWrap);
    setTabWidth(8);
    connect(this, &QPlainTextEdit::blockCountChanged, this, &CodeEditor::updateLineNumberAreaWidth);
    connect(this, &QPlainTextEdit::updateRequest, this, &CodeEditor::updateLineNumberArea);
    connect(this, &QPlainTextEdit::cursorPositionChanged, this, &CodeEditor::updateExtraSelections);
    updateLineNumberAreaWidth();
    updateExtraSelections();
}

int CodeEditor::lineNumberAreaWidth() const
{
    int digits = 1;
    for (int max = qMax(1, blockCount()); max >= 10; max /= 10)
        ++digits;
    return 14 + fontMetrics().horizontalAdvance(u'9') * qMax(3, digits);
}

void CodeEditor::updateLineNumberAreaWidth()
{
    setViewportMargins(lineNumberAreaWidth(), 0, 0, 0);
}

void CodeEditor::updateLineNumberArea(const QRect &rect, int dy)
{
    if (dy)
        m_lineNumbers->scroll(0, dy);
    else
        m_lineNumbers->update(0, rect.y(), m_lineNumbers->width(), rect.height());
    if (rect.contains(viewport()->rect()))
        updateLineNumberAreaWidth();
}

void CodeEditor::resizeEvent(QResizeEvent *event)
{
    QPlainTextEdit::resizeEvent(event);
    const QRect cr = contentsRect();
    m_lineNumbers->setGeometry(QRect(cr.left(), cr.top(), lineNumberAreaWidth(), cr.height()));
}

void CodeEditor::paintLineNumbers(QPaintEvent *event)
{
    QPainter painter(m_lineNumbers);
    const QPalette pal = palette();
    painter.fillRect(event->rect(), dark(pal) ? pal.color(QPalette::Base).lighter(120) : QColor(0xf3, 0xf3, 0xf3));
    const int current = textCursor().blockNumber();
    QTextBlock block = firstVisibleBlock();
    int number = block.blockNumber();
    int top = qRound(blockBoundingGeometry(block).translated(contentOffset()).top());
    int bottom = top + qRound(blockBoundingRect(block).height());
    while (block.isValid() && top <= event->rect().bottom()) {
        if (block.isVisible() && bottom >= event->rect().top()) {
            QFont f = font();
            f.setBold(number == current);
            painter.setFont(f);
            painter.setPen(number == current ? pal.color(QPalette::Text) : pal.color(QPalette::Disabled, QPalette::Text));
            painter.drawText(0, top, m_lineNumbers->width() - 6, fontMetrics().height(), Qt::AlignRight, QString::number(number + 1));
        }
        block = block.next();
        top = bottom;
        bottom = top + qRound(blockBoundingRect(block).height());
        ++number;
    }
}

void CodeEditor::setSearchMarks(const QRegularExpression &re)
{
    m_marks.clear();
    if (re.isValid() && !re.pattern().isEmpty()) {
        const QString text = toPlainText();
        auto it = re.globalMatch(text);
        while (it.hasNext() && m_marks.size() < 20000) {
            const auto m = it.next();
            if (m.capturedLength() > 0)
                m_marks << qMakePair(int(m.capturedStart()), int(m.capturedLength()));
        }
    }
    updateExtraSelections();
}

int CodeEditor::currentMarkIndex() const
{
    const QTextCursor c = textCursor();
    for (int i = 0; i < m_marks.size(); ++i) {
        if (m_marks.at(i).first == c.selectionStart() && m_marks.at(i).first + m_marks.at(i).second == c.selectionEnd())
            return i + 1;
    }
    return 0;
}

void CodeEditor::updateExtraSelections()
{
    QList<QTextEdit::ExtraSelection> sel;
    const QPalette pal = palette();
    const bool isDark = dark(pal);

    QTextEdit::ExtraSelection line;
    line.format.setBackground(isDark ? QColor(255, 255, 255, 18) : QColor(0xe8, 0xf2, 0xff));
    line.format.setProperty(QTextFormat::FullWidthSelection, true);
    line.cursor = textCursor();
    line.cursor.clearSelection();
    sel << line;

    for (const auto &m : std::as_const(m_marks)) {
        QTextEdit::ExtraSelection s;
        s.format.setBackground(isDark ? QColor(0x7a, 0x62, 0x00) : QColor(0xff, 0xe8, 0x6b));
        s.cursor = QTextCursor(document());
        s.cursor.setPosition(m.first);
        s.cursor.setPosition(m.first + m.second, QTextCursor::KeepAnchor);
        sel << s;
    }

    // The bracket at (or just before) the cursor and its partner.
    const QString text = document()->toPlainText();
    const int pos = textCursor().position();
    static const QString open = QStringLiteral("([{<"), close = QStringLiteral(")]}>");
    const auto bracketAt = [&](int p) { return p >= 0 && p < text.size() && (open.contains(text.at(p)) || close.contains(text.at(p))); };
    const int at = bracketAt(pos) ? pos : bracketAt(pos - 1) ? pos - 1 : -1;
    if (at >= 0 && text.size() < 2000000) {
        const QChar c = text.at(at);
        const bool forward = open.contains(c);
        const QChar mate = forward ? close.at(open.indexOf(c)) : open.at(close.indexOf(c));
        int depth = 0;
        int match = -1;
        for (int i = at; forward ? i < text.size() : i >= 0; i += forward ? 1 : -1) {
            if (text.at(i) == c)
                ++depth;
            else if (text.at(i) == mate && --depth == 0) {
                match = i;
                break;
            }
        }
        if (match >= 0) {
            for (int p : {at, match}) {
                QTextEdit::ExtraSelection s;
                s.format.setBackground(isDark ? QColor(0x2f, 0x5f, 0x2f) : QColor(0xb4, 0xee, 0xb4));
                s.format.setFontWeight(QFont::Bold);
                s.cursor = QTextCursor(document());
                s.cursor.setPosition(p);
                s.cursor.setPosition(p + 1, QTextCursor::KeepAnchor);
                sel << s;
            }
        }
    }
    setExtraSelections(sel);
    m_lineNumbers->update();
}

void CodeEditor::toggleComment()
{
    if (m_comment.isEmpty())
        return;
    QTextCursor c = textCursor();
    QTextBlock first = document()->findBlock(c.selectionStart());
    QTextBlock last = document()->findBlock(c.hasSelection() ? c.selectionEnd() - 1 : c.selectionEnd());
    if (c.hasSelection() && c.selectionEnd() == last.position() && last != first)
        last = last.previous();
    // All commented: uncomment them; else comment all.
    bool allCommented = true;
    for (QTextBlock b = first; b.isValid(); b = b.next()) {
        const QString t = b.text().trimmed();
        if (!t.isEmpty() && !t.startsWith(m_comment))
            allCommented = false;
        if (b == last)
            break;
    }
    c.beginEditBlock();
    for (QTextBlock b = first; b.isValid(); b = b.next()) {
        const QString t = b.text();
        QTextCursor bc(b);
        if (allCommented) {
            const qsizetype i = t.indexOf(m_comment);
            if (i >= 0) {
                bc.setPosition(b.position() + int(i));
                bc.setPosition(b.position() + int(i + m_comment.size() + (t.mid(i + m_comment.size(), 1) == u' ' ? 1 : 0)),
                               QTextCursor::KeepAnchor);
                bc.removeSelectedText();
            }
        } else if (!t.trimmed().isEmpty()) {
            bc.insertText(m_comment + u' ');
        }
        if (b == last)
            break;
    }
    c.endEditBlock();
}

void CodeEditor::goToLine(int line, int column)
{
    const QTextBlock b = document()->findBlockByNumber(qBound(0, line - 1, blockCount() - 1));
    QTextCursor c(b);
    c.setPosition(b.position() + qBound(0, column, b.length() - 1));
    setTextCursor(c);
    centerCursor();
    setFocus();
}

void CodeEditor::setShowWhitespace(bool on)
{
    QTextOption opt = document()->defaultTextOption();
    QTextOption::Flags flags = opt.flags();
    flags.setFlag(QTextOption::ShowTabsAndSpaces, on);
    opt.setFlags(flags);
    document()->setDefaultTextOption(opt);
}

void CodeEditor::setTabWidth(int spaces)
{
    m_tabWidth = spaces;
    setTabStopDistance(fontMetrics().horizontalAdvance(u' ') * spaces);
}

void CodeEditor::zoom(int steps)
{
    QFont f = font();
    f.setPointSize(qBound(6, f.pointSize() + steps, 48));
    setFont(f);
    setTabWidth(m_tabWidth);
    updateLineNumberAreaWidth();
    emit zoomChanged(f.pointSize());
}

void CodeEditor::resetZoom()
{
    zoom(m_basePointSize - font().pointSize());
}

void CodeEditor::wheelEvent(QWheelEvent *event)
{
    if (event->modifiers() & Qt::ControlModifier) {
        zoom(event->angleDelta().y() > 0 ? 1 : -1);
        event->accept();
        return;
    }
    QPlainTextEdit::wheelEvent(event);
}

void CodeEditor::keyPressEvent(QKeyEvent *event)
{
    // Enter keeps the indentation of the line it breaks.
    if ((event->key() == Qt::Key_Return || event->key() == Qt::Key_Enter) && event->modifiers() == Qt::NoModifier) {
        const QString line = textCursor().block().text();
        qsizetype n = 0;
        while (n < line.size() && (line.at(n) == u' ' || line.at(n) == u'\t'))
            ++n;
        QPlainTextEdit::keyPressEvent(event);
        if (n > 0)
            textCursor().insertText(line.left(qMin(n, qsizetype(textCursor().block().previous().text().size()))));
        return;
    }
    QPlainTextEdit::keyPressEvent(event);
}
