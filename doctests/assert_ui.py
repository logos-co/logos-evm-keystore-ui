#!/usr/bin/env python3
"""Assertions for evm_keystore_ui's accounts tree.

Two halves, and the split is the point.

Section 0 opens no socket and needs no app: `--grep-only` runs it alone. It covers the claims
a source file can answer for — which Theme tokens exist, which strings reach an AutoText
control, which controls were removed — plus doctests/tree_table.mjs, which runs the view's own
src/qml/tree.js against a case table. Every rule that decides which node an account belongs to
and what its badge claims lives in that file precisely so a table can run it: a rule expressed
only as a QML binding can be checked by nothing but a running app, and this screen's defects
were all claims about where an account came from.

Sections 1 and up drive a live app over the QML inspector on port 3768 and are READ-ONLY —
they open sheets and toggle a disclosure, and press no confirm button. Port 3768 is also
Basecamp's inspector port. Only ever point this at a fixture app you started yourself.

Run against Basecamp's standalone mode (`#app-standalone`) started with
QT_QPA_PLATFORM=offscreen and QML_INSPECTOR_PORT=3768, with `--module` this repo's #install,
keystore_module in `--modules-dir`, and a keystore holding at least two derivable wallets — the
whole subject of this screen is two wallets whose first accounts sit at the same path.

A source assertion here names the SITE it is about, never a region: asking whether
`Text.PlainText` appears anywhere in a 600-line file is answered by the first item that sets
it, and the item that does not is the one that matters.
"""

import json, re, subprocess, sys, time
from pathlib import Path

QML = Path(__file__).resolve().parent.parent / "src" / "qml"
SRC = QML.parent
FAIL = []

def check(label, got, want, mode="eq"):
    ok = (got == want) if mode == "eq" else (str(want) in str(got))
    print(("  PASS  " if ok else "  FAIL  ") + label + ("" if ok else f"   got={got!r}"))
    if not ok:
        FAIL.append(label)

def text(name):
    return (QML / name).read_text()

def srctext(name):
    """The C++/`.rep` half. Three of the four claims below are settled between the two: the
    view can only tell a refusal from an empty answer if the backend reports one."""
    return (SRC / name).read_text()

def block(src, anchor, lines=14):
    """The `lines` lines that follow `anchor`, so an assertion is about ONE item."""
    i = src.find(anchor)
    return "" if i < 0 else "\n".join(src[i:].splitlines()[:lines])

def code(src):
    """The file without its comments. Every check below is about what SHIPS, and a comment
    naming the control it forbids answered three of these checks before this existed."""
    return "\n".join(l for l in src.splitlines() if not l.strip().startswith("//"))

def speech(src):
    """The file with adjacent string literals joined, so a sentence broken across a `+` at
    the margin is still one string to search for. Nine safety paragraphs wrap that way."""
    return re.sub(r'"\s*\+\s*"', "", code(src))

def dialog_titles(src):
    """Every `title:` that belongs to a dialog — the one title Qt renders as AutoText.
    A node's `title` is a declared property of a Frame and is asserted PlainText below.

    Matched as a pattern, not as the literal "LogosDialog": LogosWarningDialog does not
    contain that substring, so its title would have been the one nothing here looked at."""
    out = []
    lines = code(src).splitlines()
    for i, line in enumerate(lines):
        if not re.search(r"\bLogos\w*Dialog\s*\{", line):
            continue
        for follow in lines[i:i + 10]:
            m = re.match(r"\s*title:\s*(.+)$", follow)
            if m:
                out.append(m.group(1).strip())
                break
    return out

def literal_choice(expr):
    """A literal, or a ternary chain whose every result is one: only this file's own words.
    Walked by hand, one `?` at a time: a single regex for the chain backtracks exponentially."""
    rest = expr.strip()
    while not re.fullmatch(r'"[^"]*"', rest):
        quoted, q = False, -1
        for i, ch in enumerate(rest):
            quoted ^= ch == '"'
            if ch == "?" and not quoted:
                q = i
                break
        branch = re.match(r'\s*"[^"]*"\s*:', rest[q + 1:]) if q >= 0 else None
        if not branch:
            return False
        rest = rest[q + 1 + branch.end():].strip()
    return True

def combo_models(src):
    """The `model:` of every LogosComboBox, or "" where none is set within the item's head."""
    out, lines = [], code(src).splitlines()
    for i, line in enumerate(lines):
        if re.search(r"\bLogosComboBox\s*\{", line):
            found = [re.search(r"\bmodel:\s*(.+?)\s*$", l) for l in lines[i:i + 8]]
            out.append(next((m.group(1) for m in found if m), ""))
    return out

def in_order(src, *anchors):
    """Whether every anchor is present and each comes after the one before it."""
    at = [src.find(a) for a in anchors]
    return all(i >= 0 for i in at) and at == sorted(at)


# ── 0) no app, no socket ───────────────────────────────────────────────────────────
print("0) Theme tokens — Theme.palette is a var, so a wrong name is invisible until load")
# Read from the design system when the workspace has it beside us; otherwise the pinned set
# below, taken from logos-design-system/src/qml/Logos/Theme on 2026-08-31. A token dropped
# upstream would break at load either way; this catches the typo, which nothing else does.
DS = QML.parent.parent.parent / "logos-design-system" / "src" / "qml" / "Logos" / "Theme"
PINNED = {
    "palette": {"background", "backgroundSecondary", "backgroundTertiary", "backgroundElevated",
                "backgroundMuted", "backgroundBlack", "backgroundInset", "backgroundButton",
                "surface", "surfaceRaised", "surfaceInteractiveHover", "surfaceRecessed",
                "surfaceContrast", "text", "textSecondary", "textSubtle", "textTertiary",
                "textPlaceholder", "textMuted", "border", "borderSecondary", "borderTertiary",
                "borderTertiaryMuted", "borderSubtle", "borderHairline", "borderInteractive",
                "borderDark", "borderStrong", "primary", "primaryHover", "primaryPressed",
                "primarySoft", "success", "successHover", "successPressed", "error", "errorHover",
                "errorPressed", "warning", "warningHover", "info", "notification", "accentOrange",
                "accentOrangeMid", "accentOrangeDeep", "accentBurntOrange", "accentYellowSoft",
                "hover", "pressed", "disabled", "focus", "glassOverlay", "glassStrong",
                "overlayDark", "overlayLight", "overlayOrange", "scrim"},
    "typography": {"publicSansRegular", "publicSansMedium", "publicSansBold", "publicSans", "mono",
                   "weightRegular", "weightMedium", "weightBold", "mainTitleText", "pageTitleText",
                   "titleText", "panelTitleText", "subtitleText", "primaryText", "secondaryText",
                   "badgeText"},
    "spacing": {"tiny", "small", "medium", "large", "xlarge", "xxlarge", "radiusSmall",
                "radiusMedium", "radiusLarge", "radiusXlarge", "radiusPill"},
}
KNOWN, source = dict(PINNED), "pinned"
if DS.is_dir():
    files = {"palette": "DarkTheme.qml", "typography": "Typography.qml", "spacing": "Spacing.qml"}
    read = {}
    for group, fname in files.items():
        f = DS / fname
        if not f.is_file():
            read = {}
            break
        read[group] = set(re.findall(r"property\s+\S+\s+(\w+)\s*:", f.read_text()))
    if all(read.get(g) for g in files):
        KNOWN, source = read, "logos-design-system"
