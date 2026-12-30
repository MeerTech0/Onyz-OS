#include "railwindow.h"

#include "sharplayer.h"
#include "wayland.h"
#include "client.h"
#include "input.h"
#include "kwin.h"
#include "rail.h"

#include <KConfig>
#include <KConfigGroup>

#include <QCoreApplication>
#include <QGuiApplication>
#include <QInputMethod>
#include <QInputMethodEvent>
#include <QPainter>
#include <QPainterPath>
#include <QPlatformSurfaceEvent>
#include <QPointer>
#include <QResizeEvent>
#include <QScreen>
#include <QTimer>
#include <qpa/qwindowsysteminterface.h>

#include <freerdp/input.h>
#include <freerdp/rail.h>
#include <freerdp/window.h>

#include <cmath>
#include <cstring>

namespace
{
// Whether an input method that writes text runs on the desktop: one KWin
// starts (Settings' Vietnamese, Chinese and the rest) or one of the person's
// own. Only then does a Windows app's window take its text. Otherwise keys
// stay plain keys: Qt would put dead keys together here instead of Windows,
// and the on-screen keyboard would come up at every window.
bool typingMethodInUse()
{
    const auto writes = [](const QString &name) {
        return name.contains(QLatin1String("fcitx"), Qt::CaseInsensitive) || name.contains(QLatin1String("ibus"), Qt::CaseInsensitive);
    };
    const KConfig kwin(QStringLiteral("kwinrc"), KConfig::NoGlobals);
    return writes(kwin.group(QStringLiteral("Wayland")).readPathEntry("InputMethod", QString())) || writes(qEnvironmentVariable("QT_IM_MODULE"))
           || writes(qEnvironmentVariable("QT_IM_MODULES"));
}

constexpr quint32 stateMinimized = 0x02;
constexpr quint32 stateMaximized = 0x03;
// The largest size a window can have, Qt's own limit for "none".
constexpr int sizeLimit = (1 << 24) - 1;
constexpr quint32 stateHidden = 0x00;
// A window that has drawn nothing by then is shown as it is: an app that
// never draws must still be reachable, to be closed.
constexpr int handoffBlankMs = 10000;
// An edge drag paused this long is taken as done: the compositor never says
// when it lets go, and the pointer often ends off the window.
constexpr int sizeSettleMs = 200;
// How long Windows has to leave a window's size alone before the window
// here is made to match it.
constexpr int frameSettleMs = 800;
// Windows answers a new place or size within this, or has refused it.
constexpr int askedMs = 1000;

QRect deviceRect(const QRect &logical, qreal dpr, const QSize &bounds)
{
    const int x0 = int(std::floor(logical.left() * dpr));
    const int y0 = int(std::floor(logical.top() * dpr));
    const int x1 = int(std::ceil((logical.left() + logical.width()) * dpr));
    const int y1 = int(std::ceil((logical.top() + logical.height()) * dpr));
    return QRect(x0, y0, x1 - x0, y1 - y0).intersected(QRect(QPoint(0, 0), bounds));
}

Qt::Edges edgesFor(quint16 type)
{
    switch (type) {
    case RAIL_WMSZ_LEFT: return Qt::LeftEdge;
    case RAIL_WMSZ_RIGHT: return Qt::RightEdge;
    case RAIL_WMSZ_TOP: return Qt::TopEdge;
    case RAIL_WMSZ_TOPLEFT: return Qt::TopEdge | Qt::LeftEdge;
    case RAIL_WMSZ_TOPRIGHT: return Qt::TopEdge | Qt::RightEdge;
    case RAIL_WMSZ_BOTTOM: return Qt::BottomEdge;
    case RAIL_WMSZ_BOTTOMLEFT: return Qt::BottomEdge | Qt::LeftEdge;
    case RAIL_WMSZ_BOTTOMRIGHT: return Qt::BottomEdge | Qt::RightEdge;
    default: return {};
    }
}
}

RailWindow::RailWindow(Rail *rail, Client *client, const QString &appId)
    : m_rail(rail)
    , m_client(client)
    , m_appId(appId)
{
    static quint64 nextPlaceKey = 1;
    m_placeKey = nextPlaceKey++;
    setSurfaceType(QSurface::RasterSurface);
    QSurfaceFormat format;
    format.setAlphaBufferSize(8);
    setFormat(format);
    setFlags(Qt::Window | Qt::FramelessWindowHint);
    m_store = std::make_unique<QBackingStore>(this);
    m_sharp = std::make_unique<SharpLayer>(this);
    setCursor(rail->cursor());
    m_handoffTimer.setSingleShot(true);
    connect(&m_handoffTimer, &QTimer::timeout, this, &RailWindow::appReady);
    m_followSettle.setSingleShot(true);
    connect(&m_followSettle, &QTimer::timeout, this, &RailWindow::followSettled);
    // A window dragged across screens can change screen more than once on
    // the way; Windows hears where it ended up.
    m_screenSettle.setSingleShot(true);
    m_screenSettle.setInterval(300);
    connect(&m_screenSettle, &QTimer::timeout, this, &RailWindow::followScreen);
    connect(this, &QWindow::screenChanged, this, [this] { m_screenSettle.start(); });
    m_maximiseTimer.setSingleShot(true);
    connect(&m_maximiseTimer, &QTimer::timeout, this, &RailWindow::maximiseTimeout);
    m_sizeSettle.setSingleShot(true);
    m_sizeSettle.setInterval(sizeSettleMs);
    connect(&m_sizeSettle, &QTimer::timeout, this, &RailWindow::sizeSettled);
    m_frameSettle.setSingleShot(true);
    m_frameSettle.setInterval(frameSettleMs);
    connect(&m_frameSettle, &QTimer::timeout, this, &RailWindow::frameSettled);
}

RailWindow::~RailWindow()
{
    releaseKeys();
}

