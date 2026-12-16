#pragma once

#include <QDialog>

class QLabel;
class QLineEdit;
class QPushButton;
class QCheckBox;

class Config;
class CloudService;

// 登录窗口（独立）：账号/密码登录 + 记住密码/自动登录。
class LoginWindow : public QDialog {
    Q_OBJECT
public:
    explicit LoginWindow(Config* config, CloudService* cloud, QWidget* parent = nullptr);

signals:
    // 用户在可见登录窗口里登录成功后发出（自动登录静默启动不触发）
    void authenticated();

private:
    void buildUi();
    void onLoginClicked();

    Config* m_config = nullptr;
    CloudService* m_cloud = nullptr;

    QLineEdit* m_account = nullptr;
    QLineEdit* m_password = nullptr;
    QCheckBox* m_rememberPwd = nullptr;
    QCheckBox* m_autoLogin = nullptr;
    QPushButton* m_loginBtn = nullptr;
    QLabel* m_status = nullptr;
    QLabel* m_registerLink = nullptr;
};
