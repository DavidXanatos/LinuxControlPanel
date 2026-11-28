#pragma once

#include "core/JournalEntry.h"

#include <QTabWidget>

class QTableWidget;
class QTextBrowser;

//
// The selected event, as Event Viewer shows it below the list: "General" --
// the message and the fields a person asks about first -- and "Details",
// every field the journal recorded, the trusted ones (set by journald, "_"
// prefix) marked as such.
//
class DetailsPane : public QTabWidget
{
    Q_OBJECT

public:
    explicit DetailsPane(QWidget *parent = nullptr);

    void showEntry(const JournalEntry &entry);
    void clearEntry();

private:
    QTextBrowser *m_general;
    QTableWidget *m_fields;
};