print(f"  (token names read from: {source})")
unknown = []
for f in sorted(QML.glob("*.qml")):
    for n, line in enumerate(f.read_text().splitlines(), 1):
        if line.strip().startswith("//"):
            continue
        for group, token in re.findall(r"Theme\.(palette|typography|spacing)\.(\w+)", line):
            if token not in KNOWN[group]:
                unknown.append(f"{f.name}:{n}: Theme.{group}.{token}")
check("every Theme token resolves", unknown, [])

print("0a) a wallet's NAME is the first user-typed string this view shows")
# LogosBadge, LogosComboBox, LogosItemDelegate, LogosGroupBox and LogosDialog's title all
# render through a bare LogosText, i.e. Qt AutoText. A name must reach none of them.
titles = [t for f in QML.glob("*.qml") for t in dialog_titles(f.read_text())]
check("every dialog title is a literal, or a choice between literals",
      [t for t in titles if not literal_choice(t)], [])
# A combo may list this file's own words, or ids the keystore mints (`p_` + hex), never a name.
combos = [(f.name, m) for f in QML.glob("*.qml") for m in combo_models(f.read_text())]
check("no LogosComboBox lists a string anyone typed",
      [c for c in combos
       if not re.fullmatch(r'\[\s*"[^"]*"(?:\s*,\s*"[^"]*")*\s*\]', c[1])
       and not re.fullmatch(r'[\w.]+\.map\(function\((\w+)\)\s*\{\s*return \1\.id\s*\}\)', c[1])],
      [])
check("no LogosItemDelegate or LogosGroupBox",
      [f.name for f in QML.glob("*.qml")
       if re.search(r"LogosItemDelegate|LogosGroupBox", code(f.read_text()))], [])
node = text("AccountGroupNode.qml")
check("the node's title is PlainText",
      "textFormat: Text.PlainText" in block(node, 'objectName: "nodeTitle_"'), True)
check("the node's subtitle is PlainText",
      "textFormat: Text.PlainText" in block(node, 'objectName: "nodeSubtitle_"'), True)
# The address moved into LogosCopyableText, which hardcodes PlainText via
# LogosSelectableText. What still needs saying so is the NAME — the user-typed half.
check("an account's name is PlainText",
      "textFormat: Text.PlainText" in block(node, 'objectName: "accountName_" + modelData'), True)
check("and the wallet named in the removal confirmation is too",
      "textFormat: Text.PlainText" in block(text("KeystoreView.qml"),
                                            'objectName: "removeWalletName"'), True)
check("the wallet named in the add sheet is PlainText",
      "textFormat: Text.PlainText" in block(text("AddAccountSheet.qml"),
                                            'objectName: "addAccountWallet"'), True)
check("the wallet named in the manage sheet is PlainText",
      "textFormat: Text.PlainText" in block(text("ManageWalletSheet.qml"),
                                            'objectName: "manageWalletName"'), True)

print("0b) the badge that named the path within a wallet is gone")
view = text("KeystoreView.qml")
# Two wallets both badged `HD 0'/0/0`: the one piece of provenance on screen said the same
# thing about both, because the path WITHIN a wallet is the same for every wallet's first.
check("no chipText", "chipText" in view, False)
check("no HD badge", '"HD ' in view, False)
# "UNKNOWN" fired both for an account with no record and for a REFUSED provenance read, so a
# failed read rendered as a claim about every account on screen.
check("no UNKNOWN badge", "UNKNOWN" in view, False)
check("a refused read is a screen state",
      "unreadableNodes" in (QML / "tree.js").read_text() and "refusedReads" in view, True)

print("0c) add account belongs to a wallet, and says which by where it is")
check("no global add button", "addAccountButton" in view, False)
check("the button is on the node", 'objectName: "nodeAdd_"' in node, True)
check("and the sheet no longer picks a wallet",
      "walletPicker" in text("AddAccountSheet.qml"), False)
check("creating a key from randomness is not offered on this screen",
      "unrelatedKeyButton" in view or "UnrelatedAccountSheet" in view, False)
check("and the sheet behind it is gone, not merely unreachable",
      (QML / "UnrelatedAccountSheet.qml").exists(), False)
# A QtRO slot with no caller is still an invocable surface on the replica in the shell
# process, so the way to remove the option is to remove the slot as well.
check("as is the slot that reached it",
      "createUnrelatedAccount" in srctext("evm_keystore_ui.rep")
      or "createUnrelatedAccount" in srctext("evm_keystore_ui_backend.cpp"), False)
check("and it never hid inside the add sheet either",
      "createUnrelatedConfirm" in text("AddAccountSheet.qml"), False)

print("0c1) a wallet operation is offered once per wallet, not once per account")
# It was in the per-account sheet, so a wallet with three accounts offered "stop keeping the
# derivation key" three times, each behind a different address and each doing the same thing.
check("forgetting a derivation key is a wallet action",
      "forgetDerivationConfirm" in code(text("ManageWalletSheet.qml")), True)
