#include <QCoreApplication>
#include "DrawPanel.h"
#include "AnnotationIcon.h"

#include <QPen>
#include <QPainter>
#include <QPainterPathStroker>
#include <QPoint>
#include <QPolygon>
#include <QStaticText>
#include <QTextDocument>
#include <QTextCursor>
#include <QTextCharFormat>
#include <QDebug>
#include <QPushButton>
#include <QButtonGroup>
#include <QFrame>
#include <QHBoxLayout>
#include <QGridLayout>
#include <QLabel>
#include <QMouseEvent>
#include <QKeyEvent>
#include <QApplication>
#include <QPaintEvent>
#include <QTimer>
#include <QTextEdit>
#include <QScrollBar>
#include <QAbstractTextDocumentLayout>
#include <QtMath>
#include <QStyleOptionButton>
#include "core/theme/AppTheme.h"
#include "core/theme/ThemeManager.h"
#include <algorithm>
#include <QScreen>
#include <QVBoxLayout>
#include "core/theme/ThemeIcon.h"
#include "core/theme/UiStyler.h"
#include <QClipboard>
#include "core/settings/SettingModel.h"
#include "modules/capture/pin/PinWidget.h"
#include "modules/capture/screenshot/Screenshot.h"
#include "shared/ui/TextEdit.h"
#include "core/foundation/Constants.h"
#include "core/platform/Util.h"
#include "core/platform/CaptureCursor.h"

#include <opencv2/opencv.hpp>

namespace {
constexpr int ToolbarButtonSize = 32;
constexpr int ToolbarIconSize = 18;
constexpr int CopyButtonMinWidth = 72;
constexpr int CopyButtonContentPadding = 42;
constexpr int PopupPadding = 8;
constexpr int PopupGap = 4;
constexpr int PopupOptionHeight = 30;
DrawMode::Shape lastSelectedShape = DrawMode::Arrow;

class ToolPopup : public QFrame {
public:
    using QFrame::QFrame;
protected:
    void paintEvent(QPaintEvent*) override {
        const auto& tokens = ThemeManager::tokens();
        QPainter painter(this);
        painter.setRenderHint(QPainter::Antialiasing);
        painter.setPen(QPen(tokens.border, 1));
        painter.setBrush(tokens.surfaceRaised);
        painter.drawRoundedRect(QRectF(rect()).adjusted(0.5, 0.5, -0.5, -0.5),
                                Util::scaleSize(10), Util::scaleSize(10));
    }
};

void showToolPopup(QWidget* popup, QWidget* button)
{
    popup->adjustSize();
    const QPoint anchor = button->mapToGlobal(QPoint(0, 0));
    QScreen* target = QGuiApplication::screenAt(anchor);
    const QRect bounds = (target ? target : button->screen())->availableGeometry();
    int y = anchor.y() - popup->height() - Util::scaleSize(6);
    if (y < bounds.top()) y = anchor.y() + button->height() + Util::scaleSize(6);
    popup->move(qBound(bounds.left(), anchor.x(), qMax(bounds.left(), bounds.right() + 1 - popup->width())),
                qBound(bounds.top(), y, qMax(bounds.top(), bounds.bottom() + 1 - popup->height())));
    popup->show();
    popup->raise();
}

class AnnotationButton : public QPushButton
{
public:
    using QPushButton::QPushButton;

protected:
    void paintEvent(QPaintEvent*) override
    {
        const auto& tokens = ThemeManager::tokens();
        QStyleOptionButton option;
        initStyleOption(&option);
        const bool primary = property("uiRole").toString() == QStringLiteral("primary");
        const bool hovered = option.state.testFlag(QStyle::State_MouseOver);
        const bool pressed = option.state.testFlag(QStyle::State_Sunken);
        QColor background = Qt::transparent;
        if (!isEnabled()) background = primary ? tokens.surfaceSubtle : QColor(Qt::transparent);
        else if (primary) background = pressed ? tokens.accentPressed : hovered ? tokens.accentHover : tokens.accent;
        else if (isChecked() || pressed) background = tokens.accentSubtle;
        else if (hovered) background = tokens.border;

        QPainter painter(this);
        painter.setRenderHint(QPainter::Antialiasing);
        // Derive the outline from the final geometry, with one shared radius
        // for both axes. QSS border-radius rounding cannot distort the circle.
        const QRectF surface = QRectF(rect()).adjusted(0.5, 0.5, -0.5, -0.5);
        painter.setPen(hasFocus() ? QPen(tokens.accent, 1) : QPen(Qt::NoPen));
        painter.setBrush(background);
        if (property("popupOption").toBool()) {
            const qreal radius = Util::scaleSize(6);
            painter.drawRoundedRect(surface, radius, radius);
        } else if (!primary) {
            const qreal diameter = qMin(surface.width(), surface.height());
            painter.drawEllipse(QRectF(surface.center().x() - diameter / 2,
                                       surface.center().y() - diameter / 2, diameter, diameter));
        } else {
            painter.drawRoundedRect(surface, surface.height() / 2, surface.height() / 2);
        }

        const int gap = text().isEmpty() ? 0 : Util::scaleSize(6);
        const int textWidth = fontMetrics().horizontalAdvance(text());
        const int contentWidth = iconSize().width() + gap + textWidth;
        const int left = (width() - contentWidth) / 2;
        const QRect iconRect(left, (height() - iconSize().height()) / 2,
                             iconSize().width(), iconSize().height());
        icon().paint(&painter, iconRect, Qt::AlignCenter,
                     isEnabled() ? QIcon::Normal : QIcon::Disabled,
                     isChecked() ? QIcon::On : QIcon::Off);
        if (!text().isEmpty()) {
            painter.setPen(!isEnabled() ? tokens.textDisabled : primary ? QColor(Qt::white) : tokens.textPrimary);
            painter.drawText(QRect(left + iconSize().width() + gap, 0, textWidth, height()),
                             Qt::AlignCenter, text());
        }
    }
};

class MoreToolButton : public QPushButton
{
public:
    using QPushButton::QPushButton;

    int labelWidth() const
    {
        return QFontMetrics(labelFont()).horizontalAdvance(text());
    }

    int widthWithoutLabel() const
    {
        return labelInset() + horizontalPadding();
    }

    int heightForWidth(int width) const override
    {
        const QRect labelBounds(0, 0, qMax(1, width - widthWithoutLabel()), 0);
        const int labelHeight = QFontMetrics(labelFont()).boundingRect(labelBounds, LabelAlignment, text()).height();
        return qMax(Util::scaleSize(PopupOptionHeight), labelHeight + 2 * Util::scaleSize(3));
    }

protected:
    void paintEvent(QPaintEvent*) override
    {
        const auto& tokens = ThemeManager::tokens();
        QPainter painter(this);
        painter.setRenderHint(QPainter::Antialiasing);
        if (isEnabled() && (underMouse() || isDown() || hasFocus())) {
            QColor fill = tokens.textPrimary;
            fill.setAlphaF(isDown() ? 0.14 : 0.08);
            painter.setBrush(fill);
            painter.setPen(hasFocus() ? QPen(tokens.accent, 1) : QPen(Qt::NoPen));
            const QRectF background = QRectF(rect()).adjusted(0.5, 0.5, -0.5, -0.5);
            const qreal radius = background.height() / 2;
            painter.drawRoundedRect(background, radius, radius);
        }

        const QRect iconRect(QPoint(horizontalPadding(), (height() - iconSize().height()) / 2), iconSize());
        icon().paint(&painter, iconRect, Qt::AlignCenter, isEnabled() ? QIcon::Normal : QIcon::Disabled);
        const int verticalPadding = Util::scaleSize(3);
        const QRect labelRect = rect().adjusted(labelInset(), verticalPadding,
                                               -horizontalPadding(), -verticalPadding);
        painter.setFont(labelFont());
        painter.setPen(isEnabled() ? tokens.textSecondary : tokens.textDisabled);
        painter.drawText(labelRect, LabelAlignment, text());
    }

private:
    static constexpr int LabelAlignment = Qt::AlignLeft | Qt::AlignVCenter | Qt::TextWordWrap;

    static int horizontalPadding() { return Util::scaleSize(6); }

    int labelInset() const
    {
        return horizontalPadding() + iconSize().width() + Util::scaleSize(4);
    }