double RailWindow::scale() const
{
    if (m_id && m_frame.isValid()) {
        return m_rail->scaleFor(m_frame);
    }
    return m_rail->scaleForScreen(screen());
}

void RailWindow::followScreen()
{
    const QList<Monitor> &layout = m_rail->layout();
    if (!m_id || m_loading || m_popup || !isVisible() || (windowStates() & Qt::WindowMinimized) || !m_frame.isValid() || layout.size() < 2) {
        return;
    }
    // Rail::relayout calls this again once Windows has the new layout.
    if (!m_rail->layoutCurrent()) {
        return;
    }
    const int to = m_rail->monitorFor(screen());
    const int from = monitors::at(layout, m_frame);
    if (to < 0 || to == from || m_follow.monitor == to) {
        return;
    }
    moveToMonitor(to, size());
}

QRect RailWindow::placeOn(int from, int to, const QSize &size) const
{
    const QList<Monitor> &layout = m_rail->layout();
    const QRect b = layout[to].rect;
    QPoint at = b.topLeft() + QPoint((b.width() - size.width()) / 2, (b.height() - size.height()) / 2);
    if (from >= 0) {
        // The same place in proportion to the monitor.
        const QRect a = layout[from].rect;
        const QPoint rel = m_frame.topLeft() - a.topLeft();
        at = QPoint(b.left() + int(std::lround(double(rel.x()) * b.width() / a.width())), b.top() + int(std::lround(double(rel.y()) * b.height() / a.height())));
    }
    at.setX(qBound(b.left(), at.x(), std::max(b.left(), b.left() + b.width() - size.width())));
    at.setY(qBound(b.top(), at.y(), std::max(b.top(), b.top() + b.height() - size.height())));
    return QRect(at, size);
}

void RailWindow::moveToMonitor(int to, const QSize &logical)
{
    const QList<Monitor> &layout = m_rail->layout();
    const Monitor &target = layout[to];
    const int from = monitors::at(layout, m_frame);
    const double ratio = from >= 0 ? target.scale / layout[from].scale : 1.0;
    const bool maximized = (windowStates() & Qt::WindowMaximized) || m_showState == stateMaximized;
    const QSize wanted(int(std::lround(logical.width() * target.scale)), int(std::lround(logical.height() * target.scale)));
    QRect rect;
    if (maximized) {
        // Maximised on the screen here: it fills the same space there.
        rect = QRect(target.rect.topLeft(), wanted).intersected(target.rect);
    } else {
        // Moved at its own size, which Windows rescales for the monitor's
        // scale as it arrives, as it does when a window is dragged across.
        const QSize expected(int(std::lround(m_frame.width() * ratio)), int(std::lround(m_frame.height() * ratio)));
        rect = QRect(placeOn(from, to, expected).topLeft(), m_frame.size());
    }
    m_follow = Follow();
    m_follow.monitor = to;
    m_follow.logical = logical;
    m_follow.since.start();
    qInfo("wildos-rdp: window %08x goes to Windows' monitor %s (scale %.2f) at %d,%d %dx%d", m_id, qPrintable(target.name), target.scale,
          rect.x(), rect.y(), rect.width(), rect.height());
    m_client->moveWindow(m_id, rect);
    // Windows may be slow to move a busy app; the first frame from it
    // shortens this.
    m_followSettle.start(1500);
}

bool RailWindow::followFrame()
{
    if (m_follow.monitor < 0) {
        return false;
    }
    m_followSettle.start(400);
    return true;
}

void RailWindow::followSettled()
{
    if (m_follow.monitor < 0) {
        return;
    }
    const QList<Monitor> &layout = m_rail->layout();
    const bool there = monitors::at(layout, m_frame) == m_follow.monitor;
    const QSize got = logicalSize(m_frame.size());
    const bool off = std::abs(got.width() - m_follow.logical.width()) > 2 || std::abs(got.height() - m_follow.logical.height()) > 2;
    const bool maximized = windowStates() & Qt::WindowMaximized;
    if (there && off && ((m_style & WS_THICKFRAME) || maximized) && !m_follow.corrected && m_follow.since.elapsed() < 4000) {
        // It arrived at another size than it has here: rescaled twice, or
        // not at all. Asked once more for its size; an app that insists on
        // its own keeps it.
        m_follow.corrected = true;
        const QSize wanted(int(std::lround(m_follow.logical.width() * scale())), int(std::lround(m_follow.logical.height() * scale())));
        qInfo("wildos-rdp: window %08x arrived at %dx%d; asked for %dx%d", m_id, m_frame.width(), m_frame.height(), wanted.width(), wanted.height());
        m_client->moveWindow(m_id, QRect(m_frame.topLeft(), wanted));
        m_followSettle.start(600);
        return;
    }
    m_follow.monitor = -1;
    if (!there) {
        qInfo("wildos-rdp: window %08x stayed on its monitor in Windows", m_id);
    }
    if (off && !m_loading && !maximized) {
        resize(got);
    }
}

QSize RailWindow::logicalSize(const QSize &remote) const
{
    return QSize(std::max(1, int(std::lround(remote.width() / scale()))), std::max(1, int(std::lround(remote.height() / scale()))));
}

RailWindow::Alpha RailWindow::alphaIn(const uchar *data, int stride, const QRegion &area, bool layered)
{
    bool solid = false;
    bool clear = false;
    bool soft = false;
    auto shaped = [&] { return layered ? (solid || soft) && (clear || soft) : solid && (clear || soft); };
    for (const QRect &r : area) {
        for (int y = r.top(); y <= r.bottom(); ++y) {
            const auto *row = reinterpret_cast<const quint32 *>(data + qsizetype(y) * stride);
            for (int x = r.left(); x <= r.right(); ++x) {
                const quint32 a = row[x] >> 24;
                solid |= a == 0xff;
                clear |= a == 0;
                soft |= a != 0 && a != 0xff;
            }
            if (shaped()) {
                return Alpha::Shaped;
            }
        }
    }
    return Alpha::Unsure;
}

