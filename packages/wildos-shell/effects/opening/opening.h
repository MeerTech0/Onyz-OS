/*
    SPDX-FileCopyrightText: 2026 Onyz OS Developers <dev@wildos.io>

    SPDX-License-Identifier: GPL-2.0-or-later
*/

#pragma once

#include "openingscene.h"

#include <effect/effect.h>
#include <input.h>
#include <opengl/glframebuffer.h>
#include <opengl/glshader.h>
#include <opengl/gltexture.h>

#include <QDBusContext>
#include <QHash>
#include <QPointer>

#include <chrono>
#include <map>
#include <memory>
#include <vector>

class QDBusServiceWatcher;

namespace KWin
{
class Output;
class Window;
}

namespace WildOS
{

// The opening screen of a Windows app that takes a moment to start. Wild
// OS's RemoteApp client (wildos-rdp) says over D-Bus which is on its way and
// in what words. This draws it (OpeningScene) over a softened desktop, sends
// the icon back to the taskbar to wait there, and has the app's window open
// out of it, which wildos_springs does. Only Windows apps have it: Onyz OS's
// own apps with a splash screen draw theirs, and no other app has one.
//
// It also knows what was clicked last, so an app opens out of the place in
// Start, Files or the desktop it was clicked in.
//
// It is drawn here and not by a window of the client's because the desktop
// behind is softened with no edge, the app's own window grows out of the
// icon, and the movement has to stay smooth while Windows starts, which is
// when the PC is busiest and the compositor still has its frames.
//
// It takes only its buttons and Esc. Every other click and key goes where
// it would have gone.
class OpeningEffect : public KWin::Effect, public KWin::InputEventFilter, public QDBusContext
{
    Q_OBJECT
    Q_CLASSINFO("D-Bus Interface", "org.wildos.Opening")

public:
    OpeningEffect();
    ~OpeningEffect() override;

    void prePaintScreen(KWin::ScreenPrePaintData &data, std::chrono::milliseconds presentTime) override;
    void paintScreen(const KWin::RenderTarget &renderTarget, const KWin::RenderViewport &viewport, int mask, const QRegion &region, KWin::Output *screen) override;
    void postPaintScreen() override;
    void prePaintWindow(KWin::EffectWindow *w, KWin::WindowPrePaintData &data, std::chrono::milliseconds presentTime) override;
    void paintWindow(const KWin::RenderTarget &renderTarget, const KWin::RenderViewport &viewport, KWin::EffectWindow *w, int mask, QRegion region, KWin::WindowPaintData &data) override;
    bool isActive() const override;
    int requestedEffectChainPosition() const override;

    bool pointerMotion(KWin::PointerMotionEvent *event) override;
    bool pointerButton(KWin::PointerButtonEvent *event) override;
    bool keyboardKey(KWin::KeyboardKeyEvent *event) override;
    bool touchDown(qint32 id, const QPointF &pos, std::chrono::microseconds time) override;
    bool touchUp(qint32 id, std::chrono::microseconds time) override;

public Q_SLOTS:
    // An app is on its way. `state` is JSON: app (its desktop id), title,
    // line, detail, words, ring, buttons [{id, text}] and escape (what Esc
    // does); `icon` a PNG. The newest takes the middle; one there already
    // goes to wait on the taskbar.
    Q_SCRIPTABLE void Show(const QString &id, const QString &state, const QByteArray &icon);
    Q_SCRIPTABLE void Update(const QString &id, const QString &state);
    // The app's window is about to appear, from this process: it opens out
    // of the icon. Answered before the window is shown.
    Q_SCRIPTABLE void Open(const QString &id, uint pid);
    // It is over without a window to open: "back" sends the icon where it
    // came from, "fade" lets it go.
    Q_SCRIPTABLE void Finish(const QString &id, const QString &how);
    // For the taskbar: [{id, app, title, line, parked}], and where the
    // app's button is on the desktop.
    Q_SCRIPTABLE QString Waiting() const;
    Q_SCRIPTABLE void Button(const QString &id, double x, double y, double width, double height);
    // Brings one that waits on the taskbar back up.
    Q_SCRIPTABLE void Raise(const QString &id);

Q_SIGNALS:
    // A button here was pressed, or Esc.
    Q_SCRIPTABLE void Action(const QString &id, const QString &action);
    Q_SCRIPTABLE void WaitingChanged();

private:
    struct Item {
        explicit Item(bool still, double pace)
            : scene(still, pace)
        {
        }
        QString id;
        QString owner;
        QString app;
        QString title;
        QString escape;
        OpeningScene scene;
        QPointer<KWin::Output> screen;
        std::optional<QPointF> origin;
        // It was clicked on the taskbar, so `origin` is only near its button.
        bool fromBar = false;
        double askedAt = 0;
        // The app's taskbar button on each screen, as the taskbar said.
        QHash<QString, QRectF> buttons;
        bool parked = false;
        // Waiting to hear where the button is before the icon flies there.
        bool parkDue = false;
        bool escapeArmed = false;
        // The process whose next window is the app's, once Open came.
        uint pid = 0;
        KWin::EffectWindow *window = nullptr;
        std::array<std::unique_ptr<KWin::GLTexture>, OpeningScene::slotCount> textures;
        std::array<qint64, OpeningScene::slotCount> keys{};
    };
    struct Soft {
        std::array<std::unique_ptr<KWin::GLTexture>, 3> textures;
        std::array<std::unique_ptr<KWin::GLFramebuffer>, 3> targets;
    };

