import QtQuick
import QtTest
import WildOS.UI

TestCase {
    id: test
    name: "Spring"
    property var seen: []

    Spring {
        id: spring
        motion: Style.springPage
        onValueChanged: test.seen.push(value)
    }
    Spring { id: bouncy; motion: Style.springRelease }

    function init() {
        spring.jump(0);
        bouncy.jump(0);
        seen = [];
    }

    function test_arrives() {
        spring.to = 1;
        compare(spring.value, 0);
        tryCompare(spring, "running", false, 2000);
        compare(spring.value, 1);
        compare(spring.velocity, 0);
    }

    // Turned round halfway it keeps its place and carries its speed on.
    function test_turnedRound() {
        spring.to = 1;
        tryVerify(() => spring.value > 0.4);
        const at = spring.value;
        const speed = spring.velocity;
        verify(speed > 0);
        seen = [];
        spring.to = 0;
        compare(spring.value, at);
        compare(spring.velocity, speed);
        tryCompare(spring, "running", false, 2000);
        compare(spring.value, 0);
        let last = at;
        for (const v of seen) {
            verify(Math.abs(v - last) < 0.35, "jumped from " + last + " to " + v);
            last = v;
        }
    }

    function test_bounces() {
        bouncy.to = 1;
        let most = 0;
        for (let i = 0; i < 60; ++i) {
            wait(8);
            most = Math.max(most, bouncy.value);
        }
        verify(most > 1.03 && most < 1.3, "went to " + most);
    }

    function test_thrown() {
        spring.drag(0);
        for (let i = 1; i <= 6; ++i) {
            wait(10);
            spring.drag(i * 0.1);
        }
        verify(spring.held);
        spring.letGo();
        verify(spring.velocity > 3, "speed " + spring.velocity);
        spring.drag(0.5);
        wait(120);
        spring.letGo();
        compare(spring.velocity, 0);
    }
}
