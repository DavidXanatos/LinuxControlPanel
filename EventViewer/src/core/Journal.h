#pragma once

#include "core/JournalEntry.h"
#include "core/JournalQuery.h"

#include <QDateTime>
#include <QList>
#include <QObject>
#include <QString>
#include <QStringList>

class QProcess;

//
// Access to the systemd journal through journalctl -- the tool every
// distribution with systemd ships, so no libsystemd headers are needed.
// The synchronous calls are meant for a worker thread (QtConcurrent); the
// follower runs journalctl --follow and reports entries as they arrive.
//
namespace Journal {

struct Boot
{
    int index = 0;      // 0 = the current boot, -1 the one before, ...
    QString id;
    QDateTime first, last;
};

struct Page
{
    JournalEntries entries; // newest first
    QString error;          // non-empty when journalctl failed
    bool more = false;      // a full page: older entries may follow
};

/// Whether journalctl can be run at all.
bool available();
/// Whether this user sees the whole journal: root, or a member of
/// systemd-journal, adm or wheel. Otherwise only their own entries.
bool seesEverything();

/// One page of \a query: \a count entries, newest first, older than
/// \a afterCursor when given.
Page readPage(const JournalQuery &query, int count, const QString &afterCursor = QString());
/// Every boot the journal knows, the current one first.
QList<Boot> boots();
/// Every value \a field takes in the journal (journalctl -F), sorted.
QStringList fieldValues(const QString &field);

} // namespace Journal

/// journalctl --follow for a query: emits each new entry as it is written.
class JournalFollower : public QObject
{
    Q_OBJECT

public:
    explicit JournalFollower(QObject *parent = nullptr);
    ~JournalFollower() override;

    void start(const JournalQuery &query);
    void stop();
    bool isRunning() const;

signals:
    void entriesArrived(const JournalEntries &entries); // oldest first, as written
    void failed(const QString &message);

private:
    void readOutput();

    QProcess *m_process = nullptr;
    QByteArray m_pending;
};
