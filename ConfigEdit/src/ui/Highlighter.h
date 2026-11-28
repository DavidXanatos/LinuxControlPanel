#pragma once

#include <QRegularExpression>
#include <QSyntaxHighlighter>
#include <QTextCharFormat>

//
// Highlighting for the formats configuration comes in. Each is a handful of
// rules (a pattern and a format), plus the multi-line parts (XML comments)
// carried over with the block state. The colours follow the palette: darker
// on a light theme, lighter on a dark one.
//
class Highlighter : public QSyntaxHighlighter
{
    Q_OBJECT

public:
    enum class Mode { Plain, Conf, Ini, Shell, Json, Xml, Yaml, Toml, Systemd, Desktop };

    explicit Highlighter(QTextDocument *document);

    void setMode(Mode mode);
    Mode mode() const { return m_mode; }

    /// From the name and the first lines: what a file most likely is.
    static Mode detect(const QString &path, const QString &text);
    static QString modeName(Mode mode);
    static QList<Mode> modes();
    /// What starts a line comment in \a mode ("#", ";", "" for none).
    static QString lineComment(Mode mode);

protected:
    void highlightBlock(const QString &text) override;

private:
    struct Rule
    {
        QRegularExpression pattern;
        QTextCharFormat format;
        int group = 0;
    };
    void buildRules();
    QTextCharFormat fmt(const QColor &light, const QColor &dark, bool bold = false, bool italic = false) const;

    Mode m_mode = Mode::Plain;
    QList<Rule> m_rules;
    QTextCharFormat m_comment;
};
