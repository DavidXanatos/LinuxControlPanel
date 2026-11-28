#include "ui/Highlighter.h"

#include <QApplication>
#include <QFileInfo>
#include <QPalette>

namespace {

bool darkTheme()
{
    return QApplication::palette().color(QPalette::Base).lightness() < 128;
}

} // namespace

Highlighter::Highlighter(QTextDocument *document)
    : QSyntaxHighlighter(document)
{
    buildRules();
}

QList<Highlighter::Mode> Highlighter::modes()
{
    return {Mode::Plain, Mode::Conf, Mode::Ini, Mode::Systemd, Mode::Desktop, Mode::Shell,
            Mode::Json, Mode::Xml, Mode::Yaml, Mode::Toml};
}

QString Highlighter::modeName(Mode mode)
{
    switch (mode) {
    case Mode::Plain: return QStringLiteral("Plain text");
    case Mode::Conf: return QStringLiteral("Config (key value, # comments)");
    case Mode::Ini: return QStringLiteral("INI ([sections], key=value)");
    case Mode::Systemd: return QStringLiteral("systemd unit");
    case Mode::Desktop: return QStringLiteral("Desktop entry / KDE config");
    case Mode::Shell: return QStringLiteral("Shell script");
    case Mode::Json: return QStringLiteral("JSON");
    case Mode::Xml: return QStringLiteral("XML");
    case Mode::Yaml: return QStringLiteral("YAML");
    case Mode::Toml: return QStringLiteral("TOML");
    }
    return QString();
}

QString Highlighter::lineComment(Mode mode)
{
    switch (mode) {
    case Mode::Ini: return QStringLiteral(";");
    case Mode::Json: case Mode::Xml: case Mode::Plain: return QString();
    default: return QStringLiteral("#");
    }
}

Highlighter::Mode Highlighter::detect(const QString &path, const QString &text)
{
    const QFileInfo fi(path);
    const QString name = fi.fileName();
    const QString ext = fi.suffix().toLower();
    const QString dir = fi.absolutePath();
    const QString head = text.left(4096);
    const QString first = head.section(u'\n', 0, 0);

    if (first.startsWith(QLatin1String("#!")))
        return first.contains(QLatin1String("python")) || first.contains(QLatin1String("perl")) ? Mode::Conf : Mode::Shell;
    if (ext == QLatin1String("json") || ext == QLatin1String("jsonc") || ext == QLatin1String("json5"))
        return Mode::Json;
    if (ext == QLatin1String("xml") || ext == QLatin1String("plist") || ext == QLatin1String("policy")
        || ext == QLatin1String("xbel") || head.trimmed().startsWith(QLatin1String("<?xml")))
        return Mode::Xml;
    if (ext == QLatin1String("yaml") || ext == QLatin1String("yml"))
        return Mode::Yaml;
    if (ext == QLatin1String("toml"))
        return Mode::Toml;
    static const QStringList units{QStringLiteral("service"), QStringLiteral("timer"), QStringLiteral("socket"),
                                   QStringLiteral("mount"), QStringLiteral("automount"), QStringLiteral("target"),
                                   QStringLiteral("path"), QStringLiteral("slice"), QStringLiteral("network"),
                                   QStringLiteral("netdev"), QStringLiteral("link"), QStringLiteral("swap")};
    if (units.contains(ext) || dir.contains(QLatin1String("/systemd/")))
        return Mode::Systemd;
    if (ext == QLatin1String("desktop") || ext == QLatin1String("directory") || name == QLatin1String("kdeglobals"))
        return Mode::Desktop;
    if (ext == QLatin1String("sh") || ext == QLatin1String("bash") || name == QLatin1String(".bashrc")
        || name == QLatin1String(".profile") || name == QLatin1String("profile") || name == QLatin1String(".bash_profile")
        || name == QLatin1String(".bash_aliases") || name == QLatin1String(".bash_logout") || name == QLatin1String("bash.bashrc")
        || name == QLatin1String(".zshrc") || name.endsWith(QLatin1String(".zsh")) || dir.endsWith(QLatin1String("/profile.d"))
        || dir.endsWith(QLatin1String("/init.d")) || dir.startsWith(QLatin1String("/etc/default")))
        return Mode::Shell;
    // [sections]: KDE/Qt *rc files and .conf files are INI-like.
    static const QRegularExpression section(QStringLiteral("^\\s*\\[[^\\]\\n]+\\]\\s*$"), QRegularExpression::MultilineOption);
    if (section.match(head).hasMatch()) {
        if (dir.contains(QLatin1String("/.config")) || name.endsWith(QLatin1String("rc")) || name == QLatin1String("kdeglobals"))
            return Mode::Desktop;
        return Mode::Ini;
    }
    if (ext == QLatin1String("ini"))
        return Mode::Ini;
    return Mode::Conf;
}