check("and not an account one", "forgetDerivationConfirm" in code(view), False)
# A stranded key had its own strip beside the list. It is a node now, and the one affordance
# that must survive is deleting it — without its password, which nobody has.
check("a stranded key is still deletable",
      all(k in code(node) for k in ("strandedConfirm_", "strandedForget_")), True)
check("and still asks for no password",
      "Password" in block(code(node), 'objectName: "strandedForget_"', 6), False)
# It said an interrupted import stops "any unrelated account" being created. No such guard is
# in the module — creation is gated on Tier D and the acknowledgement — and the option it
# spoke about is gone from this screen entirely.
staged = block(code(text("ManageWalletSheet.qml")), 'objectName: "forgetDerivationStaged"', 12)
check("a staged key claims no refusal about unrelated accounts",
      "unrelated" in staged, False)
check("and states the one the keystore does apply",
      "removing the account file itself is refused" in staged, True)

print("0d) the flat list is gone and the tree replaced it")
check("no flat account list", "accountList" in view, False)
check("a tree", 'objectName: "accountTree"' in view, True)
check("nodes carry their accounts", "AccountGroupNode" in view, True)

print("0e) every password field still hides what is typed")
# Anchored at the FIELD, not at any item whose name mentions a password: "Change password"
# is a button, and letting it answer this check is how the field beside it goes unread.
leaks = []
for f in sorted(QML.glob("*.qml")):
    src = code(f.read_text())
    # From the match, not from find(): block() searches from the start of the file, so every
    # iteration re-read the FIRST field and no other password field on the screen was checked.
    for m in re.finditer(r"LogosTextField\s*\{", src):
        item = "\n".join(src[m.start():].splitlines()[:9])
        name = re.search(r'objectName:\s*"(\w*[Pp]assword\w*)"', item)
        # One regex for both: the reporting one carried a literal backslash-w and matched
        # nothing, so the first leak this ever found crashed instead of naming the field.
        if name and "echoMode: TextInput.Password" not in item:
            leaks.append(f"{f.name}: {name.group(1)}")
check("no password field renders in the clear", leaks, [])

print("0f) every safety string that moved is still said, verbatim")
ALL = "\n".join(speech(f.read_text()) for f in QML.glob("*.qml"))
for fragment in [
    "It is the only way to recover the account, it is shown",
    "they keep signing, they simply stop being",
    "be a live key for a whole wallet, and there is no way to tell without",
    # Both of these were the unrelated-key sheet's. The first has no screen left to be said
    # on; the second survives under two node headers, whose subject is "Their", not "its".
    "writing a recovery phrase down does not back them up",
    "only backup is a vault file you export and keep yourself",
    "it does not need the",
    "cannot add accounts, but it opens the whole account file",
    "Accounts can't be changed here: the keystore",
    "starts or ends with a space, which counts as part of it",
]:
    check(f"still said: {fragment[:44]}…", fragment in ALL, True)

print("0b1) a tooltip may only assert a path where there IS one")
# The badge showed for every kind but `none` and `path`, and its tooltip called fullPathOf →
# hdPath("") → "an unrecognised path". Hovering PRIVATE KEY therefore asserted that the
# account has a path AND that it is broken; an imported key has path "" by construction.
check("the sentence that invented a path is gone", "an unrecognised path" in ALL, False)
check("and so is the function that produced it", "fullPathOf" in ALL, False)
# The tip left with the ordinal column: a row now states its whole path, so nothing on it
# completes one on hover.
check("no row offers a path on hover",
      re.search(r"\b(LogosToolTip|HoverHandler)\b", code(node)) is None, True)
check("and the badge it left behind offers none at all",
      "pathHover" in block(code(node), 'objectName: "provenance_" + modelData', 8), False)
# Every other sentence on this screen that names a path: each must test the parse first.
check("the origin line does not call an unparsed path unrecognised",
      "The path recorded for it is not one this can read" in speech(view), True)
check("hdPath answers nothing rather than a failure word",
      'return m ? "m/44\'/60\'/" + m[0] + "\'/" + m[1] + "/" + m[2] : ""' in view, True)
# The wallet name now reaches the origin line, which is the one sentence that renders a name
# outside a title. LogosText is a bare Text, i.e. AutoText.
check("the origin line, now on the removal sheet, is PlainText",
      "textFormat: Text.PlainText" in block(text("RemoveAccountSheet.qml"), 'objectName: "removeAccountProvenance"'), True)

print("0b2) a refused read is not an empty answer")
rep, backend = srctext("evm_keystore_ui.rep"), srctext("evm_keystore_ui_backend.cpp")
# list_accounts can fail while list_groups succeeds — it goes through settle() and the vault
# scan. Every wallet frame then said "No accounts", which is the read failing, stated as a
# fact about the wallet. The view cannot see the difference unless the backend reports it.
check("the backend reports which reads answered", "readsJson" in rep, True)
# Seven since the kept recovery phrases: a refused one is named like the other six.
check("and every read is recorded, not just surfaced",
      backend.count("read(QStringLiteral("), 7)
check("the view no longer infers a refusal from an empty list",
      "accounts.length === 0" in view, False)
check("a refusal names itself", 'objectName: "refusedReadsNotice"' in view, True)
check("an empty screen says which of the two it is",
      'objectName: "accountsUnreadable"' in view, True)
# ONE refused read out of six satisfied "nothing here could be read": with only `labels`
# refused on a keystore that genuinely has no accounts, the list WAS read, and IS empty.
check("an empty screen doubts itself only for the reads the tree is BUILT from",
      "root.treeReadRefused" in block(view, 'objectName: "accountsUnreadable"'), True)
check("and 'No accounts yet' is held back by those same reads",
      "!root.treeReadRefused" in block(view, 'objectName: "accountsEmpty"'), True)
check("which are the three that decide whether there is anything at all",
      sorted(set(re.findall(r"reads\.(\w+) === false",
                            block(view, "property bool treeReadRefused", 3)))),
      ["accounts", "derivationKeys", "groups"])
check("and it no longer says nothing at all could be read",
      "Nothing here could be read" in ALL, False)
