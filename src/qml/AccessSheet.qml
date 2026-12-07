import QtQuick 2.15
import QtQuick.Controls 2.15
import QtQuick.Layouts 1.15
import Logos.Controls
import Logos.Theme

// An app asks the signer manager to open a Bitcoin wallet for it, and the person decides here.
// Signing without a password isn't offered for now: such a request can only be refused, and an
// open that asks for it too opens without it. The lines are the manager's own, shown verbatim;
// the requester's reason among them is marked as its claim. The title is fixed: LogosDialog
// renders `title` as AutoText, and a module name is not ours to render that way.
LogosDialog {
    id: sheetRoot
    objectName: "accessSheet"
    title: "A request from an app"

    property var backend: null
    // `{ handle, requester, kind, bundle_id, lines, asked }`, from the manager.
    property var shown: ({})
    // Bitcoin wallets the person may pick from: `[{ id, name, family, chain, device?, hasKey?, signer?,
    // holders? }]`, one per wallet; `holders` are every signer's id for it, `[{ id, signer, device }]`.
    property var wallets: []

    // The person adds a wallet of the kind asked for; it comes back through pickWallet.
    signal addWallet(string family, string chain)

    readonly property bool isOpen: shown.kind === "open"
    readonly property var asked: shown.asked || ({})
    // A request that names its wallet leaves nothing to pick.
    readonly property bool picks: isOpen && !asked.group
    // The networks a test wallet signs for; a main one signs for the main network only.
    function chainOf(network) {
        return network === "bitcoin" || network === "mainnet" || network === "main" ? "main" : "test"
    }
    readonly property var choices: !picks ? [] : wallets.filter(function (w) {
        return w.family === sheetRoot.asked.family && w.chain === sheetRoot.chainOf(sheetRoot.asked.network)
    })
    property string picked: ""
    // The wallet this open names, or the one picked. An app may name it by any holder's id: then
    // it opens as that holder, a device's with its data password.
    readonly property var target: {
        var id = sheetRoot.asked.group || sheetRoot.picked
        var hit = sheetRoot.wallets.filter(function (w) {
            return w.id === id || (w.holders || []).some(function (h) { return h.id === id })
        })
        if (!hit.length) return null
        var holder = (hit[0].holders || []).filter(function (h) { return h.id === id })[0]
        return holder ? Object.assign({}, hit[0], { id: id, device: holder.device, signer: holder.signer }) : hit[0]
    }
    // A device signs on its own screen, and its data has a password of its own.
    readonly property bool onDevice: isOpen && !!(target && target.device)
    readonly property bool firstOpen: onDevice && !target.hasKey
    function pickWallet(group) {
        picked = group
        for (var i = 0; i < walletRepeater.count; ++i)
            if (sheetRoot.choices[i].id === group) {
                const box = walletRepeater.itemAt(i) as LogosRadioButton
                box.checked = true
            }
    }

    preferredWidth: 600

    // The request on screen. Each starts from a clean sheet, and one that ends elsewhere takes
    // the sheet down with it.
    readonly property string shownHandle: shown.handle || ""
    // From Open's click until its call answers: the backend decides the request then. A Reject,
    // Not now or close meanwhile would read as declined while the wallet opens, so none is taken.
    property bool deciding: false
    closePolicy: deciding ? Popup.NoAutoClose : (Popup.CloseOnEscape | Popup.CloseOnPressOutside)
    onShownHandleChanged: {
        clearInputs()
        if (shownHandle === "" && opened) close()
    }
    function clearInputs() {
        sheetError.clear()
        picked = ""
        if (walletGroup.checkedButton) walletGroup.checkedButton.checked = false
        pw.text = ""
        pwAgain.text = ""
    }
    onOpened: { deciding = false; clearInputs() }
    // However it closes (a decision, Not now, Escape, a tap outside, a drag down), the backend
    // hears: a request still undecided is put off, and the next one waiting comes up.
    onClosed: {
        sheetError.clear()
        sheetRoot.backend.dismissAccess(sheetRoot.shownHandle)
    }

    body: ColumnLayout {
        spacing: Theme.spacing.small

        Repeater {
            model: sheetRoot.shown.lines || []
            delegate: LogosText {
                objectName: "accessLine"
                Layout.fillWidth: true
                textFormat: Text.PlainText
                wrapMode: Text.Wrap
                text: modelData
            }
        }

        // ── open: which wallet, and what that hands over ───────────────────────────
        LogosText {
            visible: sheetRoot.picks
            Layout.fillWidth: true
            wrapMode: Text.WordWrap
            text: sheetRoot.choices.length > 0 ? "Pick the wallet to open, or add one:"
                  : "No wallet here matches. Add one, and it is picked here."
            color: Theme.palette.textSecondary
        }
        ButtonGroup { id: walletGroup }
        Repeater {
            id: walletRepeater
            model: sheetRoot.choices
            delegate: LogosRadioButton {
                objectName: "accessWallet_" + index
                Layout.fillWidth: true
                // Ends where its label does: the rest of its line is no tap on it.
                Layout.maximumWidth: Math.ceil(implicitWidth)
                ButtonGroup.group: walletGroup
                text: modelData.name
                onCheckedChanged: if (checked) sheetRoot.picked = modelData.id
                // The list is rebuilt when wallets change; keep the pick checked.
                Component.onCompleted: if (modelData.id === sheetRoot.picked) checked = true
            }
        }
        LogosButton {
            objectName: "accessAddWallet"
            visible: sheetRoot.picks
            text: "Add a wallet…"
            onClicked: sheetRoot.addWallet(sheetRoot.asked.family || "bitcoin", sheetRoot.chainOf(sheetRoot.asked.network))
        }
        LogosText {
            objectName: "accessOpenRisk"
            visible: sheetRoot.isOpen
            Layout.fillWidth: true
            textFormat: Text.PlainText
            wrapMode: Text.WordWrap
            color: Theme.palette.warning
            text: (sheetRoot.shown.requester || "The app") + " will see every address and transaction of "
                  + "this wallet, and can ask you to sign. It can't sign by itself."
        }
        LogosText {
            objectName: "accessNoPasswordless"
            visible: !sheetRoot.isOpen || (!!sheetRoot.asked.unlock && !sheetRoot.onDevice)
            Layout.fillWidth: true
            textFormat: Text.PlainText
            wrapMode: Text.WordWrap
            color: Theme.palette.textSecondary
            text: sheetRoot.isOpen ? "It also asks to sign without the password. That isn't offered for now: only the wallet opens."
                               : "Signing without the password isn't offered for now, so this can only be rejected."
        }
        LogosText {
            objectName: "accessDeviceNote"
            visible: sheetRoot.onDevice
            Layout.fillWidth: true
            textFormat: Text.PlainText
            wrapMode: Text.WordWrap
            color: Theme.palette.textSecondary
            text: sheetRoot.onDevice
                  ? "This wallet's key is on " + sheetRoot.target.signer + ": it signs there, on its own screen. "
                    + (sheetRoot.firstOpen
                       ? "Set a password for its data: the app keeps the wallet's history encrypted with a key kept "
                         + "here, behind it. Forget it, and the app reads the wallet's history again from the start."
                       : "Type the password of its data, set the first time it was opened.")
                  : ""
        }

        LogosTextField {
            id: pw
            objectName: "accessPasswordField"
            visible: sheetRoot.isOpen
            Layout.fillWidth: true
            echoMode: TextInput.Password
            placeholderText: sheetRoot.firstOpen ? "Set a password for this wallet's data"
                             : sheetRoot.onDevice ? "This wallet's data password"
                             : "The wallet's password"
            Component.onCompleted: textInput.passwordMaskDelay = 0
        }
        LogosTextField {
            id: pwAgain
            objectName: "accessPasswordAgainField"
            visible: sheetRoot.firstOpen
            Layout.fillWidth: true
            echoMode: TextInput.Password
            placeholderText: "Type it again"
            Component.onCompleted: textInput.passwordMaskDelay = 0
        }

        LogosText {
            objectName: "accessPasswordHint"
            Layout.fillWidth: true
            visible: text.length > 0
            wrapMode: Text.WordWrap
            color: Theme.palette.textSecondary
            text: sheetRoot.firstOpen && pwAgain.text.length > 0 && pwAgain.text !== pw.text ? "The two passwords don't match." : ""
        }
        SheetError { id: sheetError; objectName: "accessError" }
        LogosButtonRow {
            Layout.fillWidth: true
            stackOnPhone: false
            leftActions: [
                LogosButton {
                    objectName: "accessRejectButton"
                    enabled: !sheetRoot.deciding
                    text: "Reject"
                    onClicked: {
                        sheetRoot.backend.rejectAccess(sheetRoot.shownHandle)
                        pw.text = ""
                        sheetRoot.close()
                    }
                },
                LogosButton {
                    objectName: "accessLaterButton"
                    enabled: !sheetRoot.deciding
                    text: "Not now"
                    onClicked: {
                        pw.text = ""
                        sheetRoot.close()
                    }
                }
            ]
            rightActions: [
                LogosButton {
                    objectName: "accessApproveButton"
                    visible: sheetRoot.isOpen
                    text: "Open"
                    enabled: !sheetRoot.deciding && sheetRoot.isOpen && pw.text.length > 0
                             && (!sheetRoot.picks || sheetRoot.picked !== "")
                             && (!sheetRoot.firstOpen || pwAgain.text === pw.text)
                    onClicked: {
                        sheetError.clear()
                        sheetRoot.deciding = true
                        logos.watch(sheetRoot.backend.approveAccess(sheetRoot.shownHandle, sheetRoot.shown.bundle_id,
                                                               sheetRoot.picks ? sheetRoot.picked : "", pw.text),
                                    function (ok) {
                                        sheetRoot.deciding = false
                                        if (ok) sheetRoot.close()
                                        else sheetError.take(sheetRoot.backend, "It was not opened.")
                                    }, function () { sheetRoot.deciding = false; sheetError.lost() })
                        pw.text = ""
                        pwAgain.text = ""
                    }
                }
            ]
        }
    }
}
