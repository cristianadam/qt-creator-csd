#pragma once

#include <QProxyStyle>

// macOS only. A thin proxy style chained under ManhattanStyle whose only job is
// to re-assert the window's rounded corner clip after each style draw.
class CSDCornersStyle : public QProxyStyle
{
public:
    explicit CSDCornersStyle(QStyle *baseStyle);

    void drawPrimitive(PrimitiveElement element, const QStyleOption *option,
                       QPainter *painter, const QWidget *widget) const override;
    void drawControl(ControlElement element, const QStyleOption *option,
                     QPainter *painter, const QWidget *widget) const override;
    void drawComplexControl(ComplexControl control,
                            const QStyleOptionComplex *option, QPainter *painter,
                            const QWidget *widget) const override;

private:
    void reassertRounding(const QWidget *widget) const;
};