    QFont labelFont() const
    {
        QFont label = font();
        label.setPixelSize(Util::scaleSize(11));
        return label;
    }
};

int mosaicBlockWidth()
{
    return Util::scaleSize(DrawSettings::fontSize() * 1.5);
}

QCursor createMosaicCursor()
{
    const int size = std::min(mosaicBlockWidth(), 30);

    QPixmap pixmap(size, size);
    pixmap.fill(Qt::transparent);

    QPainter painter(&pixmap);
    painter.setRenderHint(QPainter::Antialiasing);
    painter.setBrush(QColor(200, 200, 200, 100));
    painter.setPen(QPen(QColor(100, 100, 100, 200), 1));
    painter.drawEllipse(0, 0, size - 1, size - 1);
    return QCursor(pixmap, size / 2, size / 2);
}

QCursor createPolyLineCursor()
{
    const QPixmap pixmap = CaptureCursor::brush(DrawSettings::penWidth(), DrawSettings::currentColor(),
                                               Util::getScreenScaleFactor());
    return QCursor(pixmap, pixmap.width() / 2, pixmap.height() / 2);
}

}

DrawPanel::DrawPanel(SettingModel* settings, QWidget *parent, QWidget *drawWidget)
    : QWidget(parent), settings_(settings), drawer_(drawWidget)
{
    // Windows requires an explicitly frameless top-level window for per-pixel
    // translucency. Configure it before any child can create a native handle.
    if (!parent) {
        setWindowFlags(Qt::Tool | Qt::FramelessWindowHint | Qt::WindowStaysOnTopHint);
        setAttribute(Qt::WA_TranslucentBackground);
        setAttribute(Qt::WA_ShowWithoutActivating);
    }
    setCursor(Qt::ArrowCursor);
    setMouseTracking(true);
    setupButtonGroup();
    setupPanels();
    setupButtonsAndLayout(parent != nullptr);
    if (drawWidget) drawWidget->installEventFilter(this);
    adjustPos();
}

void DrawPanel::setupButtonGroup()
{
    this->setObjectName("DrawPanel");
    shapeGroup_ = new QButtonGroup(this);
    shapeGroup_->setExclusive(false);
    connect(shapeGroup_, &QButtonGroup::buttonClicked, this, &DrawPanel::onShapeBtnClicked);
}

void DrawPanel::setupPanels()
{
    // 使用通用DPI适配方法调整按钮大小
    const int btnSize = Util::scaleSize(ToolbarButtonSize);
    const int iconSize = Util::scaleSize(ToolbarIconSize);

    pbFont_ = new AnnotationButton(AnnotationIcon::icon("color.png"), "", this);
    pbFont_->setCheckable(true);
    pbFont_->setFixedSize(btnSize, btnSize);
    pbFont_->setIconSize(QSize(iconSize, iconSize));
    pbFont_->setToolTip(QCoreApplication::translate("App", "颜色与线条"));
    UiStyler::setRole(pbFont_, UiRole::IconButton);
    connect(pbFont_, &QPushButton::clicked, this, &DrawPanel::onColorBtnClicked);

    drawSettings_ = new DrawSettings(this);
    drawSettings_->setVisible(false);
    connect(drawSettings_, &DrawSettings::sigChanged, this, &DrawPanel::onSettingChanged);

    toolMessageLabel_ = new QTextEdit(this);
    toolMessageLabel_->setObjectName(QStringLiteral("DrawPanelToolMessage"));
    toolMessageLabel_->setVisible(false);
    toolMessageLabel_->setReadOnly(true);
    toolMessageLabel_->setAcceptRichText(false);
    toolMessageLabel_->setWordWrapMode(QTextOption::WrapAtWordBoundaryOrAnywhere);
    toolMessageLabel_->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    toolMessageLabel_->setVerticalScrollBarPolicy(Qt::ScrollBarAsNeeded);
    toolMessageLabel_->document()->setDocumentMargin(Util::scaleSize(6));
    toolMessageLabel_->installEventFilter(this);
    toolMessageLabel_->viewport()->installEventFilter(this);
    toolMessageLabel_->verticalScrollBar()->installEventFilter(this);

    toolMessageTimer_ = new QTimer(this);
    toolMessageTimer_->setSingleShot(true);
    connect(toolMessageTimer_, &QTimer::timeout, this, [this] {
        if (!messageHovered_) clearToolMessage();
    });
}

void DrawPanel::setupMoreTools(bool hasParent)
{
    moreTools_ = new ToolPopup(this, Qt::Tool | Qt::FramelessWindowHint
                                   | Qt::WindowStaysOnTopHint | Qt::WindowDoesNotAcceptFocus);
    moreTools_->setObjectName(QStringLiteral("DrawPanelMoreTools"));
    moreTools_->setAttribute(Qt::WA_TranslucentBackground);
    moreTools_->setAttribute(Qt::WA_ShowWithoutActivating);
    moreTools_->hide();
    auto* popupLayout = new QVBoxLayout(moreTools_);
    const int padding = Util::scaleSize(PopupPadding);
    popupLayout->setContentsMargins(padding, padding, padding, padding);
    popupLayout->setSpacing(Util::scaleSize(PopupGap));
    auto* title = new QLabel(QCoreApplication::translate("App", "更多图像工具"), moreTools_);
    QFont titleFont = title->font(); titleFont.setBold(true); title->setFont(titleFont);
    popupLayout->addWidget(title);
    auto* toolsLayout = new QGridLayout;
    toolsLayout->setContentsMargins(0, 0, 0, 0);
    toolsLayout->setSpacing(Util::scaleSize(PopupGap));
    popupLayout->addLayout(toolsLayout);
    auto addTool = [&](const QIcon& icon, const QString& label, void (DrawPanel::*action)()) {
        auto* button = new MoreToolButton(icon, label, moreTools_);
        button->setCursor(Qt::PointingHandCursor);
        button->setFocusPolicy(Qt::NoFocus);
        button->setToolTip(label);
        const int index = toolsLayout->count();
        toolsLayout->addWidget(button, index / 2, index % 2);
        connect(button, &QPushButton::clicked, this, [this, action] {
            pbMore_->setChecked(false);
            (this->*action)();
        });
        return button;
    };

    if (hasParent) {
        addTool(AnnotationIcon::icon("scroll-capture"), QCoreApplication::translate("App", "长截图"),
                &DrawPanel::sigLongScreenshot);
        addTool(AnnotationIcon::icon("gif-record"), QCoreApplication::translate("App", "录制 GIF"),
                &DrawPanel::sigGifRecording);
    }
    auto* scanButton = addTool(AnnotationIcon::icon("qr"), QCoreApplication::translate("App", "扫码"),
                               &DrawPanel::sigScanCode);
    scanButton->setToolTip(QCoreApplication::translate("App", "识别二维码/条码"));
    addTool(AnnotationIcon::icon("mosaic.png"), QCoreApplication::translate("App", "智能打码"),
            &DrawPanel::sigSmartMask);
    addTool(ThemeIcon::icon("browser-crop.png"), QCoreApplication::translate("App", "自动裁边"),
            &DrawPanel::sigAutoCrop);
    addTool(AnnotationIcon::icon("color.png"), QCoreApplication::translate("App", "提取主色"),
            &DrawPanel::sigExtractColors);

    connect(pbMore_, &QPushButton::toggled, this, [this](bool expanded) {
        if (expanded) {
            stampPicker_->hide();
            shapePopup_->hide();
            showMoreTools();
        } else moreTools_->hide();
    });
    connect(&drawer_, &Drawer::interactionStarted, this, [this] { pbMore_->setChecked(false); });
}

void DrawPanel::showMoreTools()
{
    int buttonHeight = Util::scaleSize(PopupOptionHeight);
    const auto buttons = moreTools_->findChildren<QPushButton*>();
    for (auto* button : buttons) {
        button->setIconSize(QSize(Util::scaleSize(ToolbarIconSize), Util::scaleSize(ToolbarIconSize)));
        button->setFixedWidth(Util::scaleSize(104));
        buttonHeight = qMax(buttonHeight, static_cast<MoreToolButton*>(button)->heightForWidth(button->width()));
    }
    for (auto* button : buttons) button->setFixedHeight(buttonHeight);
    showToolPopup(moreTools_, pbMore_);
}

