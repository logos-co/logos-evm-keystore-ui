// At a phone's width the keystore is one column that scrolls down, and nothing on it or on any
// of its sheets reaches past the view's right edge; widened again, it is the 560 column. Every
// test file shares one window size, so this narrows the view itself. Run with `nix run .#ui-tests`.
import { resolve } from "node:path";

const root = process.env.LOGOS_QT_MCP || new URL("../result-mcp", import.meta.url).pathname;
const { test, run } = await import(resolve(root, "test-framework/framework.mjs"));

// The imported key's address: the one bundle no recovery phrase holds.
const LOOSE = "root.seedNodes.filter(function (b) { return !b.seed })[0].nodes[0].addresses[0]";

// A phone's width, less nothing: the view is the app's whole area.
const PHONE = 360;
const PHRASE = "test test test test test test test test test test test junk";

// Evaluated in the context of the object, so the ids of its file resolve.
async function evalOn(app, objectName, expression) {
  const match = ((await app.findByProperty("objectName", objectName)).matches ?? [])[0];
  if (!match) throw new Error(`no ${objectName}`);
  const res = await app.inspector.send("evaluate", { objectId: match.id, expression });
  if (res.error) throw new Error(res.error);
  return res.result;
}
const view = (app, expression) => evalOn(app, "keystoreRoot", expression);

async function until(app, expression, description, timeout = 30000) {
  await app.waitFor(async () => {
    if (await view(app, expression) !== true) throw new Error(await view(app, "root.backend.lastError"));
  }, { timeout, interval: 250, description });
}

// The outermost visible items whose right edge passes the view's, on the page and on every
// sheet that is open (a sheet is a popup, outside the view's own children).
const PAST_THE_EDGE = `(function () {
  var out = [];
  function walk(it, parentRight) {
    if (!it || !it.visible || it.width <= 0) return;
    var right = it.mapToItem(root, 0, 0).x + it.width;
    if (right > root.width + 1 && parentRight <= root.width + 1) {
      out.push((it.objectName || String(it).replace(/\\(0x.*$/, "")) + " to " + Math.round(right));
      return;
    }
    for (var i = 0; i < it.children.length; i++) walk(it.children[i], right);
  }
  walk(root, 0);
  root.sheets.forEach(function (s) { if (s && s.visible && s.contentItem) walk(s.contentItem.parent, 0) });
  return JSON.stringify(out);
})()`;

async function nothingPastTheEdge(app, what) {
  await app.waitFor(async () => {
    const past = JSON.parse(await view(app, PAST_THE_EDGE));
    if (past.length) throw new Error(past.join(", "));
  }, { timeout: 5000, interval: 250, description: `${what} inside the view` });
}

test("narrow width: the keystore opens", async (app) => {
  await until(app, "root.ready", "the view and its backend", 60000);
});

test("narrow width: a wallet with a kept phrase, a Bitcoin wallet and a loose key", async (app) => {
  // The backend is the keystore's custodian with nothing configured.
  await until(app, "root.custodian", "the backend as the custodian");

  await view(app, `root.backend.importMnemonic(${JSON.stringify(PHRASE)}, "", "wallet-test", "wallet-test", true,
                                               "Ethereum test", "phrase-test")`);
  await until(app, "root.groups.length === 1", "the Ethereum wallet");
  await view(app, `root.backend.importBitcoin("abandon abandon abandon abandon abandon abandon abandon abandon abandon abandon abandon about",
                                              "", "bitcoin", "test", "btc-test", "Bitcoin test", "")`);
  await until(app, "root.groups.length === 2", "the Bitcoin wallet");
  await view(app, `root.backend.importPrivateKey("4c0883a69102937d6231471b5dbb6204fe5129617082792ae468d01a3f362318", "key-test")`);
  await until(app, "root.accounts.length >= 2", "the loose key");
});

test("narrow width: at a phone's width the page fits", async (app) => {
  // The view fills the app's area: let go of that first.
  await view(app, `root.anchors.fill = undefined; root.width = ${PHONE}`);
  await nothingPastTheEdge(app, "the page");
});

