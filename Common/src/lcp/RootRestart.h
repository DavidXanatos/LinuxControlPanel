#pragma once

#include <QObject>
#include <QString>

#include <memory>

class QTemporaryDir;
class QTimer;

//
// "Restart as root": start this program again
// through pkexec and report back only once the root window is up, so a
// cancelled or refused authentication leaves the current window as it is.
//
// The root instance is given --elevated-ready <file>; once its window shows
// it calls signalReady(), which creates that file in this instance's private
// temporary folder. pkexec starts its program with an empty environment, so
// the display and the desktop session variables are handed over explicitly.
//
class RootRestart : public QObject
{
    Q_OBJECT

public:
    explicit RootRestart(QObject *parent = nullptr);
    ~RootRestart() override;

    static QString optionName() { return QStringLiteral("elevated-ready"); }
    /// Whether restarting is possible: not root already, and pkexec there.
    static bool possible();
    /// In the root instance, after its window is shown.
    static void signalReady(const QString &file);

    /// Starts pkexec; \a extraArgs are passed on to the new instance.
    void start(const QStringList &extraArgs = {});
    bool isPending() const { return m_pid != 0; }

signals:
    void waiting();             // pkexec is up, polkit is asking
    void succeeded();           // the root window is up: close this one
    void failed(const QString &why);

private:
    std::unique_ptr<QTemporaryDir> m_dir;
    QTimer *m_timer = nullptr;
    qint64 m_pid = 0;
};
