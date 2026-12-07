#ifndef LOGINPAGE_H
#define LOGINPAGE_H

#include <QWidget>

class QLabel;
class QLineEdit;
class QPushButton;
class QSpinBox;

class LoginPage : public QWidget
{
    Q_OBJECT

public:
    explicit LoginPage(QWidget *parent = nullptr);

    void setBusy(bool busy);
    void showError(const QString &message);
    void clearError();

signals:
    void loginRequested(const QString &host, quint16 port, const QString &nickname);

private slots:
    void submit();

private:
    void loadSettings();

    QLineEdit *m_hostEdit = nullptr;
    QSpinBox *m_portSpin = nullptr;
    QLineEdit *m_nameEdit = nullptr;
    QPushButton *m_loginButton = nullptr;
    QLabel *m_statusLabel = nullptr;
};

#endif // LOGINPAGE_H