void DrawPanel::setupButtonsAndLayout(bool hasParent)
{
    // 使用通用DPI适配方法计算尺寸
    const int btnSize = Util::scaleSize(ToolbarButtonSize);
    const int iconSize = Util::scaleSize(ToolbarIconSize);

    auto createSeparator = [this, btnSize]() -> QFrame* {
        auto* separator = new QFrame(this);
        separator->setObjectName(QStringLiteral("DrawPanelSeparator"));
        separator->setFixedSize(Util::scaleSize(1), qMax(1, btnSize - Util::scaleSize(12)));
        return separator;
    };

    auto createShapeBtn = [this, btnSize, iconSize](const QString &iconName, const QString &tooltip) -> QPushButton* {
        QPushButton* pb = new AnnotationButton(
            AnnotationIcon::icon(iconName), "", this);
        pb->setToolTip(tooltip);
        pb->setCheckable(true);
        pb->setFixedSize(btnSize, btnSize);
        pb->setIconSize(QSize(iconSize, iconSize));
        UiStyler::setRole(pb, UiRole::IconButton);
        shapeGroup_->addButton(pb);
        return pb;
    };

    auto createActionBtn = [this, btnSize, iconSize](const QString &iconName, const QString &tooltip) -> QPushButton* {
        QPushButton* pb = new AnnotationButton(
            AnnotationIcon::icon(iconName), "", this);
        pb->setToolTip(tooltip);
        pb->setFixedSize(btnSize, btnSize);
        pb->setIconSize(QSize(iconSize, iconSize));
        UiStyler::setRole(pb, UiRole::IconButton);
        return pb;
    };

    QPushButton* pbPolyLine = createShapeBtn("polyline.png", QCoreApplication::translate("App", "折线"));
    QPushButton* pbLine = createShapeBtn("line.png", QCoreApplication::translate("App", "直线"));
    QPushButton* pbArrow = createShapeBtn("arrow.png", QCoreApplication::translate("App", "箭头"));
    QPushButton* pbRectangle = createShapeBtn("rectangle.png", QCoreApplication::translate("App", "矩形"));
    QPushButton* pbEllipse = createShapeBtn("ellipse.png", QCoreApplication::translate("App", "椭圆"));
    QPushButton* pbHighlighter = createShapeBtn("highlighter", QCoreApplication::translate("App", "荧光笔"));
    pbHighlighter->setObjectName(QStringLiteral("DrawPanelHighlighterButton"));
    QPushButton* pbText = createShapeBtn("text.png", QCoreApplication::translate("App", "文本（Ctrl+Enter 完成，Esc 取消）"));

    QPushButton* pbMosaic = createShapeBtn("mosaic.png", QCoreApplication::translate("App", "马赛克"));
    pbStamp_ = createShapeBtn("stamp", QCoreApplication::translate("App", "图章"));
    pbStamp_->setObjectName(QStringLiteral("DrawPanelStampButton"));
    setupStampPicker();
    pbMore_ = createActionBtn("image-tools", QCoreApplication::translate("App", "更多图像工具"));
    pbMore_->setObjectName(QStringLiteral("DrawPanelMoreButton"));
    pbMore_->setCheckable(true);
    setupMoreTools(hasParent);

    QPushButton* pbUndo = createActionBtn("undo.png", QCoreApplication::translate("App", "撤销"));
    QPushButton* pbSticker = createActionBtn("pin.png", QCoreApplication::translate("App", "贴图"));
    QPushButton* pbOcr = createActionBtn("ocr", QCoreApplication::translate("App", "进入选字模式"));
    pbOcr->setToolTip(QCoreApplication::translate("App", "进入选字模式"));
    pbOcr->setFixedSize(btnSize, btnSize);
    pbOcr->setVisible(settings_ && settings_->paddleOcrConfig().enabled);
    QPushButton* pbSave = createActionBtn("save.png", QCoreApplication::translate("App", "保存"));
    QPushButton* pbFinished = createActionBtn("clipboard.png", QCoreApplication::translate("App", "剪切板"));
    pbFinished->setObjectName(QStringLiteral("DrawPanelCopyButton"));
    pbFinished->setText(QCoreApplication::translate("App", "复制"));
    pbFinished->setToolTip(QCoreApplication::translate("App", "复制") + QStringLiteral(" (Ctrl+C)"));
    pbFinished->setIcon(AnnotationIcon::icon("clipboard.png", true));
    UiStyler::setRole(pbFinished, UiRole::PrimaryButton);

    connect(pbUndo, &QPushButton::clicked, &drawer_, &Drawer::undo);
    connect(pbSticker, &QPushButton::clicked, this, &DrawPanel::sigSticker);
    connect(pbOcr, &QPushButton::clicked, this, &DrawPanel::sigOcr);
    connect(pbSave, &QPushButton::clicked, this, &DrawPanel::sigSave);
    connect(pbFinished, &QPushButton::clicked, this, &DrawPanel::sigFinished);

    DrawMode polylineMode(DrawMode::PolyLine);
    DrawMode lineMode(DrawMode::Line);
    DrawMode arrowMode(DrawMode::Arrow);
    arrowMode.pen().setStyle(Qt::NoPen);
    arrowMode.brush().setStyle(Qt::SolidPattern);
    DrawMode rectangleMode(DrawMode::Rectangle);
    DrawMode ellipseMode(DrawMode::Ellipse);
    DrawMode textMode(DrawMode::Text);
    DrawMode mosaicMode(DrawMode::Mosaic);
    btns_.push_back(qMakePair(pbPolyLine, polylineMode));
    btns_.push_back(qMakePair(pbLine, lineMode));
    btns_.push_back(qMakePair(pbArrow, arrowMode));
    btns_.push_back(qMakePair(pbRectangle, rectangleMode));
    btns_.push_back(qMakePair(pbEllipse, ellipseMode));
    btns_.push_back(qMakePair(pbHighlighter, DrawMode(DrawMode::Highlighter)));
    btns_.push_back(qMakePair(pbText, textMode));
    btns_.push_back(qMakePair(pbMosaic, mosaicMode));
    btns_.push_back(qMakePair(pbStamp_, DrawMode(DrawMode::Stamp)));
    pbShapes_ = createActionBtn("shapes", QCoreApplication::translate("App", "形状"));
    pbShapes_->setObjectName(QStringLiteral("DrawPanelShapesButton"));
    pbShapes_->setCheckable(true);
    lastShapeButton_ = pbArrow;
    for (const auto& entry : btns_) {
        if (entry.second.shape() == lastSelectedShape) {
            lastShapeButton_ = entry.first;
            break;
        }
    }
    setupShapePopup({pbArrow, pbRectangle, pbPolyLine, pbLine, pbEllipse, pbHighlighter});
    pbEllipse->setToolTip(QCoreApplication::translate("App", "椭圆（按住 Shift 绘制正圆）"));

    auto* hLayout = new QHBoxLayout();
    toolbarLayout_ = hLayout;
    hLayout->setContentsMargins(Util::scaleSize(8), Util::scaleSize(6),
                                Util::scaleSize(8), Util::scaleSize(6));
    hLayout->setSpacing(Util::scaleSize(2));
    hLayout->addWidget(pbFont_);
    hLayout->addWidget(pbShapes_);
    hLayout->addWidget(pbText);
    hLayout->addWidget(pbMosaic);
    hLayout->addWidget(pbStamp_);
    hLayout->addWidget(pbUndo);
    hLayout->addWidget(createSeparator(), 0, Qt::AlignVCenter);
    hLayout->addWidget(pbMore_);
    hLayout->addWidget(pbOcr);
    hLayout->addWidget(createSeparator(), 0, Qt::AlignVCenter);
    hLayout->addWidget(pbSticker);
    hLayout->addWidget(pbSave);
    hLayout->addWidget(pbFinished);

    QVBoxLayout *mLayout = new QVBoxLayout(this);
    // The panel owns its height. Letting the layout also impose a native
    // minimum size can preserve the previous result banner's height on Windows.
    mLayout->setSizeConstraint(QLayout::SetNoConstraint);
    mLayout->setContentsMargins(0, 2, 0, 0);
    mLayout->setSpacing(0);
    mLayout->addLayout(hLayout);
    auto* settingsRow = new QHBoxLayout();
    settingsRow->setContentsMargins(Util::scaleSize(16), 0, Util::scaleSize(16), 0);
    settingsRow->addWidget(drawSettings_);
    settingsRow->addStretch();
    mLayout->addLayout(settingsRow);
    auto* messageRow = new QHBoxLayout();
    messageRow->setContentsMargins(Util::scaleSize(16), 0, Util::scaleSize(16), 0);
    messageRow->addWidget(toolMessageLabel_);
    mLayout->addLayout(messageRow);
    mLayout->addStretch();

    // Polish first: stylesheet minimum sizes must not override the hit areas.
    for (auto* button : findChildren<QPushButton*>(QString(), Qt::FindDirectChildrenOnly)) {
        button->setCursor(Qt::PointingHandCursor);
        button->setAccessibleName(button->toolTip());
        button->ensurePolished();
        const int buttonWidth = button == pbFinished
            ? qMax(Util::scaleSize(CopyButtonMinWidth), button->fontMetrics().horizontalAdvance(button->text()) + Util::scaleSize(CopyButtonContentPadding))
            : btnSize;
        button->setFixedSize(buttonWidth, btnSize);
    }

    if (!hasParent) {
        pbSticker->hide();
    }
}

