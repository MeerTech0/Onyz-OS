import QtQuick

// What every button does under a press: it sinks 2.5px each side and 1.5px
// top and bottom whatever its size, leans towards the pointer and springs
// back. Set it as the button's transform:
//
//     transform: Press { pressed: control.pressed }
//
// Below 60 by 34 it sinks by less in proportion, or a 22px button would
// lose a quarter of itself.
PressFeel {
    pressMotion: Style.springPress
    releaseMotion: Style.springRelease
    leanMotion: Style.springLean
}
