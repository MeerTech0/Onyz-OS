#include "colourfade.h"

#include <QCoreApplication>
#include <QVariantAnimation>

#include <algorithm>

namespace WildOS
{

QColor mixColours(const QColor &from, const QColor &to, qreal progress)
{
    if (progress <= 0) {
        return from;
    }
    if (progress >= 1) {
        return to;
    }
    const float t = float(progress);
    const float fromWeight = from.alphaF() * (1 - t);
    const float toWeight = to.alphaF() * t;
    const float alpha = fromWeight + toWeight;
    if (alpha <= 0) {
        return to;
    }
    const auto mix = [&](float a, float b) {
        return std::clamp((a * fromWeight + b * toWeight) / alpha, 0.0f, 1.0f);
    };
    return QColor::fromRgbF(mix(from.redF(), to.redF()), mix(from.greenF(), to.greenF()), mix(from.blueF(), to.blueF()), std::min(alpha, 1.0f));
}

}

namespace
{

QVariant mixForAnimation(const QColor &from, const QColor &to, qreal progress)
{
    return WildOS::mixColours(from, to, progress);
}

// Every ColorAnimation in the process asks for this as it is made.
void installColourFade()
{
    qRegisterAnimationInterpolator<QColor>(mixForAnimation);
}

}

Q_COREAPP_STARTUP_FUNCTION(installColourFade)
