#pragma once

#include <QFrame>

#include <functional>

class RootRestart;
class QHBoxLayout;
class QLabel;
class QPushButton;

namespace Lcp {

//
// The yellow bar above a tool's content: what cannot be done here and why,
// with buttons for what can be done about it -- "Restart as root" above all.
//
class InfoBanner : public QFrame
{
    Q_OBJECT

public:
    enum class Kind { Info, Warning, Locked };

    explicit InfoBanner(QWidget *parent = nullptr, Kind kind = Kind::Info);

    void setKind(Kind kind);
    void setText(const QString &html);
    QString text() const;

    /// A button before the "Restart as root" one; clearButtons() removes them.
    QPushButton *addButton(const QString &text, const std::function<void()> &action);
    void clearButtons();

    /// Gives the bar a "Restart as root" button that runs \a start (by
    /// default \a restart->start()); it is shown only where restarting is
    /// possible, and while setRootButtonVisible() allows it.
    void setRootRestart(RootRestart *restart, const std::function<void()> &start = {});
    void setRootButtonVisible(bool visible);

private:
    QLabel *m_icon;
    QLabel *m_text;
    QHBoxLayout *m_row;
    QPushButton *m_rootButton = nullptr;
    QList<QPushButton *> m_extra;
};

} // namespace Lcp
