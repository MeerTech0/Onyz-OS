#pragma once

#include <QString>

// The code in a one-time code text ("123 456 is your code", "G-482913"), so
// Copy code puts just that on the clipboard. Empty when none is certain.
namespace OneTimeCode
{
QString find(const QString &text);
}
