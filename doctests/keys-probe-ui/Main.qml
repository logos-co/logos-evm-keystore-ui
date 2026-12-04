import QtQuick
import QtQuick.Controls

// keys_probe's face. The probe asks the signer manager; this app's backend sends the person to
// the keys app with each request's handle, through intents_module, the way a wallet app does.
Item {
    id: root
    objectName: "keysProbeRoot"
    readonly property var backend: logos.module("keys_probe_ui")
    property bool ready: false
    Connections {
        target: logos
        function onViewModuleReadyChanged(moduleName, isReady) {
            if (moduleName === "keys_probe_ui") root.ready = isReady && root.backend !== null
        }
    }
    Component.onCompleted: root.ready = root.backend !== null && logos.isViewModuleReady("keys_probe_ui")
    property string asked: ""
    readonly property string answer: ready ? backend.answer : ""
    property bool polling: false

    function poll() {
        if (root.polling || !root.ready) return
        root.polling = true
        logos.callModuleAsync("keys_probe", "status", [], function (payload) {
            root.polling = false
            var s = null
            try { s = JSON.parse(payload); if (typeof s === "string") s = JSON.parse(s) } catch (e) { return }
            if (!s || s.state !== "asking" || !s.handle || s.handle === root.asked) return
            root.asked = s.handle
            root.backend.askOpen(s.handle)
        }, 5000)
    }
    Timer { interval: 500; running: true; repeat: true; onTriggered: root.poll() }

    Column {
        anchors.centerIn: parent
        spacing: 12
        Text {
            text: root.asked === "" ? "keys_probe has not asked yet."
                                    : "keys_probe asked the keys app to decide " + root.asked + "."
        }
        // A wallet the person makes in the keys app, from this app's request.
        Button {
            objectName: "askNewWallet"
            text: "Ask for a new wallet"
            onClicked: logos.callModuleAsync("keys_probe", "ask_new_wallet", [], function () {}, 5000)
        }
    }
}