void DrawPanel::setupShapePopup(const QList<QPushButton*>& buttons)
{
    shapePopup_ = new ToolPopup(this, Qt::Tool | Qt::FramelessWindowHint
                                    | Qt::WindowStaysOnTopHint | Qt::WindowDoesNotAcceptFocus);
    shapePopup_->setObjectName(QStringLiteral("DrawPanelShapePopup"));
    shapePopup_->setAttribute(Qt::WA_TranslucentBackground);
    shapePopup_->setAttribute(Qt::WA_ShowWithoutActivating);
    auto* layout = new QVBoxLayout(shapePopup_);
    const int padding = Util::scaleSize(PopupPadding);
    layout->setContentsMargins(padding, padding, padding, padding);
    layout->setSpacing(Util::scaleSize(PopupGap));
    auto* title = new QLabel(QCoreApplication::translate("App", "形状"), shapePopup_);
    QFont font = title->font(); font.setBold(true); title->setFont(font);
    layout->addWidget(title);
    auto* grid = new QGridLayout;
    grid->setContentsMargins(0, 0, 0, 0);
    grid->setSpacing(Util::scaleSize(PopupGap));
    layout->addLayout(grid);
    for (int i = 0; i < buttons.size(); ++i) {
        auto* button = buttons.at(i);
        button->setParent(shapePopup_);
        button->setProperty("popupOption", true);
        button->setText(button->toolTip());
        button->setAccessibleName(button->text());
        button->setFocusPolicy(Qt::NoFocus);
        button->setCursor(Qt::PointingHandCursor);
        grid->addWidget(button, i / 2, i % 2);
    }
    connect(pbShapes_, &QPushButton::clicked, this, [this] {
        const bool wasVisible = shapePopup_->isVisible();
        stampPicker_->hide();
        pbMore_->setChecked(false);
        if (lastShapeButton_) onShapeBtnClicked(lastShapeButton_);
        if (wasVisible) shapePopup_->hide();
        else {
            int width = Util::scaleSize(88);
            const auto buttons = shapePopup_->findChildren<QPushButton*>();
            for (auto* button : buttons)
                width = qMax(width, button->fontMetrics().horizontalAdvance(button->text()) + Util::scaleSize(46));
            for (auto* button : buttons) {
                button->setFixedSize(width, Util::scaleSize(PopupOptionHeight));
                button->setIconSize(QSize(Util::scaleSize(ToolbarIconSize), Util::scaleSize(ToolbarIconSize)));
            }
            showToolPopup(shapePopup_, pbShapes_);
        }
        syncShapeButton();
    });
    connect(&drawer_, &Drawer::interactionStarted, this, [this] {
        shapePopup_->hide();
        syncShapeButton();
    });
}

void DrawPanel::syncShapeButton()
{
    bool selected = false;
    for (const auto& entry : btns_) {
        if (entry.first->parentWidget() == shapePopup_ && entry.first->isChecked()) {
            selected = true;
            break;
        }
    }
    pbShapes_->setChecked(selected);
}

void DrawPanel::setupStampPicker()
{
    stampPicker_ = new ToolPopup(this, Qt::Tool | Qt::FramelessWindowHint
                                   | Qt::WindowStaysOnTopHint | Qt::WindowDoesNotAcceptFocus);
    stampPicker_->setObjectName(QStringLiteral("DrawPanelStampPicker"));
    stampPicker_->setAttribute(Qt::WA_TranslucentBackground);
    stampPicker_->setAttribute(Qt::WA_ShowWithoutActivating);
    auto* layout = new QVBoxLayout(stampPicker_);
    const int padding = Util::scaleSize(PopupPadding);
    layout->setContentsMargins(padding, padding, padding, padding);
    layout->setSpacing(Util::scaleSize(PopupGap));
    auto* choices = new QButtonGroup(stampPicker_);
    choices->setExclusive(true);
    auto addRow = [&](const QString& title, const QList<QPair<Stamp::Kind, QColor>>& items) {
        auto* label = new QLabel(title, stampPicker_);
        QFont font = label->font(); font.setBold(true); label->setFont(font);
        layout->addWidget(label);
        auto* row = new QHBoxLayout;
        row->setContentsMargins(0, 0, 0, 0);
        row->setSpacing(Util::scaleSize(PopupGap));
        for (const auto& item : items) {
            auto* button = new QPushButton(stampPicker_);
            button->setObjectName(QStringLiteral("stampChoice%1").arg(choices->buttons().size()));
            button->setProperty("stampKind", int(item.first));
            button->setProperty("stampColor", item.second);
            button->setCheckable(true);
            button->setFocusPolicy(Qt::NoFocus);
            button->setCursor(Qt::PointingHandCursor);
            button->setFixedSize(Util::scaleSize(32), Util::scaleSize(32));
            button->setIconSize(QSize(Util::scaleSize(24), Util::scaleSize(24)));
            const QStringList names = {QCoreApplication::translate("App", "数字图章"),
                QCoreApplication::translate("App", "旗帜"), QCoreApplication::translate("App", "爱心"),
                QCoreApplication::translate("App", "图钉"), QCoreApplication::translate("App", "圆头图钉")};
            button->setToolTip(names.at(item.first));
            button->setAccessibleName(names.at(item.first));
            choices->addButton(button);
            if (choices->buttons().size() == 1) button->setChecked(true);
            row->addWidget(button);
            connect(button, &QPushButton::clicked, this, [this, item] {
                for (auto& entry : btns_) {
                    if (entry.first == pbStamp_) entry.second.setStamp(item.first, item.second);
                }
                uncheckOtherButtons(pbStamp_);
                pbStamp_->setChecked(true);
                drawer_.setMode(getMode());
                stampPicker_->hide();
            });
        }
        layout->addLayout(row);
    };
    addRow(QCoreApplication::translate("App", "数字"), {
        {Stamp::Number, QColor("#DC3545")}, {Stamp::Number, QColor("#FF7010")},
        {Stamp::Number, QColor("#319B39")}, {Stamp::Number, QColor("#00AEDB")}});
    addRow(QCoreApplication::translate("App", "表情符号"), {
        {Stamp::Flag, QColor("#FF343B")}, {Stamp::Heart, QColor("#FF304F")},
        {Stamp::Pushpin, QColor("#FF304F")}, {Stamp::MapPin, QColor("#FF1090")}});
    connect(&drawer_, &Drawer::interactionStarted, stampPicker_, &QWidget::hide);
}

void DrawPanel::showStampPicker()
{
    const auto& tokens = ThemeManager::tokens();
    stampPicker_->setStyleSheet(QStringLiteral(
        "QFrame#DrawPanelStampPicker { background: %1; border: 1px solid %2; border-radius: 10px; }"
        "QLabel { color: %3; background: transparent; border: none; }"
        "QPushButton { background: transparent; border: 1px solid transparent; border-radius: 5px; padding: 0; min-height: 0; }"
        "QPushButton:hover { background: %4; }"
        "QPushButton:checked { background: %4; border-color: %5; }")
        .arg(tokens.surfaceRaised.name(), tokens.border.name(), tokens.textPrimary.name(),
             tokens.accentSubtle.name(), tokens.accent.name()));
    for (auto* button : stampPicker_->findChildren<QPushButton*>()) {
        const qreal dpr = button->devicePixelRatioF();
        QPixmap icon = QPixmap::fromImage(Stamp::image(
            static_cast<Stamp::Kind>(button->property("stampKind").toInt()),
            button->property("stampColor").value<QColor>(), drawer_.nextStampNumber(), qRound(Util::scaleSize(24) * dpr)));
        icon.setDevicePixelRatio(dpr);
        button->setIcon(icon);
    }
    pbMore_->setChecked(false);
    showToolPopup(stampPicker_, pbStamp_);
}

DrawMode DrawPanel::getMode()
{
    DrawMode mode;
    for (const auto &buttonModePair : btns_) {
        if (!buttonModePair.second.isNone() && buttonModePair.first->isChecked()) {
            mode = buttonModePair.second;
            break;
        }
    }

    applyCurrentStyle(mode);
    mode.updateCursor();
    return mode;
}

void DrawPanel::applyCurrentStyle(DrawMode &mode) const
{
    mode.pen().setColor(DrawSettings::currentColor());
    mode.pen().setWidth(DrawSettings::penWidth());
    if (mode.shape() == DrawMode::Highlighter)
        mode.pen().setWidth(Util::scaleSize(qMax(12, DrawSettings::penWidth() * 5)));
    mode.brush().setColor(DrawSettings::currentColor());
    mode.font().setPixelSize(DrawSettings::fontSize());
}

