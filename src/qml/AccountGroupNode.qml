import QtQuick 2.15
import QtQuick.Controls 2.15
import QtQuick.Layouts 1.15
import Logos.Controls
import Logos.Layouts
import Logos.Icons
import Logos.Theme

// One node of the accounts tree: a header saying what these accounts have in common, and the
// accounts nested inside it. The frame is the structural fix — two wallets listed above a flat
// list of addresses say nothing about which address came from which, and indentation does not
// say it either.
//
// Every string a node shows that this view did not author is PlainText: LogosText is a bare
// Text, i.e. Qt AutoText, and a wallet's name is user-typed.
LogosFrame {
    id: node

    property var view: null
    property string nodeId: ""
    property string title: ""
    property string subtitle: ""
    property string note: ""
    property color noteColor: Theme.palette.warning
    // [{ name, text, color }] — header badges, in the order given.
    property var badges: []
    property var addresses: []
    property var bitcoinGroup: null
    // The account level the header carries, -1 for none. A child recorded at another level
    // shows its whole path rather than borrowing this one.
    property int prefix: -1
    // Shown in place of the children when a node genuinely holds none. `unreadLine` is the
    // other case, and they are two properties because they are two different sentences: one
    // reports the wallet, the other reports the read.
    property string emptyLine: ""
    property string unreadLine: ""
    property bool addVisible: false
    property bool addEnabled: false
    property string addBlockedLine: ""
    property bool manageVisible: false
    property bool manageEnabled: false
    property bool deleteKeyVisible: false
    property bool deleteKeyEnabled: false
    property bool expanded: true
    // An action of each account's own, before the others: "" for none.
    property string rowActionText: ""
    // Each account's own actions, as { id, label, enabled }: Rename…, Remove… and the rest.
    property var accountActions: []

    signal toggleRequested()
    signal addRequested()
    signal manageWalletRequested()
    signal accountActionRequested(string id, string address)
    signal forgetKeyRequested()
    signal rowActionRequested(string address)

    backgroundColor: Theme.palette.surface
    borderColor: Theme.palette.borderSubtle
    radius: Theme.spacing.radiusSmall
    padding: Theme.spacing.small

    contentItem: ColumnLayout {
        spacing: Theme.spacing.tiny

        // What these accounts share; its badges move under the title where the line is short.
        LogosItemLayout {
            Layout.fillWidth: true
            spacing: Theme.spacing.small

            leading: LogosIconButton {
                objectName: "nodeDisclosure_" + node.nodeId
                flat: true
                size: 24
                iconSize: 12
                iconColor: Theme.palette.textSecondary
                iconSource: node.expanded ? LogosIcons.triangleUp : LogosIcons.triangleDown
                Accessible.name: node.expanded ? "Hide accounts" : "Show accounts"
                onClicked: node.toggleRequested()
            }

            ColumnLayout {
                spacing: 0
                LogosText {
                    objectName: "nodeTitle_" + node.nodeId
                    Layout.fillWidth: true
                    textFormat: Text.PlainText
                    elide: Text.ElideRight
                    font.pixelSize: Theme.typography.subtitleText
                    text: node.title
                }
                LogosText {
                    objectName: "nodeSubtitle_" + node.nodeId
                    Layout.fillWidth: true
                    visible: node.subtitle.length > 0
                    textFormat: Text.PlainText
                    elide: Text.ElideRight
                    font.family: Theme.typography.mono
                    font.pixelSize: Theme.typography.secondaryText
                    color: Theme.palette.textSecondary
                    text: node.subtitle
                }
            }

            meta: Row {
                spacing: Theme.spacing.tiny
                Repeater {
                    model: node.badges
                    delegate: LogosBadge {
                        objectName: modelData.name
                        text: modelData.text
                        color: modelData.color
                    }
                }
            }

            trailing: [
                LogosButton {
                    objectName: "nodeAdd_" + node.nodeId
                    visible: node.addVisible
                    enabled: node.addEnabled
                    text: "Add account"
                    onClicked: node.addRequested()
                },
                LogosButton {
                    objectName: "nodeManage_" + node.nodeId
                    visible: node.manageVisible
                    enabled: node.manageEnabled
                    text: "Manage…"
                    onClicked: node.manageWalletRequested()
                }
            ]
        }

        LogosText {
            objectName: "nodeNote_" + node.nodeId
            Layout.fillWidth: true
            visible: node.note.length > 0
            wrapMode: Text.WordWrap
            color: node.noteColor
            text: node.note
        }

        // Said where the button would be, so a wallet that cannot add one says why in its
        // own row rather than leaving a gap the user has to interpret.
        LogosText {
            objectName: "nodeAddBlocked_" + node.nodeId
            Layout.fillWidth: true
            visible: node.addBlockedLine.length > 0
            wrapMode: Text.WordWrap
            font.pixelSize: Theme.typography.secondaryText
            color: Theme.palette.textSecondary
            text: node.addBlockedLine
        }

        // No password: this is the key nobody can open, and needing one to delete it is what
        // made it permanent. The custodian gate authorises; the checkbox is the intent.
        LogosButtonRow {
            Layout.fillWidth: true
            visible: node.deleteKeyVisible
            stackOnPhone: false
            rightActions: [
                LogosCheckbox {
                    id: forgetAck
                    objectName: "strandedConfirm_" + node.nodeId
                    // Ends where its label does, also where the row stacks and stretches it: a tap
                    // beside it must not confirm a permanent delete.
                    Layout.maximumWidth: Math.ceil(implicitWidth)
                    text: "I want this deleted"
                },
                LogosButton {
                    objectName: "strandedForget_" + node.nodeId
                    text: "Delete this derivation key"
                    enabled: node.deleteKeyEnabled && forgetAck.checked
                    onClicked: { forgetAck.checked = false; node.forgetKeyRequested() }
                }
            ]
        }

        LogosText {
            objectName: "nodeUnread_" + node.nodeId
            Layout.fillWidth: true
            visible: node.unreadLine.length > 0
            wrapMode: Text.WordWrap
            font.pixelSize: Theme.typography.secondaryText
            color: Theme.palette.warning
            text: node.unreadLine
        }

        LogosText {
            objectName: "nodeEmpty_" + node.nodeId
            Layout.fillWidth: true
            visible: node.expanded && node.emptyLine.length > 0 && node.addresses.length === 0 && !node.bitcoinGroup
            wrapMode: Text.WordWrap
            font.pixelSize: Theme.typography.secondaryText
            color: Theme.palette.textSecondary
            text: node.emptyLine
        }

        ColumnLayout {
            visible: node.expanded && node.bitcoinGroup !== null
            Layout.fillWidth: true
            Layout.leftMargin: Theme.spacing.large + Theme.spacing.xlarge
            spacing: Theme.spacing.tiny
            LogosText {
                objectName: "bitcoinPath_" + node.nodeId
                textFormat: Text.PlainText
                color: Theme.palette.textSecondary
                text: "Derivation path: " + ((node.bitcoinGroup || {}).pathPrefix || "Not recorded")
            }
            RowLayout {
                readonly property var preview: (node.bitcoinGroup || {}).preview || ({})
                LogosText {
                    text: (node.bitcoinGroup || {}).chain === "test" ? "First receiving address (testnet/signet, 0/0):" : "First receiving address (0/0):"
                    color: Theme.palette.textSecondary
                }
                LogosCopyableText {
                    objectName: "bitcoinAddress_" + node.nodeId
                    visible: !!parent.preview.address
                    text: node.view.shortAddr(parent.preview.address)
                    copyText: parent.preview.address || ""
                }
                LogosText {
                    visible: !parent.preview.address
                    text: "Address unavailable"
                    color: Theme.palette.textSecondary
                }
            }
        }

        Repeater {
            model: node.expanded ? node.addresses : []
            delegate: LogosItemLayout {
                id: accountRow
                Layout.fillWidth: true
                Layout.leftMargin: Theme.spacing.large + Theme.spacing.xlarge
                spacing: Theme.spacing.small

                readonly property string address: modelData
                readonly property var badge: node.view.badgeFor(modelData, node.prefix)
                // For the buttons and the menu alike.
                readonly property var actions: node.accountActions
                function act(id) { node.accountActionRequested(id, accountRow.address) }

                ColumnLayout {
                    Layout.fillWidth: true
                    spacing: Theme.spacing.tiny
                    LogosText {
                        objectName: "accountName_" + modelData
                        visible: text.length > 0
                        textFormat: Text.PlainText
                        elide: Text.ElideRight
                        Layout.fillWidth: true
                        text: node.view.labelFor(modelData)
                    }
                    LogosText {
                        objectName: "path_" + modelData
                        textFormat: Text.PlainText
                        color: Theme.palette.textSecondary
                        text: "Derivation path: " + (node.view.hdPath((node.view.provFor(modelData) || {}).path) || "Not recorded")
                        Layout.fillWidth: true
                        wrapMode: Text.Wrap
                    }
                    RowLayout {
                        LogosText { text: "Address:"; color: Theme.palette.textSecondary }
                        LogosCopyableText {
                            objectName: "account_" + modelData
                            text: node.view.shortAddr(modelData)
                            copyText: modelData
                        }
                    }
                    LogosBadge {
                        objectName: "provenance_" + modelData
                        visible: badge.kind === "imported"
                        text: badge.text
                        color: node.view.badgeColor(badge.kind)
                    }
                }

                meta: [
                    LogosButton {
                        objectName: "rowAction_" + accountRow.address
                        visible: node.rowActionText.length > 0
                        text: node.rowActionText
                        enabled: node.view.custodian
                        onClicked: node.rowActionRequested(accountRow.address)
                    },
                    // Folded into ⋯ where they don't fit: the menu says the same, in words.
                    LogosOverflowRow {
                        id: rowButtons
                        Layout.fillWidth: true
                        spacing: Theme.spacing.small
                        Repeater {
                            model: accountRow.actions
                            delegate: LogosButton {
                                required property var modelData
                                objectName: modelData.id + "_" + accountRow.address
                                text: modelData.label
                                enabled: modelData.enabled !== false
                                Component.onCompleted: if ("compact" in this) this["compact"] = true
                                onClicked: accountRow.act(modelData.id)
                            }
                        }
                        menu: LogosMenu {
                            id: rowMenu
                            Instantiator {
                                model: accountRow.actions
                                delegate: LogosMenuItem {
                                    required property var modelData
                                    objectName: modelData.id + "Menu_" + accountRow.address
                                    text: modelData.label
                                    enabled: modelData.enabled !== false
                                    onTriggered: accountRow.act(modelData.id)
                                }
                                onObjectAdded: function (index, object) { rowMenu.insertItem(index, object) }
                                onObjectRemoved: function (index, object) { rowMenu.removeItem(object) }
                            }
                        }
                    }
                ]
            }
        }
    }
}
