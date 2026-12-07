import QtQuick 2.15
import QtQuick.Controls 2.15
import QtQuick.Layouts 1.15
import Logos.Controls
import Logos.Theme

// A kept recovery phrase: shown again with its own password, behind the warning, or forgotten.
// The words are held in this sheet only, and cleared on close.
LogosDialog {
    id: sheetRoot
    objectName: "keptPhraseSheet"
    title: "Kept recovery phrase"

    property var backend: null
    property bool working: false
    // From an action's click until its call answers: no Escape, press outside, drag down, Cancel
    // or Close, so the answer lands on the sheet that asked, and a second click takes nothing.
    closePolicy: working ? Popup.NoAutoClose : (Popup.CloseOnEscape | Popup.CloseOnPressOutside)
    // `{ id, groups, staged }`.
    property var kept: null
    property string words: ""

    onOpened: { working = false; words = ""; pw.text = ""; sheetError.clear() }
    onClosed: { words = ""; pw.text = ""; sheetError.clear() }

    preferredWidth: 560

    body: ColumnLayout {
        spacing: Theme.spacing.small

        LogosText {
            Layout.fillWidth: true
            wrapMode: Text.WordWrap
            color: Theme.palette.textSecondary
            text: !sheetRoot.kept ? ""
                  : (sheetRoot.kept.groups || []).length === 0
                    ? "No account file here was made from it any more. It is still kept until you forget it."
                    : "Used by " + sheetRoot.kept.groups.length + " account file(s) here."
        }
        LogosText {
            objectName: "phraseShowRisk"
            Layout.fillWidth: true
            wrapMode: Text.WordWrap
            color: Theme.palette.textSecondary
            text: "Anyone who sees it owns every account it makes. Check that no camera or person can see your screen."
        }
        LogosTextField {
            id: pw
            objectName: "phrasePasswordField"
            visible: sheetRoot.words.length === 0
            Layout.fillWidth: true
            echoMode: TextInput.Password
            placeholderText: "The kept phrase's password"
            Component.onCompleted: textInput.passwordMaskDelay = 0
        }
        // The words as a numbered table, the same one Create shows them in.
        GridLayout {
            objectName: "phraseWords"
            visible: sheetRoot.words.length > 0
            Layout.fillWidth: true
            columns: width < 380 ? 1 : 2
            columnSpacing: Theme.spacing.small
            rowSpacing: Theme.spacing.small
            Repeater {
                model: sheetRoot.words ? sheetRoot.words.split(" ") : []
                delegate: Frame {
                    required property string modelData
                    required property int index
                    Layout.fillWidth: true
                    padding: 6
                    background: Rectangle { radius: 6; color: Theme.palette.backgroundMuted }
                    contentItem: RowLayout {
                        spacing: Theme.spacing.small
                        LogosText { text: (index + 1) + "."; Layout.preferredWidth: 26; color: Theme.palette.textSecondary }
                        LogosText { Layout.fillWidth: true; text: modelData; textFormat: Text.PlainText }
                    }
                }
            }
        }

        SheetError { id: sheetError; objectName: "phraseError" }
        LogosButtonRow {
            Layout.fillWidth: true
            stackOnPhone: false
            leftActions: [
                LogosButton {
                    objectName: "phraseForgetButton"
                    enabled: !sheetRoot.working
                    text: "Forget phrase"
                    onClicked: {
                        sheetError.clear()
                        sheetRoot.working = true
                        logos.watch(sheetRoot.backend.forgetPhrase(sheetRoot.kept.id),
                                    function (good) { sheetRoot.working = false; if (good) sheetRoot.close(); else sheetError.take(sheetRoot.backend, "The phrase is still kept.") },
                                    function () { sheetRoot.working = false; sheetError.lost() })
                    }
                }
            ]
            rightActions: [
                LogosButton { objectName: "phraseCloseButton"; enabled: !sheetRoot.working; text: "Close"; onClicked: sheetRoot.close() },
                LogosButton {
                    objectName: "phraseShowButton"
                    visible: sheetRoot.words.length === 0
                    enabled: !sheetRoot.working && pw.text.length > 0
                    text: "Show"
                    onClicked: {
                        sheetError.clear()
                        sheetRoot.working = true
                        logos.watch(sheetRoot.backend.showPhrase(sheetRoot.kept.id, pw.text),
                                    function (w) { sheetRoot.working = false;
                                        sheetRoot.words = w || ""
                                        if (!w) sheetError.take(sheetRoot.backend, "The phrase was not shown.")
                                    }, function () { sheetRoot.working = false; sheetError.lost() })
                        pw.text = ""
                    }
                }
            ]
        }
    }
}
