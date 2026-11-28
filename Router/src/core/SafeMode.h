#pragma once

#include <QDateTime>
#include <QObject>
#include <QSet>
#include <QString>
#include <QStringList>

class QTimer;

//
// WinBox's Safe Mode: while it is on, every change can be taken back at
// once -- and is, unless "Keep" is pressed before the countdown ends. So a
// rule that cuts off the connection to this machine (a remote desktop, SSH)
// undoes itself.
//
// The undo is a shell script in /run/linuxcp: the firewall as it was
// (nft list ruleset, taken when Safe Mode started), the files as they were,
// and the commands that reverse each change (nmcli, ip, sysctl, systemctl),
// newest first. A detached "sleep N; sh script" runs it -- not this
// program, so it happens even if this window, or the connection to it, is
// gone.
//
class SafeMode : public QObject
{
    Q_OBJECT

public:
    static SafeMode *instance();

    bool isActive() const { return m_active; }
    int timeout() const { return m_timeout; }
    void setTimeout(int seconds) { m_timeout = seconds; }
    /// Seconds left before the undo, -1 when nothing waits.
    int secondsLeft() const;
    bool hasChanges() const { return !m_undo.isEmpty() || m_firewallTouched || !m_files.isEmpty(); }

    bool start(QString *error);
    /// Keeps what was done; Safe Mode stays on for further changes.
    void keep();
    /// Undoes everything now.
    bool undoNow(QString *error);
    /// Keeps, and turns Safe Mode off.
    void stop();

    // Called before each change while active.
    /// The firewall is about to change (its snapshot covers it).
    void firewallChange();
    /// \a path is about to be written: it is put back as it is now.
    void backupFile(const QString &path);
    /// After the change: what undoes it.
    void addUndo(const QString &program, const QStringList &args);
    /// After each change: the countdown starts again.
    void changed();

signals:
    void stateChanged();
    void tick(int secondsLeft);
    /// The undo ran (on its own at the end of the countdown, or asked):
    /// whatever is shown must be read again.
    void rolledBack();

private:
    SafeMode();
    QString scriptPath() const;
    QString writeScript() const;
    void arm();
    void disarm();
    void forget();

    bool m_active = false;
    int m_timeout = 60;
    QString m_snapshot;          // nft ruleset when started
    bool m_firewallTouched = false;
    QStringList m_undo;          // shell lines, newest first
    QList<QPair<QString, QString>> m_files; // path -> backup ("" = did not exist)
    QSet<QString> m_backedUp;
    qint64 m_helper = 0;
    QDateTime m_deadline;
    QTimer *m_timer = nullptr;
};