QTextCharFormat Highlighter::fmt(const QColor &light, const QColor &dark, bool bold, bool italic) const
{
    QTextCharFormat f;
    f.setForeground(darkTheme() ? dark : light);
    if (bold)
        f.setFontWeight(QFont::Bold);
    f.setFontItalic(italic);
    return f;
}

void Highlighter::setMode(Mode mode)
{
    m_mode = mode;
    buildRules();
    rehighlight();
}

void Highlighter::buildRules()
{
    m_rules.clear();
    const QTextCharFormat section = fmt(QColor(0x80, 0x00, 0x80), QColor(0xd1, 0x9a, 0xf0), true);
    const QTextCharFormat key = fmt(QColor(0x00, 0x3d, 0xa5), QColor(0x7c, 0xb7, 0xff));
    const QTextCharFormat value = fmt(QColor(0x1f, 0x1f, 0x1f), QColor(0xe0, 0xe0, 0xe0));
    const QTextCharFormat string = fmt(QColor(0xa3, 0x15, 0x15), QColor(0xe8, 0xa0, 0x6e));
    const QTextCharFormat number = fmt(QColor(0x09, 0x86, 0x58), QColor(0xa6, 0xe2, 0x8b));
    const QTextCharFormat keyword = fmt(QColor(0x00, 0x00, 0xc0), QColor(0x8c, 0xa8, 0xff), true);
    const QTextCharFormat variable = fmt(QColor(0x8a, 0x4b, 0x00), QColor(0xf0, 0xc6, 0x74));
    const QTextCharFormat tag = fmt(QColor(0x80, 0x00, 0x00), QColor(0xf2, 0x8b, 0x82));
    const QTextCharFormat attr = fmt(QColor(0xc0, 0x40, 0x00), QColor(0xf5, 0xb9, 0x78));
    m_comment = fmt(QColor(0x5e, 0x7d, 0x4b), QColor(0x8a, 0xa8, 0x7a), false, true);
    Q_UNUSED(value)

    const auto add = [this](const QString &re, const QTextCharFormat &f, int group = 0) {
        m_rules << Rule{QRegularExpression(re), f, group};
    };
    // A number standing alone: not part of a UUID, a version or a name.
    const QString numberRe = QStringLiteral("(?<![\\w.:-])-?(0x[0-9a-fA-F]+|\\d+(\\.\\d+)?)(?![\\w.:-])");
    const QString boolRe = QStringLiteral("\\b(true|false|yes|no|on|off|True|False|Yes|No|TRUE|FALSE|null|none|None)\\b");

    switch (m_mode) {
    case Mode::Plain:
        break;
    case Mode::Conf:
        add(QStringLiteral("^\\s*([A-Za-z_][\\w.\\-/:]*)"), key, 1);
        add(numberRe, number);
        add(boolRe, keyword);
        add(QStringLiteral("\"[^\"]*\"|'[^']*'"), string);
        add(QStringLiteral("\\$\\{?\\w+\\}?"), variable);
        break;
    case Mode::Ini:
    case Mode::Desktop:
    case Mode::Systemd:
    case Mode::Toml:
        add(QStringLiteral("^\\s*(\\[\\[?[^\\]]+\\]\\]?)+"), section); // [a], [[a]], KDE's [a][b]
        add(QStringLiteral("^\\s*([^=\\[#;][^=]*?)(\\[[^\\]]*\\])?\\s*(?==)"), key, 1);
        if (m_mode == Mode::Desktop)
            add(QStringLiteral("^\\s*[^=\\[#;][^=]*?(\\[[^\\]]*\\])\\s*(?==)"), attr, 1); // Name[de]=
        add(numberRe, number);
        add(boolRe, keyword);
        add(QStringLiteral("\"(\\\\.|[^\"\\\\])*\"|'[^']*'"), string);
        if (m_mode == Mode::Systemd)
            add(QStringLiteral("%[a-zA-Z%]|\\$\\{?\\w+\\}?"), variable);
        if (m_mode == Mode::Desktop)
            add(QStringLiteral("\\$\\w+|%[a-zA-Z]"), variable);
        break;
    case Mode::Shell:
        add(QStringLiteral("\\b(if|then|else|elif|fi|for|while|until|do|done|case|esac|in|function|return|local|"
                           "export|readonly|unset|set|shift|exit|break|continue|source|alias|test|echo|printf|"
                           "eval|exec|trap|umask|declare|typeset)\\b"),
            keyword);
        add(QStringLiteral("^\\s*(?:export\\s+)?([A-Za-z_]\\w*)(?==)"), key, 1);
        add(numberRe, number);
        add(QStringLiteral("\"(\\\\.|[^\"\\\\])*\""), string);
        add(QStringLiteral("'[^']*'"), string);
        add(QStringLiteral("\\$(\\{[^}]*\\}|\\(|[A-Za-z_]\\w*|[0-9#?@*$!-])"), variable);
        break;
    case Mode::Json:
        add(numberRe, number);
        add(QStringLiteral("\\b(true|false|null)\\b"), keyword);
        add(QStringLiteral("\"(\\\\.|[^\"\\\\])*\""), string);
        add(QStringLiteral("(\"(\\\\.|[^\"\\\\])*\")\\s*:"), key, 1);
        add(QStringLiteral("(^|\\s)//.*$"), m_comment); // JSONC
        break;
    case Mode::Xml:
        add(QStringLiteral("</?[\\w:.-]+|/?>"), tag);
        add(QStringLiteral("\\s([\\w:.-]+)(?=\\s*=)"), attr, 1);
        add(QStringLiteral("\"[^\"]*\"|'[^']*'"), string);
        add(QStringLiteral("&\\w+;|&#x?[0-9a-fA-F]+;"), variable);
        add(QStringLiteral("<\\?[^?]*\\?>|<!DOCTYPE[^>]*>"), section);
        break;
    case Mode::Yaml:
        add(QStringLiteral("^\\s*(?:-\\s+)?([\\w.\\-/\"' ]+?)\\s*:(?=\\s|$)"), key, 1);
        add(numberRe, number);
        add(boolRe, keyword);
        add(QStringLiteral("\"(\\\\.|[^\"\\\\])*\"|'[^']*'"), string);
        add(QStringLiteral("^---|^\\.\\.\\.|[&*][\\w-]+|!![\\w]+"), variable);
        break;
    }
}