bool RailWindow::remoteVisible() const
{
    return m_id != 0 && m_showState != stateHidden && m_frame.width() > 0 && m_frame.height() > 0;
}

void RailWindow::startLoading(const QString &title)
{
    m_loading = true;
    setTitle(title);
}

void RailWindow::stopLoading()
{
    if (!m_loading) {
        return;
    }
    m_loading = false;
    m_handoffTimer.stop();
    const QString title = property("remoteTitle").toString();
    if (!title.isEmpty()) {
        setTitle(title);
    }
    if (m_frame.isValid()) {
        resize(logicalSize(m_frame.size()));
    }
    m_damage = QRect(QPoint(0, 0), m_hasSurface ? m_surfaceSize : m_frame.size());
    m_frameSettle.start();
}

QSize RailWindow::intendedSize() const
{
    return m_targetSize.isValid() ? m_targetSize : size();
}

void RailWindow::resizeAroundCentre(const QSize &to)
{
    if (to == intendedSize()) {
        return;
    }
    m_targetSize = to;
    if (!KWinPlace::resizeAroundCentre(this, m_appId, to)) {
        resize(to);
        return;
    }
    const QSize from = size();
    QTimer::singleShot(400, this, [this, to, from] {
        if (m_targetSize != to || size() == to) {
            return;
        }
        if (size() == from) {
            // KWin did not do it: the size matters more than the place.
            resize(to);
        } else {
            // KWin gave it another size meanwhile (an arranged desktop took
            // it into its layout as it stopped loading): that one stands.
            m_targetSize = QSize();
        }
    });
}

void RailWindow::beginHandoff()
{
    if (hasPicture()) {
        appReady();
    } else {
        m_handoffTimer.start(handoffBlankMs);
    }
}

void RailWindow::appReady()
{
    if (m_loading && m_id) {
        m_handoffTimer.stop();
        m_rail->appReady(this);
    }
}

void RailWindow::adopt(quint32 id)
{
    m_id = id;
    // Windows sends a new window's picture straight away; if it has not
    // come (a window Windows had drawn before this connection), it is asked
    // for again.
    for (int delay : {800, 2500}) {
        QTimer::singleShot(delay, this, [this] {
            if (m_loading && !m_hasSurface && !m_primary && m_frame.isValid()) {
                m_client->refresh(m_frame);
            }
        });
    }
}

void RailWindow::unadopt()
{
    m_id = 0;
    m_hasSurface = false;
    m_primary = false;
    m_hasContent = false;
    m_surfaceId = 0;
    m_surfaceSize = QSize();
    m_frame = QRect();
    m_damage = QRegion();
    m_handoffTimer.stop();
}

void RailWindow::setRemoteState(quint32 id, quint32 style, quint32 exStyle, bool popup)
{
    if (id != m_id) {
        m_alpha = false;
        m_alphaChecked = false;
    }
    m_id = id;
    m_style = style;
    m_exStyle = exStyle;
    // Not only popups: an app's splash screen is a layered window of its
    // own, drawn with soft shadows or round corners whose see-through
    // pixels came out black when the alpha was thrown away.
    m_layered = exStyle & WS_EX_LAYERED;
    // A see-through window Windows passes clicks through (an app's overlay,
    // a dimmed backdrop) does the same here. Taking the clicks, one that
    // covered the screen left nothing under it usable, Onyz OS's own apps
    // included (issue 92).
    const bool clickThrough = (exStyle & WS_EX_TRANSPARENT) && (exStyle & WS_EX_LAYERED);
    if (clickThrough != flags().testFlag(Qt::WindowTransparentForInput)) {
        setFlag(Qt::WindowTransparentForInput, clickThrough);
    }
    if (popup != m_popup && !handle()) {
        m_popup = popup;
        // Menus and tooltips are popups of the window they belong to; they
        // never take the keyboard from it, which Windows keeps routing.
        setFlags(popup ? (Qt::ToolTip | Qt::FramelessWindowHint | Qt::WindowDoesNotAcceptFocus) : (Qt::Window | Qt::FramelessWindowHint));
    }
}

bool RailWindow::setRemoteFullScreen(bool full, QScreen *screen)
{
    if (full == m_fullScreen) {
        return false;
    }
    m_fullScreen = full;
    if (full && m_popup) {
        // Shown as a popup until now (a borderless window that then grew to
        // cover its monitor). A popup stays above every other window on the
        // desktop and can never be full screen, so it is made again as a
        // window of its own.
        const bool shown = isVisible();
        destroy();
        m_popup = false;
        setTransientParent(nullptr);
        setFlags(Qt::Window | Qt::FramelessWindowHint);
        m_store = std::make_unique<QBackingStore>(this);
        m_store->resize(size());
        m_iconSent = false;
        if (screen) {
            setScreen(screen);
        }
        return shown;
    }
    if (screen) {
        setScreen(screen);
    }
    if (!isVisible() || (windowStates() & Qt::WindowMinimized)) {
        return false;
    }
    if (full) {
        showFullScreen();
    } else {
        showNormal();
        if (m_frame.isValid()) {
            resize(logicalSize(m_frame.size()));
        }
    }
    return false;
}

void RailWindow::setFrame(const QRect &frame)
{
    const bool resized = frame.size() != m_frame.size();
    m_frame = frame;
    if (m_frame == m_asked) {
        m_asked = QRect();
    }
    if ((m_minTrack.isValid() || m_maxTrack.isValid())
        && (std::abs(scale() - m_trackScale) > 0.001 || monitors::at(m_rail->layout(), m_frame) != m_trackMonitor)) {
        applyMinMax();
    }
    if (resized) {
        m_frameSettle.start();
    }
    fixSize();
    if (followFrame()) {
        // On its way to another monitor: the size here holds until the app
        // has rescaled for it.
        return;
    }
    if (m_moveSize || m_sizeSettle.isActive()) {
        // An answer to a size already left behind; sizeSettled() catches up.
        return;
    }
    if (resized && !m_loading && !m_fullScreen && !(windowStates() & (Qt::WindowMaximized | Qt::WindowFullScreen))) {
        resize(logicalSize(frame.size()));
    }
}