# Two sentences, two items: one reports the wallet, the other reports the read.
check("a node can say its count is unknown", 'objectName: "nodeUnread_"' in node, True)
check("and that is not the same item as its empty line",
      'objectName: "nodeEmpty_"' in node and "property string unreadLine" in node, True)
check("the tree is built from what was read", "Tree.treeOf" in view, True)
# The frames were decided by absence from `groups`, which a refused read empties — so every
# healthy wallet became a frame badged NO RECORD, offering to delete its live key.
check("a key frame is decided with the wallet read in hand",
      "Tree.keyFrameIdsOf(groups, derivationKeys, groupsKnown)" in view, True)
check("and 'stranded' is claimed only where that read answered",
      "reads.groups !== false" in view and 'n.kind === "unreadKey"' in code(view), True)
check("a frame whose record was not read badges that instead of NO RECORD",
      "keyRecordUnread_" in view, True)
check("and is still nameable and still deletable",
      "deleteKeyVisible: root.isKeyFrame(modelData)" in code(view)
      and "|| root.isKeyFrame(modelData)" in block(code(view), "manageVisible:", 2), True)
check("every failed read is left readable, not just the last one",
      "lastError().isEmpty()" in backend, True)

print("0b3) a wallet is named, or it is the Nth wallet here — never its first account")
manage = text("ManageWalletSheet.qml")
# The default name was the surviving account with the smallest index, and delete_account
# retires that account's provenance entry — so deleting account #0 renamed the wallet.
check("no title is built from an account", "firstAddressOf" in (QML / "tree.js").read_text(), False)
check("nor from a shortened address", '"Wallet " + shortAddr' in view, False)
check("the ordinal comes from the wallet frames", "function walletFrameIds" in
      (QML / "tree.js").read_text(), True)
check("renaming is offered", "setWalletName" in rep and "setWalletName" in backend, True)
check("where the wallet is managed", 'objectName: "walletNameConfirm"' in manage, True)
check("prefilled with the stored name, not the ordinal standing in for it",
      "nameField.text = sheetRoot.storedName" in manage, True)
check("and the sentence saying it could not be renamed is gone",
      "walletRenameUnavailable" in ALL or "no way to change one" in ALL, False)
check("the default is explained where it can be changed",
      "shown by their position in this list" in speech(manage), True)

print("0b4) two wallets given one name are still told apart")
# set_group_label has no uniqueness rule, by design. A name that names two wallets is not a
# name on screen, so the one fact that separates them for good is put beside it.
check("the duplicate is detected against the siblings",
      "walletQualifierOf" in view and "qualifier" in (QML / "tree.js").read_text(), True)
check("and said out loud", 'objectName: "walletNameDuplicate"' in manage, True)

print("0b5) one refusal does not overwrite the rest")
# `forgetDerivation` called setLastError outright after refresh(), discarding the six reads
# that refresh() had just appended — the overwrite the appending rule exists to prevent.
saybody = block(backend, "void EvmKeystoreUiBackend::say(", 4)
check("the helper appends", "lastError().isEmpty()" in saybody, True)
check("and every message on this screen goes through it",
      [l.strip() for l in backend.replace(saybody, "").splitlines()
       if "setLastError(" in l and "setLastError(QString())" not in l], [])
check("including the one that follows a refresh",
      'say(QStringLiteral("the derivation key is deleted' in backend, True)

print("0i) a note may say what the data shows, not assert a cause the data lacks")
# provenance_view falls back to Provenance::of("unknown") for anything with no entry, so a
# vault placed in the directory by hand lands under this title too — and it predates nothing.
check("the note no longer says these predate the record",
      "predate this keystore recording" in ALL, False)
check("it names what else lands there",
      "copied into the keystore directory by hand" in ALL, True)
check("and the title, which was right, is untouched", '"Origin not recorded"' in view, True)

print("0j) three more absences that were only refusals")
# The note under this section already said it; the origin line and the section HEADER both
# went on calling an unread list a wallet that is not listed.
check("an unread wallet list is not a wallet that is not listed",
      code(view).count("a wallet the list could not be read to name"), 2)
check("a wallet keeps no derivation key only where the key directory was read",
      "sheetRoot.keysKnown" in block(text("ManageWalletSheet.qml"),
                                 'objectName: "walletNothingToManage"', 8), True)
check("and it says so where the claim would have been",
      'objectName: "walletKeysUnread"' in text("ManageWalletSheet.qml"), True)
# The roles moved onto the keystore's `configure` method, so there is no config file to be
# unreadable and `caller_identity` no longer carries `configError`.
check("the notice explains no state the keystore can no longer be in",
      "configError" in view or "keystore.json" in view, False)
check("and it names the modules that do hold the role, read from the keystore",
      "root.identity.custodians" in block(view, 'objectName: "notCustodianNotice"', 14), True)

print("0k) a row states its whole path, so none abbreviates one and none is ragged")
# The ordinal column and its hover are gone: grouped under its recovery source, each row says
# its name, its path and its address, in that order.
check("the ordinal column is gone", 'objectName: "index_"' in code(node), False)
check("and so is the code that sized and filled it", "ordinal" in code(node), False)
treejs = code((QML / "tree.js").read_text())
check("nothing computes an ordinal or a path tip for a row any more",
      [f for f in ("ordinalFor", "pathTipFor", "showsOrdinals", "ordinalOf", "pathTipOf")
       if f in code(view) or f in treejs], [])
check("the path is its own item", 'objectName: "path_" + modelData' in code(node), True)
path = block(code(node), 'objectName: "path_" + modelData', 5)
check("on every row, not only some", "visible:" in path, False)
check("and it is PlainText", "textFormat: Text.PlainText" in path, True)
check("rebuilt by hdPath, which answers nothing rather than a failure word",
      "node.view.hdPath(" in path, True)
check("a Bitcoin wallet's recorded path is PlainText too",
      "textFormat: Text.PlainText" in block(code(node), 'objectName: "bitcoinPath_"', 4), True)
check("name, then path, then address",
      in_order(code(node), 'objectName: "accountName_" + modelData',
               'objectName: "path_" + modelData', 'objectName: "account_" + modelData'), True)
check("what is left beside the address is only how the account ARRIVED",
      'visible: badge.kind === "imported"'
      in block(code(node), 'objectName: "provenance_" + modelData', 8), True)

