#include "csdcornersstyle.h"

#ifdef __APPLE__
#include "maccorners.h"
#endif

#include <QStyleOption>
#include <QWidget>

CSDCornersStyle::CSDCornersStyle(QStyle *baseStyle)
    : QProxyStyle(baseStyle)
{
}

void CSDCornersStyle::reassertRounding(const QWidget *widget) const
{
#ifdef __APPLE__
    if (widget)
        CSD::Internal::reassertWindowCornerRadius(
            const_cast<QWidget *>(widget));
#endif
}

void CSDCornersStyle::drawPrimitive(PrimitiveElement element,
                                    const QStyleOption *option, QPainter *painter,
                                    const QWidget *widget) const
{
    QProxyStyle::drawPrimitive(element, option, painter, widget);
    reassertRounding(widget);
}

void CSDCornersStyle::drawControl(ControlElement element,
                                  const QStyleOption *option, QPainter *painter,
                                  const QWidget *widget) const
{
    QProxyStyle::drawControl(element, option, painter, widget);
    reassertRounding(widget);
}

void CSDCornersStyle::drawComplexControl(ComplexControl control,
                                         const QStyleOptionComplex *option,
                                         QPainter *painter,
                                         const QWidget *widget) const
{
    QProxyStyle::drawComplexControl(control, option, painter, widget);
    reassertRounding(widget);
}
