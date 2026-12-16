#include "ui/SettingsWindow.h"

#include <QCheckBox>
#include <QComboBox>
#include <QCoreApplication>
#include <QDateTime>
#include <QFrame>
#include <QHBoxLayout>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QLabel>
#include <QMessageBox>
#include <QPlainTextEdit>
#include <QPushButton>
#include <QSet>
#include <QShowEvent>
#include <QSignalBlocker>
#include <QTabWidget>
#include <QTimer>
#include <QVBoxLayout>
#include <QVariant>

#include "Config.h"
#include "net/BranchService.h"
#include "net/CloudService.h"
#include "ui/CardSettingsWindow.h"
#include "util/WinAutoStart.h"

namespace {
const QString kBranchNormalHint = QStringLiteral(
    "一台客户端只能绑定一个发货门店，仅打印该门店的云端任务；未绑定时按原逻辑接收全部任务");
const QString kBranchUnboundHint = QStringLiteral(
    "尚未绑定发货门店，请选择本机负责的门店；未绑定时会接收所有门店的打印任务");

QJsonArray branchesToJson(const QList<BranchOption>& branches)
{
    QJsonArray array;
    for (const BranchOption& branch : branches) {
        QJsonObject object;
        object.insert(QStringLiteral("id"), QString::number(branch.id));
        object.insert(QStringLiteral("name"), branch.name);
        array.append(object);
    }
    return array;
}

QList<BranchOption> branchesFromJson(const QString& json)
{
    QList<BranchOption> branches;
    if (json.trimmed().isEmpty()) {
        return branches;
    }
    QSet<quint64> seen;
    const QJsonArray array = QJsonDocument::fromJson(json.toUtf8()).array();
    for (const QJsonValue& value : array) {
        const QJsonObject object = value.toObject();
        BranchOption branch;
        branch.id = object.value(QStringLiteral("id")).toVariant().toULongLong();
        branch.name = object.value(QStringLiteral("name")).toString();
        if (branch.id == 0 || branch.name.isEmpty() || seen.contains(branch.id)) {
            continue;
        }
        seen.insert(branch.id);
        branches.append(branch);
    }
    return branches;
}
} // namespace

SettingsWindow::SettingsWindow(Config* config, CloudService* cloud, QWidget* parent)
    : QDialog(parent), m_config(config), m_cloud(cloud)
{
    m_uptime.start();
    setWindowTitle(QStringLiteral("设置 — 智朵软联打印客户端"));
    setWindowFlag(Qt::WindowMaximizeButtonHint, false);
    setWindowFlag(Qt::WindowContextHelpButtonHint, false);
    setModal(false);
    m_branchService = new BranchService(m_config, this);
    buildUi();
    loadSettingsIntoUi();

    m_loggedIn = m_cloud->isLoggedIn();
    m_connected = m_cloud->isConnected();
    updateConnectionStatus();

    connect(m_branchService, &BranchService::loaded, this,
            [this](const QList<BranchOption>& branches) {
                // 拉取成功后写入本地缓存，下次打开设置页/离线时直接展示
                m_config->setBranchCache(QString::fromUtf8(
                    QJsonDocument(branchesToJson(branches)).toJson(QJsonDocument::Compact)));
                m_config->save();
                populateBranches(branches, true);
            });
    connect(m_branchService, &BranchService::failed, this,
            [this](const QString& message) {
                m_branchHint->setText(m_config->branchCache().isEmpty()
                                          ? message
                                          : message + QStringLiteral("；显示本地缓存"));
                m_branchHint->setStyleSheet(QStringLiteral("color:#c0392b;"));
            });
    connect(m_cloud, &CloudService::loggedInChanged, this, [this](bool loggedIn) {
        m_loggedIn = loggedIn;
        updateConnectionStatus();
        updateMeta();
        // 只在设置窗口可见时拉取；托盘静默启动不请求门店列表
        if (loggedIn && isVisible()) {
            loadBranches();
        }
    });
    connect(m_cloud, &CloudService::connectedChanged, this, [this](bool connected) {
        m_connected = connected;
        updateConnectionStatus();
    });
    connect(m_cloud, &CloudService::stateChanged, this,
            [this](const QString& state, const QString& detail) {
                const QString line =
                    detail.isEmpty() ? state : (state + QStringLiteral(": ") + detail);
                const QString ts = QDateTime::currentDateTime().toString(QStringLiteral("HH:mm:ss"));
                m_log->appendPlainText(QStringLiteral("[%1] %2").arg(ts, line));
            });
}

