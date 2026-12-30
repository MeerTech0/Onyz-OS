/* The install itself, the second part of the Install step.
 * Calamares' own progress bar under the slideshow is hidden (stylesheet.qss);
 * this page shows the progress from the JobQueue instead, as five stages.
 *
 * The stages come from which module's jobs are running, never from the job
 * names: ExecutionViewStep (wildos-installer-sheet.patch) stores each
 * module's share of the overall progress as execModuleWeights, so the
 * overall percentage says which module, and so which stage, is at work.
 *
 * Slideshow API 2: Calamares sets activatedInCalamares and calls
 * onActivate() and onLeave().
 */
import io.calamares.core 1.0
import io.calamares.ui 1.0
import WildOS.UI as UI

import QtQuick
import QtQuick.Layouts

Item {
    id: show

    property bool activatedInCalamares: false
    property real progress: 0
    property double startedAt: 0
    property int minutesLeft: -1
    property bool encrypted: true
    // [{ stage, from, to }] in overall progress (0 to 1), from execModuleWeights.
    property var spans: []
    // When the progress last moved, and seconds since then. Some steps
    // report nothing while they work (making the encrypted partition, the
    // reset copy), and on some computers they take minutes: the page then
    // says it is still working rather than sitting on one number.
    property double movedAt: 0
    property int stillFor: 0
    readonly property bool waiting: stillFor >= 20

    // The five stages, and the modules (settings.conf exec) in each.
    readonly property var stages: [
        { label: qsTr("Prepare disk"), doing: qsTr("Preparing the disk"),
          modules: ["partition"] },
        { label: qsTr("Encryption"), doing: qsTr("Locking the disk with your password"),
          modules: ["wildosrecovery", "mount"] },
        { label: qsTr("System files"), doing: qsTr("Copying system files"),
          modules: ["unpackfs", "machineid", "removeuser", "fstab"] },
        //: A step of the install, not the Settings app: the language, keyboard and the answers given.
        { label: qsTr("Settings"), doing: qsTr("Applying your language, keyboard and choices"),
          modules: ["localeq", "keyboardq", "localecfg", "networkcfg", "hwclock", "wildossetup", "packages"] },
        { label: qsTr("Start-up menu"), doing: qsTr("Setting up the start-up menu"),
          modules: ["bootloader-packages", "bootloader", "finalize", "umount"] }
    ]

    function stageOf(instanceKey) {
        // "shellprocess@finalize" -> "finalize", "partition@partition" -> "partition"
        var parts = String(instanceKey).split("@");
        var names = [parts[0], parts[parts.length - 1]];
        for (var s = 0; s < stages.length; ++s) {
            for (var n = 0; n < names.length; ++n) {
                if (stages[s].modules.indexOf(names[n]) >= 0)
                    return s;
            }
        }
        return -1;
    }

    function buildSpans() {
        var weights = Global.value("execModuleWeights") || [];
        var total = 0;
        for (var i = 0; i < weights.length; ++i)
            total += weights[i].weight;
        var out = [];
        var at = 0;
        for (var j = 0; j < weights.length; ++j) {
            var share = total > 0 ? weights[j].weight / total : 0;
            // A module not in the table counts with the stage before it.
            var stage = stageOf(weights[j].module);
            if (stage < 0)
                stage = out.length ? out[out.length - 1].stage : 0;
            if (out.length && out[out.length - 1].stage === stage)
                out[out.length - 1].to = at + share;
            else
                out.push({ stage: stage, from: at, to: at + share });
            at += share;
        }
        spans = out;
    }

    // The stage at work, and how far through it.
    readonly property int currentStage: {
        for (var i = 0; i < spans.length; ++i) {
            if (progress < spans[i].to - 0.0001)
                return spans[i].stage;
        }
        return spans.length ? stages.length : 0;
    }

    // For the page that says where a failed install stopped.
    onCurrentStageChanged: Global.insert("wildosStage", currentStage)

    // One picture and what it shows, in turn as the install goes on. The
    // pictures are of Onyz OS itself (images/tour-*.webp).
    readonly property var tour: [
        { picture: "images/tour-start.webp", title: qsTr("Everything starts here"),
          body: qsTr("Press the Windows key and type. Start finds apps, files and settings on this PC, and nothing you type leaves it.") },
        { picture: "images/tour-mail.webp", title: qsTr("Mail and calendar, built in"),
          body: qsTr("Add your email accounts once and your messages, events and people are together.") },
        { picture: "images/tour-tables.webp", title: qsTr("Open the files you have"),
          body: qsTr("Tables, Write and Slides open and save Excel, Word and PowerPoint files.") }
    ]
    readonly property int showing: Math.min(tour.length - 1, Math.floor(progress * tour.length))

    function onActivate() {
        startedAt = Date.now();
        movedAt = startedAt;
        stillFor = 0;
        encrypted = Global.value("wildosEncrypt") !== false;
        buildSpans();
    }
    function onLeave() { }

    Connections {
        target: JobQueue
        function onProgress(percent, prettyName) {
            if (show.spans.length === 0)
                show.buildSpans();
            if (percent > show.progress) {
                show.movedAt = Date.now();
                show.stillFor = 0;
            }
            show.progress = Math.max(show.progress, percent);
            // After the first few per cent the pace is steady enough to go by.
            var elapsed = (Date.now() - show.startedAt) / 1000;
            if (show.startedAt > 0 && percent >= 0.05 && elapsed >= 30)
                show.minutesLeft = Math.round(elapsed * (1 - percent) / percent / 60);
        }
    }

    Timer {
        interval: 1000
        repeat: true
        running: show.activatedInCalamares && show.startedAt > 0 && show.progress < 1
        onTriggered: show.stillFor = Math.round((Date.now() - show.movedAt) / 1000)
    }

    function stillText() {
        var minutes = Math.floor(show.stillFor / 60);
        if (minutes < 1)
            return qsTr("Still working on this step. Some computers take a few minutes here.");
        return qsTr("Still working on this step, %n minute(s) so far. Some computers take a few minutes here.", "", minutes);
    }

    WPage {
        id: page
        anchors.fill: parent
        title: qsTr("Installing Onyz OS")
        subtitle: qsTr("This takes about 10 minutes. You can leave it running and come back.")

        UI.Card {
            Layout.fillWidth: true
            clipContent: false
            topPadding: 18
            bottomPadding: 18
            leftPadding: 22
            rightPadding: 22

            contentItem: ColumnLayout {
                spacing: 10

                RowLayout {
                    Layout.fillWidth: true
                    spacing: 16
                    UI.Label {
                        Layout.fillWidth: true
                        Layout.minimumWidth: 160
                        text: show.currentStage < show.stages.length ? show.stages[show.currentStage].doing
                                                                     : qsTr("Finishing")
                        // Keeps Arabic apart from the time left beside it.
                        horizontalAlignment: Text.AlignLeft
                        font.weight: UI.Style.weightMedium
                    }
                    UI.Label {
                        Layout.maximumWidth: 280
                        text: show.minutesLeft < 0 ? qsTr("Working out the time left")
                              : (show.minutesLeft <= 1 ? qsTr("About a minute left")
                                                       : qsTr("About %n minute(s) left", "", show.minutesLeft))
                        color: UI.Style.inkMuted
                    }
                }
                Rectangle {
                    Layout.fillWidth: true
                    Layout.preferredHeight: 8
                    radius: 4
                    color: UI.Style.surfaceTrack
                    Accessible.role: Accessible.ProgressBar
                    Accessible.name: qsTr("Installation progress")

                    // The fill grows by moving its round end and stretching
                    // the straight part between the two ends, so each step
                    // of progress changes transforms only, never a size.
                    Item {
                        id: fill
                        property real shown: Math.min(1, show.progress)
                        readonly property real span: Math.max(0, width - height)
                        anchors.fill: parent
                        visible: shown > 0
                        // Flattened while it pulses, so the ends and the
                        // middle fade as one bar instead of darker overlaps.
                        layer.enabled: opacity < 1
                        Behavior on shown { NumberAnimation { duration: UI.Style.motionSlow; easing: UI.Style.easeOut } }

                        Rectangle {
                            width: fill.height
                            height: fill.height
                            radius: fill.height / 2
                            color: UI.Style.accent
                        }
                        Rectangle {
                            x: fill.height / 2
                            width: fill.span
                            height: fill.height
                            color: UI.Style.accent
                            transform: Scale { xScale: fill.shown }
                        }
                        Rectangle {
                            x: fill.span * fill.shown
                            width: fill.height
                            height: fill.height
                            radius: fill.height / 2
                            color: UI.Style.accent
                        }

                        // A step that reports nothing still shows it is at work.
                        SequentialAnimation on opacity {
                            running: show.waiting
                            loops: Animation.Infinite
                            onRunningChanged: if (!running) fill.opacity = 1
                            NumberAnimation { to: 0.45; duration: 900; easing.type: Easing.InOutSine }
                            NumberAnimation { to: 1; duration: 900; easing.type: Easing.InOutSine }
                        }
                    }
                }
                UI.Label {
                    Layout.fillWidth: true
                    // Beside the number, so the page does not move when it comes.
                    text: Math.round(show.progress * 100) + "%" + (show.waiting ? "   " + show.stillText() : "")
                    size: 13
                    color: UI.Style.inkMuted
                    wrapMode: Text.Wrap
                    elide: Text.ElideNone
                }
            }
        }

        UI.Card {
            Layout.fillWidth: true
            clipContent: false
            topPadding: 16
            bottomPadding: 13
            leftPadding: 8
            rightPadding: 8

            contentItem: RowLayout {
                spacing: 0

                Repeater {
                    model: show.stages.length
                    delegate: ColumnLayout {
                        id: step
                        required property int index
                        readonly property bool done: index < show.currentStage
                        readonly property bool current: index === show.currentStage

                        Layout.fillWidth: true
                        Layout.preferredWidth: 1
                        Layout.alignment: Qt.AlignTop
                        spacing: 1
                        Accessible.role: Accessible.ListItem
                        Accessible.name: status.text === "" ? name.text : name.text + ", " + status.text

                        Item {
                            Layout.fillWidth: true
                            Layout.bottomMargin: 6
                            implicitHeight: 22

                            // The line to the next stage, lit once this one is done.
                            Rectangle {
                                visible: step.index < show.stages.length - 1
                                x: parent.width / 2 + 11
                                y: 10
                                width: parent.width - 22
                                height: 2
                                color: step.done ? UI.Style.accent : UI.Style.borderControl
                            }
                            Rectangle {
                                anchors.horizontalCenter: parent.horizontalCenter
                                width: 22
                                height: 22
                                radius: 11
                                color: step.done ? UI.Style.accent : "transparent"
                                border.width: step.done ? 0 : 2
                                border.color: step.current ? UI.Style.accent : UI.Style.borderControl
                                UI.Icon {
                                    visible: step.done
                                    anchors.centerIn: parent
                                    name: "checkmark"
                                    size: 12
                                    strokeWidth: 3
                                    color: UI.Style.textOnAccent
                                }
                                Rectangle {
                                    visible: step.current
                                    anchors.centerIn: parent
                                    width: 8
                                    height: 8
                                    radius: 4
                                    color: UI.Style.accent
                                }
                            }
                        }
                        UI.Label {
                            id: name
                            Layout.fillWidth: true
                            Layout.leftMargin: 4
                            Layout.rightMargin: 4
                            horizontalAlignment: Text.AlignHCenter
                            wrapMode: Text.Wrap
                            maximumLineCount: 2
                            text: show.stages[step.index].label
                            size: 13
                            color: step.current ? UI.Style.ink : step.done ? UI.Style.inkStatus : UI.Style.inkMuted
                            font.weight: step.current ? UI.Style.weightMedium : UI.Style.weightRegular
                        }
                        UI.Label {
                            id: status
                            Layout.fillWidth: true
                            horizontalAlignment: Text.AlignHCenter
                            text: step.done ? (step.index === 1 && !show.encrypted
                                               //: Under the "Encryption" step of the install: it was skipped.
                                               ? qsTr("Off")
                                               //: Under a step of the install that is finished.
                                               : qsTr("Done"))
                                  //: Under the step the install is at.
                                  : step.current ? qsTr("Now")
                                  //: Under the last step of the install, still to come.
                                  : step.index === show.stages.length - 1 ? qsTr("Last")
                                  //: Under the step that comes after the one the install is at.
                                  : step.index === show.currentStage + 1 ? qsTr("Next") : ""
                            size: 12
                            color: UI.Style.inkMuted
                        }
                    }
                }
            }
        }

        // The picture and its words, faded from one to the next.
        Item {
            Layout.fillWidth: true
            Layout.fillHeight: true
            Layout.minimumHeight: 232

            Repeater {
                model: show.tour
                delegate: RowLayout {
                    id: stop
                    required property var modelData
                    required property int index
                    anchors.fill: parent
                    spacing: 28
                    opacity: index === show.showing ? 1 : 0
                    visible: opacity > 0
                    Behavior on opacity {
                        NumberAnimation { duration: UI.Style.motionSlow; easing: UI.Style.easeOut }
                    }

                    // Its corners are rounded in the picture itself.
                    Image {
                        Layout.preferredWidth: 400
                        Layout.preferredHeight: 232
                        Layout.alignment: Qt.AlignVCenter
                        source: stop.modelData.picture
                        sourceSize: Qt.size(800, 464)
                        smooth: true
                        mipmap: true
                        Accessible.ignored: true
                    }
                    ColumnLayout {
                        Layout.fillWidth: true
                        Layout.alignment: Qt.AlignVCenter
                        spacing: 6
                        UI.Label {
                            Layout.fillWidth: true
                            text: stop.modelData.title
                            size: 20
                            wrapMode: Text.Wrap
                            elide: Text.ElideNone
                        }
                        UI.Label {
                            Layout.fillWidth: true
                            text: stop.modelData.body
                            color: UI.Style.inkStatus
                            wrapMode: Text.Wrap
                            elide: Text.ElideNone
                            lineHeight: 1.3
                        }
                    }
                }
            }
        }
    }
}
