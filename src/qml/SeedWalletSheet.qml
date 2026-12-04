import QtQuick 2.15
import QtQuick.Controls 2.15
import QtQuick.Layouts 1.15
import Logos.Controls
import Logos.Theme
import "accountkit" as Accounts

LogosDialog {
    id: sheetRoot
    objectName: "seedWalletSheet"
    title: "Add a wallet from this seed"
    property var backend: null
    property var bundle: null
    property string keptId: ""
    property bool working: false
    readonly property string family: kind.currentIndex === 0 ? "evm" : kind.currentIndex === 1 ? "bitcoin" : "bitcoin_taproot"
    readonly property string chain: testNetwork.checked ? "test" : "main"
    function clearSecrets() { words.text = ""; phrasePw.text = ""; passphrase.text = ""; walletPw.text = "" }
    function suggestAccount() {
        var used = {}
        if (bundle) bundle.nodes.forEach(function(n) {
            var g = n.group
            if ((g.family || "evm") === sheetRoot.family && (sheetRoot.family === "evm" || g.chain === sheetRoot.chain)) {
                var segments = g.pathPrefix.split("/")
                used[parseInt(segments[segments.length - 1])] = true
            }
        })
        var n = 0
        while (used[n]) ++n
        account.text = String(n)
    }
    onOpened: { clearSecrets(); working = false; sheetError.clear(); walletName.text = ""; kind.currentIndex = 0; derivable.checked = false; suggestAccount() }
    onClosed: { clearSecrets(); working = false; sheetError.clear() }
    preferredWidth: 620
    body: ColumnLayout {
        spacing: Theme.spacing.small
        LogosText {
            Layout.fillWidth: true
            wrapMode: Text.WordWrap
            text: sheetRoot.keptId ? "Open the saved recovery phrase with its password. Its words stay inside the Keystore."
                               : "Enter the recovery phrase for this seed group. It will be checked against the existing wallet and will not be saved."
        }
        Accounts.PhraseGrid {
            id: words; objectName: "seedWords"
            visible: !sheetRoot.keptId
            Layout.fillWidth: true
        }
        LogosTextField {
            id: phrasePw; objectName: "seedPhrasePassword"
            visible: !!sheetRoot.keptId
            Layout.fillWidth: true
            echoMode: TextInput.Password
            placeholderText: "Saved phrase's password"
        }
        LogosTextField {
            id: passphrase; objectName: "seedPassphrase"
            Layout.fillWidth: true
            echoMode: TextInput.Password
            placeholderText: "BIP39 passphrase, if you originally used one"
        }
        RowLayout {
            Layout.fillWidth: true
            ComboBox {
                id: kind; objectName: "seedWalletKind"
                Layout.fillWidth: true
                model: ["Ethereum", "Bitcoin — native segwit", "Bitcoin — taproot"]
                onActivated: sheetRoot.suggestAccount()
            }
            LogosCheckbox {
                id: testNetwork; objectName: "seedTestNetwork"
                visible: sheetRoot.family !== "evm"
                text: "Test networks"; checked: true
                onToggled: sheetRoot.suggestAccount()
            }
        }
        RowLayout {
            LogosText { text: "Account index" }
            LogosTextField {
                id: account; objectName: "seedAccountIndex"
                text: "0"; Layout.fillWidth: true
                validator: RegularExpressionValidator { regularExpression: /[0-9]{1,10}/ }
            }
        }
        LogosTextField {
            id: walletName; objectName: "seedWalletName"
            Layout.fillWidth: true
            placeholderText: "Account name (optional)"
        }
        LogosTextField {
            id: walletPw; objectName: "seedWalletPassword"
            Layout.fillWidth: true
            echoMode: TextInput.Password
            placeholderText: "Password for the new wallet"
        }
        LogosCheckbox {
            id: derivable; objectName: "seedDerivable"
            Layout.fillWidth: true
            // Ends where its label does: the rest of its line is no tap on it.
            Layout.maximumWidth: Math.ceil(implicitWidth)
            visible: sheetRoot.family === "evm"
            text: "Allow adding Ethereum addresses with this wallet password"
        }
        SheetError { id: sheetError; objectName: "seedAddError" }
        LogosButtonRow {
            stackOnPhone: false
            leftActions: [
                LogosButton { text: "Cancel"; enabled: !sheetRoot.working; onClicked: sheetRoot.close() }
            ]
            rightActions: [
                LogosButton {
                    objectName: "seedAddConfirm"
                    text: sheetRoot.working ? "Adding…" : "Add wallet"
                    enabled: !sheetRoot.working && sheetRoot.bundle && walletPw.text.length > 0
                             && (sheetRoot.keptId ? phrasePw.text.length > 0 : words.text.trim().length > 0)
                             && account.text.length > 0 && Number(account.text) < 2147483648
                    onClicked: {
                        var p = { sourceGroup: sheetRoot.bundle.nodes[0].group.id, family: sheetRoot.family,
                            passphrase: passphrase.text, password: walletPw.text, chain: sheetRoot.chain,
                            account: Number(account.text), bip44Account: Number(account.text),
                            storage: derivable.checked ? "extkey" : "plain", groupPassword: walletPw.text,
                            groupLabel: walletName.text.trim(), label: walletName.text.trim() }
                        if (sheetRoot.keptId) { p.keptPhrase = sheetRoot.keptId; p.phrasePassword = phrasePw.text }
                        else p.phrase = words.text
                        sheetRoot.working = true
                        sheetError.clear()
                        var reply = sheetRoot.backend.addSeedWallet(JSON.stringify(p))
                        p = {}; sheetRoot.clearSecrets()
                        logos.watch(reply, function(ok) {
                            sheetRoot.working = false
                            if (ok) sheetRoot.close()
                            else sheetError.take(sheetRoot.backend, "The wallet was not added.")
                        }, function () { sheetRoot.working = false; sheetError.lost() })
                    }
                }
            ]
        }
    }
}