print("0l) the address is copyable, and it is the whole one that gets copied")
check("the row uses the copy control", "LogosCopyableText" in code(node), True)
check("the shown address is the short form",
      "node.view.shortAddr(modelData)"
      in block(code(node), 'objectName: "account_" + modelData', 6), True)
check("and what it copies is the whole one", "copyText: modelData" in code(node), True)
check("the name is a separate item, because it is a separate string",
      'objectName: "accountName_" + modelData' in code(node), True)
check("the name elides; the address is a fixed 13 characters and does not",
      "elide: Text.ElideRight" in block(node, 'objectName: "accountName_" + modelData'), True)
# The export sheet shows all 42 characters and WRAPS. LogosSelectableText cannot wrap — it
# clips — so the button is added beside the text instead of the control being swapped.
export = text("ExportAccountSheet.qml")
check("the whole address is copyable where it is shown whole",
      'objectName: "exportAddressCopy"' in code(export), True)
check("and it is still wrapping text there, not a clipping one",
      "wrapMode: Text.WrapAnywhere" in block(export, 'objectName: "exportAddress"'), True)

print("0m) a name is a claim of custody, so setting one has to prove it")
# A name is the one string on this screen an attacker chooses and a human reads, and a wallet
# renders it in place of an address. It was the only mutation with no proof behind it.
check("the account rename carries a password",
      "setLabel(QString address, QString label, QString password)" in rep, True)
check("and the wallet rename carries one of its own accounts, with that account's password",
      "setWalletName(QString group, QString name, QString address, QString password)" in rep, True)
# Asked once the keystore refuses: a wallet the Signer app unlocked this session takes a name
# with none, and one it didn't still proves custody.
rename = text("RenameAccountSheet.qml")
check("the field is on the account's rename sheet", 'objectName: "renameAccountPassword"' in code(rename), True)
check("and shown only after a refusal",
      "if (good) { sheetRoot.close(); return }" in code(rename) and "if (name.length > 0) sheetRoot.askPassword = true" in code(rename), True)
check("and on the wallet sheet", 'objectName: "walletNamePasswordField"' in code(manage), True)
# Clearing is exempt on purpose: it can only move the display TOWARD the raw address, and it
# is the one way to strip a stale name off an account whose password is lost.
check("clearing an account name still asks for nothing",
      "nameField.text.trim().length === 0 || password.text.length > 0" in code(rename), True)
check("and the wallet rename asks only where there is something to prove",
      "!sheetRoot.needsCredential || credPw.text.length > 0" in code(manage), True)
# "Has no accounts" was read as "holds nothing", so a DERIVABLE wallet with none could be
# named by proving nothing — and the account it then derived was shown under that name.
check("which is whether the wallet HOLDS anything, not whether it has accounts today",
      "(sheetRoot.provedByAccount || sheetRoot.provedByKey) && nameField.text.trim().length > 0"
      in code(manage), True)
check("an account proves it where there are accounts",
      "readonly property bool provedByAccount: sheetRoot.addresses.length > 0" in code(manage), True)
check("and the derivation key where there are none but a key is kept",
      "readonly property bool provedByKey: sheetRoot.addresses.length === 0 && sheetRoot.keptKey"
      in code(manage), True)
check("that key is looked for at BOTH paths, as removal looks for it",
      "function keptKeyOf" in code(view)
      and all(f in block(code(view), "function keptKeyOf", 5)
              for f in ("hasKeyOnDisk", "stagedKeys.indexOf", "staged === true")), True)
check("and the sheet is told, rather than guessing",
      "walletSheet.keptKey = root.keptKeyOf(modelData)" in code(view), True)
check("any of them will do, and the first is offered without a step to take",
      "sheetRoot.addresses.length > 0 ? sheetRoot.addresses[0]" in code(manage), True)
check("the address is sent only where an ACCOUNT is the proof",
      "sheetRoot.provedByAccount ? sheetRoot.credAddress" in code(manage), True)
check("and the password reaches the module without one",
      "if (!password.isEmpty())" in backend, True)
# The shape with no secret is said outright rather than left as a silent exemption.
check("a wallet that holds nothing says why it is not asked for one",
      'objectName: "walletNameNoSecret"' in code(manage), True)
check("'holds nothing' is one predicate, over all four facts",
      "readonly property bool holdsNothing:\n        sheetRoot.countKnown && sheetRoot.addresses.length "
      "=== 0 && sheetRoot.keysKnown && !sheetRoot.keptKey" in code(manage), True)
check("and the sentence is shown on exactly that",
      "visible: sheetRoot.holdsNothing"
      in block(code(manage), 'objectName: "walletNameNoSecret"', 4), True)
# It used to assert the false half aloud: "a wallet that keeps no derivation key can never
# gain an account, so that stays true" — said over a wallet that kept one.
check("and it no longer claims a keyless wallet where the key was never checked",
      "keeps no derivation key can never gain an" in code(manage), False)
check("the account rename says why it asks",
      'objectName: "renameAccountNeedsPassword"' in code(rename), True)

print("0n) a wallet that holds nothing can be removed, and the confirmation says what is lost")
# forget_derivation removes the KEY and answers NotFound when there is none, so a wallet with
# a record, no key and no accounts had nothing that would remove it: the row was permanent.
check("removal is its own call", "removeWallet(QString group)" in rep, True)
check("and it reaches remove_group, not forget_derivation",
      "keystore_module.remove_group(" in backend, True)
check("offered from the wallet's own sheet", 'objectName: "removeWalletStart"' in code(manage), True)
check("only where the view can SHOW the wallet holds nothing", "function walletRemovable" in view, True)
guard = block(code(view), "function walletRemovable", 7)
for fact in ("countKnown === true", "addresses.length === 0", "root.keyDirectoryKnown",
             "!root.keptKeyOf(n)"):
    check("  with " + fact + " in hand", fact in guard, True)
# Already gone is not a refusal to report: the row this was pressed on is simply stale.
check("a wallet that is already gone refreshes instead of erroring",
      "no such group" in backend, True)
# The confirmation IS the safety property here; nothing behind it checks the user meant it.
check("it states what goes", 'objectName: "removeWalletLost"' in code(view), True)
check("that nothing signable is affected, and why no password is asked for",
      'objectName: "removeWalletNothingSignable"' in code(view), True)
