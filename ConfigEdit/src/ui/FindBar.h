#pragma once

#include <QRegularExpression>
#include <QWidget>

class CodeEditor;
class QCheckBox;
class QLabel;
class QLineEdit;
class QPushButton;
class QToolButton;

//
// Find and replace under the editor, as in an IDE: every match marked, "3 of
// 12", case / whole word / regular expression, Replace and Replace All (one
// undo step). Esc closes it.
//
class FindBar : public QWidget
{
    Q_OBJECT

public:
    explicit FindBar(CodeEditor *editor, QWidget *parent = nullptr);

    void showFind();
    void showReplace();
    void findNext(bool backwards = false);
    QRegularExpression expression() const;
    /// Re-marks after the text or file changed.
    void refresh();
    void setSearchText(const QString &text);

protected:
    void keyPressEvent(QKeyEvent *event) override;

private:
    void replaceOne();
    void replaceAll();
    void updateCount();

    CodeEditor *m_editor;
    QLineEdit *m_find;
    QLineEdit *m_replace;
    QCheckBox *m_case;
    QCheckBox *m_word;
    QCheckBox *m_regex;
    QLabel *m_count;
    QWidget *m_replaceRow;
};