void DrawPanel::refreshPanelSize()
{
    // Keep the existing 2px visual gap inside the toolbar's mouse region.
    // Its window starts immediately outside the selection, never over its edge.
    constexpr int bridge = 2;
    const bool hasMessage = !toolMessageLabel_->isHidden();
    const bool hasDetails = !drawSettings_->isHidden() || hasMessage;
    const int bottomPadding = hasDetails
        ? Util::scaleSize(hasMessage ? 16 : (!drawSettings_->isHidden() ? 12 : 7))
        : 0;
    layout()->setContentsMargins(0, aboveSelection_ ? 0 : bridge,
                                 0, bottomPadding + (aboveSelection_ ? bridge : 0));
    int panelWidth = toolbarLayout_->sizeHint().width();
    if (hasMessage) {
        const int minMsgWidth = Util::scaleSize(280);
        const int maxMsgWidth = referRect_.isValid()
            ? qMax(minMsgWidth, qMin(referRect_.width(), Util::scaleSize(420)))
            : Util::scaleSize(360);
        const int horizontalPadding = Util::scaleSize(32);
        panelWidth = qMax(panelWidth, maxMsgWidth + horizontalPadding);
        const int msgWidth = panelWidth - horizontalPadding;
        toolMessageLabel_->setFixedWidth(msgWidth);
        // Reserve scrollbar width while measuring so wrapping is stable when
        // the content crosses the height cap.
        const int scrollbarWidth = style()->pixelMetric(QStyle::PM_ScrollBarExtent);
        toolMessageLabel_->document()->setTextWidth(qMax(1, msgWidth - scrollbarWidth - 2 * toolMessageLabel_->frameWidth()));
        const int contentHeight = qCeil(toolMessageLabel_->document()->documentLayout()->documentSize().height())
            + 2 * toolMessageLabel_->frameWidth();
        const int messageHeight = qBound(Util::scaleSize(32), contentHeight, Util::scaleSize(160));
        toolMessageLabel_->setFixedHeight(messageHeight);
    }
    // Refresh the size hint before Windows handles the native resize request;
    // otherwise its old minimum height can reject shrinking a floating panel.
    layout()->invalidate();
    layout()->activate();
    setFixedSize(panelWidth, layout()->sizeHint().height());
}

void DrawPanel::showToolMessage(const QString& message, bool isError)
{
    if (!toolMessageLabel_) {
        return;
    }

    const ThemeTokens& tokens = ThemeManager::tokens();
    const QColor tone = isError ? tokens.danger : tokens.success;
    QColor background = tone;
    background.setAlpha(tokens.theme == AppTheme::Dark ? 48 : 24);

    toolMessageLabel_->setStyleSheet(
        QStringLiteral("QTextEdit#DrawPanelToolMessage {"
                       " background-color:%1; color:%2;"
                       " border-top:1px solid %3; font-size:%4px; }")
            .arg(background.name(QColor::HexArgb), tone.name(), tokens.border.name())
            .arg(Util::scaleSize(12)));
    toolMessageLabel_->setPlainText(message);
    toolMessageLabel_->setVisible(true);
    toolMessageLabel_->setToolTip(isError ? QString() : QCoreApplication::translate("App", "可选中提示文字进行复制"));
    adjustPos();

    if (toolMessageTimer_) {
        toolMessageTimer_->stop();
        toolMessageTimer_->setInterval(isError ? 3500 : 8000);
        messageHovered_ = toolMessageLabel_->isVisible()
            && toolMessageLabel_->rect().contains(toolMessageLabel_->mapFromGlobal(QCursor::pos()));
        if (!messageHovered_) toolMessageTimer_->start();
    }
}

void DrawPanel::clearToolMessage()
{
    if (!toolMessageLabel_ || toolMessageLabel_->isHidden()) {
        return;
    }
    if (toolMessageTimer_) toolMessageTimer_->stop();
    messageHovered_ = false;
    toolMessageLabel_->clear();
    toolMessageLabel_->setVisible(false);
    toolMessageLabel_->setToolTip(QString());
    adjustPos();
}

void DrawPanel::adjustPos()
{
    double& lastScaleFactor = lastScaleFactor_;
    double currentScale = Util::getScreenScaleFactor();
    if (qAbs(currentScale - lastScaleFactor) > 0.01) {
        lastScaleFactor = currentScale;
        
        const int btnSize = Util::scaleSize(ToolbarButtonSize);
        const int iconSize = Util::scaleSize(ToolbarIconSize);
        
        QList<QPushButton*> btns = this->findChildren<QPushButton*>();
        for (QPushButton* btn : btns) {
            if (moreTools_->isAncestorOf(btn)) {
                btn->setIconSize(QSize(iconSize, iconSize));
            }
            if (btn->parent() == this) {
                const int buttonWidth = btn->objectName() == QStringLiteral("DrawPanelCopyButton")
                    ? qMax(Util::scaleSize(CopyButtonMinWidth), btn->fontMetrics().horizontalAdvance(btn->text()) + Util::scaleSize(CopyButtonContentPadding))
                    : btnSize;
                btn->setFixedSize(buttonWidth, btnSize);
                if (!btn->icon().isNull()) {
                    const int baseIconSize = btn->property("iconBaseSize").toInt();
                    const int adjustedIconSize = baseIconSize > 0
                        ? Util::scaleSize(baseIconSize) : iconSize;
                    btn->setIconSize(QSize(adjustedIconSize, adjustedIconSize));
                }
            }
        }
        
        if (drawSettings_) {
            drawSettings_->rescaleForDpi();
        }
    }
    QRect bounds;
    if (parentWidget()) {
        bounds = parentWidget()->rect();
    } else {
        QScreen* targetScreen = QGuiApplication::screenAt(referRect_.center());
        bounds = (targetScreen ? targetScreen : screen())->geometry();
    }
    refreshPanelSize();
    if (!referRect_.isValid()) {
        return;
    }
    const int belowY = referRect_.bottom() + 1;
    const int spaceBelow = bounds.bottom() + 1 - belowY;
    const int spaceAbove = referRect_.top() - bounds.top();
    const bool above = height() > spaceBelow && spaceAbove > spaceBelow;
    if (aboveSelection_ != above) {
        aboveSelection_ = above;
        refreshPanelSize();
        update();
    }
    const int x = qBound(bounds.left(), referRect_.right() + 1 - width(),
                         qMax(bounds.left(), bounds.right() + 1 - width()));
    const int y = qBound(bounds.top(), above ? referRect_.top() - height() : belowY,
                         qMax(bounds.top(), bounds.bottom() + 1 - height()));
    move(x, y);
}

Drawer* DrawPanel::drawer()
{
    return &drawer_;
}

void DrawPanel::cancelChecked()
{
    pbMore_->setChecked(false);
    shapePopup_->hide();
    stampPicker_->hide();
    for (const auto &buttonModePair : btns_) {
        if (!buttonModePair.first->isChecked()) {
            continue;
        }
        buttonModePair.first->setChecked(false);
        drawer_.setMode(DrawMode(DrawMode::None));
        break;
    }
    syncShapeButton();
}

int DrawPanel::fontSize()
{
    return DrawSettings::fontSize();
}

QColor DrawPanel::currentColor()
{
    return DrawSettings::currentColor();
}

void DrawPanel::onReferRectChanged(const QRect &rect)
{
    referRect_ = rect;
    drawer_.setDrawRect(rect);
    adjustPos();
}

void DrawPanel::onShapeBtnClicked(QAbstractButton* btn)
{
    shapePopup_->hide();
    if (btn->parentWidget() == shapePopup_) {
        lastShapeButton_ = btn;
        for (const auto& entry : btns_) {
            if (entry.first == btn) {
                lastSelectedShape = entry.second.shape();
                break;
            }
        }
        btn->setChecked(true);
    }
    const bool pickerWasVisible = stampPicker_->isVisible();
    stampPicker_->hide();
    if (btn == pbStamp_) {
        uncheckOtherButtons(btn);
        // Clicking the active tool opens its palette again without losing the mode.
        pbStamp_->setChecked(true);
        drawer_.setMode(getMode());
        if (!pickerWasVisible) showStampPicker();
        return;
    }
    uncheckOtherButtons(btn);

    if (btn->isChecked()) {
        drawer_.setMode(getMode());
    } else {
        drawer_.setMode(DrawMode(DrawMode::None));
    }
}

void DrawPanel::uncheckOtherButtons(QAbstractButton *checkedButton)
{
    for (const auto &buttonModePair : btns_) {
        if (buttonModePair.first != checkedButton && buttonModePair.first->isChecked()) {
            buttonModePair.first->setChecked(false);
        }
    }
    syncShapeButton();
}