check("and that re-importing the phrase does not bring the row back",
      'objectName: "removeWalletNotUndo"' in code(view), True)
check("with an intent gesture in front of it", 'objectName: "removeWalletAck"' in code(view), True)
# The dead end it replaces: true about the KEY, and useless to someone who wants the row gone.
check("the dead-end sentence is gone", "There is nothing stored here to remove" in ALL, False)
check("and what stands in the way is named where it stood",
      "removeBlockedLine" in code(manage), True)

print("0o) a name left standing over nothing is a row, so it can be removed")
# The keystore removes a name whose record and key have both gone. The tree was built from
# records and key ids alone, so no row was drawn and there was nothing to press.
check("its frame is decided with the wallet read in hand",
      "Tree.nameFrameIdsOf(groups, walletNames, keyFrames, groupsKnown)" in view, True)
check("and it reaches the tree", "Tree.treeOf(accounts, provenance, groups, derivationKeys, "
      "reads, walletNames, addAgain)" in view, True)
check("the row says what is under it, which is nothing but the name",
      'n.kind === "nameOnly"' in code(view) and "Only a name is stored under this wallet"
      in code(view), True)
check("it is badged rather than passing as a wallet", "nameOnlyBadge_" in code(view), True)
check("its sheet is reachable", 'modelData.kind === "nameOnly"'
      in block(code(view), "manageVisible:", 2), True)
check("and removal is offered on it", 'n.kind === "nameOnly"'
      in block(code(view), "function walletRemovable", 7), True)
check("the sheet does not offer to manage a wallet that is not there",
      "!sheetRoot.nameOnly" in block(code(manage), 'objectName: "walletNothingToManage"', 8), True)
check("it says what is left instead", 'objectName: "nameOnlyLeftover"' in code(manage), True)

print("0p) an older build's wallet says what it needs, and offers it")
# Added before wallets could be locked, it was offered to apps whose sends ended at "unlock it in
# the Signer app", where it isn't. The keystore names it now; this screen is where it is fixed.
again = text("AddAgainSheet.qml")
check("the keystore's list reaches the view", 'j(backend.addAgainJson, "[]")' in view, True)
treesrc = speech((QML / "tree.js").read_text())
check("the wallet's card says why it can't sign, and that it is stored unencrypted",
      "It can't sign until you add its recovery phrase again" in treesrc
      and "stored unencrypted on this computer" in treesrc, True)
check("the phrase is offered on that strip", 'id: "addphrase"' in treesrc
      and 'if (id === "addphrase") root.openAddAgain(bundle)' in code(view), True)
check("an older key is offered its own button", '"Add to the Signer app…"' in view, True)
check("the sheet sends one call, and clears what was typed",
      "backend.restoreUnlockRoot(JSON.stringify(p))" in again and "clearSecrets()" in again, True)
check("the wallet's name is in the body, as plain text",
      re.search(r'objectName: "addAgainName"[^}]*textFormat: Text.PlainText', again, re.S) is not None, True)

print("0q) signing without the password is set aside: not offered, and nothing left to grant it")
# "Unlock" now means a wallet's data, in the Signer app; this app named its signing sessions the same.
access = text("AccessSheet.qml")
rep = srctext("evm_keystore_ui.rep")
check("its sheet and terms are gone", [n for n in ("UnlockSheet.qml", "UnlockTerms.qml") if (QML / n).exists()], [])
check("the view no longer takes the Signer's request for one", "keystore.accounts.unlock" in code(view), False)
check("...nor says it does", "keystore.accounts.unlock" in (SRC.parent / "metadata.json").read_text(), False)
check("the backend can't grant or end one", [n for n in ("unlockAccount", "lockAccount", "unlockedJson") if n in rep], [])
check("an app's request for one can only be rejected",
      "visible: sheetRoot.isOpen" in block(code(access), 'objectName: "accessApproveButton"', 2), True)
check("...and says why", 'objectName: "accessNoPasswordless"' in code(access), True)
check("an open approves the open alone", "approveAccess(QString handle, QString bundleId, QString group, "
      "QString password)" in rep, True)
check("a kept phrase opens with its password, rather than unlocking",
      [n for n in ("AccountFlowSheet.qml", "SeedWalletSheet.qml") if '"Unlock' in speech(code(text(n)))], [])

print("0r) an earlier version's keystore is offered, and what stays is not offered again")
# This build reads keystore/v2 only; what an earlier one left beside it is listed nowhere else.
rep = srctext("evm_keystore_ui.rep")
check("the keystore's report reaches the view", 'j(backend.olderKeystoreJson, "{}")' in view
      and "PROP(QString olderKeystoreJson" in rep, True)
check("offered only while a move would bring something",
      "Tree.olderHolds(root.olderKeystore)" in block(code(view), 'objectName: "olderKeystore"', 4), True)
check("one button moves it, for the custodian",
      "root.backend.moveOlderKeystore()" in code(view) and "SLOT(bool moveOlderKeystore())" in rep
      and "root.custodian" in block(code(view), 'objectName: "moveOlderKeystore"', 3), True)
check("what stays there is named, as plain text",
      re.search(r'objectName: "olderKeystoreLeft"[^}]*textFormat: Text.PlainText', view, re.S) is not None, True)
# Possible key material is a report: the keystore refuses nothing on it any more.
check("the key directory notice no longer claims creating is refused",
      "creating an account is refused" in view, False)

print("0s) a wallet is the shared card, and each account's actions sit on its row")
# The Signer, Keycard and Keys apps draw a wallet alike: its name and Wallet ID (the master
# fingerprint), one row per account with its path and address, and each app's own actions.
check("a recovery phrase's files are one WalletCard", "Accounts.WalletCard" in code(view), True)
check("its rows, strips and ID are decided in tree.js",
      all(f in code(view) for f in ("Tree.cardEntries(", "Tree.cardStrips(", "Tree.cardFingerprint(")), True)
check("Rename… and Remove… on every row, Export… or Descriptor… beside them",
      all(f in code(view) for f in ('id: "rename", label: "Rename…"', 'id: "remove", label: "Remove…"',
                                    'id: "export", label: "Export keystore file…"', 'id: "descriptor", label: "Descriptor…"')), True)