test("narrow width: a loose account's four actions fold into ⋯, all four in its menu", async (app) => {
  // The imported key: the one bundle no recovery phrase holds.
  const address = await view(app, LOOSE);
  // From an item in the account's row, where the row's ids resolve.
  const state = await evalOn(app, `account_${address}`,
    "JSON.stringify({ folded: rowButtons.folded, more: rowButtons.moreButtonItem.visible, items: rowButtons.menu.count })");
  const s = JSON.parse(state);
  if (!s.folded || !s.more || s.items !== 4) throw new Error(state);
});

// The page's own functions open each one as its buttons do.
const W = "root.seedNodes.filter(function (b) { return b.seed && b.nodes.length && !b.nodes[0].group.family })[0]";
const B = "root.seedNodes.filter(function (b) { return b.seed && b.nodes.length && b.nodes[0].group.family })[0]";
const SHEETS = {
  "create": `accountFlow.mode = "create"; accountFlow.open()`,
  "import": `accountFlow.mode = "import"; accountFlow.open()`,
  "add accounts": `root.walletAction(${W}, 0, "add")`,
  "import a key": "keySheet.open()",
  "import a keystore file": "vaultSheet.open()",
  "rename the wallet": `root.walletAction(${W}, 0, "rename")`,
  "the wallet's password": `root.walletAction(${W}, 0, "password")`,
  "remove the wallet": `root.walletAction(${W}, 0, "removewallet")`,
  "the kept phrase": `root.stripAction(${W}, null, "phrase")`,
  "rename an account": `root.accountAction("rename", root.cardAccounts(${W})[0])`,
  "remove an account": `root.accountAction("remove", root.cardAccounts(${W})[0])`,
  "export an account": `root.accountAction("export", root.cardAccounts(${W})[0])`,
  "a Bitcoin descriptor": `root.accountAction("descriptor", root.cardAccounts(${B})[0])`,
  "add one account": "addSheet.group = root.groups[0]; addSheet.open()",
  "a loose key's password": `accountPasswordSheet.address = ${LOOSE}; accountPasswordSheet.open()`,
  "forget a key": "forgetKeyDialog.group = root.groups[0]; forgetKeyDialog.open()",
  "remove a file": "removeWalletDialog.group = root.groups[0]; removeWalletDialog.open()",
  "add again": `addAgainSheet.group = root.groups[0].id; addAgainSheet.walletName = "Ethereum test"; addAgainSheet.open()`,
  "an app's request": `accessSheet.shown = ({ handle: "sma_x", requester: "bitcoin_wallet_ui", kind: "open", bundle_id: "b1",
                         lines: ["Open a Bitcoin wallet for bitcoin_wallet_ui"], asked: { family: "bitcoin", network: "regtest" } });
                       accessSheet.open()`,
};

test("narrow width: every sheet fits a phone", async (app) => {
  for (const [what, open] of Object.entries(SHEETS)) {
    await view(app, `(function () { ${open} })()`);
    // Measured open: a sheet that didn't open has nothing past the edge either.
    await app.waitFor(async () => {
      if (await view(app, "root.sheets.some(function (s) { return s && s.opened })") !== true) throw new Error("not open");
    }, { timeout: 5000, interval: 100, description: `${what} open` });
    await nothingPastTheEdge(app, what);
    await view(app, "root.sheets.forEach(function (s) { if (s && s.visible) s.close() })");
    await app.waitFor(async () => {
      if (await view(app, "root.sheetUp") !== false) throw new Error("a sheet is still up");
    }, { timeout: 5000, interval: 250, description: `${what} closed` });
  }
});

// The Import and Create flows, step by step, from an item inside AccountFlowSheet.qml, where its
// ids resolve (the sheet's own root sees the view's).
const flow = (app, expression) => evalOn(app, "flowCancel", expression);

// Opened, and reset by its onOpened, before anything is typed into it.
async function openFlow(app, mode) {
  await view(app, `accountFlow.mode = "${mode}"; accountFlow.open()`);
  await app.waitFor(async () => {
    if (await view(app, "accountFlow.opened") !== true) throw new Error("not yet");
  }, { timeout: 5000, interval: 100, description: `the ${mode} sheet open` });
}
async function closeFlow(app) {
  await view(app, "accountFlow.close()");
  await app.waitFor(async () => {
    if (await view(app, "accountFlow.visible") !== false) throw new Error("still up");
  }, { timeout: 5000, interval: 100, description: "the sheet closed" });
}