    static double now();
    Item *find(const QString &id) const;
    Item *middle() const;
    QPointF centre(const Item &item) const;
    QRectF softRect(const Item &item) const;
    QRectF reach(const Item &item) const;
    // What was pressed last, if that is what asked for an app just now.
    bool takePress(Item &item);
    Item *add(const QString &id);
    void lift(Item &item);
    void openFromPress(KWin::EffectWindow *w);
    void read(Item &item, const QString &state);
    void place(Item &item);
    void park(Item &item);
    void flyToBar(Item &item);
    std::optional<QPointF> barPoint(const Item &item) const;
    void windowAdded(KWin::EffectWindow *w);
    void openBehind(KWin::EffectWindow *w, KWin::Window *front);
    void drop(const QString &id);
    void repaint(const Item &item);
    void changed();
    // The pointer is over a button: KWin shows the hand and keeps the
    // pointer from whatever is underneath.
    void hold(Item *item, const QString &button);
    void act(Item &item, const QString &action);
    void noteElsewhere();
    void pressed(const QPointF &at);
    QString buttonAt(const QPointF &at, Item **item) const;

    bool ensureShaders();
    void drawSoft(const KWin::RenderTarget &renderTarget, const KWin::RenderViewport &viewport, Item &item);
    bool blurBehind(const KWin::RenderTarget &renderTarget, const KWin::RenderViewport &viewport, const QRect &rect, Soft &soft);
    enum class Which { All, Under, Over };
    void drawLayers(const KWin::RenderTarget &renderTarget, const KWin::RenderViewport &viewport, Item &item, Which which);

    std::vector<std::unique_ptr<Item>> m_items;
    // The window in use and the one before it: KWin gives a new window the
    // keyboard before effects hear of it.
    QPointer<KWin::Window> m_active;
    QPointer<KWin::Window> m_activeBefore;
    QDBusServiceWatcher *m_watcher;
    bool m_registered = false;

    // Where and when something was last pressed: the icon comes from there.
    QPointF m_pressAt;
    double m_pressTime = -1e9;
    // What it was pressed on: the taskbar, or a place apps are opened from
    // (Start, the desktop or Files).
    bool m_pressBar = false;
    bool m_pressPlace = false;
    double m_typedTime = -1e9;
    bool m_escapeHeld = false;
    bool m_intercepting = false;
    QString m_hoverItem;
    QString m_hoverButton;
    qint32 m_touch = -1;
    QString m_touchItem;
    QString m_touchButton;

    bool m_shadersFailed = false;
    std::unique_ptr<KWin::GLShader> m_blur;
    std::unique_ptr<KWin::GLShader> m_soften;
    int m_blurStep = -1;
    int m_blurSpread = -1;
    int m_softStrength = -1;
    int m_softSize = -1;
    int m_softCentre = -1;
    int m_softBlurred = -1;
    int m_softDim = -1;
    int m_softSaturation = -1;
    std::map<KWin::Output *, Soft> m_soft;
    // Drawn already on this pass, under the app's window as it opens: the
    // softening, and whose glow and words.
    bool m_softDrawn = false;
    const Item *m_underDrawn = nullptr;
    // This PC's graphics can't keep up with the blur: the desktop is only
    // darkened from the next app on.
    bool m_plain = false;
    double m_lastFrame = 0;
    int m_slowFrames = 0;
    int m_frames = 0;
};

}
