#include "ui/CardSettingsWindow.h"

#include <QCheckBox>
#include <QComboBox>
#include <QDateTime>
#include <QDoubleSpinBox>
#include <QFontMetricsF>
#include <QFrame>
#include <QGridLayout>
#include <QHBoxLayout>
#include <QLabel>
#include <QLineEdit>
#include <QPainter>
#include <QPushButton>
#include <QShowEvent>
#include <QSizePolicy>
#include <QVBoxLayout>

#include "Config.h"
#include "ui/FontDownloadWindow.h"
#include "print/PrinterEnumerator.h"
#include "print/PrintManager.h"
#include "print/TextWrap.h"

namespace {

// 翻折面（装饰面，即“封面”所在半区）。主内容面是相反半区，见 mainFaceRect()。
QRectF foldFaceRect(const QSizeF& sz, const QString& style)
{
    const double w = sz.width();
    const double h = sz.height();
    if (style == QLatin1String("fold_left_right_l")) return QRectF(0, 0, w / 2.0, h);
    if (style == QLatin1String("fold_left_right_r")) return QRectF(w / 2.0, 0, w / 2.0, h);
    if (style == QLatin1String("fold_top_bottom_t")) return QRectF(0, 0, w, h / 2.0);
    if (style == QLatin1String("fold_top_bottom_b")) return QRectF(0, h / 2.0, w, h / 2.0);
    return QRectF();
}

// 主内容面（文字所在半区）。与 CardRenderer::foldContentRect 保持一致。
QRectF mainFaceRect(const QSizeF& sz, const QString& style)
{
    const double w = sz.width();
    const double h = sz.height();
    if (style == QLatin1String("fold_left_right_l")) return QRectF(w / 2.0, 0, w / 2.0, h);
    if (style == QLatin1String("fold_left_right_r")) return QRectF(0, 0, w / 2.0, h);
    if (style == QLatin1String("fold_top_bottom_t")) return QRectF(0, h / 2.0, w, h / 2.0);
    if (style == QLatin1String("fold_top_bottom_b")) return QRectF(0, 0, w, h / 2.0);
    return QRectF(0, 0, w, h);
}

QString foldHint(const QString& style)
{
    if (style == QLatin1String("fold_left_right_l")) return QStringLiteral("封面 ←");
    if (style == QLatin1String("fold_left_right_r")) return QStringLiteral("→ 封面");
    if (style == QLatin1String("fold_top_bottom_t")) return QStringLiteral("↑ 封面");
    if (style == QLatin1String("fold_top_bottom_b")) return QStringLiteral("↓ 封面");
    return QString();
}

} // namespace

// 贺卡预览控件：按 mm 等比缩放，绘制卡片、翻折面与文字（对齐 card.vue 的 card-preview）。
class CardPreviewWidget : public QWidget {
public:
    explicit CardPreviewWidget(QWidget* parent = nullptr) : QWidget(parent)
    {
        setMinimumHeight(340);
        setStyleSheet(QStringLiteral(
            "background:#f8fafc; border:1px dashed #dbe3ee; border-radius:10px;"));
    }

    void setConfig(const CardConfig& c)
    {
        m_config = c;
        update();
    }