test("narrow width: importing a phrase fits a phone, step by step", async (app) => {
  await openFlow(app, "import");
  await nothingPastTheEdge(app, "the phrase step");
  await flow(app, `words.words = ${JSON.stringify(PHRASE)}.split(" "); words.publish(); hasPassphrase.checked = true; sheetRoot.preview()`);
  await app.waitFor(async () => {
    if (await flow(app, "sheetRoot.step === 1 && sheetRoot.rows.length > 0") !== true) throw new Error(await flow(app, "sheetRoot.notice"));
  }, { timeout: 20000, interval: 250, description: "the accounts to pick from" });
  await nothingPastTheEdge(app, "the Ethereum accounts");
  await flow(app, "coin.currentIndex = 1; coin.activated(1); advanced.checked = true");
  await app.waitFor(async () => {
    if (await flow(app, "!sheetRoot.working && sheetRoot.rows.length > 0") !== true) throw new Error("not yet");
  }, { timeout: 20000, interval: 250, description: "the Bitcoin accounts" });
  await flow(app, "sheetRoot.toggle(sheetRoot.rows[0], true); sheetRoot.toggle(sheetRoot.rows[1], true)");
  await nothingPastTheEdge(app, "the Bitcoin accounts, two picked");
  await flow(app, "sheetRoot.step = 2");
  await nothingPastTheEdge(app, "the names step");
  await flow(app, "sheetRoot.step = 3");
  await nothingPastTheEdge(app, "the password step");
  await closeFlow(app);
});

test("narrow width: creating a phrase fits a phone, step by step", async (app) => {
  await openFlow(app, "create");
  await app.waitFor(async () => {
    if (await flow(app, "sheetRoot.generated.length > 0") !== true) throw new Error("not yet");
  }, { timeout: 20000, interval: 250, description: "a phrase" });
  await nothingPastTheEdge(app, "the warning before the words");
  await flow(app, "sheetRoot.revealed = true");
  await nothingPastTheEdge(app, "the words");
  await flow(app, "sheetRoot.showGenerated = false; sheetRoot.pickConfirm()");
  await nothingPastTheEdge(app, "the words to confirm");
  await closeFlow(app);
});

// A key nobody can open is deleted on a checkbox and a button. At a phone's width the two stack, and
// a tap beside the checkbox's label must not tick a permanent delete.
const STRANDED = (show) => `(function () {
  var found = null;
  function walk(it) {
    if (!it || found) return;
    if (String(it.objectName).indexOf("strandedConfirm_") === 0) found = it;
    for (var i = 0; i < it.children.length; i++) walk(it.children[i]);
  }
  walk(root);
  var node = found;
  while (node && node.deleteKeyVisible === undefined) node = node.parent;
  node.deleteKeyVisible = ${show};
  return found.objectName;
})()`;

test("narrow width: at a phone's width a tap beside the stranded key's checkbox is no tap on it", async (app) => {
  // Shown for a key frame only; the first wallet's node stands in for one.
  const name = await view(app, STRANDED(true));
  try {
    let got;
    await app.waitFor(async () => {
      got = JSON.parse(await view(app, TAP_PAST("strandedConfirm_")));
      if (got.seen === 0) throw new Error("no strandedConfirm_ shown");
    }, { timeout: 5000, interval: 250, description: "the stranded key's row up" });
    // The row stacked: the checkbox has a line of its own, wider than its label.
    const line = JSON.parse(await evalOn(app, name, "JSON.stringify({ line: parent.width, label: Math.ceil(implicitWidth) })"));
    if (line.line <= line.label + 2) throw new Error(`not stacked: ${JSON.stringify(line)}`);
    if (got.hits.length) throw new Error(`a tap past the label reaches ${got.hits.join(", ")}`);
  } finally {
    await view(app, STRANDED(false));
  }
});

