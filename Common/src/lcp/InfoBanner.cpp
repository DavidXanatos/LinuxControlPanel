#include "lcp/InfoBanner.h"

#include "lcp/AppShell.h"
#include "lcp/RootRestart.h"

#include <QHBoxLayout>
#include <QLabel>
#include <QPushButton>

Lcp::InfoBanner::InfoBanner(QWidget *parent, Kind kind)
    : QFrame(parent),
      m_icon(new QLabel(this)),
      m_text(new QLabel(this)),
      m_row(new QHBoxLayout(this))
{
    setFrameShape(QFrame::StyledPanel);
    setAutoFillBackground(true);
    // The same pale yellow whatever the theme: it is a notice, not content.
    QPalette pal = palette();
    pal.setColor(QPalette::Window, QColor(0xff, 0xf4, 0xce));
    pal.setColor(QPalette::WindowText, QColor(0x3d, 0x2e, 0x00));
    setPalette(pal);
    m_text->setWordWrap(true);
    m_text->setTextFormat(Qt::RichText);
    m_row->setContentsMargins(8, 4, 8, 4);
    m_row->addWidget(m_icon);
    m_row->addWidget(m_text, 1);
    setKind(kind);
}

void Lcp::InfoBanner::setKind(Kind kind)
{
    const QIcon icon = kind == Kind::Warning ? themedIcon("dialog-warning", QStyle::SP_MessageBoxWarning)
                       : kind == Kind::Locked ? themedIcon("object-locked", QStyle::SP_MessageBoxWarning)
                                              : themedIcon("dialog-information", QStyle::SP_MessageBoxInformation);
    m_icon->setPixmap(icon.pixmap(22, 22));
}

void Lcp::InfoBanner::setText(const QString &html)
{
    m_text->setText(html);
}

QString Lcp::InfoBanner::text() const
{
    return m_text->text();
}

QPushButton *Lcp::InfoBanner::addButton(const QString &text, const std::function<void()> &action)
{
    auto *b = new QPushButton(text, this);
    connect(b, &QPushButton::clicked, this, [action] { action(); });
    const int at = m_rootButton ? m_row->indexOf(m_rootButton) : m_row->count();
    m_row->insertWidget(at, b);
    m_extra << b;
    return b;
}

void Lcp::InfoBanner::clearButtons()
{
    qDeleteAll(m_extra);
    m_extra.clear();
}

void Lcp::InfoBanner::setRootRestart(RootRestart *restart, const std::function<void()> &start)
{
    if (!m_rootButton) {
        m_rootButton = new QPushButton(QStringLiteral("Restart as root"), this);
        m_row->addWidget(m_rootButton);
    }
    disconnect(m_rootButton, nullptr, nullptr, nullptr);
    connect(m_rootButton, &QPushButton::clicked, this, [restart, start] {
        if (start)
            start();
        else if (restart)
            restart->start();
    });
    m_rootButton->setVisible(RootRestart::possible());
}

void Lcp::InfoBanner::setRootButtonVisible(bool visible)
{
    if (m_rootButton)
        m_rootButton->setVisible(visible && RootRestart::possible());
}
