#pragma once

#include <QWidget>

#include "print/CardConfig.h"

class QCheckBox;
class QComboBox;
class QDoubleSpinBox;
class QLabel;
class QLineEdit;
class QPushButton;

class Config;
class PrintManager;
class CardPreviewWidget;
class FontDownloadWindow;

// 贺卡样式设置页：尺寸/样式/字体/字号/行距/间距/过滤 + 实时预览 + 打印测试页 + 保存。
// 作为「设置」窗口的标签页使用；贺卡样式以这里为准，SaaS 只读拉取展示。
class CardSettingsWindow : public QWidget {
    Q_OBJECT
public:
    explicit CardSettingsWindow(Config* config, PrintManager* printManager, QWidget* parent = nullptr);

    void refreshPrinters();

signals:
    // 样式/打印机保存后通知云端重报，SaaS 页面无需等下一次刷新
    void settingsSaved();

protected:
    void showEvent(QShowEvent* event) override;

private slots:
    void onSizeTypeChanged();
    void printTest();
    void saveSettings();

private:
    void buildUi();
    void loadFromConfig();
    void collectConfig(CardConfig& out, QString& sizeType) const;
    void updatePreview();
    void openFontDownload();

    Config* m_config = nullptr;
    PrintManager* m_printManager = nullptr;

    QComboBox* m_printer = nullptr;
    QComboBox* m_sizeType = nullptr;
    QDoubleSpinBox* m_customW = nullptr;
    QDoubleSpinBox* m_customH = nullptr;
    QComboBox* m_cardStyle = nullptr;
    QComboBox* m_fontFamily = nullptr;
    QComboBox* m_fontSize = nullptr;
    QComboBox* m_lineHeight = nullptr;
    QDoubleSpinBox* m_padTop = nullptr;
    QDoubleSpinBox* m_padBottom = nullptr;
    QDoubleSpinBox* m_padLeft = nullptr;
    QDoubleSpinBox* m_padRight = nullptr;
    QCheckBox* m_filter = nullptr;
    CardPreviewWidget* m_preview = nullptr;
    QPushButton* m_fontDownloadBtn = nullptr;
    QPushButton* m_printTestBtn = nullptr;
    QPushButton* m_saveBtn = nullptr;
    QLabel* m_status = nullptr;
    QLabel* m_previewMeta = nullptr;
    QLineEdit* m_previewText = nullptr;

    FontDownloadWindow* m_fontDownload = nullptr;
};
