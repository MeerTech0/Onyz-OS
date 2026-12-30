/*
    SPDX-FileCopyrightText: 2026 Onyz OS Developers <dev@wildos.io>

    SPDX-License-Identifier: GPL-2.0-or-later
*/

#include "openingscene.h"

#include <QFont>
#include <QFontMetricsF>
#include <QGuiApplication>
#include <QPainter>
#include <QPainterPath>
#include <QRadialGradient>
#include <QTextLayout>
#include <QTextOption>

#include <algorithm>
#include <cmath>
#include <numbers>
#include <vector>

namespace WildOS
{

namespace
{
// The sizes are the design's ("Opening a Windows app"), the movement that of
// "How Onyz OS could feel".
constexpr Feel liftX{0.5, 0.9};
constexpr Feel liftY{0.5, 0.8};
constexpr Feel liftSize{0.5, 0.72};
constexpr Feel liftShow{0.1, 1};
constexpr Feel parkMove{0.36, 1};
constexpr Feel cancelMove{0.3, 1};
constexpr Feel growSize{0.35, 1};
constexpr Feel growFade{0.24, 1};
constexpr Feel fadeOnly{0.24, 1};
constexpr double softMs = 500;
constexpr double glowMs = 600;
constexpr double wordsMs = 350;
constexpr double wordsAfterMs = 750;
constexpr double wordsSoonMs = 500;
constexpr double ringAfterMs = 1100;
constexpr double ringMs = 300;
constexpr double leaveMs = 600;
constexpr double floatMs = 3200;
constexpr double floatBy = 7;
constexpr double fadeOnlyMs = 200;

constexpr double glowRadius = 300;
constexpr double iconShadow = 26;
constexpr double iconShadowDrop = 18;
constexpr double ringTop = 110;
constexpr double ringSize = 28;
constexpr double gap = 16;
constexpr double lineHeight = 24;
constexpr double lineWidth = 700;
constexpr double linePixels = 17;
constexpr double detailGap = 6;
constexpr double detailPixels = 14.5;
constexpr double detailWidth = 520;
constexpr double buttonsGap = 22;
constexpr double buttonPixels = 14;
constexpr double buttonPad = 20;
constexpr double buttonHeight = 34;
constexpr double buttonRadius = 8;
constexpr double buttonsApart = 10;
constexpr double textShadow = 10;
// Room round a picture of words for its shadow.
constexpr double textRoom = 16;

enum Slot { Glow, Icon = OpeningScene::iconSlot, Ring, OldLine, Line, Detail, FirstButton, SecondButton };

double clamp01(double v)
{
    return std::clamp(v, 0.0, 1.0);
}

// CSS's "ease", which every plain transition in the design has.
double ease(double t)
{
    return OpeningScene::bezier(0.25, 0.1, 0.25, 1, t);
}

// Three passes of a box blur, near enough a Gaussian of CSS's `blur`
// radius (twice its deviation).
void blurAlpha(std::vector<float> &a, int w, int h, double blur)
{
    const int r = std::max(1, int(std::lround(blur / 2 * 0.94)));
    std::vector<float> line(std::max(w, h));
    const auto pass = [&](int count, int stride, qsizetype start) {
        float sum = 0;
        for (int i = -r; i < count + r; ++i) {
            if (i + r < count && i + r >= 0) {
                sum += a[start + qsizetype(i + r) * stride];
            }
            if (i - r - 1 >= 0 && i - r - 1 < count) {
                sum -= a[start + qsizetype(i - r - 1) * stride];
            }
            if (i >= 0 && i < count) {
                line[i] = sum / float(2 * r + 1);
            }
        }
        for (int i = 0; i < count; ++i) {
            a[start + qsizetype(i) * stride] = line[i];
        }
    };
    for (int n = 0; n < 3; ++n) {
        for (int y = 0; y < h; ++y) {
            pass(w, 1, qsizetype(y) * w);
        }
        for (int x = 0; x < w; ++x) {
            pass(h, w, x);
        }
    }
}

// The picture with a soft black shadow under it.
QImage shadowed(const QImage &picture, double blur, double drop, double strength)
{
    const int w = picture.width();
    const int h = picture.height();
    std::vector<float> alpha(size_t(w) * h, 0);
    const int down = int(std::lround(drop));
    for (int y = 0; y + down < h; ++y) {
        const auto *row = reinterpret_cast<const QRgb *>(picture.constScanLine(y));
        for (int x = 0; x < w; ++x) {
            alpha[size_t(y + down) * w + x] = float(qAlpha(row[x]));
        }
    }
    blurAlpha(alpha, w, h, blur);
    QImage out(picture.size(), QImage::Format_ARGB32_Premultiplied);
    for (int y = 0; y < h; ++y) {
        auto *row = reinterpret_cast<QRgb *>(out.scanLine(y));
        for (int x = 0; x < w; ++x) {
            row[x] = qRgba(0, 0, 0, std::clamp(int(std::lround(alpha[size_t(y) * w + x] * strength)), 0, 255));
        }
    }
    QPainter p(&out);
    p.drawImage(0, 0, picture);
    return out;
}

QImage blank(const QSizeF &logical, double scale)
{
    QImage image(std::max(1, int(std::ceil(logical.width() * scale))), std::max(1, int(std::ceil(logical.height() * scale))),
                 QImage::Format_ARGB32_Premultiplied);
    image.fill(Qt::transparent);
    return image;
}

QFont fontOf(double pixels, double scale)
{
    QFont font = QGuiApplication::font();
    font.setPixelSize(std::max(1, int(std::lround(pixels * scale))));
    font.setWeight(QFont::Normal);
    return font;
}

// Words as a picture with their shadow, `textRoom` larger on every side.
QImage words(const QString &text, double pixels, double width, int lines, double scale, const QColor &colour)
{
    if (text.isEmpty()) {
        return {};
    }
    const QFont font = fontOf(pixels, scale);
    const QFontMetricsF metrics(font);
    QTextLayout layout(text, font);
    QTextOption option(Qt::AlignHCenter);
    option.setWrapMode(QTextOption::WordWrap);
    option.setTextDirection(text.isRightToLeft() ? Qt::RightToLeft : Qt::LeftToRight);
    layout.setTextOption(option);
    const double spacing = std::ceil(pixels * scale * 1.45);
    double used = 0;
    int count = 0;
    const auto run = [&](double within) {
        layout.beginLayout();
        used = 0;
        count = 0;
        for (QTextLine l = layout.createLine(); l.isValid(); l = layout.createLine()) {
            l.setLineWidth(within);
            l.setPosition(QPointF(0, count * spacing + (spacing - metrics.height()) / 2));
            used = std::max(used, l.naturalTextWidth());
            ++count;
        }
        layout.endLayout();
    };
    if (lines == 1 && metrics.horizontalAdvance(text) > width * scale) {
        layout.setText(metrics.elidedText(text, Qt::ElideRight, width * scale));
    }
    run(width * scale);
    run(std::ceil(used) + 1);
    QImage image = blank(QSizeF((used + 1) / scale + 2 * textRoom, count * spacing / scale + 2 * textRoom), scale);
    {
        QPainter p(&image);
        p.setRenderHint(QPainter::TextAntialiasing);
        p.setPen(colour);
        layout.draw(&p, QPointF(textRoom, textRoom) * scale);
    }
    return shadowed(image, textShadow * scale, scale, 0.5);
}
}

double OpeningScene::bezier(double x1, double y1, double x2, double y2, double x)
{
    if (x <= 0) {
        return 0;
    }
    if (x >= 1) {
        return 1;
    }
    const auto at = [](double a, double b, double t) {
        return 3 * a * t * (1 - t) * (1 - t) + 3 * b * t * t * (1 - t) + t * t * t;
    };
    double low = 0;
    double high = 1;
    double t = x;
    for (int i = 0; i < 30; ++i) {
        at(x1, x2, t) < x ? low = t : high = t;
        t = (low + high) / 2;
    }
    return at(y1, y2, t);
}

void OpeningScene::Fade::go(double target, double now, double duration)
{
    if (target == to) {
        return;
    }
    from = value(now);
    to = target;
    at = now;
    length = duration;
}

double OpeningScene::Fade::value(double now) const
{
    return length <= 0 ? to : from + (to - from) * ease(clamp01((now - at) / length));
}

OpeningScene::OpeningScene(bool still, double pace)
    : m_still(still)
    , m_pace(still || pace <= 0 ? 1 : pace)
{
}

QColor OpeningScene::glowOf(const QImage &icon)
{
    if (icon.isNull()) {
        return QColor(143, 180, 255);
    }
    // The strongest hue, by how much of the icon has it and how vivid it
    // is, so a small bright mark on a grey plate still counts.
    const QImage small = icon.scaled(48, 48, Qt::KeepAspectRatio, Qt::SmoothTransformation).convertToFormat(QImage::Format_ARGB32);
    constexpr int bins = 24;
    std::array<double, bins> weight{};
    std::array<std::array<double, 3>, bins> sum{};
    for (int y = 0; y < small.height(); ++y) {
        const auto *row = reinterpret_cast<const QRgb *>(small.constScanLine(y));
        for (int x = 0; x < small.width(); ++x) {
            const QColor c(row[x]);
            float h, s, v;
            c.getHsvF(&h, &s, &v);
            if (h < 0 || qAlpha(row[x]) < 40) {
                continue;
            }
            const double w = double(s) * s * v * qAlpha(row[x]) / 255;
            const int bin = std::min(bins - 1, int(h * bins));
            weight[bin] += w;
            sum[bin][0] += c.redF() * w;
            sum[bin][1] += c.greenF() * w;
            sum[bin][2] += c.blueF() * w;
        }
    }
    const auto best = std::max_element(weight.begin(), weight.end());
    if (*best < 6) {
        // A black, white or grey icon has no colour to give.
        return QColor(196, 204, 220);
    }
    const auto &s = sum[size_t(best - weight.begin())];
    const QColor found = QColor::fromRgbF(float(s[0] / *best), float(s[1] / *best), float(s[2] / *best));
    float h, sat, v;
    found.getHsvF(&h, &sat, &v);
    // Dark ones are lifted, or the glow would be a stain.
    return QColor::fromHsvF(h, std::min(sat, 0.8f), std::max(v, 0.85f));
}

void OpeningScene::setIcon(const QImage &icon)
{
    m_icon = icon;
    m_glowColour = glowOf(icon);
    m_glowImage = QImage();
    m_iconImage = QImage();
}

void OpeningScene::setScale(double scale)
{
    if (scale <= 0 || scale == m_scale) {
        return;
    }
    m_scale = scale;
    m_iconImage = QImage();
    m_ringImage = QImage();
    m_oldLineImage = QImage();
    layOut();
}

void OpeningScene::setContent(const Content &content, double now)
{
    if (content == m_content) {
        return;
    }
    const Content before = std::exchange(m_content, content);
    if (before.line != content.line) {
        // Each new line replaces the last: that one lifts away as this
        // comes in.
        m_oldLineImage = m_lineImage;
        m_lineAt = now;
    }
    layOut();
}

void OpeningScene::layOut()
{
    const double line = m_content.ring ? ringTop + ringSize + gap : ringTop;
    m_lineImage = words(m_content.line, linePixels, lineWidth, 1, m_scale, Qt::white);
    m_detailImage = words(m_content.detail, detailPixels, detailWidth, 0, m_scale, QColor(255, 255, 255, 204));
    double y = line + lineHeight + buttonsGap;
    if (!m_detailImage.isNull()) {
        y = line + lineHeight + detailGap + m_detailImage.height() / m_scale - 2 * textRoom + buttonsGap;
    }
    m_buttonRects = {};
    const int count = std::min<int>(2, int(m_content.buttons.size()));
    std::array<double, 2> widths{};
    double total = 0;
    for (int i = 0; i < count; ++i) {
        const QFontMetricsF metrics(fontOf(buttonPixels, m_scale));
        widths[size_t(i)] = std::ceil(metrics.horizontalAdvance(m_content.buttons[i].text) / m_scale) + 2 * buttonPad;
        total += widths[size_t(i)] + (i ? buttonsApart : 0);
    }
    double x = -total / 2;
    for (int i = 0; i < count; ++i) {
        m_buttonRects[size_t(i)] = QRectF(x, y, widths[size_t(i)], buttonHeight);
        x += widths[size_t(i)] + buttonsApart;
    }
    drawButtons();
}

void OpeningScene::drawButtons()
{
    for (int i = 0; i < 2; ++i) {
        QImage &image = m_buttonImages[size_t(i)];
        const QRectF rect = m_buttonRects[size_t(i)];
        if (i >= m_content.buttons.size()) {
            image = QImage();
            continue;
        }
        image = blank(rect.size(), m_scale);
        QPainter p(&image);
        p.setRenderHint(QPainter::Antialiasing);
        p.setPen(Qt::NoPen);
        p.setBrush(QColor(255, 255, 255, m_hover == m_content.buttons[i].id ? 56 : 36));
        p.drawRoundedRect(QRectF(QPointF(0, 0), rect.size() * m_scale), buttonRadius * m_scale, buttonRadius * m_scale);
        p.setPen(Qt::white);
        p.setFont(fontOf(buttonPixels, m_scale));
        p.drawText(QRectF(QPointF(0, 0), rect.size() * m_scale), Qt::AlignCenter, m_content.buttons[i].text);
    }
}

void OpeningScene::setHover(const QString &button)
{
    if (button != m_hover) {
        m_hover = button;
        drawButtons();
    }
}

void OpeningScene::send(SpringValue &v, double to, Feel feel) const
{
    v.to = to;
    v.feel = paced(feel);
}

void OpeningScene::moveTo(double now)
{
    const double seconds = std::max(0.0, now - m_now) / 1000;
    for (SpringValue *v : {&m_x, &m_y, &m_size, &m_opacity}) {
        v->step(seconds);
    }
    m_now = now;
}

// At rest it floats up a little and back.
double OpeningScene::floating(double now) const
{
    return m_still || m_phase != Phase::Resting ? 0 : -floatBy * (0.5 - 0.5 * std::cos(std::numbers::pi * (now - m_phaseAt) / floatMs));
}

// The springs take over from the floating without a jump.
void OpeningScene::land(double now)
{
    moveTo(now);
    m_y.value += floating(now);
}

void OpeningScene::lift(std::optional<QPointF> from, double now, bool wordsSoon, std::optional<double> asked)
{
    if (visible()) {
        land(now);
    } else {
        const bool flies = from && !m_still;
        m_x = SpringValue{flies ? from->x() : 0};
        m_y = SpringValue{flies ? from->y() : 0};
        m_size = SpringValue{flies ? barScale : 1};
        m_opacity = SpringValue{};
        m_soft = {};
        m_glow = {};
        send(m_opacity, 1, flies ? liftShow : fadeOnly);
    }
    m_opacity.to = 1;
    send(m_x, 0, liftX);
    send(m_y, 0, liftY);
    send(m_size, 1, liftSize);
    m_leaveFar = 0;
    m_phase = Phase::Lifting;
    m_handOver = false;
    m_phaseAt = now;
    m_now = now;
    m_wordsDue = now + time(wordsSoon ? wordsSoonMs : wordsAfterMs);
    m_ringDue = wordsSoon ? m_wordsDue : asked.value_or(now) + ringAfterMs;
    m_words = {};
    m_ring = {};
    m_more = {};
    m_oldLineImage = QImage();
    m_lineAt = -1;
    m_soft.go(1, now, time(softMs));
    m_glow.go(1, now, time(glowMs));
}

void OpeningScene::leave(std::optional<QPointF> to, double now, bool quick)
{
    if (!visible()) {
        return;
    }
    land(now);
    m_leaveFar = 0;
    if (!m_still && to) {
        const Feel feel = quick ? cancelMove : parkMove;
        m_leaveFar = std::hypot(to->x() - m_x.value, to->y() - m_y.value);
        send(m_x, to->x(), feel);
        send(m_y, to->y(), feel);
        send(m_size, barScale, feel);
    }
    if (m_leaveFar < 1) {
        m_leaveFar = 0;
        send(m_opacity, 0, fadeOnly);
    }
    m_phase = Phase::Leaving;
    m_handOver = false;
    m_phaseAt = now;
    m_soft.go(0, now, time(softMs));
    m_glow.go(0, now, time(glowMs));
    m_words.go(0, now, time(wordsMs));
    m_ring.go(0, now, time(ringMs));
}

void OpeningScene::open(double now)
{
    if (!visible()) {
        return;
    }
    land(now);
    m_phase = Phase::Opening;
    m_phaseAt = now;
    m_handOver = true;
}

// Begins with the first frame drawn, as the window's own movement does. A
// new window can hold that frame up, and the icon must not fade without it.
void OpeningScene::handOver(double now)
{
    m_handOver = false;
    m_now = now;
    m_phaseAt = now;
    if (!m_still) {
        send(m_size, 1.5 * m_size.value, growSize);
    }
    send(m_opacity, 0, growFade);
    m_leaveFar = 0;
    m_soft.go(0, now, time(softMs));
    m_glow.go(0, now, time(glowMs));
    m_words.go(0, now, time(wordsMs));
    m_ring.go(0, now, time(ringMs / 2));
}

OpeningScene::Pose OpeningScene::pose() const
{
    Pose pose{QPointF(m_x.value, m_y.value + floating(m_now)), std::max(0.0, m_size.value), clamp01(m_opacity.value)};
    if (m_phase == Phase::Leaving && m_leaveFar > 0) {
        // It melts into the button over the last of the way.
        const double far = std::hypot(m_x.to - m_x.value, m_y.to - m_y.value) / m_leaveFar;
        pose.opacity *= clamp01(far / 0.15);
    }
    return pose;
}

void OpeningScene::advance(double now)
{
    if (m_handOver) {
        handOver(now);
    }
    moveTo(now);
    if (m_phase == Phase::Lifting && m_x.settled(0.3) && m_y.settled(0.3) && m_size.settled(0.002) && m_opacity.settled(0.004)) {
        m_phaseAt = now;
        m_phase = Phase::Resting;
    }
    if (m_phase == Phase::Lifting || m_phase == Phase::Resting) {
        const bool due = m_content.words && !m_content.line.isEmpty() && now >= m_wordsDue;
        if (due && m_words.to == 0) {
            m_oldLineImage = QImage();
            m_lineAt = -1;
        }
        m_words.go(due ? 1 : 0, now, time(wordsMs));
        m_ring.go(m_content.ring && (due || now >= m_ringDue) ? 1 : 0, now, time(ringMs));
        m_more.go(m_content.detail.isEmpty() && m_content.buttons.isEmpty() ? 0 : 1, now, m_words.value(now) > 0.05 ? time(fadeOnlyMs) : 0);
    }
    if ((m_phase == Phase::Leaving || m_phase == Phase::Opening) && now - m_phaseAt >= time(leaveMs)) {
        m_phase = Phase::Gone;
    }
    m_pose = pose();
    m_softNow = visible() ? m_soft.value(now) : 0;
    if (visible()) {
        draw();
        if (m_ring.value(now) > 0) {
            drawRing(now);
        }
    }
}

void OpeningScene::draw()
{
    if (m_glowImage.isNull()) {
        // Drawn at a quarter of its size; a gradient this soft loses
        // nothing by it.
        const int side = int(glowRadius / 2);
        m_glowImage = blank(QSizeF(side, side), 1);
        QRadialGradient gradient(side / 2.0, side / 2.0, side / 2.0);
        const auto stop = [&](double at, double alpha) {
            QColor c = m_glowColour;
            c.setAlphaF(float(alpha));
            gradient.setColorAt(at, c);
        };
        stop(0, 0.42);
        stop(0.45, 0.17);
        stop(0.78, 0.04);
        stop(1, 0);
        QPainter p(&m_glowImage);
        p.fillRect(m_glowImage.rect(), gradient);
    }
    if (m_iconImage.isNull() && !m_icon.isNull()) {
        // A small icon is shown at its own size, never stretched.
        const double most = std::min(iconSize, double(std::max(m_icon.width(), m_icon.height())));
        const QSizeF size = QSizeF(m_icon.size()).scaled(most, most, Qt::KeepAspectRatio);
        const double side = iconSize + 2 * (iconShadow + iconShadowDrop);
        QImage image = blank(QSizeF(side, side), m_scale);
        {
            QPainter p(&image);
            p.setRenderHint(QPainter::SmoothPixmapTransform);
            const QImage fitted = m_icon.scaled((size * m_scale).toSize(), Qt::KeepAspectRatio, Qt::SmoothTransformation);
            p.drawImage(QPointF((image.width() - fitted.width()) / 2, (image.height() - fitted.height()) / 2), fitted);
        }
        m_iconImage = shadowed(image, iconShadow * m_scale, iconShadowDrop * m_scale, 0.42);
    }
}

void OpeningScene::drawRing(double now)
{
    if (m_still && !m_ringImage.isNull()) {
        return;
    }
    m_ringImage = blank(QSizeF(ringSize, ringSize), m_scale);
    QPainter p(&m_ringImage);
    p.setRenderHint(QPainter::Antialiasing);
    p.scale(m_scale * ringSize / 24, m_scale * ringSize / 24);
    p.setBrush(Qt::NoBrush);
    const QRectF circle(2, 2, 20, 20);
    p.setPen(QPen(QColor(255, 255, 255, 56), 1.8));
    p.drawEllipse(circle);
    p.setPen(QPen(Qt::white, 1.8, Qt::SolidLine, Qt::RoundCap));
    const double t = m_still ? 0 : now / 1000;
    const double sweep = 0.9 + 0.35 * std::sin(2.1 * t + 1.2);
    const double start = std::fmod(3.3 * t + 0.6 * std::sin(2.1 * t), 2 * std::numbers::pi);
    // QPainter turns the other way round from SVG.
    const auto units = [](double radians) {
        return int(std::lround(-radians * 180 / std::numbers::pi * 16));
    };
    p.drawArc(circle, units(start), units(sweep));
    p.drawArc(circle, units(start + std::numbers::pi), units(sweep));
}

QRectF OpeningScene::iconRect() const
{
    const double side = iconSize * m_pose.scale;
    return QRectF(m_pose.offset.x() - side / 2, m_pose.offset.y() - side / 2, side, side);
}

QList<OpeningScene::Layer> OpeningScene::layers() const
{
    QList<Layer> out;
    if (!visible()) {
        return out;
    }
    const auto add = [&out](Slot slot, const QImage &image, const QRectF &rect, double opacity) {
        if (!image.isNull() && opacity > 0.002) {
            out.append({slot, &image, rect, std::min(1.0, opacity)});
        }
    };
    const auto natural = [this](const QImage &image, double middle, double top) {
        const QSizeF size = QSizeF(image.size()) / m_scale;
        return QRectF(middle - size.width() / 2, top, size.width(), size.height());
    };
    add(Glow, m_glowImage, QRectF(-glowRadius, -glowRadius, 2 * glowRadius, 2 * glowRadius), m_glow.value(m_now));
    if (const double r = m_ring.value(m_now); r > 0) {
        add(Ring, m_ringImage, QRectF(-ringSize / 2, ringTop + (m_still ? 0 : 8 * (1 - r)), ringSize, ringSize), r);
    }
    const double w = m_words.value(m_now);
    if (w > 0) {
        const double rise = m_still ? 0 : 8 * (1 - w);
        const double line = m_content.ring ? ringTop + ringSize + gap : ringTop;
        const double in = m_lineAt < 0 ? 1 : ease(clamp01((m_now - m_lineAt) / time(wordsMs)));
        const double by = m_still ? 0 : 9;
        // The picture's line box is a little taller than the words' 24.
        const auto top = [&](const QImage &image) {
            return line + rise + (lineHeight - (image.height() / m_scale - 2 * textRoom)) / 2 - textRoom;
        };
        if (in < 1) {
            add(OldLine, m_oldLineImage, natural(m_oldLineImage, 0, top(m_oldLineImage) - by * in), w * (1 - in));
        }
        add(Line, m_lineImage, natural(m_lineImage, 0, top(m_lineImage) + by * (1 - in)), w * in);
        const double more = w * m_more.value(m_now);
        add(Detail, m_detailImage, natural(m_detailImage, 0, line + lineHeight + detailGap - textRoom + rise), more);
        for (int i = 0; i < 2; ++i) {
            add(Slot(FirstButton + i), m_buttonImages[size_t(i)], m_buttonRects[size_t(i)].translated(0, rise), more);
        }
    }
    if (!m_iconImage.isNull()) {
        const double side = m_iconImage.width() / m_scale * m_pose.scale;
        add(Icon, m_iconImage, QRectF(m_pose.offset.x() - side / 2, m_pose.offset.y() - side / 2, side, side), m_pose.opacity);
    }
    return out;
}

QString OpeningScene::buttonAt(const QPointF &at) const
{
    if ((m_phase != Phase::Lifting && m_phase != Phase::Resting) || m_words.to < 1) {
        return {};
    }
    for (int i = 0; i < std::min<int>(2, int(m_content.buttons.size())); ++i) {
        if (m_buttonRects[size_t(i)].contains(at)) {
            return m_content.buttons[i].id;
        }
    }
    return {};
}

}