void RailWindow::setShowState(quint32 state)
{
    m_showState = state;
}

void RailWindow::setRemoteTitle(const QString &title)
{
    if (!m_loading) {
        setTitle(title);
    } else {
        // Kept for when the app takes over.
        setProperty("remoteTitle", title);
    }
}

void RailWindow::setIcon(const QImage &image, bool big)
{
    if (image.isNull()) {
        return;
    }
    if (!big && !m_remoteIcon.isNull()) {
        return;
    }
    m_remoteIcon = image;
    QWindow::setIcon(QIcon(QPixmap::fromImage(image)));
    if (isVisible()) {
        sendIcon();
    }
}

void RailWindow::sendIcon()
{
    // Qt 6.8 does not pass a window's icon on to the compositor; the icon
    // Windows sent (or the app's, while loading) goes over the protocol
    // for it, so the taskbar shows it even for an app with no entry.
    if (m_popup) {
        return;
    }
    QImage image = m_remoteIcon;
    if (image.isNull()) {
        // Windows sent none (a WPF window often has none of its own): the
        // app's Start entry icon, before this program's own, which is all
        // QWindow::icon() falls back to.
        const QIcon entry = QIcon::fromTheme(m_appId);
        const QIcon fallback = entry.isNull() ? icon() : entry;
        if (!fallback.isNull()) {
            image = fallback.pixmap(QSize(64, 64)).toImage();
        }
    }
    if (!image.isNull()) {
        m_iconSent = WaylandExtras::instance().setIcon(this, image);
    }
}

void RailWindow::setAppId(const QString &appId)
{
    if (appId == m_appId) {
        return;
    }
    m_appId = appId;
    if (!isVisible() || m_popup) {
        return;
    }
    if (WaylandExtras::instance().setAppId(this, appId)) {
        // The icon may have been the stand-in for an app with no entry.
        if (m_remoteIcon.isNull()) {
            sendIcon();
        }
        return;
    }
    // Without the window's own protocol object the app id is only read
    // when the window is shown, so it is shown again to carry the new one.
    {
        const QString saved = QGuiApplication::desktopFileName();
        QGuiApplication::setDesktopFileName(appId);
        hide();
        show();
        QGuiApplication::setDesktopFileName(saved);
    }
}

void RailWindow::setMinMax(const QSize &minTrack, const QSize &maxTrack)
{
    if (minTrack.isValid() && minTrack.width() > 0) {
        m_minTrack = minTrack;
    }
    if (maxTrack.isValid() && maxTrack.width() > 0 && maxTrack.width() < 30000) {
        m_maxTrack = maxTrack;
    }
    applyMinMax();
}

void RailWindow::keepWindowsSize()
{
    m_windowsSize = true;
    fixSize();
}

void RailWindow::fixSize()
{
    if (!m_windowsSize || !m_frame.isValid()) {
        return;
    }
    // No other size is allowed, so the compositor leaves it out of the
    // layout of an arranged desktop. One laid out there was made the size of
    // its place, which went on to Windows as the menu's own size (#430).
    // The least size goes first: it may never be over the largest.
    const QSize size = logicalSize(m_frame.size());
    if (size == minimumSize() && size == maximumSize()) {
        return;
    }
    setMinimumSize(QSize(0, 0));
    setMaximumSize(size);
    setMinimumSize(size);
}

void RailWindow::applyMinMax()
{
    if (m_windowsSize) {
        return;
    }
    m_trackScale = scale();
    m_trackMonitor = m_frame.isValid() ? monitors::at(m_rail->layout(), m_frame) : -1;
    if (m_minTrack.isValid()) {
        setMinimumSize(logicalSize(m_minTrack));
    }
    if (!m_maxTrack.isValid()) {
        return;
    }
    // Windows' own largest size for a window that has none of its own is
    // its monitor and the borders round it. That is no limit here: the
    // window may be on a screen at another scale by now, where the same
    // pixels are a smaller part of it, and maximising would stop short
    // (#188).
    const QList<Monitor> &layout = m_rail->layout();
    const int monitor = m_trackMonitor;
    if (monitor >= 0 && m_maxTrack.width() >= layout[monitor].rect.width() && m_maxTrack.height() >= layout[monitor].rect.height()) {
        setMaximumSize(QSize(sizeLimit, sizeLimit));
        return;
    }
    setMaximumSize(logicalSize(m_maxTrack));
}

void RailWindow::surfaceDamaged(quint16 surfaceId, const QRegion &damage, const QSize &size)
{
    if (!m_hasSurface || surfaceId != m_surfaceId || size != m_surfaceSize) {
        m_surfaceId = surfaceId;
        m_surfaceSize = size;
        m_hasSurface = true;
        m_primary = false;
        m_damage = QRect(QPoint(0, 0), size);
    } else {
        m_damage += damage;
    }
    appReady();
    scheduleRender();
}

void RailWindow::primaryDamaged(const QRegion &desktopDamage)
{
    if (m_hasSurface) {
        return;
    }
    const QRect frame = m_frame.translated(-m_client->desktopOrigin());
    const QRegion mine = desktopDamage.intersected(frame).translated(-frame.topLeft());
    if (mine.isEmpty()) {
        return;
    }
    m_primary = true;
    m_damage += mine;
    appReady();
    scheduleRender();
}

