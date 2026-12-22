#pragma once

#include "app_context.h"

#include <QMainWindow>

class QLabel;
class QListWidget;
class QStackedWidget;

namespace smartpet {

class MainWindow : public QMainWindow
{
    Q_OBJECT
public:
    explicit MainWindow(AppContext *context, int startPage = 1, int startSubTab = 0, QWidget *parent = nullptr);

private slots:
    void updateHeader();

private:
    AppContext *m_context = nullptr;
    QListWidget *m_nav = nullptr;
    QStackedWidget *m_stack = nullptr;
    QLabel *m_deviceBadge = nullptr;
    QLabel *m_envSummary = nullptr;
    QLabel *m_stockSummary = nullptr;
    QLabel *m_alarmBadge = nullptr;
};

} // namespace smartpet