    void setText(const QString& text)
    {
        m_text = text;
        update();
    }

protected:
    void paintEvent(QPaintEvent*) override
    {
        QPainter p(this);
        p.setRenderHint(QPainter::Antialiasing, true);
        p.setRenderHint(QPainter::TextAntialiasing, true);

        const double wMm = m_config.widthMm;
        const double hMm = m_config.heightMm;
        const double margin = 28.0;
        const double pxPerMm = qMax(qMin((width() - margin * 2) / wMm, (height() - margin * 2) / hMm), 0.5);

        const QSizeF cardPx(wMm * pxPerMm, hMm * pxPerMm);
        const QPointF topLeft((width() - cardPx.width()) / 2.0, (height() - cardPx.height()) / 2.0);
        const QRectF cardRect(topLeft, cardPx);

        // 阴影
        p.setPen(Qt::NoPen);
        p.setBrush(QColor(0, 0, 0, 32));
        p.drawRect(cardRect.translated(3.0, 5.0));

        // 卡片底色 + 边框
        p.setBrush(Qt::white);
        p.setPen(QPen(QColor(0xe4, 0xe7, 0xed), 1.0));
        p.drawRect(cardRect);

        const QString style = m_config.cardStyle;

        // 翻折面（装饰面）
        if (style != QLatin1String("plain")) {
            const QRectF ff = foldFaceRect(cardPx, style).translated(topLeft);
            p.setBrush(QColor(0xfa, 0xfa, 0xfa));
            p.setPen(QPen(QColor(0xdc, 0xdf, 0xe6), 1.0, Qt::DashLine));
            p.drawRect(ff);

            p.setPen(QColor(0xc0, 0xc4, 0xcc));
            QFont hint = font();
            hint.setPointSizeF(9.0);
            p.setFont(hint);
            p.drawText(ff, Qt::AlignCenter, foldHint(style));
        }

        // 主内容面（减去内容间距）
        QRectF mf = mainFaceRect(cardPx, style).translated(topLeft);
        mf.adjust(m_config.paddingLeft * pxPerMm, m_config.paddingTop * pxPerMm,
                  -m_config.paddingRight * pxPerMm, -m_config.paddingBottom * pxPerMm);

        // 文字：字号随卡片等比缩放（与打印的相对比例一致），自动换行 + 整块垂直居中
        const double fontScreenPx = m_config.fontSizePx / 96.0 * 25.4 * pxPerMm;
        QFont f(m_config.fontFamily);
        f.setPixelSize(qMax(1, qRound(fontScreenPx)));
        p.setFont(f);
        p.setPen(QColor(0x30, 0x31, 0x33));

        QFontMetricsF fm(f);
        const double lineHeightPx = fm.lineSpacing() * m_config.lineHeight;

        const QString sample = m_text;
        const QList<QString> wrapped = wrapText(sample, fm, mf.width());

        const double blockHeight = wrapped.size() * lineHeightPx;
        double top = mf.top() + (mf.height() - blockHeight) / 2.0;
        if (top < mf.top()) {
            top = mf.top();
        }
        for (const QString& seg : wrapped) {
            p.drawText(QRectF(mf.left(), top, mf.width(), lineHeightPx),
                       Qt::AlignVCenter | Qt::TextSingleLine | alignFlag(QStringLiteral("center")),
                       seg);
            top += lineHeightPx;
        }
    }

private:
    CardConfig m_config;
    QString m_text = QStringLiteral("祝您生意兴隆！财源广进！");
};

CardSettingsWindow::CardSettingsWindow(Config* config, PrintManager* printManager, QWidget* parent)
    : QWidget(parent), m_config(config), m_printManager(printManager)
{
    buildUi();
    refreshPrinters();
    loadFromConfig();
}

