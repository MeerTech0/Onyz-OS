/*
    SPDX-FileCopyrightText: 2026 Onyz OS Developers <dev@wildos.io>

    SPDX-License-Identifier: GPL-2.0-or-later
*/

#pragma once

#include "../springs/springvalue.h"

#include <QColor>
#include <QImage>
#include <QList>
#include <QPointF>
#include <QRectF>
#include <QString>

#include <array>
#include <optional>

namespace WildOS
{

// What an app that is being opened looks like while it is on its way: its
// icon in the middle of the screen over a softened desktop, with a ring, one
// line of words and, when it takes long, two buttons. This class holds the
// timings and the layout and knows nothing of KWin, so it can be tested and
// drawn on its own; OpeningEffect puts it on screen.
//
// Every place is in logical units from the middle of the icon. Times are
// milliseconds on one steady clock, passed in.
class OpeningScene
{
public:
    struct Button {
        QString id;
        QString text;
        bool operator==(const Button &) const = default;
    };
    struct Content {
        QString line;
        QString detail;
        QList<Button> buttons;
        // Whether the words are due. Until then there is only the icon and,
        // after about a second, the ring.
        bool words = false;
        bool ring = true;
        bool operator==(const Content &) const = default;
    };
    enum class Phase { Hidden, Lifting, Resting, Leaving, Opening, Gone };

    // One picture to draw. The slot stays the same from frame to frame, so
    // a texture can be kept for it; `image` changes only when the picture
    // does.
    struct Layer {
        int slot;
        const QImage *image;
        QRectF rect;
        double opacity;
    };
    static constexpr int slotCount = 8;
    static constexpr int iconSlot = 1;

    // `still`: reduced motion, so nothing flies, floats or grows. `pace`
    // stretches or shortens every movement (Settings' animation speed).
    OpeningScene(bool still, double pace);

    void setIcon(const QImage &icon);
    // The pixels per logical unit of the screen it is on.
    void setScale(double scale);
    void setContent(const Content &content, double now);
    const Content &content() const { return m_content; }
    void setHover(const QString &button);

    // The icon comes from there; with nowhere known it fades in. One still
    // on its way somewhere turns round where it is. `asked` is when the
    // app was asked for, which the ring counts from.
    void lift(std::optional<QPointF> from, double now, bool wordsSoon = false, std::optional<double> asked = std::nullopt);
    // The icon goes there, or fades where it is. `quick` is the pace for a
    // launch that was cancelled.
    void leave(std::optional<QPointF> to, double now, bool quick);
    // The app's window opens out of the icon.
    void open(double now);
    void hide() { m_phase = Phase::Hidden; }

    Phase phase() const { return m_phase; }
    bool visible() const { return m_phase != Phase::Hidden && m_phase != Phase::Gone; }
    bool flying() const { return m_phase == Phase::Lifting || m_phase == Phase::Leaving || m_phase == Phase::Opening; }

    // Moves everything on to `now`; call once before drawing.
    void advance(double now);
    QList<Layer> layers() const;
    // How far the desktop is softened, 0 to 1.
    double softness() const { return m_softNow; }
    // Where the icon is and how large, for the window that opens out of it.
    QRectF iconRect() const;
    QString buttonAt(const QPointF &at) const;

    static constexpr double softRadius = 600;
    // The softening sits a little below the icon.
    static constexpr double softDrop = 10;
    static constexpr double iconSize = 128;
    // The icon on the taskbar next to the one in the middle.
    static constexpr double barScale = 0.234;
    // The colour of the glow: the icon's own.
    static QColor glowOf(const QImage &icon);
    static double bezier(double x1, double y1, double x2, double y2, double x);

private:
    struct Fade {
        double from = 0;
        double to = 0;
        double at = 0;
        double length = 0;
        void go(double target, double now, double duration);
        double value(double now) const;
    };
    struct Pose {
        QPointF offset;
        double scale = 1;
        double opacity = 0;
    };

    double time(double ms) const { return ms * m_pace; }
    Feel paced(Feel feel) const { return {feel.response * m_pace, feel.damping}; }
    // Sends a spring there from where it is, as fast as it is moving.
    void send(SpringValue &v, double to, Feel feel) const;
    void moveTo(double now);
    double floating(double now) const;
    void land(double now);
    void handOver(double now);
    Pose pose() const;
    void draw();
    void drawRing(double now);
    void drawButtons();
    void layOut();

    const bool m_still;
    const double m_pace;
    double m_scale = 1;
    Phase m_phase = Phase::Hidden;
    double m_phaseAt = 0;
    bool m_handOver = false;
    double m_wordsDue = 0;
    double m_ringDue = 0;
    SpringValue m_x;
    SpringValue m_y;
    SpringValue m_size;
    SpringValue m_opacity;
    // Leaving for the taskbar: how far it had to go. 0 when it only fades.
    double m_leaveFar = 0;
    double m_now = 0;

    Content m_content;
    QString m_hover;
    QImage m_icon;
    QColor m_glowColour;

    Fade m_soft;
    Fade m_glow;
    Fade m_words;
    Fade m_ring;
    Fade m_more;
    double m_lineAt = -1;
    double m_softNow = 0;
    Pose m_pose;

    QImage m_glowImage;
    QImage m_iconImage;
    QImage m_ringImage;
    QImage m_lineImage;
    QImage m_oldLineImage;
    QImage m_detailImage;
    std::array<QImage, 2> m_buttonImages;
    std::array<QRectF, 2> m_buttonRects;
};

}
