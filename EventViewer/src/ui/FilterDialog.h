#pragma once

#include "core/Journal.h"
#include "core/JournalQuery.h"

#include <QDialog>

class QCheckBox;
class QComboBox;
class QDateTimeEdit;
class QLineEdit;

//
// "Filter Current Log", as Event Viewer has it: levels, source, unit, a time
// range, text, and the boot. Works on the filter part of a query only; the
// view (which tree node) stays as it is.
//
class FilterDialog : public QDialog
{
    Q_OBJECT

public:
    FilterDialog(const JournalQuery &query, const QStringList &identifiers, const QStringList &units,
                 const QList<Journal::Boot> &boots, QWidget *parent = nullptr);

    /// \a base with this dialog's filter applied.
    JournalQuery result(const JournalQuery &base) const;

private:
    void clearAll();

    QCheckBox *m_levels[5];
    QComboBox *m_source;
    QComboBox *m_unit;
    QCheckBox *m_useSince;
    QCheckBox *m_useUntil;
    QDateTimeEdit *m_since;
    QDateTimeEdit *m_until;
    QLineEdit *m_text;
    QComboBox *m_boot;
};
