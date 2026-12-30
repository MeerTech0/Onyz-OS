#include <QCoreApplication>
#include <QQuickWindow>

namespace
{

// Qt Quick draws letters from distance fields, which look soft on an ordinary
// screen. The font's own drawing keeps the strokes crisp. A Text item reads
// this as it is made, so it has to be set before an app builds its window.
void installSharpText()
{
    QQuickWindow::setTextRenderType(QQuickWindow::NativeTextRendering);
}

}

Q_COREAPP_STARTUP_FUNCTION(installSharpText)