void CardSettingsWindow::buildUi()
{
    setObjectName(QStringLiteral("cardSettings"));
    setStyleSheet(QStringLiteral(R"QSS(
QWidget#cardSettings { background: transparent; }
QLabel#pageTitle { font-size: 20px; font-weight: 600; color: #111827; }
QLabel#pageSubtitle { font-size: 12px; color: #6b7280; }
QFrame#panel { background: #ffffff; border: 1px solid #e6eaf0; border-radius: 12px; }
QLabel#panelTitle { font-size: 14px; font-weight: 600; color: #111827; }
QLabel#fieldLabel { font-size: 12px; color: #6b7280; }
QLabel#hint { font-size: 12px; color: #9ca3af; }
QLabel#previewMeta { font-size: 12px; color: #4b5563; background: #eef2f7; border-radius: 9px; padding: 3px 9px; }
QPushButton#secondary { background: #ffffff; color: #374151; border: 1px solid #d1d5db; font-weight: 500; padding: 8px 14px; }
QPushButton#secondary:hover { background: #f3f4f6; }
QPushButton#secondary:pressed { background: #e5e7eb; }
QPushButton#secondary:disabled { background: #f9fafb; color: #9ca3af; border-color: #e5e7eb; }
)QSS"));

    auto* root = new QVBoxLayout(this);
    root->setContentsMargins(20, 16, 20, 14);
    root->setSpacing(12);

    auto fieldLabel = [](const QString& text) {
        auto* l = new QLabel(text);
        l->setObjectName(QStringLiteral("fieldLabel"));
        return l;
    };

    // 卡片面板：标题 + 内容区
    auto makePanel = [](const QString& titleText, QVBoxLayout** body) {
        auto* frame = new QFrame();
        frame->setObjectName(QStringLiteral("panel"));
        frame->setFrameShape(QFrame::NoFrame);
        auto* lay = new QVBoxLayout(frame);
        lay->setContentsMargins(14, 12, 14, 12);
        lay->setSpacing(10);
        auto* head = new QLabel(titleText);
        head->setObjectName(QStringLiteral("panelTitle"));
        lay->addWidget(head);
        *body = lay;
        return frame;
    };

    auto* content = new QHBoxLayout();
    content->setSpacing(14);

    // ===== 左侧：设置 =====
    auto* left = new QVBoxLayout();
    left->setSpacing(10);

    // 打印机与纸张
    QVBoxLayout* paperBody = nullptr;
    auto* paperPanel = makePanel(QStringLiteral("打印机与纸张"), &paperBody);
    auto* paperForm = new QGridLayout();
    paperForm->setContentsMargins(0, 0, 0, 0);
    paperForm->setHorizontalSpacing(12);
    paperForm->setVerticalSpacing(8);
    paperForm->setColumnMinimumWidth(0, 76);
    paperForm->setColumnStretch(1, 1);

    int row = 0;
    paperForm->addWidget(fieldLabel(QStringLiteral("打印机")), row, 0);
    m_printer = new QComboBox();
    paperForm->addWidget(m_printer, row++, 1);

    paperForm->addWidget(fieldLabel(QStringLiteral("贺卡尺寸")), row, 0);
    auto* sizeRow = new QHBoxLayout();
    sizeRow->setSpacing(6);
    m_sizeType = new QComboBox();
    m_sizeType->addItem(QStringLiteral("90mm × 90mm"), QStringLiteral("90x90"));
    m_sizeType->addItem(QStringLiteral("100mm × 100mm"), QStringLiteral("100x100"));
    m_sizeType->addItem(QStringLiteral("80mm × 80mm"), QStringLiteral("80x80"));
    m_sizeType->addItem(QStringLiteral("70mm × 70mm"), QStringLiteral("70x70"));
    m_sizeType->addItem(QStringLiteral("自定义"), QStringLiteral("custom"));
    m_customW = new QDoubleSpinBox();
    m_customW->setRange(10.0, 500.0);
    m_customW->setDecimals(1);
    m_customW->setSingleStep(1.0);
    m_customW->setButtonSymbols(QAbstractSpinBox::NoButtons);
    m_customW->setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Fixed);
    m_customH = new QDoubleSpinBox();
    m_customH->setRange(10.0, 500.0);
    m_customH->setDecimals(1);
    m_customH->setSingleStep(1.0);
    m_customH->setButtonSymbols(QAbstractSpinBox::NoButtons);
    m_customH->setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Fixed);
    auto* mul = new QLabel(QStringLiteral("×"));
    mul->setObjectName(QStringLiteral("hint"));
    auto* mm = new QLabel(QStringLiteral("mm"));
    mm->setObjectName(QStringLiteral("hint"));
    sizeRow->addWidget(m_sizeType, 2);
    sizeRow->addWidget(m_customW, 1);
    sizeRow->addWidget(mul);
    sizeRow->addWidget(m_customH, 1);
    sizeRow->addWidget(mm);
    paperForm->addLayout(sizeRow, row++, 1);

    paperForm->addWidget(fieldLabel(QStringLiteral("贺卡样式")), row, 0);
    m_cardStyle = new QComboBox();
    m_cardStyle->addItem(QStringLiteral("普通"), QStringLiteral("plain"));
    m_cardStyle->addItem(QStringLiteral("左右翻折（左）"), QStringLiteral("fold_left_right_l"));
    m_cardStyle->addItem(QStringLiteral("左右翻折（右）"), QStringLiteral("fold_left_right_r"));
    m_cardStyle->addItem(QStringLiteral("上下翻折（上）"), QStringLiteral("fold_top_bottom_t"));
    m_cardStyle->addItem(QStringLiteral("上下翻折（下）"), QStringLiteral("fold_top_bottom_b"));
    paperForm->addWidget(m_cardStyle, row++, 1);
    paperBody->addLayout(paperForm);
    left->addWidget(paperPanel);

    // 文字样式
    QVBoxLayout* textBody = nullptr;
    auto* textPanel = makePanel(QStringLiteral("文字样式"), &textBody);
    auto* textForm = new QGridLayout();
    textForm->setContentsMargins(0, 0, 0, 0);
    textForm->setHorizontalSpacing(12);
    textForm->setVerticalSpacing(8);
    textForm->setColumnMinimumWidth(0, 76);
    textForm->setColumnStretch(1, 1);

    row = 0;
    textForm->addWidget(fieldLabel(QStringLiteral("字体")), row, 0);
    auto* fontRow = new QHBoxLayout();
    fontRow->setSpacing(8);
    m_fontFamily = new QComboBox();
    m_fontFamily->setEditable(true);
    m_fontFamily->setInsertPolicy(QComboBox::NoInsert);
    m_fontFamily->addItem(QStringLiteral("方正字迹-严祖喜行楷简体"));
    m_fontFamily->addItem(QStringLiteral("宋体"));
    m_fontFamily->addItem(QStringLiteral("仿宋"));
    m_fontFamily->addItem(QStringLiteral("微软雅黑"));
    m_fontFamily->addItem(QStringLiteral("楷体"));
    m_fontDownloadBtn = new QPushButton(QStringLiteral("下载字体…"));
    m_fontDownloadBtn->setObjectName(QStringLiteral("secondary"));
    m_fontDownloadBtn->setCursor(Qt::PointingHandCursor);
    fontRow->addWidget(m_fontFamily, 1);
    fontRow->addWidget(m_fontDownloadBtn);
    textForm->addLayout(fontRow, row++, 1);
    connect(m_fontDownloadBtn, &QPushButton::clicked, this, [this] { openFontDownload(); });

    textForm->addWidget(fieldLabel(QStringLiteral("字号 / 行距")), row, 0);
    auto* typeRow = new QHBoxLayout();
    typeRow->setSpacing(8);
    m_fontSize = new QComboBox();
    const int fontSizes[] = { 12, 14, 16, 18, 20, 22, 24, 28, 32, 36, 40 };
    for (int fs : fontSizes) {
        m_fontSize->addItem(QStringLiteral("%1px").arg(fs), fs);
    }
    m_lineHeight = new QComboBox();
    const double lineHeights[] = { 1.0, 1.2, 1.5, 2.0, 2.5, 3.0 };
    for (double lh : lineHeights) {
        m_lineHeight->addItem(QStringLiteral("%1倍行距").arg(lh), lh);
    }
    typeRow->addWidget(m_fontSize, 1);
    typeRow->addWidget(m_lineHeight, 1);
    textForm->addLayout(typeRow, row++, 1);
    textBody->addLayout(textForm);
    left->addWidget(textPanel);

    // 内容与排版
    QVBoxLayout* layoutBody = nullptr;
    auto* layoutPanel = makePanel(QStringLiteral("内容与排版"), &layoutBody);
    auto* layoutForm = new QGridLayout();
    layoutForm->setContentsMargins(0, 0, 0, 0);
    layoutForm->setHorizontalSpacing(8);
    layoutForm->setVerticalSpacing(8);
    layoutForm->setColumnMinimumWidth(0, 76);
    layoutForm->setColumnStretch(1, 1);

    row = 0;
    layoutForm->addWidget(fieldLabel(QStringLiteral("内容间距")), row, 0, Qt::AlignTop);
    auto* padWrap = new QWidget();
    auto* padGrid = new QGridLayout(padWrap);
    padGrid->setContentsMargins(0, 0, 0, 0);
    padGrid->setHorizontalSpacing(8);
    padGrid->setVerticalSpacing(8);
    auto mkPad = [](QDoubleSpinBox*& sb) {
        sb = new QDoubleSpinBox();
        sb->setRange(0.0, 100.0);
        sb->setDecimals(1);
        sb->setSingleStep(1.0);
        sb->setButtonSymbols(QAbstractSpinBox::NoButtons);
        sb->setSuffix(QStringLiteral(" mm"));
        sb->setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Fixed);
    };
    mkPad(m_padTop);
    mkPad(m_padBottom);
    mkPad(m_padLeft);
    mkPad(m_padRight);
    auto padLabel = [](const QString& t) {
        auto* l = new QLabel(t);
        l->setObjectName(QStringLiteral("hint"));
        l->setAlignment(Qt::AlignCenter);
        return l;
    };
    padGrid->addWidget(padLabel(QStringLiteral("上")), 0, 0);
    padGrid->addWidget(m_padTop, 0, 1);
    padGrid->addWidget(padLabel(QStringLiteral("下")), 0, 2);
    padGrid->addWidget(m_padBottom, 0, 3);
    padGrid->addWidget(padLabel(QStringLiteral("左")), 1, 0);
    padGrid->addWidget(m_padLeft, 1, 1);
    padGrid->addWidget(padLabel(QStringLiteral("右")), 1, 2);
    padGrid->addWidget(m_padRight, 1, 3);
    layoutForm->addWidget(padWrap, row++, 1);

    layoutForm->addWidget(fieldLabel(QStringLiteral("特殊字符")), row, 0, Qt::AlignTop);
    auto* filterWrap = new QWidget();
    auto* filterLay = new QVBoxLayout(filterWrap);
    filterLay->setContentsMargins(0, 0, 0, 0);
    filterLay->setSpacing(3);
    m_filter = new QCheckBox(QStringLiteral("过滤 emoji 等无法打印的特殊字符"));
    m_filter->setToolTip(QStringLiteral("开启后，打印时会自动去除 emoji、控制字符等"));
    filterLay->addWidget(m_filter);
    layoutForm->addWidget(filterWrap, row++, 1);
    layoutBody->addLayout(layoutForm);
    left->addWidget(layoutPanel);
    left->addStretch(1);
    content->addLayout(left, 3);

    // ===== 右侧：预览 =====
    auto* previewPanel = new QFrame();
    previewPanel->setObjectName(QStringLiteral("panel"));
    previewPanel->setFrameShape(QFrame::NoFrame);
    auto* pv = new QVBoxLayout(previewPanel);
    pv->setContentsMargins(16, 14, 16, 16);
    pv->setSpacing(10);

    auto* pvHead = new QHBoxLayout();
    auto* pvTitle = new QLabel(QStringLiteral("贺卡预览"));
    pvTitle->setObjectName(QStringLiteral("panelTitle"));
    m_previewMeta = new QLabel();
    m_previewMeta->setObjectName(QStringLiteral("previewMeta"));
    pvHead->addWidget(pvTitle);
    pvHead->addStretch(1);
    pvHead->addWidget(m_previewMeta);
    pv->addLayout(pvHead);

    m_preview = new CardPreviewWidget();
    pv->addWidget(m_preview, 1);

    auto* textRow = new QHBoxLayout();
    textRow->setSpacing(8);
    textRow->addWidget(fieldLabel(QStringLiteral("预览文案")));
    m_previewText = new QLineEdit();
    m_previewText->setText(QStringLiteral("祝您生意兴隆！财源广进！"));
    m_previewText->setPlaceholderText(QStringLiteral("输入预览文字，查看自动换行与居中效果"));
    textRow->addWidget(m_previewText, 1);
    pv->addLayout(textRow);

    auto* pvHint = new QLabel(QStringLiteral("预览为近似效果，实际输出以打印机为准"));
    pvHint->setObjectName(QStringLiteral("hint"));
    pv->addWidget(pvHint);
    content->addWidget(previewPanel, 2);
    root->addLayout(content, 1);

    // ===== 底部操作 =====
    auto* footer = new QHBoxLayout();
    footer->setSpacing(10);
    m_status = new QLabel();
    m_status->setObjectName(QStringLiteral("status"));
    footer->addWidget(m_status, 1);
    m_printTestBtn = new QPushButton(QStringLiteral("打印测试页"));
    m_printTestBtn->setObjectName(QStringLiteral("secondary"));
    m_printTestBtn->setCursor(Qt::PointingHandCursor);
    m_saveBtn = new QPushButton(QStringLiteral("保存设置"));
    m_saveBtn->setCursor(Qt::PointingHandCursor);
    footer->addWidget(m_printTestBtn);
    footer->addWidget(m_saveBtn);
    root->addLayout(footer);

    setMinimumSize(820, 580);

    // ===== 信号 =====
    connect(m_sizeType, QOverload<int>::of(&QComboBox::currentIndexChanged), this,
            [this](int) { onSizeTypeChanged(); });
    connect(m_customW, QOverload<double>::of(&QDoubleSpinBox::valueChanged), this,
            [this](double) { updatePreview(); });
    connect(m_customH, QOverload<double>::of(&QDoubleSpinBox::valueChanged), this,
            [this](double) { updatePreview(); });
    connect(m_cardStyle, QOverload<int>::of(&QComboBox::currentIndexChanged), this,
            [this](int) { updatePreview(); });
    connect(m_fontFamily, QOverload<int>::of(&QComboBox::currentIndexChanged), this,
            [this](int) { updatePreview(); });
    connect(m_fontFamily, &QComboBox::currentTextChanged, this,
            [this](const QString&) { updatePreview(); });
    connect(m_fontSize, QOverload<int>::of(&QComboBox::currentIndexChanged), this,
            [this](int) { updatePreview(); });
    connect(m_lineHeight, QOverload<int>::of(&QComboBox::currentIndexChanged), this,
            [this](int) { updatePreview(); });
    connect(m_padTop, QOverload<double>::of(&QDoubleSpinBox::valueChanged), this,
            [this](double) { updatePreview(); });
    connect(m_padBottom, QOverload<double>::of(&QDoubleSpinBox::valueChanged), this,
            [this](double) { updatePreview(); });
    connect(m_padLeft, QOverload<double>::of(&QDoubleSpinBox::valueChanged), this,
            [this](double) { updatePreview(); });
    connect(m_padRight, QOverload<double>::of(&QDoubleSpinBox::valueChanged), this,
            [this](double) { updatePreview(); });
    connect(m_filter, &QCheckBox::toggled, this, [this](bool) { updatePreview(); });
    connect(m_previewText, &QLineEdit::textChanged, this, [this](const QString&) { updatePreview(); });

    connect(m_printTestBtn, &QPushButton::clicked, this, &CardSettingsWindow::printTest);
    connect(m_saveBtn, &QPushButton::clicked, this, &CardSettingsWindow::saveSettings);
}