test("narrow width: widened again, the page is the 560 column", async (app) => {
  await view(app, "root.width = 1100");
  if (await view(app, "root.width") !== 1100) throw new Error("not widened");
  await nothingPastTheEdge(app, "the page");
});

// The visible controls whose objectName starts with `prefix`, on the page and on every open sheet,
// and those a tap at the far end of their line, past their label, would reach.
const TAP_PAST = (prefix) => `(function () {
  var hits = [], seen = 0;
  function check(c) {
    var end = c.parent.width - 2;
    seen++;
    if (end > c.x + Math.ceil(c.implicitWidth) + 2 && c.contains(c.mapFromItem(c.parent, end, c.y + c.height / 2)))
      hits.push(c.objectName);
  }
  function walk(it) {
    if (!it || !it.visible) return;
    if (String(it.objectName).indexOf(${JSON.stringify(prefix)}) === 0) check(it);
    for (var i = 0; i < it.children.length; i++) walk(it.children[i]);
  }
  walk(root);
  root.sheets.forEach(function (s) { if (s && s.visible && s.contentItem) walk(s.contentItem.parent) });
  return JSON.stringify({ seen: seen, hits: hits });
})()`;

const CHOICES = [
  ["the wallet's removal", `root.walletAction(${W}, 0, "removewallet")`, "removeSeedWalletAck"],
  ["an account's removal", `root.accountAction("remove", root.cardAccounts(${W})[0])`, "removeAccountAck"],
  ["a key forgotten", "forgetKeyDialog.group = root.groups[0]; forgetKeyDialog.open()", "forgetKeyAck"],
  ["a file's removal", "removeWalletDialog.group = root.groups[0]; removeWalletDialog.open()", "removeWalletAck"],
];

test("narrow width: on a desktop a choice ends where its label does: a tap past it is no tap on it", async (app) => {
  for (const [what, open, prefix] of CHOICES) {
    await view(app, `(function () { ${open} })()`);
    let got;
    await app.waitFor(async () => {
      got = JSON.parse(await view(app, TAP_PAST(prefix)));
      if (got.seen === 0) throw new Error(`no ${prefix} shown`);
    }, { timeout: 5000, interval: 250, description: `${what} up` });
    await view(app, "root.sheets.forEach(function (s) { if (s && s.visible) s.close() })");
    await app.waitFor(async () => {
      if (await view(app, "root.sheetUp") !== false) throw new Error("a sheet is still up");
    }, { timeout: 5000, interval: 250, description: `${what} closed` });
    if (got.hits.length) throw new Error(`${what}: a tap past the label reaches ${got.hits.join(", ")}`);
  }
});

test("narrow width: on a desktop the import flow keeps its buttons on one row and Test networks beside Bitcoin", async (app) => {
  await openFlow(app, "import");
  if (await evalOn(app, "flowButtons", "stacked") !== false) throw new Error("the flow's buttons are stacked on a desktop");
  await flow(app, `words.words = ${JSON.stringify(PHRASE)}.split(" "); words.publish(); sheetRoot.preview()`);
  await app.waitFor(async () => {
    if (await flow(app, "sheetRoot.step === 1 && !sheetRoot.working") !== true) throw new Error(await flow(app, "sheetRoot.notice"));
  }, { timeout: 20000, interval: 250, description: "the accounts to pick from" });
  await flow(app, "coin.currentIndex = 1; coin.activated(1)");
  await app.waitFor(async () => {
    const at = JSON.parse(await flow(app, "JSON.stringify({ bitcoin: coinBitcoin.mapToItem(null, 0, 0), testnet: testnet.mapToItem(null, 0, 0), shown: testnet.visible })"));
    if (!at.shown || Math.abs(at.testnet.y - at.bitcoin.y) > 1 || at.testnet.x <= at.bitcoin.x) throw new Error(JSON.stringify(at));
  }, { timeout: 5000, interval: 250, description: "Test networks on Bitcoin's line" });
  if (await evalOn(app, "flowButtons", "stacked") !== false) throw new Error("the flow's buttons are stacked on step 2");
  await closeFlow(app);
});

run();
