#pragma once

#include "core/Nft.h"
#include "core/Rule.h"

#include <QDialog>

class QCheckBox;
class QComboBox;
class QLabel;
class QLineEdit;
class QTabWidget;

//
// A firewall rule, as WinBox's rule window: General (chain, addresses,
// protocol, ports, interfaces, connection state), Advanced (address lists,
// family, rate limit, other nft expressions), Action -- and the rule as nft
// text, shown as it is built and editable directly.
//
class RuleDialog : public QDialog
{
    Q_OBJECT

public:
    /// Where a rule can go: LinuxCP's table, or a chain of another.
    struct Target
    {
        QString label;
        bool own = true;
        QString family = QStringLiteral("inet"), table = QStringLiteral("linuxcp");
        QStringList chains;
        QStringList lists;
        std::function<QString(const QString &)> setFamily;
    };

    RuleDialog(Nft::Section section, const Rule &rule, const QList<Target> &targets, const QStringList &interfaces,
               QWidget *parent = nullptr);

    Rule rule() const;
    int target() const;

protected:
    void accept() override;

private:
    void fillActions();
    void updateAction();
    void updateTarget();
    void updatePreview();
    void load(const Rule &r);

    Nft::Section m_section;
    QList<Target> m_targets;
    Rule m_base;

    QComboBox *m_target = nullptr;
    QComboBox *m_chain = nullptr;
    QLineEdit *m_src = nullptr, *m_dst = nullptr, *m_srcPort = nullptr, *m_dstPort = nullptr;
    QComboBox *m_proto = nullptr, *m_in = nullptr, *m_out = nullptr;
    QCheckBox *m_states[5] = {};
    QCheckBox *m_stateNot = nullptr;
    QComboBox *m_srcList = nullptr, *m_dstList = nullptr, *m_family = nullptr;
    QLineEdit *m_limit = nullptr, *m_extra = nullptr;
    QCheckBox *m_counter = nullptr;
    QComboBox *m_action = nullptr, *m_rejectWith = nullptr;
    QLabel *m_argLabel = nullptr, *m_portsLabel = nullptr, *m_rejectLabel = nullptr;
    QLineEdit *m_arg = nullptr, *m_ports = nullptr;
    QCheckBox *m_log = nullptr;
    QLineEdit *m_logPrefix = nullptr;
    QLineEdit *m_comment = nullptr;
    QLineEdit *m_text = nullptr;
    QCheckBox *m_editText = nullptr;
    QTabWidget *m_tabs = nullptr;
    bool m_loading = false;
};
