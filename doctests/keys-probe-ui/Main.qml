import QtQuick
import QtQuick.Controls

// keys_probe's face. The probe asks the signer manager; this app's backend reads it and sends the
// person to the keys app with each request's handle, through intents_module, the way a wallet
// app does. The view has no core access, so everything goes through the backend.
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
    readonly property string asked: ready ? backend.asked : ""
    readonly property string answer: ready ? backend.answer : ""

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
            onClicked: if (root.ready) root.backend.askNewWallet()
        }
    }
}
