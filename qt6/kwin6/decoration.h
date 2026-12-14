/*
 * QtCurve KWin 6 decoration, using the KDecoration3 API.
 * The titlebar background and frame are rendered by the QtCurve Qt6 QStyle.
 */
#pragma once

#include <KDecoration3/Decoration>
#include <KDecoration3/DecorationButtonGroup>

#include <memory>

class QStyle;

namespace QtCurveKWin6
{
class Button;

class Decoration final : public KDecoration3::Decoration
{
    Q_OBJECT

public:
    explicit Decoration(QObject *parent, const QVariantList &args);
    ~Decoration() override;

    bool init() override;
    void paint(QPainter *painter, const QRectF &repaintArea) override;

    QStyle *style() const;
    qreal titleBarHeight() const;

private:
    void updateBorders();
    void updateButtonsGeometry();
    QRectF captionRect() const;

    std::unique_ptr<QStyle> m_style;
    KDecoration3::DecorationButtonGroup *m_leftButtons = nullptr;
    KDecoration3::DecorationButtonGroup *m_rightButtons = nullptr;
    qreal m_titleBarHeight = 28.0;
};

} // namespace QtCurveKWin6
