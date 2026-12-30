/*
    SPDX-FileCopyrightText: 2026 Onyz OS Developers <dev@wildos.io>

    SPDX-License-Identifier: GPL-2.0-or-later
*/

#include "opening.h"

#include "../openfrom.h"

#include <core/output.h>
#include <core/rendertarget.h>
#include <core/renderviewport.h>
#include <effect/effecthandler.h>
#include <effect/effectwindow.h>
#include <input_event.h>
#include <opengl/glshadermanager.h>
#include <opengl/glvertexbuffer.h>
#include <opengl/openglcontext.h>
#include <window.h>
#include <workspace.h>

#include <QDBusConnection>
#include <QDBusMessage>
#include <QDBusServiceWatcher>
#include <QFile>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QPainter>
#include <QRadialGradient>
#include <QTimer>
#include <QVector2D>

#include <algorithm>
#include <cmath>

Q_LOGGING_CATEGORY(WILDOS_OPENING, "wildos.opening", QtWarningMsg)

static void ensureResources()
{
    Q_INIT_RESOURCE(opening);
}

using namespace KWin;

namespace WildOS
{

namespace
{
const QString objectPath = QStringLiteral("/org/wildos/Opening");
const QString parkAction = QStringLiteral("park");

// A press this long before the app was asked for is what opened it.
constexpr double pressMs = 4000;
// Someone who typed this recently in another app is still typing.
constexpr double typingMs = 5000;
// How long the taskbar has to say where the app's button is.
constexpr int buttonWaitMs = 250;
// How long the app's window has to appear once it was announced.
constexpr int windowWaitMs = 2000;
// How large the app's window is as it starts out of the icon, and out of
// something clicked.
constexpr double openStart = 113;
constexpr QSizeF pressStart(36, 32);
// A window this soon after a click in Start, Files or the desktop is what
// the click opened.
constexpr double placeMs = 2000;
bool modifier(Qt::Key key)
{
    switch (key) {
    case Qt::Key_Shift:
    case Qt::Key_Control:
    case Qt::Key_Alt:
    case Qt::Key_AltGr:
    case Qt::Key_Meta:
    case Qt::Key_Super_L:
    case Qt::Key_Super_R:
    case Qt::Key_CapsLock:
    case Qt::Key_NumLock:
        return true;
    default:
        return false;
    }
}
}

OpeningEffect::OpeningEffect()
    // Ahead of the windows and of other effects' grabs, behind the lock
    // screen and the global shortcuts.
    : InputEventFilter(InputFilterOrder::Effects)
    , m_watcher(new QDBusServiceWatcher(this))
{
    m_watcher->setConnection(QDBusConnection::sessionBus());
    m_watcher->setWatchMode(QDBusServiceWatcher::WatchForUnregistration);
    connect(m_watcher, &QDBusServiceWatcher::serviceUnregistered, this, [this](const QString &owner) {
        // The client went without a word: nothing is on its way any more.
        QStringList gone;
        for (const auto &item : m_items) {
            if (item->owner == owner) {
                gone.append(item->id);
            }
        }
        for (const QString &id : std::as_const(gone)) {
            Finish(id, QStringLiteral("fade"));
        }
        m_watcher->removeWatchedService(owner);
    });
    m_registered = QDBusConnection::sessionBus().registerObject(objectPath, this, QDBusConnection::ExportScriptableSlots | QDBusConnection::ExportScriptableSignals);
    if (!m_registered) {
        qCWarning(WILDOS_OPENING) << "Something else answers" << objectPath;
    }
    connect(effects, &EffectsHandler::windowAdded, this, &OpeningEffect::windowAdded);
    connect(effects, &EffectsHandler::windowActivated, this, [this](EffectWindow *w) {
        if (w && w->window() && w->window() != m_active) {
            m_activeBefore = m_active;
            m_active = w->window();
        }
    });
    m_active = workspace()->activeWindow();
    connect(effects, &EffectsHandler::windowDeleted, this, [this](EffectWindow *w) {
        for (const auto &item : m_items) {
            if (item->window == w) {
                item->window = nullptr;
            }
        }
    });
    connect(effects, &EffectsHandler::screenRemoved, this, [this](Output *screen) {
        effects->makeOpenGLContextCurrent();
        m_soft.erase(screen);
    });
    input()->installInputEventFilter(this);
}

OpeningEffect::~OpeningEffect()
{
    if (m_registered) {
        QDBusConnection::sessionBus().unregisterObject(objectPath);
    }
    if (m_intercepting) {
        effects->stopMouseInterception(this);
    }
    if (input()) {
        input()->uninstallInputEventFilter(this);
    }
    if (effects->isOpenGLCompositing()) {
        effects->makeOpenGLContextCurrent();
    }
    m_items.clear();
    m_soft.clear();
    m_blur.reset();
    m_soften.reset();
}

double OpeningEffect::now()
{
    return double(std::chrono::duration_cast<std::chrono::microseconds>(std::chrono::steady_clock::now().time_since_epoch()).count()) / 1000;
}

OpeningEffect::Item *OpeningEffect::find(const QString &id) const
{
    for (const auto &item : m_items) {
        if (item->id == id) {
            return item.get();
        }
    }
    return nullptr;
}

// The one in the middle of a screen, taking its buttons and Esc.
OpeningEffect::Item *OpeningEffect::middle() const
{
    for (const auto &item : m_items) {
        const auto phase = item->scene.phase();
        if (!item->parked && (phase == OpeningScene::Phase::Lifting || phase == OpeningScene::Phase::Resting)) {
            return item.get();
        }
    }
    return nullptr;
}

QPointF OpeningEffect::centre(const Item &item) const
{
    const QRectF g = item.screen ? item.screen->geometryF() : effects->virtualScreenGeometry().toRectF();
    // The design's place: 390 of 900 down.
    return QPointF(g.x() + g.width() / 2, g.y() + std::round(g.height() * 390 / 900));
}

QRectF OpeningEffect::softRect(const Item &item) const
{
    const QPointF c = centre(item) + QPointF(0, OpeningScene::softDrop);
    const double r = OpeningScene::softRadius;
    const QRectF all(c.x() - r, c.y() - r, 2 * r, 2 * r);
    return item.screen ? all.intersected(item.screen->geometryF()) : all;
}

// Everything the item may draw on now.
QRectF OpeningEffect::reach(const Item &item) const
{
    if (item.window) {
        return effects->virtualScreenGeometry().toRectF();
    }
    if (item.scene.flying() && item.screen) {
        return item.screen->geometryF();
    }
    return softRect(item);
}

void OpeningEffect::repaint(const Item &item)
{
    effects->addRepaint(reach(item));
}

void OpeningEffect::changed()
{
    Q_EMIT WaitingChanged();
}

void OpeningEffect::read(Item &item, const QString &state)
{
    const QJsonObject o = QJsonDocument::fromJson(state.toUtf8()).object();
    item.app = o.value(QLatin1String("app")).toString();
    item.title = o.value(QLatin1String("title")).toString();
    item.escape = o.value(QLatin1String("escape")).toString();
    OpeningScene::Content content;
    content.line = o.value(QLatin1String("line")).toString();
    content.detail = o.value(QLatin1String("detail")).toString();
    content.words = o.value(QLatin1String("words")).toBool();
    content.ring = o.value(QLatin1String("ring")).toBool(true);
    const QJsonArray buttons = o.value(QLatin1String("buttons")).toArray();
    for (const QJsonValue &b : buttons) {
        content.buttons.append({b[QLatin1String("id")].toString(), b[QLatin1String("text")].toString()});
    }
    item.scene.setContent(content, now());
}

void OpeningEffect::Show(const QString &id, const QString &state, const QByteArray &icon)
{
    if (id.isEmpty()) {
        return;
    }
    Item &item = *add(id);
    read(item, state);
    QImage picture;
    picture.loadFromData(icon);
    item.scene.setIcon(picture);
    takePress(item);
    lift(item);
}

OpeningEffect::Item *OpeningEffect::add(const QString &id)
{
    if (find(id)) {
        drop(id);
    }
    const double factor = effects->animationTimeFactor();
    auto made = std::make_unique<Item>(factor < 0.01, factor);
    Item *item = made.get();
    item->id = id;
    item->askedAt = now();
    if (calledFromDBus()) {
        item->owner = message().service();
        m_watcher->addWatchedService(item->owner);
    }
    m_items.push_back(std::move(made));
    return item;
}

bool OpeningEffect::takePress(Item &item)
{
    // Something typed since, such as Enter in Start's search, is what
    // opened it.
    if (now() - m_pressTime >= pressMs || m_typedTime > m_pressTime) {
        return false;
    }
    item.origin = m_pressAt;
    item.fromBar = m_pressBar;
    item.screen = effects->screenAt(m_pressAt.toPoint());
    // Used once: the next app may come from the keyboard.
    m_pressTime = -1e9;
    return true;
}

void OpeningEffect::lift(Item &item)
{
    if (Item *before = middle()) {
        park(*before);
    }
    if (!item.screen) {
        item.screen = effects->activeScreen();
    }
    place(item);
    item.escapeArmed = m_typedTime < item.askedAt && m_pressTime < item.askedAt;
    m_slowFrames = 0;
    m_frames = 0;
    m_lastFrame = 0;
    std::optional<QPointF> from;
    if (item.origin && !item.fromBar) {
        from = *item.origin - centre(item);
    } else {
        from = barPoint(item);
    }
    item.scene.lift(from, now(), false, item.askedAt);
    repaint(item);
    changed();
}

void OpeningEffect::place(Item &item)
{
    if (item.screen) {
        item.scene.setScale(item.screen->scale());
    }
}

void OpeningEffect::Update(const QString &id, const QString &state)
{
    Item *item = find(id);
    if (!item) {
        return;
    }
    const QString line = item->scene.content().line;
    read(*item, state);
    if (m_hoverItem == id && !m_hoverButton.isEmpty()) {
        // The buttons may have changed under the pointer.
        Item *over = nullptr;
        const QString button = buttonAt(effects->cursorPos(), &over);
        hold(over, button);
    }
    repaint(*item);
    if (line != item->scene.content().line) {
        changed();
    }
}

void OpeningEffect::Open(const QString &id, uint pid)
{
    Item *item = find(id);
    if (!item) {
        return;
    }
    item->pid = pid;
    QTimer::singleShot(windowWaitMs, this, [this, id, pid] {
        // The window never came: nothing is left to wait for here.
        if (Item *late = find(id); late && late->pid == pid && !late->window) {
            Finish(id, QStringLiteral("fade"));
        }
    });
}

void OpeningEffect::Finish(const QString &id, const QString &how)
{
    Item *item = find(id);
    if (!item || item->window) {
        return;
    }
    if (m_hoverItem == id) {
        hold(nullptr, QString());
    }
    // Off the taskbar's list at once; only the picture is still leaving.
    item->id.clear();
    item->pid = 0;
    if (item->parked || !item->scene.visible()) {
        item->scene.hide();
    } else {
        item->scene.leave(how == QLatin1String("back") ? barPoint(*item) : std::nullopt, now(), true);
    }
    repaint(*item);
    std::erase_if(m_items, [](const auto &i) {
        return i->id.isEmpty() && !i->scene.visible();
    });
    changed();
}

QString OpeningEffect::Waiting() const
{
    QJsonArray out;
    for (const auto &item : m_items) {
        if (item->id.isEmpty()) {
            continue;
        }
        out.append(QJsonObject{{QStringLiteral("id"), item->id},
                               {QStringLiteral("app"), item->app},
                               {QStringLiteral("title"), item->title},
                               {QStringLiteral("line"), item->scene.content().line},
                               {QStringLiteral("parked"), item->parked}});
    }
    return QString::fromUtf8(QJsonDocument(out).toJson(QJsonDocument::Compact));
}

void OpeningEffect::Button(const QString &id, double x, double y, double width, double height)
{
    Item *item = find(id);
    if (!item || width <= 0 || height <= 0) {
        return;
    }
    const QRectF rect(x, y, width, height);
    if (Output *screen = effects->screenAt(rect.center().toPoint())) {
        item->buttons.insert(screen->name(), rect);
    }
    if (item->parkDue) {
        flyToBar(*item);
    }
}

// Where the icon goes: the app's button on its own screen, on any other,
// or where it came from.
std::optional<QPointF> OpeningEffect::barPoint(const Item &item) const
{
    if (item.screen && item.buttons.contains(item.screen->name())) {
        return item.buttons.value(item.screen->name()).center() - centre(item);
    }
    if (item.origin) {
        return *item.origin - centre(item);
    }
    if (!item.buttons.isEmpty()) {
        return item.buttons.cbegin()->center() - centre(item);
    }
    return std::nullopt;
}

void OpeningEffect::park(Item &item)
{
    if (item.parked) {
        return;
    }
    item.parked = true;
    if (m_hoverItem == item.id) {
        hold(nullptr, QString());
    }
    if (item.screen && item.buttons.contains(item.screen->name())) {
        flyToBar(item);
    } else {
        // An app that isn't pinned gets its button now, and the taskbar
        // says where in a moment.
        item.parkDue = true;
        QTimer::singleShot(buttonWaitMs, this, [this, id = item.id] {
            if (Item *late = find(id); late && late->parkDue) {
                flyToBar(*late);
            }
        });
    }
    changed();
}

void OpeningEffect::flyToBar(Item &item)
{
    item.parkDue = false;
    item.scene.leave(barPoint(item), now(), false);
    repaint(item);
}

void OpeningEffect::Raise(const QString &id)
{
    Item *item = find(id);
    if (!item || !item->parked || item->window) {
        return;
    }
    if (Item *before = middle()) {
        park(*before);
    }
    item->parked = false;
    item->parkDue = false;
    if (Output *screen = effects->screenAt(effects->cursorPos().toPoint())) {
        // The taskbar it was clicked on is where the person is.
        item->screen = screen;
        place(*item);
    }
    item->escapeArmed = true;
    m_slowFrames = 0;
    m_frames = 0;
    m_lastFrame = 0;
    item->scene.lift(barPoint(*item), now(), true);
    repaint(*item);
    changed();
}

void OpeningEffect::drop(const QString &id)
{
    if (m_hoverItem == id) {
        hold(nullptr, QString());
    }
    if (effects->isOpenGLCompositing()) {
        effects->makeOpenGLContextCurrent();
    }
    std::erase_if(m_items, [this, &id](const auto &item) {
        if (item->id != id) {
            return false;
        }
        repaint(*item);
        return true;
    });
}

// Nobody said it was coming, as with another window of an app already
// open, but it was clicked open a moment ago.
void OpeningEffect::openFromPress(EffectWindow *w)
{
    if (!m_pressPlace || now() - m_pressTime >= placeMs || m_typedTime > m_pressTime || !w->isNormalWindow() || w->window()->isTransient()
        || w->window()->skipTaskbar()) {
        return;
    }
    m_pressTime = -1e9;
    w->setData(OpenFromRole, QRectF(m_pressAt - QPointF(pressStart.width() / 2, pressStart.height() / 2), pressStart));
}

void OpeningEffect::windowAdded(EffectWindow *w)
{
    if (!w->window() || !w->isManaged() || w->isPopupWindow() || w->isMinimized()) {
        return;
    }
    Item *item = nullptr;
    for (const auto &i : m_items) {
        if (i->id.isEmpty() || i->window) {
            continue;
        }
        if (i->pid && i->pid == uint(w->pid())) {
            item = i.get();
            break;
        }
    }
    if (!item) {
        openFromPress(w);
        return;
    }
    const double t = now();
    const auto forget = [this, item] {
        item->id.clear();
        item->pid = 0;
        std::erase_if(m_items, [item](const auto &i) {
            return i.get() == item && !i->scene.visible();
        });
        changed();
    };
    Window *front = workspace()->activeWindow();
    if (front == w->window()) {
        front = m_active == front ? m_activeBefore : m_active;
    }
    const bool typing = item->parked && t - m_typedTime < typingMs && front && !front->isDeleted() && front->isNormalWindow() && !front->isMinimized();
    if (m_hoverItem == item->id) {
        hold(nullptr, QString());
    }
    if (item->parked) {
        // Out of its button on the taskbar, as any window.
        item->scene.hide();
        forget();
        if (typing) {
            openBehind(w, front);
        }
        effects->addRepaintFull();
        return;
    }
    item->window = w;
    item->scene.advance(t);
    const QRectF icon = item->scene.iconRect();
    const double side = openStart * icon.width() / OpeningScene::iconSize;
    w->setData(OpenFromRole, QRectF(centre(*item) + icon.center() - QPointF(side / 2, side / 2), QSizeF(side, side)));
    item->scene.open(t);
    forget();
    effects->addRepaintFull();
}

// The person is typing in another app: the window goes under that one and
// asks for attention on the taskbar, once KWin has finished adding it.
void OpeningEffect::openBehind(EffectWindow *w, Window *front)
{
    QPointer<Window> window(w->window());
    QPointer<Window> before(front);
    QMetaObject::invokeMethod(
        this,
        [window, before] {
            if (!window || !before || window->isDeleted() || before->isDeleted()) {
                return;
            }
            workspace()->stackBelow(window, before);
            workspace()->activateWindow(before);
            window->demandAttention();
        },
        Qt::QueuedConnection);
}

bool OpeningEffect::isActive() const
{
    if (effects->isScreenLocked()) {
        return false;
    }
    return std::any_of(m_items.cbegin(), m_items.cend(), [](const auto &item) {
        return item->scene.visible();
    });
}

int OpeningEffect::requestedEffectChainPosition() const
{
    // Outside the other effects, as it draws over what they made of the
    // desktop.
    return 8;
}

void OpeningEffect::prePaintScreen(ScreenPrePaintData &data, std::chrono::milliseconds presentTime)
{
    const double t = now();
    for (const auto &item : m_items) {
        if (!item->scene.visible()) {
            continue;
        }
        if (item->screen) {
            item->scene.setScale(item->screen->scale());
        }
        item->scene.advance(t);
        if (!data.screen || data.screen == item->screen || item->window) {
            // All of it, every time: the blur reads what is on screen, and
            // must never read its own work from the frame before.
            data.paint += reach(*item).toAlignedRect();
        }
    }
    effects->prePaintScreen(data, presentTime);
}

void OpeningEffect::prePaintWindow(EffectWindow *w, WindowPrePaintData &data, std::chrono::milliseconds presentTime)
{
    for (const auto &item : m_items) {
        if (item->window == w) {
            data.setTranslucent();
        }
    }
    effects->prePaintWindow(w, data, presentTime);
}

void OpeningEffect::paintWindow(const RenderTarget &renderTarget, const RenderViewport &viewport, EffectWindow *w, int mask, QRegion region, WindowPaintData &data)
{
    Item *item = nullptr;
    for (const auto &i : m_items) {
        if (i->window == w) {
            item = i.get();
        }
    }
    if (!item) {
        effects->paintWindow(renderTarget, viewport, w, mask, region, data);
        return;
    }
    if (!m_softDrawn && item->screen && viewport.renderRect().intersects(softRect(*item))) {
        // Under the window, so it comes up clear while the desktop round
        // it is still clearing. Only the icon stays above it.
        drawSoft(renderTarget, viewport, *item);
        drawLayers(renderTarget, viewport, *item, Which::Under);
        m_softDrawn = true;
        m_underDrawn = item;
    }
    effects->paintWindow(renderTarget, viewport, w, mask, region, data);
}

void OpeningEffect::paintScreen(const RenderTarget &renderTarget, const RenderViewport &viewport, int mask, const QRegion &region, Output *screen)
{
    m_softDrawn = false;
    m_underDrawn = nullptr;
    effects->paintScreen(renderTarget, viewport, mask, region, screen);
    if (effects->isScreenLocked()) {
        return;
    }
    // With two on one screen (one leaving as the next comes) the desktop is
    // softened once, by the stronger.
    Item *strongest = nullptr;
    for (const auto &item : m_items) {
        if (item->screen && (!screen || item->screen == screen) && item->scene.visible()
            && (!strongest || item->scene.softness() > strongest->scene.softness())) {
            strongest = item.get();
        }
    }
    if (strongest && !m_softDrawn) {
        drawSoft(renderTarget, viewport, *strongest);
    }
    for (const auto &item : m_items) {
        if (item->screen && (!screen || item->screen == screen)) {
            drawLayers(renderTarget, viewport, *item, item.get() == m_underDrawn ? Which::Over : Which::All);
        }
    }
}

void OpeningEffect::postPaintScreen()
{
    const double t = now();
    bool any = false;
    for (const auto &item : m_items) {
        if (item->scene.visible()) {
            repaint(*item);
            any = true;
        }
    }
    std::erase_if(m_items, [](const auto &item) {
        return item->id.isEmpty() && !item->scene.visible();
    });
    if (any && !m_plain) {
        // Frames well over their time, while the desktop is softened, mean
        // the graphics here are not up to the blur.
        if (m_lastFrame > 0 && t - m_lastFrame < 500) {
            ++m_frames;
            m_slowFrames += t - m_lastFrame > 34 ? 1 : 0;
            if (m_frames >= 60) {
                m_plain = m_slowFrames > 30;
                m_frames = 0;
                m_slowFrames = 0;
            }
        }
        m_lastFrame = t;
    } else {
        m_lastFrame = 0;
    }
    effects->postPaintScreen();
}

QString OpeningEffect::buttonAt(const QPointF &at, Item **over) const
{
    *over = nullptr;
    Item *item = middle();
    if (!item || !item->screen || !item->screen->geometryF().contains(at)) {
        return {};
    }
    const QString button = item->scene.buttonAt(at - centre(*item));
    if (!button.isEmpty()) {
        *over = item;
    }
    return button;
}

void OpeningEffect::hold(Item *item, const QString &button)
{
    if (Item *before = find(m_hoverItem); before && before != item) {
        before->scene.setHover(QString());
        repaint(*before);
    }
    m_hoverItem = item ? item->id : QString();
    m_hoverButton = item ? button : QString();
    if (item) {
        item->scene.setHover(button);
        repaint(*item);
        if (!m_intercepting) {
            m_intercepting = true;
            effects->startMouseInterception(this, Qt::PointingHandCursor);
        }
    } else if (m_intercepting) {
        m_intercepting = false;
        effects->stopMouseInterception(this);
    }
}

void OpeningEffect::act(Item &item, const QString &action)
{
    if (action == parkAction) {
        park(item);
        return;
    }
    Q_EMIT Action(item.id, action);
}

// Something else was clicked or typed in: Esc is that app's from here on.
void OpeningEffect::noteElsewhere()
{
    for (const auto &item : m_items) {
        item->escapeArmed = false;
    }
}

void OpeningEffect::pressed(const QPointF &at)
{
    m_pressAt = at;
    m_pressTime = now();
    m_pressBar = false;
    m_pressPlace = false;
    if (const Window *on = input()->findToplevel(at)) {
        const QString name = on->resourceClass().toLower();
        m_pressBar = on->isDock();
        m_pressPlace = !m_pressBar && (on->isDesktop() || name.contains(QLatin1String("plasmashell")) || name.contains(QLatin1String("wildos.files")) || name.contains(QLatin1String("wildos-files")));
    }
    noteElsewhere();
}

bool OpeningEffect::pointerMotion(PointerMotionEvent *event)
{
    Item *item = nullptr;
    const QString button = effects->isScreenLocked() ? QString() : buttonAt(event->position, &item);
    if (item || m_intercepting) {
        if (button != m_hoverButton || (item ? item->id : QString()) != m_hoverItem) {
            hold(item, button);
        }
    }
    return false;
}

bool OpeningEffect::pointerButton(PointerButtonEvent *event)
{
    if (event->state != PointerButtonState::Pressed) {
        return m_intercepting;
    }
    Item *item = nullptr;
    const QString button = buttonAt(event->position, &item);
    if (!item) {
        if (event->button == Qt::LeftButton) {
            pressed(event->position);
        } else {
            noteElsewhere();
        }
        return false;
    }
    if (event->button == Qt::LeftButton) {
        act(*item, button);
    }
    return true;
}

bool OpeningEffect::touchDown(qint32 id, const QPointF &pos, std::chrono::microseconds time)
{
    Q_UNUSED(time)
    Item *item = nullptr;
    const QString button = buttonAt(pos, &item);
    if (!item) {
        pressed(pos);
        return false;
    }
    m_touch = id;
    m_touchItem = item->id;
    m_touchButton = button;
    return true;
}

bool OpeningEffect::touchUp(qint32 id, std::chrono::microseconds time)
{
    Q_UNUSED(time)
    if (m_touch != id) {
        return false;
    }
    m_touch = -1;
    if (Item *item = find(m_touchItem)) {
        act(*item, m_touchButton);
    }
    return true;
}

bool OpeningEffect::keyboardKey(KeyboardKeyEvent *event)
{
    if (event->state == KeyboardKeyState::Released) {
        // The press was taken here, so its release is too.
        return event->key == Qt::Key_Escape && std::exchange(m_escapeHeld, false);
    }
    if (event->key == Qt::Key_Escape) {
        if (m_escapeHeld) {
            return true;
        }
        Item *item = middle();
        if (item && item->escapeArmed && !item->escape.isEmpty() && !(event->modifiers & ~Qt::KeypadModifier)) {
            m_escapeHeld = true;
            act(*item, item->escape);
            return true;
        }
        return false;
    }
    if (event->state == KeyboardKeyState::Pressed && !modifier(event->key)) {
        m_typedTime = now();
        noteElsewhere();
    }
    return false;
}

bool OpeningEffect::ensureShaders()
{
    if (m_soften) {
        return true;
    }
    if (m_shadersFailed) {
        return false;
    }
    ensureResources();

    // Same choice of dialect as KWin's own generated shaders.
    const auto context = OpenGlContext::currentContext();
    QByteArray header;
    bool modern;
    if (context->isOpenGLES()) {
        modern = context->glslVersion() >= Version(3, 0);
        header = modern ? QByteArrayLiteral("#version 300 es\n") : QByteArray();
        header += QByteArrayLiteral("precision highp float;\n");
    } else {
        modern = context->glslVersion() >= Version(1, 40);
        header = modern ? QByteArrayLiteral("#version 140\n") : QByteArray();
    }
    if (modern) {
        header += QByteArrayLiteral("#define IN in\n#define TEXTURE texture\n#define FRAG_COLOR fragColor\nout vec4 fragColor;\n");
    } else {
        header += QByteArrayLiteral("#define IN varying\n#define TEXTURE texture2D\n#define FRAG_COLOR gl_FragColor\n");
    }
    const auto load = [&header](const QString &name, ShaderTraits traits) -> std::unique_ptr<GLShader> {
        QFile file(QStringLiteral(":/wildos/opening/") + name);
        if (!file.open(QIODevice::ReadOnly)) {
            qCWarning(WILDOS_OPENING) << "Could not read" << name;
            return nullptr;
        }
        auto shader = ShaderManager::instance()->generateCustomShader(traits, QByteArray(), header + file.readAll());
        if (!shader || !shader->isValid()) {
            qCWarning(WILDOS_OPENING) << name << "failed to build";
            return nullptr;
        }
        return shader;
    };
    auto blur = load(QStringLiteral("blur.frag"), ShaderTrait::MapTexture);
    auto soften = load(QStringLiteral("soften.frag"), ShaderTrait::MapTexture);
    if (!blur || !soften) {
        m_shadersFailed = true;
        return false;
    }
    m_blur = std::move(blur);
    m_soften = std::move(soften);
    m_blurStep = m_blur->uniformLocation("texel");
    m_blurSpread = m_blur->uniformLocation("spread");
    m_softStrength = m_soften->uniformLocation("strength");
    m_softSize = m_soften->uniformLocation("boxSize");
    m_softCentre = m_soften->uniformLocation("middle");
    m_softBlurred = m_soften->uniformLocation("blurred");
    m_softDim = m_soften->uniformLocation("dim");
    m_softSaturation = m_soften->uniformLocation("saturate");
    return true;
}

// Two triangles over `rect`, the texture upright.
static bool quad(GLVertexBuffer *vbo, const QRectF &rect)
{
    vbo->reset();
    vbo->setAttribLayout(std::span(GLVertexBuffer::GLVertex2DLayout), sizeof(GLVertex2D));
    const auto map = vbo->map<GLVertex2D>(6);
    if (!map) {
        return false;
    }
    const float x0 = float(rect.left());
    const float y0 = float(rect.top());
    const float x1 = float(rect.right());
    const float y1 = float(rect.bottom());
    // Offscreen textures are the GL way up: y runs bottom to top.
    (*map)[0] = GLVertex2D{.position = {x0, y0}, .texcoord = {0, 1}};
    (*map)[1] = GLVertex2D{.position = {x1, y1}, .texcoord = {1, 0}};
    (*map)[2] = GLVertex2D{.position = {x0, y1}, .texcoord = {0, 0}};
    (*map)[3] = GLVertex2D{.position = {x0, y0}, .texcoord = {0, 1}};
    (*map)[4] = GLVertex2D{.position = {x1, y0}, .texcoord = {1, 1}};
    (*map)[5] = GLVertex2D{.position = {x1, y1}, .texcoord = {1, 0}};
    vbo->unmap();
    return true;
}

// The desktop inside `rect`, blurred as by CSS's blur(22px), in the last of
// the textures. It works at half and quarter size, where the same blur
// takes a sixteenth of the reads and nobody can tell.
bool OpeningEffect::blurBehind(const RenderTarget &renderTarget, const RenderViewport &viewport, const QRect &rect, Soft &soft)
{
    const std::array<QSize, 3> sizes{QSize(rect.width() / 2, rect.height() / 2), QSize(rect.width() / 4, rect.height() / 2),
                                     QSize(rect.width() / 4, rect.height() / 4)};
    for (size_t i = 0; i < 3; ++i) {
        if (sizes[i].isEmpty()) {
            return false;
        }
        if (soft.textures[i] && soft.textures[i]->size() == sizes[i]) {
            continue;
        }
        soft.targets[i].reset();
        // More than eight bits, or a gradient this wide shows its steps.
        soft.textures[i] = GLTexture::allocate(GL_RGBA16F, sizes[i]);
        if (!soft.textures[i]) {
            soft.textures[i] = GLTexture::allocate(GL_RGBA8, sizes[i]);
        }
        if (!soft.textures[i]) {
            return false;
        }
        soft.textures[i]->setFilter(GL_LINEAR);
        soft.textures[i]->setWrapMode(GL_CLAMP_TO_EDGE);
        soft.targets[i] = std::make_unique<GLFramebuffer>(soft.textures[i].get());
        if (!soft.targets[i]->valid()) {
            soft.targets[i].reset();
            soft.textures[i].reset();
            return false;
        }
    }
    if (!soft.targets[0]->blitFromRenderTarget(renderTarget, viewport, rect, QRect(QPoint(0, 0), sizes[0]))) {
        return false;
    }
    GLVertexBuffer *vbo = GLVertexBuffer::streamingBuffer();
    if (!quad(vbo, QRectF(0, 0, 1, 1))) {
        return false;
    }
    vbo->bindArrays();
    QMatrix4x4 projection;
    projection.ortho(QRectF(0, 0, 1, 1));
    glDisable(GL_BLEND);
    {
        ShaderBinder binder(m_blur.get());
        m_blur->setUniform(GLShader::Mat4Uniform::ModelViewProjectionMatrix, projection);
        for (size_t i = 1; i < 3; ++i) {
            const GLTexture *from = soft.textures[i - 1].get();
            m_blur->setUniform(m_blurStep, i == 1 ? QVector2D(1.0f / float(from->width()), 0) : QVector2D(0, 1.0f / float(from->height())));
            // 22 logical units, in the half size pixels both passes read.
            m_blur->setUniform(m_blurSpread, 11.0f);
            soft.textures[i - 1]->bind();
            GLFramebuffer::pushFramebuffer(soft.targets[i].get());
            vbo->draw(GL_TRIANGLES, 0, 6);
            GLFramebuffer::popFramebuffer();
            soft.textures[i - 1]->unbind();
        }
    }
    vbo->unbindArrays();
    return true;
}

void OpeningEffect::drawSoft(const RenderTarget &renderTarget, const RenderViewport &viewport, Item &item)
{
    const double strength = item.scene.softness();
    const QRect rect = softRect(item).toAlignedRect();
    if (strength <= 0.002 || rect.isEmpty()) {
        return;
    }
    const QPointF middle = centre(item) + QPointF(0, OpeningScene::softDrop) - rect.topLeft();
    if (!effects->isOpenGLCompositing()) {
        QPainter *p = effects->scenePainter();
        if (!p) {
            return;
        }
        QRadialGradient gradient(rect.topLeft() + middle, OpeningScene::softRadius);
        for (const auto &[at, alpha] : {std::pair(0.0, 1.0), std::pair(0.28, 0.86), std::pair(0.58, 0.45), std::pair(0.82, 0.12), std::pair(1.0, 0.0)}) {
            gradient.setColorAt(at, QColor(0, 0, 0, int(std::lround(alpha * 0.4 * 255 * strength))));
        }
        p->fillRect(rect, gradient);
        return;
    }
    if (!ensureShaders()) {
        return;
    }
    Soft &soft = m_soft[item.screen.data()];
    const bool blurred = !m_plain && !effects->openglContext()->isSoftwareRenderer() && blurBehind(renderTarget, viewport, rect, soft);

    const double scale = viewport.scale();
    GLVertexBuffer *vbo = GLVertexBuffer::streamingBuffer();
    if (!quad(vbo, QRectF(rect.x() * scale, rect.y() * scale, rect.width() * scale, rect.height() * scale))) {
        return;
    }
    vbo->bindArrays();
    ShaderBinder binder(m_soften.get());
    m_soften->setUniform(GLShader::Mat4Uniform::ModelViewProjectionMatrix, viewport.projectionMatrix());
    m_soften->setUniform(m_softStrength, float(strength));
    m_soften->setUniform(m_softSize, QVector2D(float(rect.width()), float(rect.height())));
    m_soften->setUniform(m_softCentre, QVector2D(middle));
    m_soften->setUniform(m_softBlurred, blurred ? 1.0f : 0.0f);
    // The design's brightness(.6), which is on sRGB's scale; the desktop is
    // read as the screen takes it, and an HDR screen's scale is steeper.
    float dim = 0.6f;
    switch (renderTarget.colorDescription().transferFunction().type) {
    case TransferFunction::PerceptualQuantizer:
        dim = 0.8f;
        break;
    case TransferFunction::linear:
        dim = 0.33f;
        break;
    default:
        break;
    }
    m_soften->setUniform(m_softDim, dim);
    m_soften->setUniform(m_softSaturation, 1.15f);
    glEnable(GL_BLEND);
    glBlendFunc(GL_ONE, GL_ONE_MINUS_SRC_ALPHA);
    if (blurred) {
        soft.textures[2]->bind();
    }
    vbo->draw(GL_TRIANGLES, 0, 6);
    if (blurred) {
        soft.textures[2]->unbind();
    }
    glDisable(GL_BLEND);
    vbo->unbindArrays();
}

void OpeningEffect::drawLayers(const RenderTarget &renderTarget, const RenderViewport &viewport, Item &item, Which which)
{
    const QPointF c = centre(item);
    QList<OpeningScene::Layer> layers = item.scene.layers();
    if (which != Which::All) {
        layers.removeIf([which](const OpeningScene::Layer &layer) {
            return (layer.slot == OpeningScene::iconSlot) != (which == Which::Over);
        });
    }
    if (layers.isEmpty()) {
        return;
    }
    if (!effects->isOpenGLCompositing()) {
        QPainter *p = effects->scenePainter();
        if (!p) {
            return;
        }
        p->save();
        p->setRenderHint(QPainter::SmoothPixmapTransform);
        for (const auto &layer : layers) {
            p->setOpacity(layer.opacity);
            p->drawImage(layer.rect.translated(c), *layer.image);
        }
        p->restore();
        return;
    }
    const double scale = viewport.scale();
    ShaderBinder binder(ShaderTrait::MapTexture | ShaderTrait::Modulate | ShaderTrait::TransformColorspace);
    GLShader *shader = binder.shader();
    shader->setColorspaceUniforms(ColorDescription::sRGB, renderTarget.colorDescription(), RenderingIntent::Perceptual);
    glEnable(GL_BLEND);
    glBlendFunc(GL_ONE, GL_ONE_MINUS_SRC_ALPHA);
    for (const auto &layer : layers) {
        auto &texture = item.textures[size_t(layer.slot)];
        qint64 &key = item.keys[size_t(layer.slot)];
        if (!texture || texture->size() != layer.image->size()) {
            texture = GLTexture::upload(*layer.image);
            if (!texture) {
                continue;
            }
            texture->setFilter(GL_LINEAR);
            texture->setWrapMode(GL_CLAMP_TO_EDGE);
            key = layer.image->cacheKey();
        } else if (key != layer.image->cacheKey()) {
            texture->update(*layer.image, layer.image->rect());
            key = layer.image->cacheKey();
        }
        QRectF rect = layer.rect.translated(c);
        rect = QRectF(rect.topLeft() * scale, rect.size() * scale);
        if (std::abs(rect.width() - texture->width()) < 1 && std::abs(rect.height() - texture->height()) < 1 && layer.rect.height() < 120) {
            // Words and buttons at rest sit on whole pixels, or they blur.
            rect = QRectF(std::round(rect.x()), std::round(rect.y()), texture->width(), texture->height());
        }
        QMatrix4x4 mvp = viewport.projectionMatrix();
        mvp.translate(float(rect.x()), float(rect.y()));
        shader->setUniform(GLShader::Mat4Uniform::ModelViewProjectionMatrix, mvp);
        const float a = float(layer.opacity);
        shader->setUniform(GLShader::Vec4Uniform::ModulationConstant, QVector4D(a, a, a, a));
        texture->bind();
        texture->render(rect.size());
        texture->unbind();
    }
    glDisable(GL_BLEND);
}

}

KWIN_EFFECT_FACTORY(WildOS::OpeningEffect, "metadata.json")

#include "opening.moc"