void DrawPanel::onColorBtnClicked()
{
    shapePopup_->hide();
    pbMore_->setChecked(false);
    stampPicker_->hide();
    drawSettings_->setVisible(!drawSettings_->isVisible());
    pbFont_->setChecked(drawSettings_->isVisible());
    adjustPos();
}

void DrawPanel::onSettingChanged(int fontSize, QColor color)
{
    drawer_.setMode(getMode());
}

void DrawPanel::paintEvent(QPaintEvent *event)
{
    QPainter painter(this);
    if (isWindow()) {
        // Clear the alpha outside the rounded surface on every repaint,
        // including after the settings/result area changes the window size.
        painter.setCompositionMode(QPainter::CompositionMode_Source);
        painter.fillRect(rect(), Qt::transparent);
        painter.setCompositionMode(QPainter::CompositionMode_SourceOver);
    }
    painter.setRenderHint(QPainter::Antialiasing);
    const ThemeTokens& tokens = ThemeManager::tokens();
    const qreal inset = Util::scaleSize(4);
    const QRectF surface = QRectF(rect()).adjusted(inset, inset + (aboveSelection_ ? 0 : 2),
                                                 -inset, -inset - (aboveSelection_ ? 2 : 0));
    const qreal radius = Util::scaleSize(18);
    painter.setPen(Qt::NoPen);
    QColor shadow = tokens.shadow;
    shadow.setAlpha(tokens.theme == AppTheme::Dark ? 50 : 14);
    painter.setBrush(shadow);
    painter.drawRoundedRect(surface.adjusted(-1, 1, 1, 3), radius, radius);
    painter.setPen(QPen(tokens.border, 1));
    painter.setBrush(tokens.theme == AppTheme::Light ? QColor(QStringLiteral("#EDF2FA")) : tokens.surfaceRaised);
    painter.drawRoundedRect(surface, radius, radius);
}

void DrawPanel::showEvent(QShowEvent *event)
{
    QWidget::showEvent(event);
    adjustPos();
}

void DrawPanel::hideEvent(QHideEvent *event)
{
    shapePopup_->hide();
    stampPicker_->hide();
    pbMore_->setChecked(false);
    clearToolMessage();
    QWidget::hideEvent(event);
}

void DrawPanel::mouseReleaseEvent(QMouseEvent*event)
{
    event->accept();
}

void DrawPanel::mousePressEvent(QMouseEvent* event)
{
    event->accept();
}

void DrawPanel::mouseMoveEvent(QMouseEvent* event)
{
    // Transparent padding belongs to the toolbar too. Do not forward its
    // hover events to the screenshot's selection/resize cursor handling.
    event->accept();
}

bool DrawPanel::eventFilter(QObject* watched, QEvent* event)
{
    if (watched == drawer_.parentWidget() && event->type() == QEvent::MouseButtonPress) {
        shapePopup_->hide();
        pbMore_->setChecked(false);
        stampPicker_->hide();
    }
    if (toolMessageLabel_ && (watched == toolMessageLabel_ || watched == toolMessageLabel_->viewport()
                              || watched == toolMessageLabel_->verticalScrollBar())) {
        if (event->type() == QEvent::Enter && toolMessageLabel_->isVisible()) {
            messageHovered_ = true;
            toolMessageTimer_->stop();
        } else if (event->type() == QEvent::Leave) {
            // Moving between the text and its scrollbar is still inside the
            // result. Check after all enter/leave events have been delivered.
            QTimer::singleShot(0, this, [this] {
                if (toolMessageLabel_->isHidden()) return;
                messageHovered_ = toolMessageLabel_->rect().contains(
                    toolMessageLabel_->mapFromGlobal(QCursor::pos()));
                if (!messageHovered_) toolMessageTimer_->start();
            });
        }
    }
    return QWidget::eventFilter(watched, event);
}

//////////////////////////////////////////////////////////////////////////
DrawMode::DrawMode() 
    : shape_(None)
    , cursor_(Qt::ArrowCursor)
{
    init();
}

DrawMode::DrawMode(Shape shape)
    : shape_(shape)
{
    init();
}

void DrawMode::init()
{
    pen_.setColor(Qt::red);
    pen_.setWidth(3);
    brush_.setColor(Qt::red);
    brush_.setStyle(Qt::NoBrush);

    switch (shape_) {
    case None:
        cursor_ = Qt::SizeAllCursor;
        break;
    case Text:
        cursor_ = Qt::IBeamCursor;
        break;
    case Mosaic:
        cursor_ = Qt::ArrowCursor;
        break;
    case Bitmap:
        cursor_ = Qt::CrossCursor;
        break;
    default:
        cursor_ = Qt::CrossCursor;
        break;
    }
}

bool DrawMode::isNone() const
{
    return shape_ == None;
}

bool DrawMode::isValid() const
{
    if (isNone()) {
        return false;
    }

    if (isPathShape()) {
        return !points_.isEmpty();
    }

    if (shape_ == Text) {
        return !text_.isEmpty();
    }

    if (shape_ == Bitmap) {
        return !bitmap_.isNull() && bitmapRect_.isValid();
    }

    // 起止距离太短认为是一个无效的绘制
    return (start_ - end_).manhattanLength() > QApplication::startDragDistance();
}

void DrawMode::setPos(const QPoint &start, const QPoint &end)
{
    start_ = start;
    end_ = end;
}

void DrawMode::addPos(const QPoint &pos)
{
    points_.push_back(pos);
}

bool DrawMode::isPathShape() const
{
    return shape_ == PolyLine || shape_ == Mosaic || shape_ == Highlighter;
}

void DrawMode::initMosaicBrush(const QImage &baseImage, const QPoint &brushOrigin)
{
    if (baseImage.isNull()) {
        return;
    }

    brushOrigin_ = brushOrigin;

    // 获取需要马赛克的方块大小
    const int blockWidth = mosaicBlockWidth(); // 稍微调小一点，保留更多原始形状

    // 转换为 OpenCV Mat 处理
    QImage formattedSrc = baseImage.convertToFormat(QImage::Format_RGBA8888);
    cv::Mat mat(formattedSrc.height(), formattedSrc.width(), CV_8UC4, (void*)formattedSrc.constBits(), formattedSrc.bytesPerLine());

    cv::Mat small, result;
    // 缩小 (实现马赛克效果)
    cv::resize(mat, small, cv::Size(std::max(1, mat.cols / blockWidth), std::max(1, mat.rows / blockWidth)), 0, 0, cv::INTER_AREA);
    // 放大
    cv::resize(small, result, mat.size(), 0, 0, cv::INTER_NEAREST);

    // 【新增】：高斯模糊叠加，模拟主流产品均匀涂抹的柔和背景感
    // 先对原图进行强力模糊，然后按照一定比例混合，这样既有马赛克的颗粒感，
    // 又有模糊的深浅涂抹感，极大地提升白底上的质感。
    cv::Mat blurred;
    cv::GaussianBlur(mat, blurred, cv::Size(31, 31), 15);
    
    // 按 70% 马赛克方块 + 30% 模糊背景进行融合
    cv::addWeighted(result, 0.7, blurred, 0.3, 0, result);

    // 将结果包装为 QImage，再生成 QBrush
    QImage mosaicImage(result.data, result.cols, result.rows, result.step, QImage::Format_RGBA8888);
    QPixmap mosaicPixmap = QPixmap::fromImage(mosaicImage.copy());

    QBrush brush(mosaicPixmap);

    // 配置画笔，用于使用纹理刷沿轨迹进行绘制
    QPen p;
    p.setBrush(brush);
    p.setWidth(blockWidth);
    p.setCapStyle(Qt::SquareCap);
    p.setJoinStyle(Qt::BevelJoin);
    p.setStyle(Qt::SolidLine);
    pen_ = p;
}

void DrawMode::setText(const QRectF &rect, const QString& text)
{
    textRect_ = rect;
    text_ = text;
}

void DrawMode::setBitmap(const QImage &image, const QRect &rect)
{
    shape_ = Bitmap;
    bitmap_ = image;
    bitmapRect_ = rect;
    start_ = rect.topLeft();
    end_ = rect.bottomRight();
}

void DrawMode::updateCursor()
{
    if (shape_ == Mosaic) {
        cursor_ = createMosaicCursor();
    } else if (shape_ == Highlighter) {
        QColor color = pen_.color(); color.setAlpha(96);
        const QPixmap pixmap = CaptureCursor::brush(pen_.width() + 2, color, Util::getScreenScaleFactor());
        cursor_ = QCursor(pixmap, pixmap.width() / 2, pixmap.height() / 2);
    } else if (shape_ == PolyLine) {
        cursor_ = createPolyLineCursor();
    } else if (shape_ == Text) {
        cursor_ = Qt::IBeamCursor;
    } else if (shape_ == None) {
        cursor_ = Qt::SizeAllCursor;
    } else {
        cursor_ = Qt::CrossCursor;
    }
}

