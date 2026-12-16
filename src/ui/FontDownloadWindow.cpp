#include "ui/FontDownloadWindow.h"

#include <QFontDatabase>
#include <QFrame>
#include <QHBoxLayout>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QLabel>
#include <QNetworkAccessManager>
#include <QNetworkReply>
#include <QNetworkRequest>
#include <QPushButton>
#include <QScrollArea>
#include <QShowEvent>
#include <QUrl>
#include <QVBoxLayout>

#include "util/FontInstaller.h"

namespace {
QString formatSize(qint64 bytes)
{
    if (bytes <= 0) {
        return QString();
    }
    if (bytes < 1024) {
        return QStringLiteral("%1 B").arg(bytes);
    }
    if (bytes < 1024 * 1024) {
        return QStringLiteral("%1 KB").arg(bytes / 1024.0, 0, 'f', 1);
    }
    return QStringLiteral("%1 MB").arg(bytes / (1024.0 * 1024.0), 0, 'f', 1);
}
} // namespace

FontDownloadWindow::FontDownloadWindow(const QString& fontListUrl, QWidget* parent)
    : QDialog(parent), m_fontListUrl(fontListUrl)
{
    setWindowTitle(QStringLiteral("手写字体下载"));
    setWindowFlag(Qt::WindowContextHelpButtonHint, false);
    setModal(false);

    m_nam = new QNetworkAccessManager(this);
    m_installer = new FontInstaller(this);
    connect(m_installer, &FontInstaller::finished, this,
            [this](const QString& name, bool ok, const QString& message) {
                FontRow* target = nullptr;
                for (FontRow& row : m_rows) {
                    if (row.font.name == name) {
                        target = &row;
                        break;
                    }
                }
                if (!target) {
                    return;
                }

                target->button->setEnabled(true);
                if (ok) {
                    target->installed = true;
                    target->button->setText(QStringLiteral("选择字体"));
                    target->status->setText(QStringLiteral("已安装"));
                    target->status->setStyleSheet(QStringLiteral("color:#2e7d32;"));
                    target->status->setToolTip(QString());
                    if (target->name) {
                        QFont pf(name, 12);
                        target->name->setFont(pf);
                        target->name->setStyleSheet(QStringLiteral("color:#303133;"));
                        target->name->setToolTip(QStringLiteral("字体预览：%1").arg(name));
                    }
                    updateSummary();
                    emit fontSelected(name);
                } else {
                    target->status->setText(QStringLiteral("下载失败"));
                    target->status->setStyleSheet(QStringLiteral("color:#d32f2f;"));
                    target->status->setToolTip(message);
                }

                if (m_downloadAll) {
                    if (!ok) {
                        m_downloadAll = false;
                        m_downloadAllBtn->setEnabled(true);
                        return;
                    }
                    bool anyLeft = false;
                    for (int i = 0; i < m_rows.size(); ++i) {
                        if (m_rows[i].status->text() == QStringLiteral("未下载")) {
                            startInstall(i);
                            anyLeft = true;
                            break;
                        }
                    }
                    if (!anyLeft) {
                        m_downloadAll = false;
                        m_downloadAllBtn->setEnabled(true);
                    }
                }
            });

    buildUi();
}