check("and the per-account Manage sheet is gone", "manageSheet" in code(view), False)
check("Change password… is the wallet's, not an account's",
      'id: "password", label: "Change password…"' in code(view)
      and "changeWalletPassword(QString seed, QString passwordsJson, QString newPassword)" in rep, True)
check("Add accounts…, Rename…, Change password… and Remove wallet… sit together beside the wallet's name",
      "actions: root.walletActions(seedBranch.bundle)" in code(view)
      and "leftActions:" not in block(code(view), "Accounts.WalletCard {", 40)
      and "rightActions:" not in block(code(view), "Accounts.WalletCard {", 40), True)
check("each password the keystore left is asked once, then the call again",
      "sheetRoot.tried.concat(" in code(text("WalletPasswordSheet.qml")), True)
check("Add accounts takes the wallet's password, checked before anything is written",
      "if (joining) p.wallet = walletSeed" in code(text("AccountFlowSheet.qml"))
      and "keystore_module.opens_wallet(" in backend, True)
check("an app's request that reuses a kept phrase joins that phrase's wallet too",
      "sheetRoot.walletSeed = sheetRoot.seedOfKept(sheetRoot.keptId)" in code(text("AccountFlowSheet.qml"))
      and "fileGroups: root.groups" in code(view), True)
check("an EVM account named while being added gets its address's label, which the card shows",
      "keystore_module.set_label(" in block(backend, "QString EvmKeystoreUiBackend::saveAccounts(", 96)
      and 'request["groupLabel"]' not in block(backend, "QString EvmKeystoreUiBackend::saveAccounts(", 96), True)
check("a Bitcoin account can be removed", "deleteBitcoinAccount(QString group, QString password)" in rep
      and "keystore_module.delete_bitcoin_account(" in backend, True)
check("an EVM file goes with its last account", "keystore_module.remove_group(params(p));"
      in block(backend, "bool EvmKeystoreUiBackend::deleteAccount(", 30), True)
check("a whole wallet is removed by its seed, with its password",
      "removeSeedWallet(QString seed, QString password)" in rep
      and "keystore_module.remove_wallet(" in block(backend, "bool EvmKeystoreUiBackend::removeSeedWallet(", 16), True)
check("offered on every wallet card, behind an intent gesture",
      'id: "removewallet", label: "Remove wallet…"' in code(view)
      and 'objectName: "removeSeedWalletAck"' in code(view)
      and "removeSeedAck.checked" in block(code(view), 'objectName: "removeSeedWalletConfirm"', 4), True)
check("an empty wallet keeps its card until removed",
      "Tree.emptyBundles(emptyWallets)" in code(view) and '"emptyWallets"' in backend, True)
check("its kept phrase adds its accounts again without the words",
      'accountFlow.mode = accountFlow.keptId ? "extend" : "import"' in block(code(view), 'if (id === "add" && bundle.empty) {', 5), True)
check("removing it names the saved phrase only when there is one, and counts in words",
      'readonly property string withWhat: kept ?' in code(view) and '" account goes" : " accounts go"' in code(view), True)
check("an older file's derivation key is a strip, confirmed before it goes",
      'id: "forgetkey"' in treesrc and 'objectName: "forgetKeyConfirm"' in code(view), True)
check("the file's own name is no longer offered on a wallet's file",
      "walletSheet.seedLinked = false" in code(view), True)

print("0t) one backend error, one place: a sheet shows its own, the page only its own")
# lastError is ONE property for every action and stays set until the next success, so a
# binding to it anywhere but the page line shows another action's error, or a stale one.
for f in sorted(QML.glob("*.qml")):
    if f.name in ("KeystoreView.qml", "SheetError.qml"):
        continue
    src = code(f.read_text())
    check(f"{f.name} never renders the live lastError",
          re.search(r"text:[^\n]*lastError", src) is None, True)
    check(f"{f.name}: every logos.watch has an error callback, so a lost call frees the sheet",
          all(c.count("function") >= 2 for c in re.findall(r"logos\.watch\((?:[^()]|\([^()]*(?:\([^()]*\)[^()]*)*\))*\)", src)
              if "rejectAccess" not in c), True)
sheeterr = code(text("SheetError.qml"))
check("a sheet's error is read when its call answers, never bound", "function take(backend, fallback)" in sheeterr
      and "text: line.error" in sheeterr, True)
check("...in words: a leading machine code is dropped",
      "/^[A-Z][A-Za-z]+:\\s*/" in (QML / "errors.js").read_text(), True)
check("the page line shows only the page's error", 'text: root.pageError' in code(view), True)
check("...never while a sheet is up, nor one already on screen",
      "!ready || sheetUp || root.backend.lastError === errorSeen" in code(view), True)
popups = sorted(set(re.findall(r"^    \w*(?:Sheet|Dialog) \{\s*id: (\w+)", code(view), re.M)))
listed = code(view).split("readonly property var sheets:")[1].split("]")[0]
check(f"...and every popup ({len(popups)}) counts as a sheet",
      len(popups) >= 18 and [p for p in popups if p not in listed], [])

print("0g) tree.js decides nothing about appearance, so the table asserts claims not colours")
check("no Theme in tree.js", "Theme" in code((QML / "tree.js").read_text()), False)
check("the view imports it", 'import "tree.js" as Tree' in view, True)

print("0h) the rules themselves — doctests/tree_table.mjs")
try:
    r = subprocess.run(["node", str(Path(__file__).resolve().parent / "tree_table.mjs")],
                       capture_output=True, text=True, timeout=120)
    print("\n".join("    " + l for l in r.stdout.strip().splitlines()[-3:]))
    check("the tree table passes", r.returncode, 0)
except FileNotFoundError:
    print("  SKIP  node not found — run `node doctests/tree_table.mjs` where it is")

print("0u) intents go through the backend and intents_module: the view makes no intent calls")
qml_path = [f"{f.relative_to(SRC.parent)}:{n}"
            for f in sorted([*QML.rglob("*.qml"), *QML.rglob("*.js")])
            for n, line in enumerate(f.read_text().splitlines(), 1)
            if re.search(r"logos\.(request|respond)\s*\(|onIntentRequested", line)]
