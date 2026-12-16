#pragma once

#include <QDialog>
#include <QElapsedTimer>

#include "net/BranchService.h"

class QLabel;
class QCheckBox;
class QComboBox;
class QPlainTextEdit;
class QPushButton;
class QShowEvent;
class QTimer;

class Config;
class CloudService;

// 合并后的设置窗口：贺卡样式 + 常规（自启/自动登录/自动更新）+ 连接状态 + 运行日志 + 退出登录。
class SettingsWindow : public QDialog {
    Q_OBJECT
public:
    explicit SettingsWindow(Config* config, CloudService* cloud, QWidget* parent = nullptr);

    void loadSettingsIntoUi();

signals:
    void loggedOut();

protected:
    void showEvent(QShowEvent* event) override;

private:
    QWidget* buildGeneralPage();
    void buildUi();
    void updateConnectionStatus();
    void updateMeta();
    void loadBranches();
    void populateBranches(const QList<BranchOption>& branches, bool authoritative);
    void applyBranchBinding();
    void logout();

    Config* m_config = nullptr;
    CloudService* m_cloud = nullptr;
    BranchService* m_branchService = nullptr;

    QCheckBox* m_autoStart = nullptr;
    QCheckBox* m_autoLogin = nullptr;
    QCheckBox* m_autoUpdate = nullptr;
    QComboBox* m_branchCombo = nullptr;
    QPushButton* m_branchRefresh = nullptr;
    QLabel* m_branchHint = nullptr;
    QLabel* m_status = nullptr;
    QPlainTextEdit* m_log = nullptr;

    QLabel* m_metaLogin = nullptr;
    QLabel* m_metaLoginTime = nullptr;
    QLabel* m_metaUptime = nullptr;
    QLabel* m_metaVersion = nullptr;
    QElapsedTimer m_uptime;
    QTimer* m_metaTimer = nullptr;

    bool m_loggedIn = false;
    bool m_connected = false;
};