void Highlighter::highlightBlock(const QString &text)
{
    for (const Rule &r : std::as_const(m_rules)) {
        auto it = r.pattern.globalMatch(text);
        while (it.hasNext()) {
            const auto m = it.next();
            if (m.capturedStart(r.group) >= 0)
                setFormat(int(m.capturedStart(r.group)), int(m.capturedLength(r.group)), r.format);
        }
    }

    if (m_mode == Mode::Xml) {
        // <!-- ... --> across lines: state 1 = inside a comment.
        int start = previousBlockState() == 1 ? 0 : int(text.indexOf(QLatin1String("<!--")));
        while (start >= 0) {
            const qsizetype end = text.indexOf(QLatin1String("-->"), start);
            int len;
            if (end < 0) {
                setCurrentBlockState(1);
                len = int(text.size()) - start;
            } else {
                setCurrentBlockState(0);
                len = int(end) - start + 3;
            }
            setFormat(start, len, m_comment);
            start = end < 0 ? -1 : int(text.indexOf(QLatin1String("<!--"), start + len));
        }
        if (previousBlockState() != 1 && !text.contains(QLatin1String("<!--")))
            setCurrentBlockState(0);
        return;
    }
    if (m_mode == Mode::Json || m_mode == Mode::Plain)
        return;

    // Line comments: a whole line starting with # or ; -- and in shell/conf
    // a " #" after code, outside quotes.
    static const QRegularExpression nonSpace(QStringLiteral("\\S"));
    const qsizetype lead = text.indexOf(nonSpace);
    if (lead >= 0 && lead < text.size()) {
        const QChar c = text.at(lead);
        if (c == u'#' || (c == u';' && m_mode != Mode::Shell)) {
            setFormat(int(lead), int(text.size() - lead), m_comment);
            return;
        }
    }
    if (m_mode == Mode::Shell || m_mode == Mode::Yaml || m_mode == Mode::Toml || m_mode == Mode::Conf) {
        bool single = false, dbl = false;
        for (qsizetype i = 0; i < text.size(); ++i) {
            const QChar c = text.at(i);
            if (c == u'\\') {
                ++i;
                continue;
            }
            if (c == u'\'' && !dbl)
                single = !single;
            else if (c == u'"' && !single)
                dbl = !dbl;
            else if (c == u'#' && !single && !dbl && i > 0 && text.at(i - 1).isSpace()) {
                setFormat(int(i), int(text.size() - i), m_comment);
                return;
            }
        }
    }
}