void DrawMode::clear()
{
    constrainAspect_ = false;
    start_ = QPoint(0, 0);
    end_ = QPoint(0, 0);
    points_.clear();
    text_.clear();
    bitmap_ = QImage();
    bitmapRect_ = QRect();
}

void DrawMode::draw(QPainter &painter)
{
    if (!isValid()) {
        return;
    }

    initPainter(painter);
    switch (shape_) {
    case PolyLine:
    case Mosaic:
        drawPolyLine(points_, painter);
        return;
    case Line:
        drawLine(start_, end_, painter);
        return;
    case Highlighter:
        drawHighlighter(painter);
        return;
    case Arrow:
        drawArrows(start_, end_, painter);
        return;
    case Rectangle:
        drawRect(start_, end_, painter);
        return;
    case Ellipse:
        drawEllipse(start_, end_, painter);
        return;
    case Text:
        drawText(textRect_, text_, painter);
        return;
    case Bitmap:
        if (!bitmap_.isNull() && bitmapRect_.isValid()) {
            painter.setRenderHint(QPainter::SmoothPixmapTransform, true);
            painter.drawImage(bitmapRect_, bitmap_);
        }
        return;
    default:
        return;
    }
}

void DrawMode::initPainter(QPainter& painter)
{
    painter.setPen(pen_);
    painter.setBrush(brush_);
    painter.setFont(font_);
    painter.setBrushOrigin(brushOrigin_);
    painter.setRenderHint(QPainter::Antialiasing, true);
}

void DrawMode::drawPolyLine(const QVector<QPoint> &points, QPainter& painter)
{
    // 绘制折线
    QPolygon polygon;
    polygon.append(start_);
    polygon.append(points);
    polygon.append(end_);
    painter.drawPolyline(polygon);
}

void DrawMode::drawHighlighter(QPainter& painter)
{
    QPainterPath path;
    path.moveTo(start_);
    for (const auto& point : points_) path.lineTo(point);
    path.lineTo(end_);
    QPainterPath outline;
    if (path.isEmpty()) {
        const qreal radius = pen_.widthF() / 2;
        outline.addEllipse(QPointF(start_), radius, radius);
    } else {
        QPainterPathStroker stroker;
        stroker.setWidth(pen_.widthF());
        stroker.setCapStyle(Qt::RoundCap);
        stroker.setJoinStyle(Qt::RoundJoin);
        outline = stroker.createStroke(path);
    }
    QColor color = pen_.color();
    color.setAlpha(96);
    painter.save();
    painter.setCompositionMode(QPainter::CompositionMode_Multiply);
    // Fill the whole stroke once so bends and retraced segments stay evenly translucent.
    painter.fillPath(outline, color);
    painter.restore();
}

void DrawMode::drawLine(const QPoint& startPoint, const QPoint& endPoint, QPainter& painter)
{
    // 绘制直线
    painter.drawLine(startPoint, endPoint);
}

void DrawMode::drawArrows(const QPoint& startPoint, const QPoint& endPoint, QPainter &painter)
{
    // 箭头部分三角形的腰长
    double par = pen_.width() * 6;
    double slopy = atan2((endPoint.y() - startPoint.y()), (endPoint.x() - startPoint.x()));
    double cos_y = cos(slopy);
    double sin_y = sin(slopy);
    QPoint head_point1 = QPoint(endPoint.x() + int(-par*cos_y - (par / 2.0 * sin_y)), endPoint.y() + int(-par*sin_y + (par / 2.0 * cos_y)));
    QPoint head_point2 = QPoint(endPoint.x() + int(-par*cos_y + (par / 2.0 * sin_y)), endPoint.y() - int(par / 2.0*cos_y + par * sin_y));
    QPoint head_points[3] = { endPoint, head_point1, head_point2 };
    // 绘制箭头部分
    painter.drawPolygon(head_points, 3);
    // 计算箭身部分
    int offset_x = int(par*sin_y / 3);
    int offset_y = int(par*cos_y / 3);
    QPoint body_point1, body_point2;
    body_point1 = QPoint(endPoint.x() + int(-par*cos_y - (par / 2.0*sin_y)) + offset_x, endPoint.y() + int(-par*sin_y + (par / 2.0*cos_y)) - offset_y);
    body_point2 = QPoint(endPoint.x() + int(-par*cos_y + (par / 2.0*sin_y) - offset_x), endPoint.y() - int(par / 2.0*cos_y + par*sin_y) + offset_y);
    QPoint body_points[3] = { startPoint, body_point1, body_point2 };
    // 绘制箭身部分
    painter.drawPolygon(body_points, 3);
}

void DrawMode::drawRect(const QPoint &startPoint, const QPoint &endPoint, QPainter &painter) 
{
    // 绘制矩形
    painter.setBrush(Qt::NoBrush);
    painter.drawRect(QRect(startPoint, endPoint));
}

void DrawMode::drawEllipse(const QPoint &startPoint, const QPoint &endPoint, QPainter &painter) 
{
    // 绘制椭圆
    painter.setBrush(Qt::NoBrush);
    QPoint end = endPoint;
    if (constrainAspect_) {
        const QPoint delta = endPoint - startPoint;
        const int size = qMax(qAbs(delta.x()), qAbs(delta.y()));
        end = startPoint + QPoint(delta.x() < 0 ? -size : size, delta.y() < 0 ? -size : size);
    }
    painter.drawEllipse(QRectF(QPointF(startPoint), QPointF(end)).normalized());
}

void DrawMode::drawText(const QPoint& startPoint, const QString& text, QPainter& painter)
{
    painter.drawStaticText(startPoint, QStaticText(text));
}

void DrawMode::drawText(const QRectF &rectangle, const QString& text, QPainter& painter)
{
    QTextDocument document;
    document.setDocumentMargin(0);
    document.setDefaultFont(font_);
    document.setPlainText(text);
    document.setTextWidth(-1);
    QTextCursor cursor(&document);
    cursor.select(QTextCursor::Document);
    QTextCharFormat format;
    format.setForeground(pen_.color());
    cursor.mergeCharFormat(format);
    painter.save();
    painter.translate(rectangle.topLeft());
    document.drawContents(&painter);
    painter.restore();
}

////////////////////////////////////////////////////////////////////////////
Drawer::Drawer(QWidget* parent)
    : QObject(parent), parent_(parent), isPressed_(false), isEnabled_(false), textEdit_(nullptr)
{
    parent_->installEventFilter(this);
}

Drawer::~Drawer()
{
    // 防止drawer销毁后cursor没有重置
    setMode(DrawMode(DrawMode::None));
}

QWidget* Drawer::parentWidget()
{
    return parent_;
}

void Drawer::setEnable(bool enable)
{
    isEnabled_ = enable;
}

bool Drawer::enable() const
{
    return isEnabled_;
}

void Drawer::setMode(const DrawMode &drawMode)
{
    emit interactionStarted();
    saveText();
    drawMode_ = drawMode;
    if (parent_) {
        if (isDraw()) {
            parent_->setCursor(drawMode_.cursor());
        } else {
            parent_->setCursor(Qt::ArrowCursor);
        }
    }
}

const DrawMode& Drawer::mode() const
{
    return drawMode_;
}

bool Drawer::isDraw() const
{
    return isEnabled_ && !drawMode_.isNone();
}

void Drawer::undo()
{
    emit interactionStarted();
    if (textEdit_ && textEdit_->isVisible()) {
        cancelText();
        return;
    }
    drawStartPos_ = QPoint(0, 0);
    drawEndPos_ = QPoint(0, 0);
    if (!undoHistory_.isEmpty()) {
        UndoState previous = undoHistory_.takeLast();
        nextStampNumber_ = previous.stampNumber;
        if (previous.replacesModes) {
            drawModeCache_ = std::move(previous.modes);
            drawRect_ = previous.drawRect;
            if (previous.onUndo) previous.onUndo();
        } else if (!drawModeCache_.isEmpty()) {
            drawModeCache_.pop_back();
        }
        parent_->update();
    }
}

void Drawer::rememberState(bool replacesModes, std::function<void()> onUndo)
{
    undoHistory_.push_back({replacesModes,
                            replacesModes ? drawModeCache_ : QList<DrawMode>{},
                            replacesModes ? drawRect_ : QRect{},
                            std::move(onUndo), nextStampNumber_});
}

void Drawer::pushBitmap(const QImage &image, const QRect &rect)
{
    emit interactionStarted();
    if (image.isNull() || !rect.isValid()) {
        return;
    }
    DrawMode mode(DrawMode::Bitmap);
    mode.setBitmap(image, rect);
    rememberState();
    drawModeCache_.push_back(mode);
    parent_->update();
}