void CardSettingsWindow::showEvent(QShowEvent* event)
{
    QWidget::showEvent(event);
    refreshPrinters();
}

void CardSettingsWindow::refreshPrinters()
{
    const QString current = m_printer->currentData().toString();
    m_printer->clear();

    const QList<PrinterInfo> list = PrinterEnumerator::enumerate();
    for (const PrinterInfo& p : list) {
        const QString display = p.isDefault ? (p.name + QStringLiteral("（默认）")) : p.name;
        m_printer->addItem(display, p.name);
    }

    int idx = m_printer->findData(current);
    if (idx < 0) {
        idx = m_printer->findData(m_config->cardPrinterName());
    }
    if (idx < 0 && m_printer->count() > 0) {
        idx = 0;
    }
    m_printer->setCurrentIndex(idx);
}

void CardSettingsWindow::loadFromConfig()
{
    const CardConfig c = m_config->cardConfig();
    const QString sizeType = m_config->cardSizeType();

    int idx = m_sizeType->findData(sizeType);
    m_sizeType->setCurrentIndex(idx >= 0 ? idx : 0);

    m_customW->setValue(c.widthMm);
    m_customH->setValue(c.heightMm);

    int si = m_cardStyle->findData(c.cardStyle);
    m_cardStyle->setCurrentIndex(si >= 0 ? si : 0);

    int fi = m_fontFamily->findText(c.fontFamily);
    if (fi < 0) {
        m_fontFamily->addItem(c.fontFamily);
        fi = m_fontFamily->count() - 1;
    }
    m_fontFamily->setCurrentIndex(fi);

    int fsi = m_fontSize->findData(c.fontSizePx);
    if (fsi < 0) {
        m_fontSize->addItem(QStringLiteral("%1px").arg(c.fontSizePx), c.fontSizePx);
        fsi = m_fontSize->count() - 1;
    }
    m_fontSize->setCurrentIndex(fsi);

    int li = m_lineHeight->findData(c.lineHeight);
    m_lineHeight->setCurrentIndex(li >= 0 ? li : 2); // 默认 1.5 倍行距

    m_padTop->setValue(c.paddingTop);
    m_padBottom->setValue(c.paddingBottom);
    m_padLeft->setValue(c.paddingLeft);
    m_padRight->setValue(c.paddingRight);

    m_filter->setChecked(c.filterSpecialChars);

    onSizeTypeChanged();
    updatePreview();
}

