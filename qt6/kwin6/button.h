/*
 * QtCurve KWin 6 decoration buttons.
 */
#pragma once

#include <KDecoration3/DecorationButton>

#include <QVariantList>

namespace QtCurveKWin6
{
class Decoration;

class Button final : public KDecoration3::DecorationButton
{
    Q_OBJECT

public:
    explicit Button(KDecoration3::DecorationButtonType type,
                    Decoration *decoration,
                    QObject *parent = nullptr);
    explicit Button(QObject *parent, const QVariantList &args);

    static KDecoration3::DecorationButton *create(
        KDecoration3::DecorationButtonType type,
        KDecoration3::Decoration *decoration,
        QObject *parent);

    void paint(QPainter *painter, const QRectF &repaintArea) override;
};

} // namespace QtCurveKWin6