void RailWindow::scheduleRender()
{
    // A window Windows drew before showing it gets its picture here before
    // it is shown, when it has no platform window yet: Qt drops the update
    // request then, and a flag left set would stop every later one, so the
    // window would only redraw when the compositor exposed it again (on a
    // focus change). The damage waits in m_damage for the first expose.
    if (m_updateQueued || !handle()) {
        return;
    }
    m_updateQueued = true;
    requestUpdate();
}

bool RailWindow::event(QEvent *event)
{
    switch (event->type()) {
    case QEvent::NativeGesture:
        if (m_id && !m_loading) {
            const auto gesture = static_cast<QNativeGestureEvent *>(event);
            rdpinput::pinch(m_client, gesture->gestureType(), gesture->value(), toRemote(gesture->position()), m_pinch);
        }
        return true;
    case QEvent::InputMethodQuery:
        answerInputMethod(static_cast<QInputMethodQueryEvent *>(event));
        return true;
    case QEvent::InputMethod: {
        // Qt delivers this at once but queues keys, and Lotus corrects a word
        // with Backspace keys before it writes: those go to Windows first.
        const QPointer<RailWindow> self(this);
        QWindowSystemInterface::flushWindowSystemEvents();
        if (self && m_id && !m_loading) {
            m_composition.take(m_client, static_cast<QInputMethodEvent *>(event));
        }
        return true;
    }
    case QEvent::Hide:
        // A window shown again is a new toplevel to the compositor.
        m_iconSent = false;
        m_opaqueSent = QRect();
        m_sharp->reset();
        break;
    case QEvent::PlatformSurface:
        if (static_cast<QPlatformSurfaceEvent *>(event)->surfaceEventType() == QPlatformSurfaceEvent::SurfaceAboutToBeDestroyed) {
            m_opaqueSent = QRect();
            m_sharp->reset();
        }
        break;
    case QEvent::UpdateRequest:
        m_updateQueued = false;
        render();
        return true;
    case QEvent::Close:
        event->ignore();
        if (m_id) {
            if ((m_keysDown.contains(0x38) || m_keysDown.contains(0x38 | 0x100))) {
                // Alt+F4 is the compositor's: Windows saw Alt go down and will
                // see it come up with nothing between, which opens the app's
                // menu or its key tips. A Ctrl tap in between stops that.
                m_client->sendKey(true, false, 0x1D);
                m_client->sendKey(false, false, 0x1D);
            }
            m_rail->closeRequested(this);
        }
        return true;
    case QEvent::Enter:
        if (m_id && !m_loading) {
            m_rail->pointerOver(scale());
        }
        if (m_moveSize) {
            finishMoveSize();
        }
        break;
    case QEvent::WindowStateChange:
        if (m_id && !m_loading && !m_popup) {
            const bool maximized = windowStates() & Qt::WindowMaximized;
            if (maximized && m_showState != stateMaximized) {
                if (m_moveSize) {
                    // Dragged to the top of the screen from the app's own
                    // title bar: Windows is still in its move loop, waiting
                    // for the button, and a maximise sent into the loop can
                    // be lost or undone as it ends, which leaves the app at
                    // its old size in a maximised window here (issue 92).
                    // The loop is ended first; Windows says when it is over.
                    finishMoveSize();
                    m_maximiseAfterMove = true;
                    m_maximiseTimer.start(1000);
                } else if (!m_maximiseAfterMove) {
                    sendMaximise();
                }
            } else if (!maximized) {
                m_maximiseAfterMove = false;
                m_maximiseSent = false;
                m_maximiseTimer.stop();
            }
            if (!maximized && m_showState == stateMaximized) {
                m_client->sysCommand(m_id, SC_RESTORE);
            }
        }
        break;
    default:
        break;
    }
    return QWindow::event(event);
}

void RailWindow::exposeEvent(QExposeEvent *)
{
    if (!isExposed()) {
        return;
    }
    if (!m_iconSent) {
        sendIcon();
    }
    m_damage = QRect(QPoint(0, 0), m_hasSurface ? m_surfaceSize : m_frame.size());
    render();
    // Shown: now it is on a screen, and Windows may have it on another
    // monitor (an app that opens where it was last time).
    m_screenSettle.start();
}

void RailWindow::askFrame(const QRect &frame)
{
    m_asked = frame;
    m_askedAt.start();
    m_client->moveWindow(m_id, frame);
}

QRect RailWindow::askedFrame() const
{
    return m_asked.isValid() && m_askedAt.elapsed() < askedMs ? m_asked : m_frame;
}

void RailWindow::resizeEvent(QResizeEvent *event)
{
    m_store->resize(event->size());
    if (event->size() == m_targetSize) {
        m_targetSize = QSize();
    }
    if (m_hasSurface) {
        m_damage = QRect(QPoint(0, 0), m_surfaceSize);
    }
    if (m_moveSize && m_moveSizeType != RAIL_WMSZ_MOVE) {
        m_sizeSettle.start();
    }
    if (!m_loading && m_id && !m_popup && !m_windowsSize && !m_moveSize && !m_fullScreen) {
        // The compositor sized the window itself (snapped to half the
        // screen, maximised): Windows follows, unless the window is on its
        // way to another monitor, which sets its size there.
        const QSize remote(int(std::lround(event->size().width() * scale())), int(std::lround(event->size().height() * scale())));
        const bool maximized = windowStates() & Qt::WindowMaximized;
        if (maximized) {
            sendWorkArea(event->size());
        } else if (logicalSize(askedFrame().size()) != event->size() && m_frame.isValid() && m_follow.monitor < 0) {
            m_sizeSettle.start();
            askFrame(QRect(askedFrame().topLeft(), remote));
        }
    }
}

void RailWindow::render()
{
    if (!isExposed()) {
        return;
    }
    renderRemote();
}

