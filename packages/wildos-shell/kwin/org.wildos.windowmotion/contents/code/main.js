// Maximise and restore down as Windows 11 draws them, in place of KWin's
// maximise effect: the frame glides to its new place while the old picture
// fades into the new. Opening, minimising and restoring are the
// wildos_springs effect's.
//
// Scripted effects take only Qt's named curves; OutQuint is the nearest to
// Onyz OS's one ease out, cubic-bezier(.22, 1, .3, 1), as in snapglide.
// With animations off (reduced motion) KWin's animationTime gives 0 and
// nothing is drawn.

"use strict";

let maximiseTime = 0;

function loadConfig() {
    maximiseTime = animationTime(200);
}

function stop(w, name) {
    if (w[name] !== undefined) {
        cancel(w[name]);
        delete w[name];
    }
}

// KWin 6.3 hands scripts 0 for an ended animation's id, so each animation
// keeps when it is due to finish and animationEnded clears the ones whose
// time is up.
function due(w, name, duration) {
    w[name + "End"] = Date.now() + duration;
}

function maximiseAboutToChange(w) {
    if (maximiseTime <= 0 || !w.visible) {
        return;
    }
    w.wildosOldGeometry = Object.assign({}, w.geometry);
    stop(w, "wildosMaximise");
    if (w.wildosFade === undefined || !retarget(w.wildosFade, 1.0, maximiseTime)) {
        w.wildosFade = animate({
            window: w,
            duration: maximiseTime,
            animations: [{ type: Effect.CrossFadePrevious, from: 0.0, to: 1.0, curve: QEasingCurve.OutQuint }]
        });
    }
    due(w, "wildosFade", maximiseTime);
}

function maximiseChanged(w) {
    if (maximiseTime <= 0 || !w.visible || !w.wildosOldGeometry) {
        return;
    }
    const old = w.wildosOldGeometry;
    const now = w.geometry;
    // Blur behind a translucent window follows it while it moves.
    w.setData(Effect.WindowForceBlurRole, true);
    w.wildosMaximise = animate({
        window: w,
        duration: maximiseTime,
        animations: [{
            type: Effect.Size,
            from: { value1: old.width, value2: old.height },
            to: { value1: now.width, value2: now.height },
            curve: QEasingCurve.OutQuint
        }, {
            type: Effect.Translation,
            from: {
                value1: old.x - now.x - (now.width / 2 - old.width / 2),
                value2: old.y - now.y - (now.height / 2 - old.height / 2)
            },
            to: { value1: 0, value2: 0 },
            curve: QEasingCurve.OutQuint
        }]
    });
    due(w, "wildosMaximise", maximiseTime);
}

// An app that resizes itself again while the glide runs would be drawn at
// the wrong size, so the glide stops there.
function geometryChanged(w, old) {
    if (w.wildosMaximise === undefined || !w.wildosOldGeometry) {
        return;
    }
    const now = w.geometry;
    if (now.width === old.width && now.height === old.height) {
        return;
    }
    if (w.wildosOldGeometry.width === old.width && w.wildosOldGeometry.height === old.height) {
        return;
    }
    stop(w, "wildosMaximise");
    stop(w, "wildosFade");
    w.setData(Effect.WindowForceBlurRole, null);
}

function manage(w) {
    w.windowMaximizedStateAboutToChange.connect(maximiseAboutToChange);
    w.windowMaximizedStateChanged.connect(maximiseChanged);
    w.windowFrameGeometryChanged.connect(geometryChanged);
}

effect.animationEnded.connect(w => {
    // A little slack: the end can come a frame before the time is up.
    const now = Date.now() + 20;
    if (w.wildosMaximise !== undefined && now >= w.wildosMaximiseEnd) {
        delete w.wildosMaximise;
        w.setData(Effect.WindowForceBlurRole, null);
    }
    if (w.wildosFade !== undefined && now >= w.wildosFadeEnd) {
        delete w.wildosFade;
    }
});
effect.configChanged.connect(loadConfig);
effects.windowAdded.connect(manage);
for (const w of effects.stackingOrder) {
    manage(w);
}
loadConfig();