check("no logos.request(, logos.respond( or onIntentRequested in src/qml", qml_path, [])

if "--grep-only" in sys.argv:
    print("\n" + (f"{len(FAIL)} FAILED: {FAIL}" if FAIL else "all passed"))
    sys.exit(1 if FAIL else 0)


# ── 1 and up: a live app on 3768 ───────────────────────────────────────────────────
sys.path.insert(0, str(Path(__file__).resolve().parent))
from inspector import call

def oid(n):
    m = (call("findByProperty", {"property": "objectName", "value": n}).get("matches") or [])
    return m[0]["id"] if m else None

def props(n):
    i = oid(n)
    if i is None:
        return {}
    raw = call("getProperties", {"objectId": i}).get("properties") or {}
    return {d["name"]: d.get("value") for d in raw} if isinstance(raw, list) else raw

def ev(expr):
    """Evaluate in the VIEW's own scope, so its properties and pure functions are in scope.

    `callMethod` answers `{"invoked": name}` and throws the return value away, so the tree the
    view actually built is unreachable any other way."""
    return call("evaluate", {"objectId": oid("keystoreRoot"), "expression": expr}).get("result")

def js(expr):
    try:
        return json.loads(ev(expr))
    except Exception:
        return None

def click(name):
    i = oid(name)
    if i is not None:
        call("callMethod", {"objectId": i, "method": "clicked", "args": []})
    time.sleep(0.4)
    return i

print("\n1) the view is up and reports which role it holds")
check("root", oid("keystoreRoot") is not None, True)
check("custodian badge", props("custodianBadge").get("text") in ("CUSTODIAN", "READ ONLY"), True)

print("2) every account hangs off a node — the tree the view actually built")
tree = js("JSON.stringify(nodes.map(function(n){return {kind:n.kind,id:n.id,"
          "n:n.addresses.length,prefix:n.prefix}}))") or []
print(f"    nodes: {tree}")
check("at least one node", len(tree) > 0, True)
check("accounts are covered",
      sum(n["n"] for n in tree), js("accounts.length") if js("accounts.length") is not None
      else sum(n["n"] for n in tree))
check("no node kind outside the taxonomy",
      [n["kind"] for n in tree
       if n["kind"] not in ("wallet", "stranded", "unreadKey", "imported", "random",
                            "orphan", "unrecorded", "flat")], [])

print("3) each wallet is a card, told apart by its name, never by an id or an address")
cards = js("JSON.stringify(seedNodes.map(function(b,i){return {i:i,seed:b.seed}}).filter(function(c){return c.seed}))") or []
titles = [props(f"wallet{c['i']}_Title").get("text") for c in cards]
print(f"    wallet titles: {titles}")
check("no two wallets share a title", len(set(titles)), len(titles))
check("no title is a bare hex id", [t for t in titles if re.fullmatch(r"Wallet [0-9a-f]{8}", str(t))], [])
check("nor an address", [t for t in titles if "…" in str(t) or "0x" in str(t)], [])
check("and none is empty", [t for t in titles if not str(t).strip()], [])
check("a Wallet ID is the master fingerprint, where one is shown",
      [c["i"] for c in cards if props(f"wallet{c['i']}_WalletId").get("visible")
       and not re.fullmatch(r"[0-9a-f]{8}", str(props(f"wallet{c['i']}_WalletId").get("text")))], [])

print("4) every row states its whole path, and its address is the one copied")
for c in cards:
    k = 0
    while oid(f"wallet{c['i']}_Account_{k}") is not None:
        row = f"wallet{c['i']}_Account_{k}"
        path = props(row + "_Path").get("text") or ""
        check(f"{row} path", bool(re.fullmatch(r"m/44'/60'/\d+'/\d+/\d+|m/8[46]'/[01]'/\d+'", path)), True)
        copy = props(row + "_Copy")
        if copy.get("visible"):
            check(f"{row} copies the whole address", len(str(copy.get("value"))) > 20, True)
        k += 1

print("5) Add accounts sits on the wallet it adds to")
check("no global add button", oid("addAccountButton") is None, True)
if cards:
    c = cards[0]["i"]
    # The card's own full-width button (WalletCard's `primaryAdd`). A missing one is a failure,
    # not a skip: this section is the only one that says where Add accounts lives.
    add = props(f"wallet{c}_Action_add")
    check("the card has its Add accounts button", bool(add.get("visible")), True)
    if add.get("visible"):
        click(f"wallet{c}_Action_add")
        check("the account wizard opened", props("accountFlowSheet").get("opened"), True)
        click("flowCancel")

print("7) creating a key from randomness is not reachable from this screen")
check("no toolbar action", oid("unrelatedKeyButton") is None, True)
check("and no sheet behind it", oid("unrelatedAccountSheet") is None, True)

print("8) a refused read is named, and no frame claims a count it did not read")
refused = js("JSON.stringify(refusedReads)") or []
print(f"    refused: {refused}")
check("the notice is shown exactly when something was refused",
      bool(props("refusedReadsNotice").get("visible")), len(refused) > 0)
unknown = js("JSON.stringify(nodes.filter(function(n){return n.countKnown===false})"
             ".map(function(n){return n.id}))") or []
check("a frame whose count was not read says so, and says nothing else",
      [i for i in unknown if (props(f"nodeEmpty_{i}").get("text") or "")
       or not (props(f"nodeUnread_{i}").get("text") or "")], [])

print("10) removing a wallet is offered only where the view can show it holds nothing")
offered = js("JSON.stringify(nodes.filter(function(n){return walletRemovable(n)})"
             ".map(function(n){return [n.id, n.addresses.length, n.countKnown]}))") or []
print(f"    removable: {offered}")
check("nothing holding accounts is offered removal", [o for o in offered if o[1] > 0], [])
check("nor anything whose account list was not read", [o for o in offered if o[2] is not True], [])
check("nor anything with a key still on disk",
      js("JSON.stringify(nodes.filter(function(n){return walletRemovable(n)"
         "&& hasKeyOnDisk(n.group)}).length)"), 0)

print("\n" + (f"{len(FAIL)} FAILED: {FAIL}" if FAIL else "all passed"))
sys.exit(1 if FAIL else 0)