void CardSettingsWindow::onSizeTypeChanged()
{
    const QString st = m_sizeType->currentData().toString();
    const bool custom = (st == QLatin1String("custom"));
    m_customW->setEnabled(custom);
    m_customH->setEnabled(custom);
    if (!custom) {
        const QStringList wh = st.split(QLatin1Char('x'));
        if (wh.size() == 2) {
            m_customW->setValue(wh.at(0).toDouble());
            m_customH->setValue(wh.at(1).toDouble());
        }
    }
    updatePreview();
}

void CardSettingsWindow::collectConfig(CardConfig& out, QString& sizeType) const
{
    sizeType = m_sizeType->currentData().toString();
    if (sizeType == QLatin1String("custom")) {
        out.widthMm = m_customW->value();
        out.heightMm = m_customH->value();
    } else {
        const QStringList wh = sizeType.split(QLatin1Char('x'));
        out.widthMm = wh.size() == 2 ? wh.at(0).toDouble() : 90.0;
        out.heightMm = wh.size() == 2 ? wh.at(1).toDouble() : 90.0;
    }
    out.cardStyle = m_cardStyle->currentData().toString();
    out.fontFamily = m_fontFamily->currentText();
    out.fontSizePx = m_fontSize->currentData().toInt();
    out.lineHeight = m_lineHeight->currentData().toDouble();
    out.paddingTop = m_padTop->value();
    out.paddingBottom = m_padBottom->value();
    out.paddingLeft = m_padLeft->value();
    out.paddingRight = m_padRight->value();
    out.filterSpecialChars = m_filter->isChecked();
}

