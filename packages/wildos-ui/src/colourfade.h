#pragma once

#include <QColor>

namespace WildOS
{

// The colour part of the way between two, as if one were fading out over the
// other. Qt mixes red, green and blue without regard to how clear each colour
// is, so going from a faint white to a faint black passes a solid grey.
QColor mixColours(const QColor &from, const QColor &to, qreal progress);

}