void RailWindow::renderRemote()
{
    if (m_unresponsive) {
        m_damage = QRect(QPoint(0, 0), m_hasSurface ? m_surfaceSize : m_frame.size());
    }
    if (m_damage.isEmpty()) {
        return;
    }
    const qreal dpr = devicePixelRatio();
    const QSize logical = size();
    // Windows' pixels become logical units at the monitor's scale. The
    // window's own pixel ratio differs from it on another screen, and below
    // 100%, where Qt keeps it at 1: only part of the window was painted
    // then, and its changes landed in the wrong places (#188).
    const double drawn = scale();
    QRegion logicalDamage;
    for (const QRect &r : m_damage) {
        logicalDamage += monitors::toLogical(r, drawn).intersected(QRect(QPoint(0, 0), logical));
    }
    const QRegion damage = m_damage;
    m_damage = QRegion();
    if (logicalDamage.isEmpty()) {
        return;
    }
    m_store->beginPaint(logicalDamage);
    auto *image = dynamic_cast<QImage *>(m_store->paintDevice());
    const bool exact = image && std::abs(dpr - drawn) < 0.01;
    // A layered popup keeps its alpha as it always has; a layered app window
    // only once its picture shows some, so one drawn by GDI with a fixed
    // opacity never turns invisible.
    bool opaque = !(m_layered && m_popup) && !m_alpha;
    auto copy = [&](const uchar *data, int stride, QSize size) {
        if (exact) {
            const QSize bounds = image->size().boundedTo(size);
            for (const QRect &l : logicalDamage) {
                const QRect d = deviceRect(l, dpr, bounds);
                for (int y = d.top(); y <= d.bottom(); ++y) {
                    auto *dst = reinterpret_cast<quint32 *>(image->scanLine(y)) + d.left();
                    const auto *src = reinterpret_cast<const quint32 *>(data + qsizetype(y) * stride) + d.left();
                    if (opaque) {
                        for (int x = 0; x < d.width(); ++x) {
                            dst[x] = src[x] | 0xff000000u;
                        }
                    } else {
                        std::memcpy(dst, src, size_t(d.width()) * 4);
                    }
                }
            }
        } else {
            // This screen's scale is not the one Windows draws at (the window
            // is on another screen): scaled, which costs some sharpness.
            const QImage source(data, size.width(), size.height(), stride, opaque ? QImage::Format_RGB32 : QImage::Format_ARGB32_Premultiplied);
            QPainter p(m_store->paintDevice());
            p.setRenderHint(QPainter::SmoothPixmapTransform);
            p.setClipRegion(logicalDamage);
            p.setCompositionMode(QPainter::CompositionMode_Source);
            p.drawImage(QRectF(0, 0, size.width() / drawn, size.height() / drawn), source);
        }
    };
    bool ok = false;
    if (m_hasSurface && (m_popup || m_layered) && !m_alphaChecked) {
        // A popup Windows draws with real transparency (rounded menus, key
        // tips) is drawn with it here; one drawn by GDI leaves the alpha
        // byte empty everywhere and is opaque. A layered window's first
        // pictures can be empty while it fades in, so it is looked at again
        // in what changes until its shape shows.
        m_client->withSurface(m_surfaceId, [&](const uchar *data, int stride, QSize size) {
            const QRegion area = damage.intersected(QRect(QPoint(0, 0), size));
            m_alpha = alphaIn(data, stride, area, m_layered) == Alpha::Shaped;
            m_alphaChecked = m_popup || m_alpha;
        });
        opaque = !(m_layered && m_popup) && !m_alpha;
    }
    auto withPixels = [&](const std::function<void(const uchar *data, int stride, QSize size)> &use) {
        if (m_hasSurface) {
            return m_client->withSurface(m_surfaceId, use);
        }
        if (m_primary) {
            return m_client->withPrimary([&](const uchar *data, int stride, QSize desktop) {
                const QRect area = m_frame.translated(-m_client->desktopOrigin()).intersected(QRect(QPoint(0, 0), desktop));
                if (area.isEmpty()) {
                    return;
                }
                const uchar *origin = data + qsizetype(area.top()) * stride + qsizetype(area.left()) * 4;
                use(origin, stride, area.size());
            });
        }
        return false;
    };
    ok = withPixels(copy);
    if (ok && m_unresponsive) {
        QPainter p(m_store->paintDevice());
        paintUnresponsive(p);
    }
    m_store->endPaint();
    // Where the window's own picture had to be scaled, Windows' pixels go
    // over it one for one; the scaled picture stays underneath for the
    // moments the two differ in size (a resize on its way). Not while the
    // window shows something over the app, nor for any window drawn with
    // its alpha (a see-through popup, a shaped splash screen): what shows
    // through would be drawn twice. Such a window is shown as before.
    bool sharp = false;
    if (ok && !exact && opaque && !m_unresponsive && SharpLayer::available()) {
        withPixels([&](const uchar *data, int stride, QSize size) {
            sharp = m_sharp->show(data, stride, size, opaque, damage, drawn, logical);
        });
    }
    if (!sharp) {
        m_sharp->hide();
    }
    if (ok) {
        // A Windows 11 app window has round corners, which KWin cuts once
        // the window says it is solid. Menus and tooltips (popups) and any
        // window drawn with see-through pixels (a splash screen's own shape)
        // keep the shape Windows drew them with; a layered window with none
        // is an ordinary one (Affinity's main window is layered). Solid only
        // where Windows' pixels reach, which mid resize can stop short of
        // the window's edge.
        QRect solid;
        if (opaque && !m_popup) {
            const QSize from = m_hasSurface ? m_surfaceSize : m_frame.size();
            solid = QRect(0, 0, int(from.width() / drawn), int(from.height() / drawn)).intersected(QRect(QPoint(0, 0), logical));
        }
        sendOpaque(solid);
        m_store->flush(logicalDamage);
        if (!m_hasContent) {
            m_hasContent = true;
            m_rail->windowDrawn(this);
        }
    }
}