void CardSettingsWindow::updatePreview()
{
    CardConfig cfg;
    QString sizeType;
    collectConfig(cfg, sizeType);
    m_preview->setText(m_previewText->text());
    m_preview->setConfig(cfg);
    if (m_previewMeta) {
        auto mmText = [](double value) {
            return QString::number(value, 'f', value == double(qRound(value)) ? 0 : 1);
        };
        m_previewMeta->setText(QStringLiteral("%1 × %2 mm · %3")
                                   .arg(mmText(cfg.widthMm))
                                   .arg(mmText(cfg.heightMm))
                                   .arg(m_cardStyle->currentText()));
    }
}

void CardSettingsWindow::printTest()
{
    const QString printerName = m_printer->currentData().toString();
    if (printerName.isEmpty()) {
        m_status->setText(QStringLiteral("请先选择打印机"));
        m_status->setStyleSheet(QStringLiteral("color:#d32f2f; font-size:12px;"));
        return;
    }

    CardConfig cfg;
    QString sizeType;
    collectConfig(cfg, sizeType);

    PrintJob job;
    job.jobId = QStringLiteral("local_test_%1").arg(QDateTime::currentMSecsSinceEpoch());
    job.printerName = printerName;
    job.copies = 1;
    job.config = cfg;
    job.lines = {
        { QStringLiteral("祝您生意兴隆！财源广进！"), QStringLiteral("center") },
    };

    m_printManager->enqueue(job);

    m_status->setText(QStringLiteral("已发送测试页到打印机：%1").arg(printerName));
    m_status->setStyleSheet(QStringLiteral("color:#2e7d32; font-size:12px;"));
}

void CardSettingsWindow::saveSettings()
{
    CardConfig cfg;
    QString sizeType;
    collectConfig(cfg, sizeType);

    m_config->setCardPrinterName(m_printer->currentData().toString());
    m_config->setCardSizeType(sizeType);
    m_config->setCardConfig(cfg);
    m_config->save();

    m_status->setText(QStringLiteral("保存成功"));
    m_status->setStyleSheet(QStringLiteral("color:#2e7d32; font-size:12px;"));
    emit settingsSaved();
}

void CardSettingsWindow::openFontDownload()
{
    if (!m_fontDownload) {
        m_fontDownload = new FontDownloadWindow(m_config->fontListUrl(), this);
        connect(m_fontDownload, &FontDownloadWindow::fontSelected, this, [this](const QString& familyName) {
            if (m_fontFamily->findText(familyName) < 0) {
                m_fontFamily->addItem(familyName);
            }
            m_fontFamily->setCurrentText(familyName);
            updatePreview();
        });
    }
    m_fontDownload->show();
    m_fontDownload->raise();
    m_fontDownload->activateWindow();
}