void SettingsWindow::showEvent(QShowEvent* event)
{
    QDialog::showEvent(event);
    // 打开设置页时先用本地缓存渲染，再后台刷新
    loadBranches();
}

void SettingsWindow::buildUi()
{
    setObjectName(QStringLiteral("settingsWindow"));
    setStyleSheet(QStringLiteral(R"QSS(
QDialog#settingsWindow { background: #f4f6fb; }
QTabWidget::pane { border: none; background: transparent; }
QTabBar::tab { background: transparent; color: #6b7280; padding: 9px 18px; border: none; border-bottom: 2px solid transparent; font-size: 13px; }
QTabBar::tab:selected { color: #1d4ed8; border-bottom: 2px solid #3b82f6; font-weight: 600; }
QTabBar::tab:hover { color: #111827; }
QFrame#panel { background: #ffffff; border: 1px solid #e6eaf0; border-radius: 12px; }
QLabel#panelTitle { font-size: 14px; font-weight: 600; color: #111827; }
QLabel#hint { font-size: 12px; color: #9ca3af; }
QPushButton#danger { background: #ffffff; color: #dc2626; border: 1px solid #fecaca; font-weight: 600; }
QPushButton#danger:hover { background: #fef2f2; }
QFrame#metaBar { background: #ffffff; border: 1px solid #e6eaf0; border-radius: 10px; }
QLabel#metaCaption { font-size: 12px; color: #9ca3af; }
QLabel#metaValue { font-size: 12px; color: #374151; font-weight: 500; }
)QSS"));

    auto* root = new QVBoxLayout(this);
    root->setContentsMargins(16, 12, 16, 14);
    root->setSpacing(10);

    auto* tabs = new QTabWidget();
    tabs->setDocumentMode(true);
    auto* cardSettings = new CardSettingsWindow(m_config, m_cloud->printManager(), this);
    connect(cardSettings, &CardSettingsWindow::settingsSaved, m_cloud,
            &CloudService::reportPrintersNow);
    tabs->addTab(cardSettings, QStringLiteral("贺卡样式"));
    tabs->addTab(buildGeneralPage(), QStringLiteral("常规与日志"));
    root->addWidget(tabs, 1);

    // 底部状态信息：登录名 / 登录时间 / 运行时长 / 版本
    auto* metaBar = new QFrame();
    metaBar->setObjectName(QStringLiteral("metaBar"));
    metaBar->setFrameShape(QFrame::NoFrame);
    auto* metaLay = new QHBoxLayout(metaBar);
    metaLay->setContentsMargins(14, 8, 14, 8);
    metaLay->setSpacing(8);
    auto addMeta = [&](const QString& caption, QLabel*& value) {
        auto* cap = new QLabel(caption);
        cap->setObjectName(QStringLiteral("metaCaption"));
        value = new QLabel(QStringLiteral("—"));
        value->setObjectName(QStringLiteral("metaValue"));
        metaLay->addWidget(cap);
        metaLay->addWidget(value);
        metaLay->addSpacing(14);
    };
    addMeta(QStringLiteral("登录名"), m_metaLogin);
    addMeta(QStringLiteral("登录时间"), m_metaLoginTime);
    addMeta(QStringLiteral("运行时长"), m_metaUptime);
    metaLay->addStretch(1);
    m_metaVersion = new QLabel(QStringLiteral("v%1").arg(QCoreApplication::applicationVersion()));
    m_metaVersion->setObjectName(QStringLiteral("metaValue"));
    metaLay->addWidget(m_metaVersion);
    root->addWidget(metaBar);

    m_metaTimer = new QTimer(this);
    m_metaTimer->setInterval(1000);
    connect(m_metaTimer, &QTimer::timeout, this, &SettingsWindow::updateMeta);
    m_metaTimer->start();
    updateMeta();

    setMinimumSize(920, 700);
    resize(1000, 720);
}

QWidget* SettingsWindow::buildGeneralPage()
{
    auto* page = new QWidget();
    auto* lay = new QVBoxLayout(page);
    lay->setContentsMargins(4, 12, 4, 4);
    lay->setSpacing(14);

    auto makePanel = [](const QString& titleText, QVBoxLayout** body) {
        auto* frame = new QFrame();
        frame->setObjectName(QStringLiteral("panel"));
        frame->setFrameShape(QFrame::NoFrame);
        auto* panelLay = new QVBoxLayout(frame);
        panelLay->setContentsMargins(16, 14, 16, 16);
        panelLay->setSpacing(10);
        auto* head = new QLabel(titleText);
        head->setObjectName(QStringLiteral("panelTitle"));
        panelLay->addWidget(head);
        *body = panelLay;
        return frame;
    };

    // 启动与更新
    QVBoxLayout* startBody = nullptr;
    auto* startPanel = makePanel(QStringLiteral("启动与更新"), &startBody);
    auto* opts = new QHBoxLayout();
    opts->setSpacing(18);
    m_autoStart = new QCheckBox(QStringLiteral("开机自启"));
    m_autoLogin = new QCheckBox(QStringLiteral("自动登录"));
    m_autoUpdate = new QCheckBox(QStringLiteral("自动更新"));
    opts->addWidget(m_autoStart);
    opts->addWidget(m_autoLogin);
    opts->addWidget(m_autoUpdate);
    opts->addStretch(1);
    startBody->addLayout(opts);
    auto* startHint = new QLabel(QStringLiteral("自动登录需要同时勾选「记住密码」"));
    startHint->setObjectName(QStringLiteral("hint"));
    startBody->addWidget(startHint);
    lay->addWidget(startPanel);

    // 连接状态
    QVBoxLayout* statusBody = nullptr;
    auto* statusPanel = makePanel(QStringLiteral("连接状态"), &statusBody);
    m_status = new QLabel();
    statusBody->addWidget(m_status);
    auto* statusHint = new QLabel(QStringLiteral("登录后客户端会自动连接云端并上报本机打印机"));
    statusHint->setObjectName(QStringLiteral("hint"));
    statusBody->addWidget(statusHint);
    lay->addWidget(statusPanel);

    // 绑定门店
    QVBoxLayout* branchBody = nullptr;
    auto* branchPanel = makePanel(QStringLiteral("绑定门店"), &branchBody);
    auto* branchRow = new QHBoxLayout();
    branchRow->setSpacing(8);
    m_branchCombo = new QComboBox();
    m_branchCombo->setMinimumWidth(320);
    m_branchRefresh = new QPushButton(QStringLiteral("刷新门店"));
    m_branchRefresh->setCursor(Qt::PointingHandCursor);
    branchRow->addWidget(m_branchCombo);
    branchRow->addWidget(m_branchRefresh);
    branchRow->addStretch(1);
    branchBody->addLayout(branchRow);
    m_branchHint = new QLabel(kBranchNormalHint);
    m_branchHint->setObjectName(QStringLiteral("hint"));
    m_branchHint->setWordWrap(true);
    branchBody->addWidget(m_branchHint);
    lay->addWidget(branchPanel);
    connect(m_branchCombo, QOverload<int>::of(&QComboBox::currentIndexChanged), this,
            [this](int) { applyBranchBinding(); });
    connect(m_branchRefresh, &QPushButton::clicked, this, [this]() { loadBranches(); });

    // 运行日志
    QVBoxLayout* logBody = nullptr;
    auto* logPanel = makePanel(QStringLiteral("运行日志"), &logBody);
    m_log = new QPlainTextEdit();
    m_log->setReadOnly(true);
    m_log->setMaximumBlockCount(500);
    logBody->addWidget(m_log, 1);
    lay->addWidget(logPanel, 1);

    // 退出登录
    auto* actions = new QHBoxLayout();
    actions->addStretch(1);
    auto* logoutBtn = new QPushButton(QStringLiteral("退出登录"));
    logoutBtn->setObjectName(QStringLiteral("danger"));
    logoutBtn->setCursor(Qt::PointingHandCursor);
    actions->addWidget(logoutBtn);
    lay->addLayout(actions);
    connect(logoutBtn, &QPushButton::clicked, this, &SettingsWindow::logout);

    connect(m_autoStart, &QCheckBox::toggled, this, [this](bool on) {
        m_config->setAutoStart(on);
        m_config->save();
        WinAutoStart::setEnabled(on, QStringLiteral("ZhiDuoPrintClient"),
                                 QCoreApplication::applicationFilePath());
    });
    connect(m_autoLogin, &QCheckBox::toggled, this, [this](bool on) {
        m_config->setAutoLogin(on);
        m_config->save();
    });
    connect(m_autoUpdate, &QCheckBox::toggled, this, [this](bool on) {
        m_config->setAutoUpdate(on);
        m_config->save();
    });

    return page;
}

void SettingsWindow::loadSettingsIntoUi()
{
    m_autoStart->setChecked(m_config->autoStart());
    m_autoLogin->setChecked(m_config->autoLogin());
    m_autoUpdate->setChecked(m_config->autoUpdate());
    populateBranches(QList<BranchOption>(), false);
}

void SettingsWindow::loadBranches()
{
    if (!m_branchCombo || !m_branchService) {
        return;
    }

    // 先用本地缓存渲染，避免每次打开设置页都空白等待网络
    const QList<BranchOption> cached = branchesFromJson(m_config->branchCache());
    if (!cached.isEmpty()) {
        populateBranches(cached, false);
    }

    if (m_config->token().isEmpty()) {
        if (cached.isEmpty()) {
            m_branchHint->setText(QStringLiteral("登录后可绑定发货门店"));
            m_branchHint->setStyleSheet(QString());
        }
        return;
    }
    if (cached.isEmpty()) {
        m_branchHint->setText(QStringLiteral("门店加载中…"));
        m_branchHint->setStyleSheet(QString());
    }
    m_branchService->fetch();
}

void SettingsWindow::populateBranches(const QList<BranchOption>& branches, bool authoritative)
{
    const quint64 current = m_config->branchId();
    const QSignalBlocker blocker(m_branchCombo);
    m_branchCombo->clear();
    m_branchCombo->addItem(QStringLiteral("未绑定门店"), QVariant::fromValue<qulonglong>(0));

    bool matched = false;
    for (const BranchOption& branch : branches) {
        m_branchCombo->addItem(branch.name, QVariant::fromValue<qulonglong>(branch.id));
        if (branch.id == current) {
            matched = true;
        }
    }

    if (current == 0) {
        m_branchHint->setText(kBranchUnboundHint);
        m_branchHint->setStyleSheet(QStringLiteral("color:#c0392b;"));
    } else if (matched) {
        m_branchHint->setText(kBranchNormalHint);
        m_branchHint->setStyleSheet(QString());
    } else if (authoritative) {
        // 服务端返回的完整列表里没有该门店，判定为已失效
        const QString name = m_config->branchName().isEmpty()
                                 ? QStringLiteral("#%1").arg(current)
                                 : m_config->branchName();
        m_branchCombo->addItem(QStringLiteral("%1（已失效）").arg(name),
                               QVariant::fromValue<qulonglong>(current));
        m_branchHint->setText(QStringLiteral("绑定门店已不存在，请重新选择"));
        m_branchHint->setStyleSheet(QStringLiteral("color:#c0392b;"));
    } else {
        // 本地缓存未包含该门店（可能缓存过期）：先展示已绑定门店，等待刷新结果
        const QString name = m_config->branchName().isEmpty()
                                 ? QStringLiteral("#%1").arg(current)
                                 : m_config->branchName();
        m_branchCombo->addItem(name, QVariant::fromValue<qulonglong>(current));
        m_branchHint->setText(kBranchNormalHint);
        m_branchHint->setStyleSheet(QString());
    }

    const int index = m_branchCombo->findData(QVariant::fromValue<qulonglong>(current));
    m_branchCombo->setCurrentIndex(index >= 0 ? index : 0);
}

void SettingsWindow::applyBranchBinding()
{
    if (!m_branchCombo) {
        return;
    }
    const quint64 id = m_branchCombo->currentData().toULongLong();
    QString name;
    if (id > 0) {
        name = m_branchCombo->currentText();
        // 失效项沿用配置里保存的名称，不把「（已失效）」写进配置
        if (name.endsWith(QStringLiteral("（已失效）"))) {
            name = m_config->branchName();
        }
    }
    if (id == m_config->branchId() && name == m_config->branchName()) {
        return;
    }
    m_config->setBranchId(id);
    m_config->setBranchName(name);
    m_config->save();
    m_cloud->reportPrintersNow();
    if (id > 0) {
        m_branchHint->setText(QStringLiteral("已绑定：%1").arg(name));
        m_branchHint->setStyleSheet(QString());
    } else {
        m_branchHint->setText(kBranchUnboundHint);
        m_branchHint->setStyleSheet(QStringLiteral("color:#c0392b;"));
    }
    if (m_log) {
        const QString ts = QDateTime::currentDateTime().toString(QStringLiteral("HH:mm:ss"));
        const QString line = id > 0 ? QStringLiteral("绑定门店: %1").arg(name)
                                    : QStringLiteral("已取消绑定门店");
        m_log->appendPlainText(QStringLiteral("[%1] %2").arg(ts, line));
    }
}

void SettingsWindow::updateConnectionStatus()
{
    if (!m_loggedIn) {
        m_status->setText(QStringLiteral("● 未登录"));
        m_status->setStyleSheet(QStringLiteral("color:#9ca3af;")); // 灰
    } else if (m_connected) {
        m_status->setText(QStringLiteral("● 已连接云端"));
        m_status->setStyleSheet(QStringLiteral("color:#16a34a;")); // 绿
    } else {
        m_status->setText(QStringLiteral("● 连接断开"));
        m_status->setStyleSheet(QStringLiteral("color:#dc2626;")); // 红
    }
}

void SettingsWindow::updateMeta()
{
    if (!m_metaLogin) {
        return;
    }
    const bool loggedIn = m_cloud->isLoggedIn();
    const QString account = m_config->account();
    m_metaLogin->setText(loggedIn && !account.isEmpty() ? account : QStringLiteral("—"));

    const QDateTime loginAt = m_cloud->loginAt();
    m_metaLoginTime->setText(loggedIn && loginAt.isValid()
                                 ? loginAt.toString(QStringLiteral("yyyy-MM-dd HH:mm:ss"))
                                 : QStringLiteral("—"));

    const qint64 totalSeconds = m_uptime.elapsed() / 1000;
    const qint64 hours = totalSeconds / 3600;
    const qint64 minutes = (totalSeconds % 3600) / 60;
    const qint64 seconds = totalSeconds % 60;
    m_metaUptime->setText(QStringLiteral("%1:%2:%3")
                              .arg(hours, 2, 10, QLatin1Char('0'))
                              .arg(minutes, 2, 10, QLatin1Char('0'))
                              .arg(seconds, 2, 10, QLatin1Char('0')));
}

void SettingsWindow::logout()
{
    const auto answer = QMessageBox::question(
        this, QStringLiteral("退出登录"), QStringLiteral("确定要退出当前账号吗？"),
        QMessageBox::Yes | QMessageBox::No, QMessageBox::No);
    if (answer != QMessageBox::Yes) {
        return;
    }
    m_cloud->logout();
    hide();
    emit loggedOut();
}
