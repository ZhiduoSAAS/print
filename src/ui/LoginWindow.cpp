#include "ui/LoginWindow.h"

#include <QCheckBox>
#include <QFont>
#include <QFormLayout>
#include <QHBoxLayout>
#include <QLabel>
#include <QLineEdit>
#include <QPushButton>
#include <QVBoxLayout>

#include "Config.h"
#include "net/CloudService.h"

LoginWindow::LoginWindow(Config* config, CloudService* cloud, QWidget* parent)
    : QDialog(parent), m_config(config), m_cloud(cloud)
{
    setWindowTitle(QStringLiteral("登录 — 智朵软联打印客户端"));
    setWindowFlag(Qt::WindowMaximizeButtonHint, false);
    setWindowFlag(Qt::WindowContextHelpButtonHint, false);
    setModal(false);
    buildUi();

    m_account->setText(m_config->account());
    if (m_config->rememberPassword()) {
        m_password->setText(m_config->password());
    }
    m_rememberPwd->setChecked(m_config->rememberPassword());
    m_autoLogin->setChecked(m_config->autoLogin());

    connect(m_cloud, &CloudService::stateChanged, this,
            [this](const QString& state, const QString& detail) {
                if (state == QStringLiteral("登录成功")) {
                    m_status->setText(QStringLiteral("● 登录成功"));
                    m_loginBtn->setEnabled(true);
                    const bool wasVisible = isVisible();
                    hide();
                    // 仅当用户在可见登录窗口里手动登录成功后，才关登录页并打开设置面板
                    if (wasVisible) {
                        emit authenticated();
                    }
                } else if (state == QStringLiteral("登录失败")
                           || state == QStringLiteral("登录失效")) {
                    m_status->setText(detail.isEmpty() ? state : detail);
                    m_loginBtn->setEnabled(true);
                }
            });
}

void LoginWindow::buildUi()
{
    auto* root = new QVBoxLayout(this);
    root->setContentsMargins(28, 24, 28, 20);
    root->setSpacing(12);

    auto* title = new QLabel(QStringLiteral("智朵软联打印客户端"));
    title->setObjectName(QStringLiteral("appTitle"));
    title->setAlignment(Qt::AlignCenter);
    root->addWidget(title);

    auto* form = new QFormLayout();
    form->setSpacing(10);
    m_account = new QLineEdit();
    m_account->setPlaceholderText(QStringLiteral("请输入账号"));
    m_password = new QLineEdit();
    m_password->setEchoMode(QLineEdit::Password);
    m_password->setPlaceholderText(QStringLiteral("请输入密码"));
    form->addRow(QStringLiteral("账号"), m_account);
    form->addRow(QStringLiteral("密码"), m_password);
    root->addLayout(form);

    auto* opts = new QHBoxLayout();
    m_rememberPwd = new QCheckBox(QStringLiteral("记住密码"));
    m_autoLogin = new QCheckBox(QStringLiteral("自动登录"));
    m_rememberPwd->setChecked(true);
    opts->addWidget(m_rememberPwd);
    opts->addWidget(m_autoLogin);
    opts->addStretch(1);
    root->addLayout(opts);

    m_loginBtn = new QPushButton(QStringLiteral("登  录"));
    root->addWidget(m_loginBtn);

    m_status = new QLabel(QString());
    m_status->setObjectName(QStringLiteral("status"));
    m_status->setAlignment(Qt::AlignCenter);
    m_status->setWordWrap(true);
    root->addWidget(m_status);

    // 注册账号：打开 SaaS 网页端（Vue 使用 hash 路由）
    QString webBase = m_config->apiBaseUrl();
    if (webBase.endsWith(QLatin1Char('/'))) {
        webBase.chop(1);
    }
    if (webBase.endsWith(QLatin1String("/api"))) {
        webBase.chop(4);
    }
    const QString registerUrl = webBase + QStringLiteral("/#/register");
    m_registerLink = new QLabel(
        QStringLiteral("<a href=\"%1\" style=\"color:#2563eb; text-decoration:none;\">注册账号</a>")
            .arg(registerUrl));
    m_registerLink->setObjectName(QStringLiteral("registerLink"));
    m_registerLink->setAlignment(Qt::AlignCenter);
    m_registerLink->setTextFormat(Qt::RichText);
    m_registerLink->setTextInteractionFlags(Qt::TextBrowserInteraction);
    m_registerLink->setOpenExternalLinks(true);
    m_registerLink->setToolTip(QStringLiteral("在浏览器中打开注册页面"));
    root->addWidget(m_registerLink);

    setFixedSize(360, 344);

    connect(m_loginBtn, &QPushButton::clicked, this, &LoginWindow::onLoginClicked);
    connect(m_account, &QLineEdit::returnPressed, this, &LoginWindow::onLoginClicked);
    connect(m_password, &QLineEdit::returnPressed, this, &LoginWindow::onLoginClicked);
    // 自动登录依赖记住密码
    connect(m_autoLogin, &QCheckBox::toggled, this, [this](bool on) {
        if (on) {
            m_rememberPwd->setChecked(true);
        }
    });
}

void LoginWindow::onLoginClicked()
{
    const QString account = m_account->text().trimmed();
    const QString password = m_password->text();
    if (account.isEmpty() || password.isEmpty()) {
        m_status->setText(QStringLiteral("请输入账号和密码"));
        return;
    }
    const bool remember = m_rememberPwd->isChecked();
    const bool autoLogin = m_autoLogin->isChecked() && remember;
    m_config->setRememberPassword(remember);
    m_config->setAutoLogin(autoLogin);
    m_config->save();

    m_loginBtn->setEnabled(false);
    m_status->setText(QStringLiteral("登录中…"));
    m_cloud->login(account, password);
}
