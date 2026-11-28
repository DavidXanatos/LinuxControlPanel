#pragma once

#include "core/Tasks.h"

#include <QDialog>

class QCheckBox;
class QComboBox;
class QLabel;
class QLineEdit;
class QRadioButton;
class QSpinBox;
class QStackedWidget;
class QTimeEdit;
class QTimer;

//
// Create Task / Properties, as Windows' Task Scheduler has them, in one page:
// name, kind (a cron job or a systemd timer), whose (mine, or the system's as
// root), the trigger -- a preset (every N minutes, hourly, daily, weekly on
// some days, monthly, at boot) or an expression of its own -- with the next
// runs as a preview, and the command.
//
class TaskDialog : public QDialog
{
    Q_OBJECT

public:
    /// \a task null: a new task.
    TaskDialog(const Task *task, QWidget *parent = nullptr);
    Tasks::Spec spec() const;

protected:
    void accept() override;

private:
    enum Preset { EveryMinutes, Hourly, Daily, Weekly, Monthly, AtBoot, Custom };

    bool isTimer() const;
    QString cronExpression() const;
    QString onCalendar() const;
    void loadSchedule(const QString &expression, bool timer);
    void updatePreview();
    void updateVisibility();

    bool m_new;
    QLineEdit *m_name;
    QLineEdit *m_description;
    QRadioButton *m_cron;
    QRadioButton *m_timer;
    QRadioButton *m_mine;
    QRadioButton *m_system;
    QLineEdit *m_runAs;
    QComboBox *m_preset;
    QStackedWidget *m_params;
    QSpinBox *m_everyMinutes;
    QSpinBox *m_hourlyMinute;
    QTimeEdit *m_dailyTime;
    QTimeEdit *m_weeklyTime;
    QCheckBox *m_days[7];       // Monday .. Sunday
    QSpinBox *m_monthDay;
    QTimeEdit *m_monthlyTime;
    QLineEdit *m_custom;
    QLabel *m_customHint;
    QLineEdit *m_command;
    QCheckBox *m_persistent;
    QLabel *m_preview;
    QLabel *m_problem;
    QTimer *m_previewDelay;
    bool m_scheduleValid = true;
};