void Drawer::replaceWithBitmap(const QImage &image, const QRect &rect,
                               std::function<void()> onUndo)
{
    emit interactionStarted();
    if (image.isNull() || !rect.isValid()) return;
    rememberState(true, std::move(onUndo));
    drawModeCache_.clear();
    DrawMode mode(DrawMode::Bitmap);
    mode.setBitmap(image, rect);
    drawModeCache_.push_back(mode);
    parent_->update();
}

void Drawer::clearForTransformation(std::function<void()> onUndo)
{
    emit interactionStarted();
    rememberState(true, std::move(onUndo));
    drawModeCache_.clear();
    parent_->update();
}

void Drawer::clearHistory()
{
    emit interactionStarted();
    drawModeCache_.clear();
    undoHistory_.clear();
    nextStampNumber_ = 1;
    drawMode_.clear();
    drawStartPos_ = QPoint(0, 0);
    drawEndPos_ = QPoint(0, 0);
    parent_->update();
}

void Drawer::onPaint(QPainter &painter)
{
    for (DrawMode &cachedMode : drawModeCache_) {
        cachedMode.draw(painter);
    }

    if (!isDraw()) {
        return;
    }

    drawMode_.setPos(drawStartPos_, drawEndPos_);
    drawMode_.draw(painter);
}

void Drawer::showTextEdit(const QPoint &pos)
{
    if (!textEdit_) {
        textEdit_ = new TextEdit(parent_);
        connect(textEdit_, &TextEdit::commitRequested, this, &Drawer::saveText);
        connect(textEdit_, &TextEdit::cancelRequested, this, &Drawer::cancelText);
    }

    textEdit_->setStyle(drawMode_.font(), drawMode_.pen().color());
    textEdit_->move(pos - QPoint(2, 12));
    textEdit_->show();
    textEdit_->setFocus();
}

bool Drawer::saveText()
{
    if (textEdit_ && textEdit_->isVisible()) {
        const bool hadFocus = QApplication::focusWidget() == textEdit_;
        const QString text = textEdit_->toPlainText();
        if (!text.trimmed().isEmpty()) {
            QPoint start = textEdit_->startCursorPoint();
            drawMode_.setText(QRectF(start.x(), start.y(), textEdit_->width(), textEdit_->height()), text);
            rememberState();
            drawModeCache_.push_back(drawMode_);
        }
        drawMode_.clear();
        textEdit_->clear();
        textEdit_->setVisible(false);
        if (hadFocus) parent_->setFocus();
        parent_->update();
        return true;
    }
    return false;
}

void Drawer::cancelText()
{
    if (!textEdit_ || !textEdit_->isVisible()) return;
    const bool hadFocus = QApplication::focusWidget() == textEdit_;
    textEdit_->clear();
    textEdit_->hide();
    if (hadFocus) parent_->setFocus();
    drawMode_.clear();
    parent_->update();
}

void Drawer::setDrawRect(const QRect &rect)
{
    drawRect_ = rect;
}

void Drawer::drawPixmap(QPixmap &pixmap, const QPoint &offset)
{
    saveText();
    
    QPainter painter(&pixmap);
    painter.setRenderHint(QPainter::Antialiasing);
    painter.setRenderHint(QPainter::SmoothPixmapTransform);
    painter.setRenderHint(QPainter::TextAntialiasing);
    
    painter.translate(-offset);
    
    for (DrawMode &cachedMode : drawModeCache_) {
        cachedMode.draw(painter);
    }
    
    if (isDraw()) {
        drawMode_.setPos(drawStartPos_, drawEndPos_);
        drawMode_.draw(painter);
    }
}

bool Drawer::eventFilter(QObject* watched, QEvent* event)
{
    if (parent_ != watched) {
        return false;
    }

    switch (event->type()) {
    case QEvent::KeyPress:
    case QEvent::KeyRelease:
        if (isPressed_ && isDraw() && drawMode_.shape() == DrawMode::Ellipse
            && static_cast<QKeyEvent*>(event)->key() == Qt::Key_Shift) {
            drawMode_.setConstrainAspect(event->type() == QEvent::KeyPress);
            parent_->update();
            return true;
        }
        return false;
    case QEvent::MouseButtonPress:
        return onMousePressEvent(static_cast<QMouseEvent*>(event));
    case QEvent::MouseButtonRelease:
        return onMouseReleaseEvent(static_cast<QMouseEvent*>(event));
    case QEvent::MouseMove:
        return onMouseMoveEvent(static_cast<QMouseEvent*>(event));
    default:
        return false;
    }
}

bool Drawer::onMousePressEvent(QMouseEvent *e)
{
    if (isDraw() && drawMode_.shape() == DrawMode::Stamp) {
        if (e->button() != Qt::LeftButton) return false;
        emit interactionStarted();
        const QRect bounds = drawRect_.isValid() ? drawRect_ : parent_->rect();
        isPressed_ = bounds.contains(e->pos());
        return true;
    }
    if (e->button() == Qt::LeftButton) {
        isPressed_ = true;
        drawMode_.setConstrainAspect(e->modifiers().testFlag(Qt::ShiftModifier));
        drawStartPos_ = e->pos();
        drawEndPos_ = e->pos();
        // Reset background image for new stroke (e.g. Mosaic)
        bkImage_ = QImage();

        // 性能优化：马赛克纹理初始化非常耗时（涉及到全屏grab和OpenCV的resize与blur操作）。
        // 如果放在 onMouseMoveEvent 里，会导致鼠标按下后第一次移动瞬间发生严重卡顿。
        // 所以我们提前在鼠标按下时（且确实是处于马赛克模式下）就完成初始化。
        if (isDraw() && drawMode_.shape() == DrawMode::Mosaic) {
            QRect targetRect = parentWidget()->rect();
            if (drawRect_.isValid() && targetRect.contains(drawRect_)) {
                targetRect = drawRect_;
            }
            bkImage_ = parentWidget()->grab(targetRect).toImage();
            drawMode_.initMosaicBrush(bkImage_, targetRect.topLeft());
        }
    }
    return false;
}

bool Drawer::onMouseReleaseEvent(QMouseEvent *e)
{
    if (isDraw() && drawMode_.shape() == DrawMode::Stamp && e->button() == Qt::LeftButton) {
        const QRect bounds = drawRect_.isValid() ? drawRect_ : parent_->rect();
        if (isPressed_ && bounds.contains(e->pos())) {
            const int size = qMin(Util::scaleSize(32), qMin(bounds.width(), bounds.height()));
            const QImage image = Stamp::image(drawMode_.stampKind(), drawMode_.stampColor(), nextStampNumber_, size);
            const QPoint topLeft(qBound(bounds.left(), e->pos().x() - size / 2, bounds.right() + 1 - size),
                                 qBound(bounds.top(), e->pos().y() - size / 2, bounds.bottom() + 1 - size));
            pushBitmap(image, QRect(topLeft, QSize(size, size)));
            if (drawMode_.stampKind() == Stamp::Number) ++nextStampNumber_;
        }
        isPressed_ = false;
        return true;
    }
    if (e->button() == Qt::LeftButton) {
        // 绘制文本
        if (isDraw()) {
            if (!saveText()) {
                if (drawMode_.shape() == DrawMode::Text) {
                    showTextEdit(e->pos());
                }
            }
        }

        // 当前绘制结束，存档、清理
        if (isPressed_) {
            drawMode_.setConstrainAspect(e->modifiers().testFlag(Qt::ShiftModifier));
            drawMode_.setPos(drawStartPos_, e->pos());
            if (drawMode_.isPathShape()) {
                drawMode_.addPos(e->pos());
            }

            if (isEnabled_ && drawMode_.isValid()) {
                rememberState();
                drawModeCache_.push_back(drawMode_);
            }
            drawMode_.clear();
            parent_->update();
        }

        drawStartPos_ = QPoint(0, 0);
        drawEndPos_ = QPoint(0, 0);
        isPressed_ = false;
        bkImage_ = QImage();
    }
    return false;
}

bool Drawer::onMouseMoveEvent(QMouseEvent *e)
{
    if (isPressed_ && isDraw()) {
        // 进入绘制模式
        drawEndPos_ = e->pos();
        drawMode_.setConstrainAspect(e->modifiers().testFlag(Qt::ShiftModifier));

        if (drawMode_.isPathShape()) {
            // 注意：马赛克纹理笔刷已经在 onMousePressEvent 中初始化完毕，
            // 这里仅记录轨迹点。
            drawMode_.addPos(e->pos());
        }

        parent_->update();
        return true;
    }
    return false;
}