void FontDownloadWindow::buildUi()
{
    setObjectName(QStringLiteral("fontDownload"));
    setStyleSheet(QStringLiteral(R"QSS(
QDialog#fontDownload { background: #f4f6fb; }
QLabel#fontHint { font-size: 12px; color: #6b7280; }
QFrame#emptyPanel { background: #f8fafc; border: 1px dashed #dbe3ee; border-radius: 12px; }
QLabel#emptyTitle { font-size: 14px; font-weight: 600; color: #4b5563; }
QLabel#emptyHint { font-size: 12px; color: #9ca3af; }
QPushButton#secondary { background: #ffffff; color: #374151; border: 1px solid #d1d5db; font-weight: 500; padding: 8px 14px; }
QPushButton#secondary:hover { background: #f3f4f6; }
QPushButton#secondary:pressed { background: #e5e7eb; }
)QSS"));

    auto* root = new QVBoxLayout(this);
    root->setContentsMargins(20, 18, 20, 16);
    root->setSpacing(12);

    auto* hint = new QLabel(QStringLiteral("从服务器获取字体清单，点击「下载安装」即可安装到本机。"));
    hint->setObjectName(QStringLiteral("fontHint"));
    hint->setWordWrap(true);
    root->addWidget(hint);

    auto* topBar = new QHBoxLayout();
    topBar->setSpacing(8);
    m_refreshBtn = new QPushButton(QStringLiteral("刷新"));
    m_refreshBtn->setObjectName(QStringLiteral("secondary"));
    m_refreshBtn->setCursor(Qt::PointingHandCursor);
    m_downloadAllBtn = new QPushButton(QStringLiteral("全部下载安装"));
    m_downloadAllBtn->setCursor(Qt::PointingHandCursor);
    topBar->addWidget(m_refreshBtn);
    topBar->addStretch(1);
    topBar->addWidget(m_downloadAllBtn);
    root->addLayout(topBar);
    connect(m_refreshBtn, &QPushButton::clicked, this, &FontDownloadWindow::refreshList);
    connect(m_downloadAllBtn, &QPushButton::clicked, this, &FontDownloadWindow::downloadAll);

    m_summary = new QLabel();
    m_summary->setObjectName(QStringLiteral("fontHint"));
    root->addWidget(m_summary);

    m_loading = new QLabel();
    m_loading->setObjectName(QStringLiteral("fontHint"));
    m_loading->hide();
    root->addWidget(m_loading);

    // 空状态：服务器未配置字体时给出明确说明，而不是一片空白
    m_empty = new QWidget();
    auto* emptyLay = new QVBoxLayout(m_empty);
    emptyLay->setContentsMargins(24, 24, 24, 24);
    emptyLay->setSpacing(8);
    auto* emptyPanel = new QFrame();
    emptyPanel->setObjectName(QStringLiteral("emptyPanel"));
    auto* emptyPanelLay = new QVBoxLayout(emptyPanel);
    emptyPanelLay->setContentsMargins(28, 32, 28, 32);
    emptyPanelLay->setSpacing(10);
    m_emptyTitle = new QLabel(QStringLiteral("暂无可用字体"));
    m_emptyTitle->setObjectName(QStringLiteral("emptyTitle"));
    m_emptyTitle->setAlignment(Qt::AlignCenter);
    m_emptyHint = new QLabel(QStringLiteral("服务器尚未配置可下载字体。你仍可使用系统已安装字体，或联系管理员在后台添加字体清单。"));
    m_emptyHint->setObjectName(QStringLiteral("emptyHint"));
    m_emptyHint->setWordWrap(true);
    m_emptyHint->setAlignment(Qt::AlignCenter);
    auto* emptyRefresh = new QPushButton(QStringLiteral("重新加载"));
    emptyRefresh->setObjectName(QStringLiteral("secondary"));
    emptyRefresh->setCursor(Qt::PointingHandCursor);
    emptyRefresh->setFixedWidth(120);
    auto* emptyBtnRow = new QHBoxLayout();
    emptyBtnRow->addStretch(1);
    emptyBtnRow->addWidget(emptyRefresh);
    emptyBtnRow->addStretch(1);
    emptyPanelLay->addWidget(m_emptyTitle);
    emptyPanelLay->addWidget(m_emptyHint);
    emptyPanelLay->addSpacing(6);
    emptyPanelLay->addLayout(emptyBtnRow);
    emptyLay->addWidget(emptyPanel);
    m_empty->hide();
    root->addWidget(m_empty, 1);
    connect(emptyRefresh, &QPushButton::clicked, this, &FontDownloadWindow::refreshList);

    m_scroll = new QScrollArea();
    m_scroll->setWidgetResizable(true);
    m_scroll->setFrameShape(QFrame::NoFrame);
    m_scroll->setStyleSheet(QStringLiteral("QScrollArea { background: transparent; }"));
    auto* container = new QWidget();
    m_listLayout = new QVBoxLayout(container);
    m_listLayout->setContentsMargins(0, 0, 0, 0);
    m_listLayout->setSpacing(8);
    m_scroll->setWidget(container);
    root->addWidget(m_scroll, 1);

    auto* btns = new QHBoxLayout();
    btns->addStretch(1);
    auto* closeBtn = new QPushButton(QStringLiteral("关闭"));
    closeBtn->setObjectName(QStringLiteral("secondary"));
    closeBtn->setCursor(Qt::PointingHandCursor);
    btns->addWidget(closeBtn);
    root->addLayout(btns);
    connect(closeBtn, &QPushButton::clicked, this, &QDialog::close);

    resize(460, 500);
}

void FontDownloadWindow::showEmptyState(const QString& title, const QString& hint)
{
    m_emptyTitle->setText(title);
    m_emptyHint->setText(hint);
    m_empty->show();
    m_scroll->hide();
    m_loading->hide();
    m_downloadAllBtn->setEnabled(false);
}

void FontDownloadWindow::showEvent(QShowEvent* event)
{
    QDialog::showEvent(event);
    if (!m_loadedOnce) {
        m_loadedOnce = true;
        refreshList();
    }
}

void FontDownloadWindow::refreshList()
{
    m_loading->setText(QStringLiteral("加载字体清单…"));
    m_loading->show();
    m_downloadAllBtn->setEnabled(false);
    if (m_empty) {
        m_empty->hide();
    }
    if (m_scroll) {
        m_scroll->show();
    }

    QNetworkRequest req((QUrl(m_fontListUrl)));
    req.setRawHeader("Accept", "application/json");
    req.setTransferTimeout(15000);

    QNetworkReply* reply = m_nam->get(req);
    connect(reply, &QNetworkReply::finished, this, [this, reply]() {
        reply->deleteLater();
        m_loading->hide();
        m_downloadAllBtn->setEnabled(true);

        if (reply->error() != QNetworkReply::NoError) {
            showEmptyState(QStringLiteral("字体清单加载失败"), reply->errorString());
            return;
        }

        const QJsonDocument jsonDocRoot = QJsonDocument::fromJson(reply->readAll());

        const QJsonObject root = jsonDocRoot.object();
        const QJsonObject data = root.value(QStringLiteral("data")).toObject();
        const QJsonArray arr = data.value(QStringLiteral("fonts")).toArray();

        QList<HandwritingFont> fonts;
        for (const QJsonValue& v : arr) {
            const QJsonObject fo = v.toObject();
            HandwritingFont hf;
            hf.name = fo.value(QStringLiteral("name")).toString();
            hf.url = fo.value(QStringLiteral("url")).toString();
            hf.size = static_cast<qint64>(fo.value(QStringLiteral("size")).toDouble());
            if (!hf.name.isEmpty() && !hf.url.isEmpty()) {
                fonts.append(hf);
            }
        }
        populateRows(fonts);
    });
}

void FontDownloadWindow::populateRows(const QList<HandwritingFont>& fonts)
{
    clearRows();
    if (fonts.isEmpty()) {
        showEmptyState(QStringLiteral("暂无可用字体"),
                       QStringLiteral("服务器尚未配置可下载字体。你仍可使用系统已安装字体，"
                                      "或联系管理员在后台添加字体清单。"));
        return;
    }
    m_empty->hide();
    m_scroll->show();
    m_loading->hide();
    m_downloadAllBtn->setEnabled(true);

    const QStringList installedFamilies = QFontDatabase().families();

    for (const HandwritingFont& hf : fonts) {
        auto* row = new QWidget();
        auto* h = new QHBoxLayout(row);
        h->setContentsMargins(0, 0, 0, 0);
        h->setSpacing(8);

        const bool installed = installedFamilies.contains(hf.name);

        auto* name = new QLabel(hf.name);
        if (installed) {
            // 已安装：用该字体本身渲染名字，直接预览字形效果
            QFont pf(hf.name, 12);
            name->setFont(pf);
            name->setStyleSheet(QStringLiteral("color:#303133;"));
            name->setToolTip(QStringLiteral("字体预览：%1").arg(hf.name));
        } else {
            name->setStyleSheet(QStringLiteral("font-weight:600; color:#303133;"));
        }

        const QString sizeText = formatSize(hf.size);
        auto* sizeLabel = new QLabel(sizeText);
        sizeLabel->setStyleSheet(QStringLiteral("color:#909399;"));

        auto* status = new QLabel();
        auto* btn = new QPushButton();
        if (installed) {
            status->setText(QStringLiteral("已安装"));
            status->setStyleSheet(QStringLiteral("color:#2e7d32;"));
            btn->setText(QStringLiteral("选择字体"));
        } else {
            status->setText(QStringLiteral("未下载"));
            status->setStyleSheet(QStringLiteral("color:#909399;"));
            btn->setText(QStringLiteral("下载安装"));
        }

        h->addWidget(name, 1);
        h->addWidget(sizeLabel);
        h->addWidget(status);
        h->addWidget(btn);
        m_listLayout->addWidget(row);

        FontRow fr;
        fr.font = hf;
        fr.name = name;
        fr.status = status;
        fr.button = btn;
        fr.installed = installed;
        m_rows.append(fr);

        const int idx = m_rows.size() - 1;
        connect(btn, &QPushButton::clicked, this, [this, idx]() {
            if (idx < 0 || idx >= m_rows.size()) {
                return;
            }
            if (m_rows.at(idx).installed) {
                emit fontSelected(m_rows.at(idx).font.name);
                close();
            } else {
                startInstall(idx);
            }
        });
    }
    updateSummary();
    m_listLayout->addStretch(1);
}

void FontDownloadWindow::clearRows()
{
    m_rows.clear();
    while (QLayoutItem* item = m_listLayout->takeAt(0)) {
        if (QWidget* w = item->widget()) {
            delete w;
        }
        delete item;
    }
}

void FontDownloadWindow::updateSummary()
{
    int installedCount = 0;
    for (const FontRow& row : m_rows) {
        if (row.installed) {
            ++installedCount;
        }
    }
    if (m_rows.isEmpty()) {
        m_summary->setText(QString());
    } else {
        m_summary->setText(QStringLiteral("共 %1 个字体，已安装 %2 个").arg(m_rows.size()).arg(installedCount));
    }
}

void FontDownloadWindow::startInstall(int index)
{
    if (index < 0 || index >= m_rows.size()) {
        return;
    }
    FontRow& row = m_rows[index];
    row.button->setEnabled(false);
    row.status->setText(QStringLiteral("下载中…"));
    row.status->setStyleSheet(QStringLiteral("color:#3b82f6;"));
    row.status->setToolTip(QString());
    m_installer->install(row.font.name, row.font.url);
}

void FontDownloadWindow::downloadAll()
{
    m_downloadAll = true;
    m_downloadAllBtn->setEnabled(false);
    for (int i = 0; i < m_rows.size(); ++i) {
        if (m_rows[i].status->text() == QStringLiteral("未下载")) {
            startInstall(i);
            return;
        }
    }
    m_downloadAll = false;
    m_downloadAllBtn->setEnabled(true);
}
