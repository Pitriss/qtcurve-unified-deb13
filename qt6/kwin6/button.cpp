/*
 * QtCurve KWin 6 decoration buttons.
 */
#include "button.h"

#include "decoration.h"
#include "../common/common.h"

#include <KDecoration3/DecoratedWindow>
#include <KDecoration3/DecorationSettings>

#include <QPainter>
#include <QPainterPath>
#include <QPolygonF>
#include <QStyle>
#include <QStyleOptionToolButton>

namespace QtCurveKWin6
{
using KDecoration3::ColorGroup;
using KDecoration3::ColorRole;
using KDecoration3::DecorationButtonType;

Button::Button(DecorationButtonType type, Decoration *decoration, QObject *parent)
    : DecorationButton(type, decoration, parent)
{
    const qreal size = qMax<qreal>(18.0, decoration->settings()->fontMetrics().height());
    setGeometry(QRectF(QPointF(0, 0), QSizeF(size, size)));
    connect(this, &DecorationButton::hoveredChanged, this, [this] { update(); });
    connect(this, &DecorationButton::pressedChanged, this, [this] { update(); });
    connect(this, &DecorationButton::checkedChanged, this, [this] { update(); });
}

Button::Button(QObject *parent, const QVariantList &args)
    : Button(args.at(0).value<DecorationButtonType>(),
             args.at(1).value<Decoration *>(), parent)
{
}

KDecoration3::DecorationButton *Button::create(DecorationButtonType type,
                                                KDecoration3::Decoration *decoration,
                                                QObject *parent)
{
    auto *qtcurveDecoration = qobject_cast<Decoration *>(decoration);
    if (!qtcurveDecoration) {
        return nullptr;
    }

    auto *button = new Button(type, qtcurveDecoration, parent);
    const auto *window = qtcurveDecoration->window();

    switch (type) {
    case DecorationButtonType::Close:
        button->setVisible(window->isCloseable());
        QObject::connect(window, &KDecoration3::DecoratedWindow::closeableChanged,
                         button, &Button::setVisible);
        break;
    case DecorationButtonType::Maximize:
        button->setCheckable(true);
        button->setChecked(window->isMaximized());
        QObject::connect(window, &KDecoration3::DecoratedWindow::maximizeableChanged,
                         button, &Button::setEnabled);
        QObject::connect(window, &KDecoration3::DecoratedWindow::maximizedChanged,
                         button, &Button::setChecked);
        break;
    case DecorationButtonType::Minimize:
        button->setEnabled(window->isMinimizeable());
        QObject::connect(window, &KDecoration3::DecoratedWindow::minimizeableChanged,
                         button, &Button::setEnabled);
        break;
    case DecorationButtonType::ContextHelp:
        button->setVisible(window->providesContextHelp());
        QObject::connect(window, &KDecoration3::DecoratedWindow::providesContextHelpChanged,
                         button, &Button::setVisible);
        break;
    case DecorationButtonType::Shade:
        button->setCheckable(true);
        button->setChecked(window->isShaded());
        button->setVisible(window->isShadeable());
        QObject::connect(window, &KDecoration3::DecoratedWindow::shadeableChanged,
                         button, &Button::setVisible);
        QObject::connect(window, &KDecoration3::DecoratedWindow::shadedChanged,
                         button, &Button::setChecked);
        break;
    case DecorationButtonType::KeepAbove:
        button->setCheckable(true);
        button->setChecked(window->isKeepAbove());
        QObject::connect(window, &KDecoration3::DecoratedWindow::keepAboveChanged,
                         button, &Button::setChecked);
        break;
    case DecorationButtonType::KeepBelow:
        button->setCheckable(true);
        button->setChecked(window->isKeepBelow());
        QObject::connect(window, &KDecoration3::DecoratedWindow::keepBelowChanged,
                         button, &Button::setChecked);
        break;
    case DecorationButtonType::OnAllDesktops:
        button->setCheckable(true);
        button->setVisible(qtcurveDecoration->settings()->isOnAllDesktopsAvailable());
        button->setChecked(window->isOnAllDesktops());
        QObject::connect(window, &KDecoration3::DecoratedWindow::onAllDesktopsChanged,
                         button, &Button::setChecked);
        QObject::connect(qtcurveDecoration->settings().get(),
                         &KDecoration3::DecorationSettings::onAllDesktopsAvailableChanged,
                         button, &Button::setVisible);
        break;
    case DecorationButtonType::ApplicationMenu:
        button->setVisible(window->hasApplicationMenu());
        QObject::connect(window, &KDecoration3::DecoratedWindow::hasApplicationMenuChanged,
                         button, &Button::setVisible);
        break;
    case DecorationButtonType::Menu:
        QObject::connect(window, &KDecoration3::DecoratedWindow::iconChanged,
                         button, [button] { button->update(); });
        break;
    case DecorationButtonType::Custom:
    case DecorationButtonType::Spacer:
        break;
    }

    return button;
}

void Button::paint(QPainter *painter, const QRectF &repaintArea)
{
    if (!geometry().intersects(repaintArea)) {
        return;
    }

    auto *deco = qobject_cast<Decoration *>(decoration());
    if (!deco || !deco->style()) {
        return;
    }

    const auto *window = deco->window();
    const auto group = window->isActive() ? ColorGroup::Active : ColorGroup::Inactive;
    QColor foreground = window->color(group, ColorRole::Foreground);
    if (!foreground.isValid()) {
        foreground = window->palette().color(window->isActive() ? QPalette::Active : QPalette::Inactive,
                                             QPalette::WindowText);
    }
    QColor background = window->color(group, ColorRole::TitleBar);
    if (!background.isValid()) {
        background = window->palette().color(window->isActive() ? QPalette::Active : QPalette::Inactive,
                                             QPalette::Button);
    }

    painter->save();
    painter->setClipRect(repaintArea, Qt::IntersectClip);

    if (isHovered() || isPressed() || isChecked()) {
        QStyleOptionToolButton option;
        option.rect = geometry().toRect();
        option.palette = window->palette();
        option.palette.setColor(QPalette::Button, background);
        option.palette.setColor(QPalette::ButtonText, foreground);
        option.state = QStyle::State_Enabled | QStyle::State_Raised | QtC_StateKWin;
        if (window->isActive()) {
            option.state |= QStyle::State_Active;
        }
        if (isHovered()) {
            option.state |= QStyle::State_MouseOver;
        }
        if (isPressed()) {
            option.state |= QStyle::State_Sunken;
        }
        if (isChecked()) {
            option.state |= QStyle::State_On;
        }
        deco->style()->drawPrimitive(QStyle::PE_PanelButtonTool, &option, painter, nullptr);
    }

    const QRectF iconRect = geometry().adjusted(geometry().width() * 0.27,
                                                geometry().height() * 0.27,
                                                -geometry().width() * 0.27,
                                                -geometry().height() * 0.27);
    const qreal cx = iconRect.center().x();
    const qreal cy = iconRect.center().y();
    const qreal w = iconRect.width();
    const qreal h = iconRect.height();

    if (type() == DecorationButtonType::Menu && !window->icon().isNull()) {
        window->icon().paint(painter, geometry().adjusted(4, 4, -4, -4).toRect());
        painter->restore();
        return;
    }

    QPen pen(foreground);
    pen.setWidthF(qMax<qreal>(1.25, geometry().width() * 0.075));
    pen.setCapStyle(Qt::RoundCap);
    pen.setJoinStyle(Qt::RoundJoin);
    painter->setPen(pen);
    painter->setBrush(Qt::NoBrush);

    switch (type()) {
    case DecorationButtonType::Close:
        painter->drawLine(QPointF(cx - w * 0.34, cy - h * 0.34),
                          QPointF(cx + w * 0.34, cy + h * 0.34));
        painter->drawLine(QPointF(cx + w * 0.34, cy - h * 0.34),
                          QPointF(cx - w * 0.34, cy + h * 0.34));
        break;
    case DecorationButtonType::Maximize:
        if (isChecked()) {
            painter->drawRect(QRectF(cx - w * 0.25, cy - h * 0.25, w * 0.58, h * 0.58));
            painter->drawLine(QPointF(cx - w * 0.34, cy - h * 0.10), QPointF(cx - w * 0.34, cy - h * 0.34));
            painter->drawLine(QPointF(cx - w * 0.34, cy - h * 0.34), QPointF(cx - w * 0.10, cy - h * 0.34));
        } else {
            painter->drawRect(QRectF(cx - w * 0.34, cy - h * 0.34, w * 0.68, h * 0.68));
        }
        break;
    case DecorationButtonType::Minimize:
        painter->drawLine(QPointF(cx - w * 0.38, cy + h * 0.22), QPointF(cx + w * 0.38, cy + h * 0.22));
        break;
    case DecorationButtonType::ContextHelp:
        painter->setFont(deco->settings()->font());
        painter->drawText(geometry(), Qt::AlignCenter, QStringLiteral("?"));
        break;
    case DecorationButtonType::Shade:
        if (isChecked()) {
            painter->drawPolyline(QPolygonF{QPointF(cx - w * 0.32, cy - h * 0.12),
                                            QPointF(cx, cy + h * 0.20),
                                            QPointF(cx + w * 0.32, cy - h * 0.12)});
        } else {
            painter->drawPolyline(QPolygonF{QPointF(cx - w * 0.32, cy + h * 0.12),
                                            QPointF(cx, cy - h * 0.20),
                                            QPointF(cx + w * 0.32, cy + h * 0.12)});
        }
        break;
    case DecorationButtonType::KeepAbove:
        painter->drawPolyline(QPolygonF{QPointF(cx - w * 0.30, cy + h * 0.10),
                                        QPointF(cx, cy - h * 0.20),
                                        QPointF(cx + w * 0.30, cy + h * 0.10)});
        painter->drawPolyline(QPolygonF{QPointF(cx - w * 0.30, cy + h * 0.34),
                                        QPointF(cx, cy + h * 0.04),
                                        QPointF(cx + w * 0.30, cy + h * 0.34)});
        break;
    case DecorationButtonType::KeepBelow:
        painter->drawPolyline(QPolygonF{QPointF(cx - w * 0.30, cy - h * 0.10),
                                        QPointF(cx, cy + h * 0.20),
                                        QPointF(cx + w * 0.30, cy - h * 0.10)});
        painter->drawPolyline(QPolygonF{QPointF(cx - w * 0.30, cy - h * 0.34),
                                        QPointF(cx, cy - h * 0.04),
                                        QPointF(cx + w * 0.30, cy - h * 0.34)});
        break;
    case DecorationButtonType::OnAllDesktops:
        painter->drawEllipse(QRectF(cx - w * 0.34, cy - h * 0.34, w * 0.68, h * 0.68));
        painter->drawPoint(QPointF(cx, cy));
        break;
    case DecorationButtonType::ApplicationMenu:
    case DecorationButtonType::Menu:
        for (int line = -1; line <= 1; ++line) {
            const qreal y = cy + line * h * 0.28;
            painter->drawLine(QPointF(cx - w * 0.36, y), QPointF(cx + w * 0.36, y));
        }
        break;
    case DecorationButtonType::Custom:
    case DecorationButtonType::Spacer:
        break;
    }

    painter->restore();
}

} // namespace QtCurveKWin6
