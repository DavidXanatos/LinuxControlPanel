#pragma once

#include <QDialog>
#include <QMap>
#include <QPair>

class QCheckBox;
class QComboBox;
class QLineEdit;
class QPlainTextEdit;
class QSpinBox;
class QTabWidget;

//
// A connection profile's properties, in Windows' terms: General (name,
// adapter, connect automatically), IPv4 and IPv6 ("Obtain an IP address
// automatically" / "Use the following IP address", DNS likewise), Ethernet
// (MTU, MAC address). changes() is what differs from what was loaded, as
// nmcli connection modify key/value pairs -- nothing else is rewritten.
//
class ConnectionDialog : public QDialog
{
    Q_OBJECT

public:
    /// \a settings: Nm::settings() of the profile; \a adapters: the devices it
    /// could be bound to.
    ConnectionDialog(const QMap<QString, QString> &settings, const QStringList &adapters, QWidget *parent = nullptr);

    QList<QPair<QString, QString>> changes() const;
    /// The addresses, gateway or method changed: an active link is reconfigured.
    bool addressingChanged() const;

    /// "192.0.2.10/24" or "192.0.2.10 255.255.255.0" -> "192.0.2.10/24";
    /// empty with \a error set when it is not an address of that family.
    static QString normalizeAddress(const QString &text, bool ipv6, QString *error);

    void accept() override;

private:
    struct IpPage
    {
        QComboBox *method = nullptr;
        QPlainTextEdit *addresses = nullptr;
        QLineEdit *gateway = nullptr;
        QCheckBox *autoDns = nullptr;
        QLineEdit *dns = nullptr;
        QLineEdit *search = nullptr;
        QSpinBox *metric = nullptr;
        QCheckBox *neverDefault = nullptr;
    };
    QWidget *buildIpPage(IpPage &page, bool ipv6);
    void loadIp(IpPage &page, const QString &prefix);
    void updateIpPage(IpPage &page);
    QMap<QString, QString> desired() const;
    void desiredIp(const IpPage &page, const QString &prefix, bool ipv6, QMap<QString, QString> &out) const;
    bool validateIp(const IpPage &page, bool ipv6, QString *error) const;

    QMap<QString, QString> m_settings;
    QTabWidget *m_tabs = nullptr;
    QLineEdit *m_name = nullptr;
    QComboBox *m_adapter = nullptr;
    QCheckBox *m_autoconnect = nullptr;
    QSpinBox *m_priority = nullptr;
    IpPage m_ip4, m_ip6;
    QSpinBox *m_mtu = nullptr;
    QComboBox *m_mac = nullptr;
    bool m_ethernet = false;
};
