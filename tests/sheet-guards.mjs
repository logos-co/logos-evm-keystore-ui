// Every dialog that makes a call from its button keeps it to itself until the call answers: the
// button takes no second click (a double click added two accounts), and Cancel, Close, Escape, a
// press outside and a phone's drag down are off, so the answer lands on the sheet that asked it
// (an export's vault or a kept phrase's words landed in a closed sheet). Each is asked about
// something that isn't there, so the call is refused and nothing changes. Runs after the other
// files. Run with `nix run .#ui-tests`.
import { resolve } from "node:path";

const root = process.env.LOGOS_QT_MCP || new URL("../result-mcp", import.meta.url).pathname;
const { test, run } = await import(resolve(root, "test-framework/framework.mjs"));

async function evalOn(app, objectName, expression) {
  const match = ((await app.findByProperty("objectName", objectName)).matches ?? [])[0];
  if (!match) throw new Error(`no ${objectName}`);
  const res = await app.inspector.send("evaluate", { objectId: match.id, expression });
  if (res.error) throw new Error(res.error);
  return res.result;
}
// In the view's context, where its ids resolve.
const view = (app, expression) => evalOn(app, "keystoreRoot", expression);
async function until(app, expression, description, timeout = 20000) {
  await app.waitFor(async () => {
    if (await view(app, expression) !== true) throw new Error("not yet");
  }, { timeout, interval: 250, description });
}

const NONE = JSON.stringify("sheet-guards-none");
const ZERO = JSON.stringify("0x0000000000000000000000000000000000000000");
// `before` runs before the dialog opens, `after` once it is open (its onOpened clears fields).
const DIALOGS = [
  { sheet: "addSheet", before: `addSheet.group = ({ id: ${NONE}, derivable: true })`, confirm: "deriveNextConfirm", cancel: "addAccountClose" },
  { sheet: "exportAccountSheet", before: `exportAccountSheet.address = ${ZERO}`, confirm: "exportConfirm", cancel: "exportClose" },
  { sheet: "keptPhraseSheet", before: `keptPhraseSheet.kept = ({ id: ${NONE}, groups: [], staged: [] })`, confirm: "phraseShowButton", cancel: "phraseCloseButton" },
  { sheet: "walletSheet", before: `walletSheet.group = ({ id: ${NONE} })`, confirm: "forgetDerivationConfirm", cancel: "manageWalletClose" },
  { sheet: "bitcoinWalletSheet", before: `bitcoinWalletSheet.group = ({ id: ${NONE} })`, confirm: "btcShowDescriptor", cancel: "btcWalletClose" },
  { sheet: "accountPasswordSheet", before: `accountPasswordSheet.address = ${ZERO}`, confirm: "changePasswordConfirm", cancel: "accountPasswordCancel" },
  { sheet: "addAgainSheet", before: `addAgainSheet.account = ${ZERO}`, confirm: "addAgainConfirm", cancel: "addAgainCancel" },
  { sheet: "removeAccountSheet", before: `removeAccountSheet.entry = ({ address: ${ZERO}, family: "evm" })`, confirm: "removeAccountConfirm", cancel: "removeAccountCancel" },
  { sheet: "renameAccountSheet", before: `renameAccountSheet.entry = ({ address: ${ZERO}, family: "evm", label: "" })`, confirm: "saveAccountName", cancel: "renameAccountCancel" },
  { sheet: "walletNameSheet", before: `walletNameSheet.bundle = ({ nodes: [{ id: ${NONE}, group: { id: ${NONE} } }] })`, confirm: "seedWalletNameConfirm", cancel: "seedWalletNameClose" },
  { sheet: "walletPasswordSheet", before: `walletPasswordSheet.seed = ${NONE}`, confirm: "walletPasswordConfirm", cancel: "walletPasswordClose" },
  { sheet: "removeSeedWalletDialog", before: `removeSeedWalletDialog.seed = ${NONE}`, confirm: "removeSeedWalletConfirm", cancel: "removeSeedWalletCancel" },
  { sheet: "removeWalletDialog", before: `removeWalletDialog.group = ({ id: ${NONE} })`, confirm: "removeWalletConfirm", cancel: "removeWalletCancel" },
  { sheet: "keySheet", after: `keyField.text = "00"; keyPw.text = "x"`, confirm: "importKeyConfirm", cancel: "importKeyCancel" },
  { sheet: "vaultSheet", after: `pasteJson.checked = true; vaultField.text = "{}"`, confirm: "importVaultConfirm", cancel: "importVaultCancel" },
  { sheet: "forgetKeyDialog", before: `forgetKeyDialog.group = ({ id: ${NONE} })`, confirm: "forgetKeyConfirm", cancel: "forgetKeyCancel" },
];

test("sheet guards: the keystore is up", async (app) => {
  await until(app, "root.ready && root.custodian", "the keystore, as its custodian", 60000);
  await view(app, `root.sheets.forEach(function (s) { if (s && s.visible) s.close() }); true`);
});

for (const d of DIALOGS) {
  test(`sheet guards: ${d.sheet} keeps itself until its call answers`, async (app) => {
    if (d.before) await view(app, `${d.before}; true`);
    await view(app, `${d.sheet}.open(); true`);
    await until(app, `${d.sheet}.opened`, `${d.sheet} open`);
    if (d.after) await view(app, `${d.after}; true`);
    // The button's click and what the sheet offers right after it, in one go: before any answer.
    const during = JSON.parse(await view(app, `(function () {
      function find(o, n) {
        if (!o) return null
        if (o.objectName === n) return o
        var k = o.children || []
        for (var j = 0; j < k.length; ++j) { var f = find(k[j], n); if (f) return f }
        return null
      }
      var s = ${d.sheet}
      var confirm = find(s.contentItem, "${d.confirm}"), cancel = find(s.contentItem, "${d.cancel}")
      if (!confirm || !cancel) return JSON.stringify({ missing: !confirm ? "${d.confirm}" : "${d.cancel}" })
      confirm.clicked()
      return JSON.stringify({ again: confirm.enabled, cancel: cancel.enabled, closes: s.closePolicy !== Popup.NoAutoClose })
    })()`));
    if (during.missing) throw new Error(`no ${during.missing} in ${d.sheet}`);
    const open = Object.entries(during).filter(([, v]) => v).map(([k]) => k);
    if (open.length) throw new Error(`while its call ran, ${d.sheet} still offered: ${open.join(", ")}`);
    await until(app, `!${d.sheet}.working`, `${d.sheet}'s call to answer`, 30000);
    await view(app, `${d.sheet}.close(); true`);
    await until(app, `!${d.sheet}.visible`, `${d.sheet} closed`);
  });
}

run();
