#pragma once

#include <QString>

// The Onyz OS build a computer has. Every Onyz OS package's version carries
// the build that made it (0.1.56+r1612 is build 1612), and a build stamps
// only the packages it changed, so the highest number among the installed
// onyzos-* packages is the build this computer is on.
namespace OsBuild
{
// The build in one package version, 0 for a local build with no +r.
int ofVersion(const QString &version);

// The highest build among the onyzos-* packages dpkg's status file lists as
// installed, 0 when there are none or the file cannot be read.
int installed(const QString &statusFile = QStringLiteral("/var/lib/dpkg/status"));
}
