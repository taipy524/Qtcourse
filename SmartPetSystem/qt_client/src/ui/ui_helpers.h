#pragma once

#include <QString>

class QMessageBox;
class QTableView;
class QWidget;

namespace smartpet {

void configureTableView(QTableView *table);
void showWarning(QWidget *parent, const QString &title, const QString &message);
void showInfo(QWidget *parent, const QString &title, const QString &message);
bool askConfirm(QWidget *parent, const QString &title, const QString &message);

} // namespace smartpet
