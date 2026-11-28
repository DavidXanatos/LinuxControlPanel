#pragma once

#include <QPlainTextEdit>
#include <QRegularExpression>

//
// The text editor: line numbers, the current line marked, every match of the
// search marked, the bracket matching the one at the cursor marked, comment
// toggling, zoom, whitespace shown on request.
//
class CodeEditor : public QPlainTextEdit
{
    Q_OBJECT

public:
    explicit CodeEditor(QWidget *parent = nullptr);

    int lineNumberAreaWidth() const;
    void paintLineNumbers(QPaintEvent *event);

    /// Marks every match of \a re (an invalid/empty one clears the marks).
    void setSearchMarks(const QRegularExpression &re);
    int searchMarkCount() const { return m_marks.size(); }
    /// Which mark the cursor's selection is (1-based), 0 if none.
    int currentMarkIndex() const;

    void setLineComment(const QString &prefix) { m_comment = prefix; }
    void toggleComment();
    void goToLine(int line, int column = 0);
    void setShowWhitespace(bool on);
    void setTabWidth(int spaces);
    void zoom(int steps);
    void resetZoom();

signals:
    void zoomChanged(int pointSize);

protected:
    void resizeEvent(QResizeEvent *event) override;
    void wheelEvent(QWheelEvent *event) override;
    void keyPressEvent(QKeyEvent *event) override;

private:
    void updateLineNumberAreaWidth();
    void updateLineNumberArea(const QRect &rect, int dy);
    void updateExtraSelections();

    QWidget *m_lineNumbers = nullptr;
    QList<QPair<int, int>> m_marks; // position, length
    QString m_comment = QStringLiteral("#");
    int m_basePointSize = 0;
    int m_tabWidth = 8;
};