void RailWindow::sendOpaque(const QRect &area)
{
    if (area == m_opaqueSent) {
        return;
    }
    if (WaylandExtras::instance().setOpaque(this, area)) {
        m_opaqueSent = area;
    }
}

void RailWindow::setUnresponsive(bool unresponsive)
{
    if (unresponsive == m_unresponsive) {
        return;
    }
    m_unresponsive = unresponsive;
    m_damage = QRect(QPoint(0, 0), m_hasSurface ? m_surfaceSize : m_frame.size());
    scheduleRender();
}

void RailWindow::paintUnresponsive(QPainter &p) const
{
    // The app's last picture, dimmed, with what is going on over it: a
    // window that simply stops reads as the app having hung.
    const QRectF all(QPointF(0, 0), QSizeF(size()));
    p.fillRect(all, QColor(9, 11, 15, 150));
    QFont f(QStringLiteral("Albert Sans"));
    f.setPixelSize(15);
    p.setFont(f);
    p.setPen(QColor(0xee, 0xf1, 0xf8));
    p.drawText(all.adjusted(24, 24, -24, -24), Qt::AlignCenter | Qt::TextWordWrap,
               QCoreApplication::translate("RailWindow", "Windows isn't responding. Reconnecting..."));
}

QPoint RailWindow::toRemote(const QPointF &local) const
{
    return QPoint(m_frame.x() + int(std::lround(local.x() * scale())), m_frame.y() + int(std::lround(local.y() * scale())));
}

void RailWindow::sendButton(QMouseEvent *event, bool down)
{
    rdpinput::button(m_client, event->button(), down, toRemote(event->position()));
}

void RailWindow::mousePressEvent(QMouseEvent *event)
{
    if (!m_id) {
        return;
    }
    if (!m_popup) {
        m_rail->windowActivated(this, true);
    }
    if (m_composition.active()) {
        // The click moves Windows' cursor away from the unfinished word.
        QGuiApplication::inputMethod()->commit();
        m_composition.forget();
    }
    m_pressLocal = event->position();
    if (event->button() == Qt::LeftButton) {
        m_pressRemote = toRemote(event->position());
    }
    sendButton(event, true);
}

void RailWindow::mouseReleaseEvent(QMouseEvent *event)
{
    if (!m_id) {
        return;
    }
    sendButton(event, false);
}

void RailWindow::mouseMoveEvent(QMouseEvent *event)
{
    if (!m_id) {
        return;
    }
    if (m_moveSize) {
        if (event->buttons() != Qt::NoButton) {
            return;
        }
        finishMoveSize();
    }
    m_rail->pointerOver(scale());
    rdpinput::move(m_client, toRemote(event->position()));
}

void RailWindow::mouseDoubleClickEvent(QMouseEvent *)
{
    // Qt sends the second press of a double click as well; Windows works out
    // double clicks from those itself.
}

void RailWindow::wheelEvent(QWheelEvent *event)
{
    if (!m_id) {
        return;
    }
    rdpinput::wheel(m_client, event->angleDelta(), toRemote(event->position()), m_wheelX, m_wheelY);
}

void RailWindow::keyPressEvent(QKeyEvent *event)
{
    if (!m_id) {
        return;
    }
    rdpinput::key(m_client, event, true, m_keysDown);
}

void RailWindow::keyReleaseEvent(QKeyEvent *event)
{
    if (!m_id) {
        return;
    }
    rdpinput::key(m_client, event, false, m_keysDown);
}

void RailWindow::answerInputMethod(QInputMethodQueryEvent *event) const
{
    const Qt::InputMethodQueries queries = event->queries();
    if (queries & Qt::ImEnabled) {
        event->setValue(Qt::ImEnabled, m_id && !m_loading && typingMethodInUse());
    }
    if (queries & Qt::ImHints) {
        // Windows' apps have their own capitals and suggestions.
        event->setValue(Qt::ImHints, int(Qt::ImhNoAutoUppercase | Qt::ImhNoPredictiveText));
    }
    if (queries & Qt::ImCursorRectangle) {
        const QPointF at = m_pressLocal.isNull() ? QPointF(width() / 2.0, height() / 2.0) : m_pressLocal;
        event->setValue(Qt::ImCursorRectangle, QRectF(at.x(), at.y() - 12, 1, 24));
    }
    event->accept();
}

void RailWindow::releaseKeys()
{
    // Keys held when the window lost the keyboard would otherwise stay down
    // in Windows: Alt from Alt+Tab is the usual one.
    rdpinput::releaseAll(m_client, m_keysDown);
}

void RailWindow::focusInEvent(QFocusEvent *)
{
    if (m_id && !m_loading && !m_popup) {
        m_rail->windowActivated(this, true);
    }
}

void RailWindow::focusOutEvent(QFocusEvent *)
{
    m_composition.forget();
    releaseKeys();
    if (m_id && !m_loading && !m_popup) {
        m_rail->windowActivated(this, false);
    }
}

void RailWindow::beginLocalMoveSize(quint16 type)
{
    bool started = false;
    if (type == RAIL_WMSZ_MOVE) {
        started = startSystemMove();
    } else if (const Qt::Edges edges = edgesFor(type)) {
        started = startSystemResize(edges);
    }
    if (started) {
        m_moveSize = true;
        m_moveSizeType = type;
        m_moveSizeStart = m_frame;
    }
}

void RailWindow::endLocalMoveSize()
{
    // Windows ended its loop before the drag here was seen to end: it still
    // needs the size the window was given.
    finishMoveSize(false);
    if (m_maximiseAfterMove) {
        m_maximiseAfterMove = false;
        m_maximiseTimer.stop();
        if ((windowStates() & Qt::WindowMaximized) && m_showState != stateMaximized) {
            sendMaximise();
        }
    }
}

