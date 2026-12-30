/*
    SPDX-FileCopyrightText: 2026 Onyz OS Developers <dev@wildos.io>

    SPDX-License-Identifier: GPL-2.0-or-later
*/

#pragma once

#include "springvalue.h"

#include <effect/effectwindow.h>
#include <effect/offscreeneffect.h>
#include <opengl/glshader.h>

#include <QHash>
#include <QPointer>

#include <chrono>
#include <map>
#include <memory>
#include <optional>

namespace KWin
{
class LayerSurfaceV1Interface;
class SurfaceInterface;
}

namespace WildOS
{

// Everything on the desktop that opens, closes and can be thrown moves on
// one spring here: windows out of and into their taskbar button, quick
// settings up from the taskbar, notifications in from the side.
//
// KWin's own animations and its scripted ones have a fixed length, so a
// change of mind halfway restarts them or plays them backwards. A spring
// carries on from where the window is at the speed it has, so it can be
// turned round at any moment.
//
// Windows themselves change at once; only the picture travels. Nothing
// waits for it, and clicks go where the window really is.
class SpringsEffect : public KWin::OffscreenEffect
{
    Q_OBJECT
    Q_CLASSINFO("D-Bus Interface", "org.wildos.Springs")

public:
    SpringsEffect();
    ~SpringsEffect() override;

    void prePaintScreen(KWin::ScreenPrePaintData &data, std::chrono::milliseconds presentTime) override;
    void postPaintScreen() override;
    void prePaintWindow(KWin::EffectWindow *w, KWin::WindowPrePaintData &data, std::chrono::milliseconds presentTime) override;
    void paintWindow(const KWin::RenderTarget &renderTarget, const KWin::RenderViewport &viewport, KWin::EffectWindow *w, int mask, QRegion region, KWin::WindowPaintData &data) override;
    bool isActive() const override;
    int requestedEffectChainPosition() const override;

public Q_SLOTS:
    // From the taskbar on `screen`: where each app's button is, as JSON
    // {"desktop id": [x, y, width, height]}, and under "" where the next
    // new button will go.
    Q_SCRIPTABLE void Buttons(const QString &screen, const QString &buttons);
    // A panel is under a finger or a held mouse button, this far towards
    // the edge it came from. `panel` is its layer shell scope, or its title.
    Q_SCRIPTABLE void Hold(const QString &panel, double offset);
    // Let go at this speed in pixels a second. `away` says its owner is
    // closing it, otherwise it goes back.
    Q_SCRIPTABLE void LetGo(const QString &panel, double velocity, bool away);

private:
    enum class Edge { Left, Top, Right, Bottom };

    // A window between its taskbar button (0) and its own place (1).
    struct Flight {
        SpringValue place;
        // How much of a closing window is left.
        SpringValue left;
        bool closing = false;
        // Where it comes from or goes to. That can change on the way, when a
        // window still opening out of Start is minimised to the taskbar.
        SpringValue homeX;
        SpringValue homeY;
        SpringValue homeWidth;
        SpringValue homeHeight;
        // How soon it is solid on its way out of there.
        double fade = 3.4;
        bool redirected = false;
        std::chrono::milliseconds last{-1};
        KWin::EffectWindowDeletedRef deleted;
        KWin::EffectWindowVisibleRef visible;
    };
    // Quick settings or a notification, pixels from its place towards the
    // edge it comes from.
    struct Panel {
        QString name;
        bool toast = false;
        Edge edge = Edge::Bottom;
        SpringValue away;
        bool held = false;
        bool thrown = false;
        bool closing = false;
        bool moving = false;
        std::chrono::milliseconds last{-1};
        KWin::EffectWindowDeletedRef deleted;
    };

    void watch(KWin::EffectWindow *w);
    void windowAdded(KWin::EffectWindow *w);
    void windowClosed(KWin::EffectWindow *w);
    void windowDeleted(KWin::EffectWindow *w);
    void minimisedChanged(KWin::EffectWindow *w);
    void dataChanged(KWin::EffectWindow *w, int role);
    void openFrom(KWin::EffectWindow *w);
    bool still() const;
    bool flies(KWin::EffectWindow *w) const;
    QString panelName(KWin::EffectWindow *w) const;
    QRectF homeOf(KWin::EffectWindow *w) const;
    static void aim(Flight &f, const QRectF &home, bool atOnce);
    Flight &flight(KWin::EffectWindow *w, double from);
    void land(KWin::EffectWindow *w);
    void stopAll();
    double travel(KWin::EffectWindow *w, const Panel &panel) const;
    double edgeLine(KWin::EffectWindow *w, Edge edge) const;
    Feel paced(Feel feel) const;
    bool ensureShader();

    std::map<KWin::EffectWindow *, Flight> m_flights;
    std::map<KWin::EffectWindow *, Panel> m_panels;
    QHash<KWin::SurfaceInterface *, QString> m_scopes;
    QHash<QString, QHash<QString, QRectF>> m_buttons;

    bool m_registered = false;
    bool m_shaderFailed = false;
    std::unique_ptr<KWin::GLShader> m_shader;
    int m_origin = -1;
    int m_size = -1;
    int m_frame = -1;
    int m_radius = -1;
    int m_shadow = -1;
};

}
