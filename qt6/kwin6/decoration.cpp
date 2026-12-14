/*
 * QtCurve KWin 6 decoration, using the KDecoration3 API.
 * The titlebar background and frame are painted by the existing QtCurve QStyle.
 */
#include "decoration.h"

#include "button.h"
#include "../common/common.h"

#include <KPluginFactory>
#include <KDecoration3/DecoratedWindow>
#include <KDecoration3/DecorationSettings>

#include <QFontMetricsF>
#include <QPainter>
#include <QStyle>
#include <QStyleFactory>
#include <QStyleOptionFrame>
#include <QStyleOptionTitleBar>
#include <QDebug>

K_PLUGIN_FACTORY_WITH_JSON(QtCurveDecorationFactory,
                            "qtcurve.json",
                            registerPlugin<QtCurveKWin6::Decoration>();
                            registerPlugin<QtCurveKWin6::Button>();)

namespace QtCurveKWin6
{
using KDecoration3::BorderSize;
using KDecoration3::ColorGroup;
using KDecoration3::ColorRole;

Decoration::Decoration(QObject *parent, const QVariantList &args)
    : KDecoration3::Decoration(parent, args)
{
}

Decoration::~Decoration() = default;

QStyle *Decoration::style() const
{
    return m_style.get();
}

qreal Decoration::titleBarHeight() const
{
    return m_titleBarHeight;
}

bool Decoration::init()
{
    m_style.reset(QStyleFactory::create(QStringLiteral("QtCurve")));
    if (!m_style) {
        qWarning() << "QtCurve KWin decoration: the QtCurve Qt6 QStyle plugin is not available";
        return false;
    }

    m_leftButtons = new KDecoration3::DecorationButtonGroup(
        KDecoration3::DecorationButtonGroup::Position::Left, this, &Button::create);
    m_rightButtons = new KDecoration3::DecorationButtonGroup(
        KDecoration3::DecorationButtonGroup::Position::Right, this, &Button::create);

    const auto s = settings();
    connect(s.get(), &KDecoration3::DecorationSettings::borderSizeChanged,
            this, &Decoration::updateBorders);
    connect(s.get(), &KDecoration3::DecorationSettings::fontChanged,
            this, &Decoration::updateBorders);
    connect(s.get(), &KDecoration3::DecorationSettings::spacingChanged,
            this, [this] { updateBorders(); updateButtonsGeometry(); });
    connect(s.get(), &KDecoration3::DecorationSettings::decorationButtonsLeftChanged,
            this, &Decoration::updateButtonsGeometry);
    connect(s.get(), &KDecoration3::DecorationSettings::decorationButtonsRightChanged,
            this, &Decoration::updateButtonsGeometry);

    connect(window(), &KDecoration3::DecoratedWindow::widthChanged,
            this, [this] { updateBorders(); updateButtonsGeometry(); });
    connect(window(), &KDecoration3::DecoratedWindow::heightChanged,
            this, &Decoration::updateBorders);
    connect(window(), &KDecoration3::DecoratedWindow::maximizedChanged,
            this, [this] { updateBorders(); updateButtonsGeometry(); });
    connect(window(), &KDecoration3::DecoratedWindow::maximizedHorizontallyChanged,
            this, &Decoration::updateBorders);
    connect(window(), &KDecoration3::DecoratedWindow::maximizedVerticallyChanged,
            this, &Decoration::updateBorders);
    connect(window(), &KDecoration3::DecoratedWindow::shadedChanged,
            this, &Decoration::updateBorders);
    connect(window(), &KDecoration3::DecoratedWindow::activeChanged,
            this, [this] { update(); });
    connect(window(), &KDecoration3::DecoratedWindow::captionChanged,
            this, [this] { update(); });
    connect(window(), &KDecoration3::DecoratedWindow::paletteChanged,
            this, [this] { update(); });

    connect(m_leftButtons, &KDecoration3::DecorationButtonGroup::geometryChanged,
            this, [this] { update(); });
    connect(m_rightButtons, &KDecoration3::DecorationButtonGroup::geometryChanged,
            this, [this] { update(); });

    updateBorders();
    updateButtonsGeometry();
    return true;
}

void Decoration::updateBorders()
{
    qreal side = 4.0;
    qreal bottom = 4.0;
    switch (settings()->borderSize()) {
    case BorderSize::None:
        side = 0.0;
        bottom = 0.0;
        break;
    case BorderSize::NoSides:
        side = 0.0;
        bottom = 4.0;
        break;
    case BorderSize::Tiny:
        side = 2.0;
        bottom = 2.0;
        break;
    case BorderSize::Normal:
        side = 4.0;
        bottom = 4.0;
        break;
    case BorderSize::Large:
        side = 6.0;
        bottom = 6.0;
        break;
    case BorderSize::VeryLarge:
        side = 8.0;
        bottom = 8.0;
        break;
    case BorderSize::Huge:
        side = 10.0;
        bottom = 10.0;
        break;
    case BorderSize::VeryHuge:
        side = 12.0;
        bottom = 12.0;
        break;
    case BorderSize::Oversized:
        side = 20.0;
        bottom = 20.0;
        break;
    }

    if (window()->isMaximizedHorizontally()) {
        side = 0.0;
    }
    if (window()->isMaximizedVertically() || window()->isShaded()) {
        bottom = 0.0;
    }

    m_titleBarHeight = qMax<qreal>(24.0, settings()->fontMetrics().height() +
                                             settings()->smallSpacing() * 2.0);
    setBorders(QMarginsF(side, m_titleBarHeight, side, bottom));

    const qreal resizeBorder = settings()->largeSpacing();
    setResizeOnlyBorders(QMarginsF(side == 0.0 ? resizeBorder : 0.0,
                                   0.0,
                                   side == 0.0 ? resizeBorder : 0.0,
                                   bottom == 0.0 ? resizeBorder : 0.0));
    setTitleBar(QRectF(0.0, 0.0, size().width(), m_titleBarHeight));
    setOpaque(!settings()->isAlphaChannelSupported());

    updateButtonsGeometry();
    update();
}

void Decoration::updateButtonsGeometry()
{
    if (!m_leftButtons || !m_rightButtons || !settings()) {
        return;
    }

    const qreal buttonSize = qMax<qreal>(18.0, m_titleBarHeight - 4.0);
    const qreal spacing = qMax<qreal>(1.0, settings()->smallSpacing() / 2.0);
    const qreal padding = qMax<qreal>(4.0, settings()->smallSpacing());

    for (auto *button : m_leftButtons->buttons()) {
        button->setGeometry(QRectF(button->geometry().topLeft(), QSizeF(buttonSize, buttonSize)));
    }
    for (auto *button : m_rightButtons->buttons()) {
        button->setGeometry(QRectF(button->geometry().topLeft(), QSizeF(buttonSize, buttonSize)));
    }

    m_leftButtons->setSpacing(spacing);
    m_rightButtons->setSpacing(spacing);
    const qreal y = qMax<qreal>(0.0, (m_titleBarHeight - buttonSize) / 2.0);
    m_leftButtons->setPos(QPointF(padding, y));
    m_rightButtons->setPos(QPointF(qMax<qreal>(padding,
                                               size().width() - m_rightButtons->geometry().width() - padding),
                                   y));
    update();
}

QRectF Decoration::captionRect() const
{
    const qreal padding = qMax<qreal>(6.0, settings()->smallSpacing());
    const qreal left = m_leftButtons
        ? m_leftButtons->geometry().right() + padding
        : padding;
    const qreal right = m_rightButtons
        ? m_rightButtons->geometry().left() - padding
        : size().width() - padding;
    return QRectF(left, 0.0, qMax<qreal>(0.0, right - left), m_titleBarHeight);
}

void Decoration::paint(QPainter *painter, const QRectF &repaintArea)
{
    if (!m_style) {
        return;
    }

    const bool active = window()->isActive();
    const auto group = active ? QPalette::Active : QPalette::Inactive;
    const auto colorGroup = active ? ColorGroup::Active : ColorGroup::Inactive;
    const QPalette palette = window()->palette();
    const QColor windowColor = palette.color(group, QPalette::Window);
    QColor titleColor = window()->color(colorGroup, ColorRole::TitleBar);
    QColor foreground = window()->color(colorGroup, ColorRole::Foreground);
    if (!titleColor.isValid()) {
        titleColor = palette.color(group, QPalette::Button);
    }
    if (!foreground.isValid()) {
        foreground = palette.color(group, QPalette::WindowText);
    }

    painter->save();
    painter->setClipRect(repaintArea, Qt::IntersectClip);
    painter->fillRect(rect(), windowColor);

    QStyleOptionTitleBar option;
    option.rect = rect().toRect();
    option.palette = palette;
    option.palette.setColor(QPalette::Button, titleColor);
    option.palette.setColor(QPalette::Window, windowColor);
    option.palette.setColor(QPalette::WindowText, foreground);
    option.state = QStyle::State_Enabled | QStyle::State_Horizontal | QStyle::State_Raised |
                   (active ? QStyle::State_Active : QStyle::State_None) |
                   QtC_StateKWin | QtC_StateKWinFillBgnd;
    if (settings()->isAlphaChannelSupported()) {
        option.state |= QtC_StateKWinCompositing;
    }
    option.titleBarState = int(active ? QStyle::State_Active : QStyle::State_None) | int(QtC_StateKWin);
    option.titleBarFlags = Qt::WindowSystemMenuHint | Qt::WindowMinimizeButtonHint |
                           Qt::WindowMaximizeButtonHint | Qt::WindowCloseButtonHint;
    option.subControls = QStyle::SC_TitleBarLabel | QStyle::SC_TitleBarSysMenu |
                         QStyle::SC_TitleBarMinButton | QStyle::SC_TitleBarMaxButton |
                         QStyle::SC_TitleBarCloseButton;
    option.activeSubControls = QStyle::SC_None;
    option.text = window()->caption();
    option.icon = window()->icon();

    m_style->drawPrimitive(QStyle::PE_FrameWindow, &option, painter, nullptr);
    option.rect = QRect(0, 0, qRound(size().width()), qRound(m_titleBarHeight));
    m_style->drawComplexControl(QStyle::CC_TitleBar, &option, painter, nullptr);

    const QRectF textRect = captionRect();
    if (textRect.width() > 0.0) {
        const QFont font = settings()->font();
        const QFontMetricsF metrics(font);
        const int alignMetric = m_style->pixelMetric(static_cast<QStyle::PixelMetric>(QtC_TitleAlignment),
                                                      nullptr, nullptr);
        Qt::Alignment alignment = Qt::Alignment(alignMetric);
        if (alignment == Qt::Alignment()) {
            alignment = Qt::AlignHCenter;
        }
        const QString caption = metrics.elidedText(window()->caption(), Qt::ElideRight,
                                                    qRound(textRect.width()));
        painter->setFont(font);
        painter->setPen(foreground);
        painter->drawText(textRect, alignment | Qt::AlignVCenter, caption);
    }

    if (m_leftButtons) {
        m_leftButtons->paint(painter, repaintArea);
    }
    if (m_rightButtons) {
        m_rightButtons->paint(painter, repaintArea);
    }
    painter->restore();
}

} // namespace QtCurveKWin6

#include "decoration.moc"