void RailWindow::sendMaximise()
{
    // Maximised to the monitor it is on in Windows, which has to be this
    // screen's, and to the space this window has: the size event that
    // sends it may have come while the move was still under way.
    followScreen();
    sendWorkArea(size());
    m_client->sysCommand(m_id, SC_MAXIMIZE);
    m_maximiseSent = true;
    m_maximiseTimer.start(2000);
}

void RailWindow::maximiseTimeout()
{
    if (m_maximiseAfterMove) {
        // Windows never said its move loop was over.
        m_maximiseAfterMove = false;
        if ((windowStates() & Qt::WindowMaximized) && m_showState != stateMaximized) {
            sendMaximise();
        }
        return;
    }
    if (!m_maximiseSent) {
        return;
    }
    m_maximiseSent = false;
    if ((windowStates() & Qt::WindowMaximized) && m_showState != stateMaximized && m_frame.isValid()) {
        // Windows would not maximise the app (one with no maximise, or a
        // largest size of its own): this window goes back to the app's
        // size rather than show it in a corner of a bigger one.
        qInfo("wildos-rdp: window %08x was not maximised by Windows; shown at its own size", m_id);
        showNormal();
        resize(logicalSize(m_frame.size()));
    }
}

void RailWindow::sendWorkArea(const QSize &logical)
{
    const int monitor = m_rail->monitorFor(screen());
    // KWin's own work area for the screen, the same one every monitor is
    // given from the start; it also knows a taskbar at the top or left.
    if (const QRect known = m_rail->workAreaFor(monitor); known.isValid()) {
        m_client->setWorkArea(known);
        return;
    }
    const double s = m_rail->scaleForScreen(screen());
    const QPoint corner = monitor >= 0 ? m_rail->layout()[monitor].rect.topLeft() : QPoint(0, 0);
    m_client->setWorkArea(QRect(corner, QSize(int(std::lround(logical.width() * s)), int(std::lround(logical.height() * s)))));
}

void RailWindow::finishMoveSize(bool release)
{
    if (!m_moveSize) {
        return;
    }
    m_moveSize = false;
    // The compositor kept the button's release, so Windows is still in its
    // move loop: it gets the release where the press was, which leaves its
    // window where it is, and then the size the window was given here.
    if (release) {
        m_client->sendMouse(PTR_FLAGS_BUTTON1, m_pressRemote.x(), m_pressRemote.y());
    }
    if (m_moveSizeType == RAIL_WMSZ_MOVE) {
        return;
    }
    // Windows' answers to the size below wait for the window to settle.
    m_sizeSettle.start();
    const QSize remote(int(std::lround(width() * scale())), int(std::lround(height() * scale())));
    const Qt::Edges edges = edgesFor(m_moveSizeType);
    QRect next(m_moveSizeStart.topLeft(), remote);
    if (edges & Qt::LeftEdge) {
        next.moveLeft(m_moveSizeStart.left() + m_moveSizeStart.width() - remote.width());
    }
    if (edges & Qt::TopEdge) {
        next.moveTop(m_moveSizeStart.top() + m_moveSizeStart.height() - remote.height());
    }
    if (next != m_frame) {
        m_client->moveWindow(m_id, next);
    }
}

void RailWindow::sizeSettled()
{
    if (m_moveSize) {
        // The drag may still be going on: the next size the compositor
        // gives is sent to Windows as it comes, as for a snap.
        finishMoveSize();
        return;
    }
    // Windows' last frame came while the window was still being sized:
    // if Windows kept the app at another size (one it has a limit for),
    // the window takes that size.
    if (!m_loading && m_id && !m_popup && !m_fullScreen && m_frame.isValid() && m_follow.monitor < 0
        && !(windowStates() & (Qt::WindowMaximized | Qt::WindowFullScreen | Qt::WindowMinimized))
        && logicalSize(m_frame.size()) != size()) {
        resize(logicalSize(m_frame.size()));
    }
}

void RailWindow::frameSettled()
{
    if (!m_id || m_popup || m_fullScreen || !m_frame.isValid() || m_follow.monitor >= 0
        || (windowStates() & (Qt::WindowMaximized | Qt::WindowFullScreen | Qt::WindowMinimized))) {
        return;
    }
    if (m_loading || m_moveSize || m_sizeSettle.isActive()) {
        // Still being handed over or sized here: looked at again after.
        m_frameSettle.start();
        return;
    }
    if (m_hasSurface && m_surfaceSize != m_frame.size()) {
        // The last picture is from another size: Windows draws it again.
        m_client->refresh(m_frame);
    }
    const QSize wanted = logicalSize(m_frame.size());
    if (wanted == size()) {
        return;
    }
    m_rail->log(m_id, QStringLiteral("size here %1x%2 caught up with Windows' %3x%4").arg(size().width()).arg(size().height())
        .arg(m_frame.width()).arg(m_frame.height()));
    if (wanted == intendedSize()) {
        resize(wanted);
    } else {
        resizeAroundCentre(wanted);
    }
    m_damage = QRect(QPoint(0, 0), m_hasSurface ? m_surfaceSize : m_frame.size());
    requestUpdate();
}

QImage RailWindow::snapshot() const
{
    QImage out;
    auto copy = [&out](const uchar *data, int stride, QSize size) {
        out = QImage(data, size.width(), size.height(), stride, QImage::Format_RGB32).copy();
    };
    if (m_hasSurface) {
        m_client->withSurface(m_surfaceId, copy);
    } else if (m_primary) {
        m_client->withPrimary([&](const uchar *data, int stride, QSize desktop) {
            const QRect area = m_frame.translated(-m_client->desktopOrigin()).intersected(QRect(QPoint(0, 0), desktop));
            if (!area.isEmpty()) {
                copy(data + qsizetype(area.top()) * stride + qsizetype(area.left()) * 4, stride, area.size());
            }
        });
    }
    return out;
}
