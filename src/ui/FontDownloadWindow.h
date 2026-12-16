#pragma once

#include <QDialog>
#include <QList>

#include "util/FontCatalog.h"

class QLabel;
class QPushButton;
class QScrollArea;
class QVBoxLayout;
class QWidget;
class QNetworkAccessManager;

class FontInstaller;

struct FontRow {
    HandwritingFont font;
    QLabel* name = nullptr;
    QLabel* status = nullptr;
    QPushButton* button = nullptr;
    bool installed = false;
};

// 手写体字体下载窗口：从服务器拉取字体清单，一键下载并安装到本机。
class FontDownloadWindow : public QDialog {
    Q_OBJECT
public:
    explicit FontDownloadWindow(const QString& fontListUrl, QWidget* parent = nullptr);

signals:
    void fontSelected(const QString& familyName);

protected:
    void showEvent(QShowEvent* event) override;

private:
    void buildUi();
    void refreshList();
    void populateRows(const QList<HandwritingFont>& fonts);
    void clearRows();
    void updateSummary();
    void startInstall(int index);
    void downloadAll();
    void showEmptyState(const QString& title, const QString& hint);

    QString m_fontListUrl;
    QNetworkAccessManager* m_nam = nullptr;
    FontInstaller* m_installer = nullptr;
    QVBoxLayout* m_listLayout = nullptr;
    QScrollArea* m_scroll = nullptr;
    QWidget* m_empty = nullptr;
    QLabel* m_emptyTitle = nullptr;
    QLabel* m_emptyHint = nullptr;
    QLabel* m_loading = nullptr;
    QLabel* m_summary = nullptr;
    QList<FontRow> m_rows;
    QPushButton* m_downloadAllBtn = nullptr;
    QPushButton* m_refreshBtn = nullptr;
    bool m_downloadAll = false;
    bool m_loadedOnce = false;
};
