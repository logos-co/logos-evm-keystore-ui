// Intents go through this app's backend, evm_keystore_ui_backend, and intents_module only. The
// fixture app keystore_intent_probe (tests/fixtures/intent-probe) asks for this app's intents from
// its own backend, which this app's deliver() answers; and it answers wallets.unlock, which this
// app's backend asks for, through its deliver(), in the Signer app's place. A chooser offers the
// provider, and the test picks it. ui-tests open the probe beside this app (see flake.nix).
// Basecamp opens a request only soon after a click in the app that asks, so each ask follows a
// click there, as a person's would. Run with `nix run .#ui-tests`.
import { readdirSync, readFileSync } from "node:fs";
import { join, resolve } from "node:path";

const root = process.env.LOGOS_QT_MCP || new URL("../result-mcp", import.meta.url).pathname;
const { test, run } = await import(resolve(root, "test-framework/framework.mjs"));

const APP = "evm_keystore_ui";
const BACKEND = `${APP}_backend`;
const PROBE = "keystore_intent_probe";
const BTC_PHRASE = "abandon abandon abandon abandon abandon abandon abandon abandon abandon abandon abandon about";
const BTC_PASSWORD = "btc-test";

function sessionLog() {
  const logs = join(process.env.BASECAMP_TEST_USER_DIR, "logs");
  const file = readdirSync(logs).filter((f) => /^basecamp_.*\.log$/.test(f)).sort().pop();
  if (!file) throw new Error(`no session log in ${logs}`);
  return readFileSync(join(logs, file), "utf8");
}

// Evaluated in the context of the object, so the ids of its file resolve.
async function evalOn(app, objectName, expression) {
  const match = ((await app.findByProperty("objectName", objectName)).matches ?? [])[0];
  if (!match) throw new Error(`no ${objectName}`);
  const res = await app.inspector.send("evaluate", { objectId: match.id, expression });
  if (res.error) throw new Error(res.error);
  return res.result;
}
const probe = (app, expression) => evalOn(app, "probe.root", expression);

// A click on the item, posted to its view as a person's would be: what Basecamp counts as the
// person having just clicked in that app.
async function clickOn(app, objectName) {
  const match = ((await app.findByProperty("objectName", objectName)).matches ?? [])[0];
  if (!match) throw new Error(`no ${objectName}`);
  const res = await app.inspector.send("click", { objectId: match.id });
  if (res.error) throw new Error(`click on ${objectName}: ${res.error}`);
}
const view = (app, expression) => evalOn(app, "keystoreRoot", expression);
const outcomes = (app) => probe(app, "backend.outcomesJson").then(JSON.parse);
const unlockAsk = async (app) => JSON.parse(await view(app, "root.backend.unlockAskJson"));
const delivered = async (app) => JSON.parse(await probe(app, "backend.deliveredJson"));

// The chooser that is up, from its Open button: an item inside its file, where the file's ids resolve.
async function chooser(app) {
  return JSON.parse(await evalOn(app, "intentChooserConfirm",
    `JSON.stringify({ visible: root.visible, dispatch: d.dispatchId, intent: d.intentName,
                      offered: d.providers.map(function (p) { return p.moduleName }) })`));
}
// Waits for the chooser for `intent` offering `provider`, other than the one `not` names; its dispatch.
async function chooserFor(app, intent, provider, not = "") {
  let shown = null;
  await app.waitFor(async () => {
    shown = await chooser(app);
    if (!shown.visible || shown.intent !== intent || !shown.offered.includes(provider) || shown.dispatch === not)
      throw new Error(`${JSON.stringify(shown)}; the probe: ${await probe(app, "backend.outcome")}`);
  }, { timeout: 20000, interval: 250, description: `the chooser for ${intent} offering ${provider}` });
  return shown.dispatch;
}
const pick = (app, provider) => evalOn(app, "intentChooserConfirm", `d.answer("${provider}")`);

// The probe asks; the chooser offers the Keystore, and it is picked. The ask's index in outcomes.
async function offer(app, intent, params) {
  await clickOn(app, "probe.root");
  await probe(app, `backend.ask(${JSON.stringify(intent)}, ${JSON.stringify(JSON.stringify(params))})`);
  await chooserFor(app, intent, APP);
  await pick(app, APP);
  return (await outcomes(app)).length - 1;
}
// The answer to ask `i`, once there is one.
async function answerTo(app, i, what) {
  let outcome = "";
  await app.waitFor(async () => {
    outcome = (await outcomes(app))[i];
    if (outcome === "asking" || outcome === "waiting") throw new Error(outcome);
  }, { timeout: 20000, interval: 250, description: `the answer to ${what}` });
  return outcome;
}
async function ask(app, intent, params) {
  return answerTo(app, await offer(app, intent, params), intent);
}

// A set-up call made as the probe module; its reply, parsed.
async function setUp(app, method, arg) {
  const before = await probe(app, "backend.replies");
  await probe(app, `backend.call(${JSON.stringify(method)}, ${JSON.stringify(JSON.stringify(arg))})`);
  let reply;
  await app.waitFor(async () => {
    if (await probe(app, "backend.replies") <= before) throw new Error("no answer yet");
    reply = await probe(app, "backend.reply");
  }, { timeout: 30000, interval: 250, description: `${method} to answer` });
  const r = JSON.parse(reply);
  if (!r.ok) throw new Error(`${method}: ${reply}`);
  return r;
}
const requestOpen = async (app) => (await setUp(app, "request_open", { family: "bitcoin", network: "signet" })).handle;

// The request on the sheet: the backend's, and the sheet open on it.
const onScreen = (app) => view(app, `JSON.stringify({ handle: JSON.parse(root.backend.accessShownJson).handle || "",
                                                       opened: accessSheet.opened })`).then(JSON.parse);
async function shownOn(app, handle) {
  await app.waitFor(async () => {
    const s = await onScreen(app);
    if (s.handle !== handle || s.opened !== true) throw new Error(JSON.stringify(s));
  }, { timeout: 20000, interval: 250, description: `${handle} on an open sheet` });
}
async function sheetClosed(app) {
  await app.waitFor(async () => {
    if (await view(app, "accessSheet.visible") !== false) throw new Error("still up");
  }, { timeout: 10000, interval: 250, description: "the request sheet closed" });
}
// The person presses a button on the sheet: only one they can see and use.
async function press(app, objectName) {
  await app.waitFor(async () => {
    if (await evalOn(app, objectName, "visible && enabled") !== true) throw new Error(`${objectName} can't be pressed`);
  }, { timeout: 5000, interval: 250, description: `${objectName} visible and enabled` });
  await evalOn(app, objectName, "clicked()");
}
const field = (app, objectName, expression) => evalOn(app, objectName, expression);
const managerHolds = (app, handle) =>
  view(app, `root.access.some(function (r) { return r.handle === ${JSON.stringify(handle)} })`);
// How often the session log has `text` so far.
const logCount = (text) => sessionLog().split(text).length - 1;
async function logged(app, text, before, what) {
  await app.waitFor(async () => {
    if (logCount(text) <= before) throw new Error("not yet");
  }, { timeout: 15000, interval: 250, description: what });
}
// The probe's ask `i` to end as `outcome`.
async function outcomeIs(app, i, outcome) {
  await app.waitFor(async () => {
    const o = (await outcomes(app))[i];
    if (o !== outcome) throw new Error(o);
  }, { timeout: 15000, interval: 250, description: `the probe's ask to be ${outcome}` });
}
// The request on screen, a wallet picked and its password typed, ready for Open.
async function readyToOpen(app, handle) {
  await shownOn(app, handle);
  await view(app, `accessSheet.pickWallet(accessSheet.choices.filter(function (w) { return !w.device })[0].id)`);
  await field(app, "accessPasswordField", `(text = ${JSON.stringify(BTC_PASSWORD)}, true)`);
}

test("intents: the keystore and the probe are up", async (app) => {
  await app.waitFor(async () => {
    if (await view(app, "root.ready") !== true) throw new Error("the keystore");
    if (await probe(app, "ready") !== true) throw new Error("the probe");
  }, { timeout: 60000, interval: 500, description: "both views and their backends" });
});

test("intents: evm.accounts.manage is answered by the keystore's backend", async (app) => {
  const outcome = await ask(app, "evm.accounts.manage", {});
  if (outcome !== "ok") throw new Error(`the probe got ${outcome}`);
  if (!sessionLog().includes(`${APP}: evm.accounts.manage for`))
    throw new Error("the backend did not say it took evm.accounts.manage");
});

test("intents: keystore.accounts.open for a handle the manager never issued is a bad request", async (app) => {
  const outcome = await ask(app, "keystore.accounts.open", { handle: "sma_not_issued" });
  if (outcome !== "error: bad_request") throw new Error(`the probe got ${outcome}`);
  if (!sessionLog().includes("names no request the manager holds"))
    throw new Error("the backend did not say why it refused");
  if (await view(app, "accessSheet.opened") !== false)
    throw new Error("the request sheet opened for a handle the manager refused");
});

test("intents: a signet Bitcoin wallet to open", async (app) => {
  await app.waitFor(async () => {
    if (await view(app, "root.custodian && root.managerCustodian") !== true) throw new Error("not yet");
  }, { timeout: 30000, interval: 250, description: "the backend as both modules' custodian" });
  await view(app, `root.backend.importBitcoin(${JSON.stringify(BTC_PHRASE)}, "", "bitcoin", "test",
                                              ${JSON.stringify(BTC_PASSWORD)}, "Bitcoin test", "")`);
  await app.waitFor(async () => {
    if (await view(app, `root.openChoices.some(function (w) { return w.family === "bitcoin" && w.chain === "test" })`) !== true)
      throw new Error(await view(app, "root.backend.lastError"));
  }, { timeout: 30000, interval: 250, description: "the wallet among the ones an open offers" });
});

let first = "";
let firstAsk = -1;

test("intents: keystore.accounts.open puts the manager's request on an open sheet, waiting", async (app) => {
  // The probe asks the signer manager to open a signet Bitcoin wallet for it, then asks the
  // Keystore to show that request: it is on screen, waiting for the person.
  first = await requestOpen(app);
  firstAsk = await offer(app, "keystore.accounts.open", { handle: first });
  await shownOn(app, first);
  if ((await outcomes(app))[firstAsk] !== "waiting") throw new Error(`the ask got ${(await outcomes(app))[firstAsk]}`);
  // Another ask names a request the manager never issued: refused, and nothing else moves.
  const outcome = await ask(app, "keystore.accounts.open", { handle: "sma_not_issued" });
  if (outcome !== "error: bad_request") throw new Error(`the probe got ${outcome}`);
  await shownOn(app, first);
  if ((await outcomes(app))[firstAsk] !== "waiting") throw new Error("the ask on screen was answered");
});

test("intents: keystore.accounts.open for a request already asked for is refused, and the first ask still waits", async (app) => {
  const outcome = await ask(app, "keystore.accounts.open", { handle: first });
  if (outcome !== "error: bad_request") throw new Error(`the second ask got ${outcome}`);
  await shownOn(app, first);
  if ((await outcomes(app))[firstAsk] !== "waiting") throw new Error(`the first ask got ${(await outcomes(app))[firstAsk]}`);
});

let second = "";
let secondAsk = -1;

// The person is typing into the first; another app's request must not take its place.
test("intents: a request delivered while one is on screen waits, then comes up on a clean sheet", async (app) => {
  await field(app, "accessPasswordField", `(text = "typed for the first", true)`);
  second = await requestOpen(app);
  secondAsk = await offer(app, "keystore.accounts.open", { handle: second });
  await new Promise((r) => setTimeout(r, 1500));
  await shownOn(app, first);
  if (await field(app, "accessPasswordField", "text") !== "typed for the first")
    throw new Error("what was typed for the first request was cleared or moved");
  if ((await outcomes(app))[secondAsk] !== "waiting") throw new Error(`the second ask got ${(await outcomes(app))[secondAsk]}`);
  // Not now: the first is put off, and the second comes up with nothing typed.
  await press(app, "accessLaterButton");
  const outcome = await answerTo(app, firstAsk, "the first ask");
  if (outcome !== "error: cancelled") throw new Error(`the first ask got ${outcome}`);
  if (await managerHolds(app, first) !== true) throw new Error("Not now settled the request with the manager");
  await shownOn(app, second);
  if (await field(app, "accessPasswordField", "text") !== "") throw new Error("the second request's sheet has a password in it");
  if ((await outcomes(app))[secondAsk] !== "waiting") throw new Error(`the second ask got ${(await outcomes(app))[secondAsk]}`);
});

// Escape, a tap outside and a phone's drag down all reject() the dialog.
test("intents: closing the sheet without deciding puts the request off", async (app) => {
  await view(app, "(accessSheet.reject(), true)");
  await sheetClosed(app);
  const outcome = await answerTo(app, secondAsk, "the second ask");
  if (outcome !== "error: cancelled") throw new Error(`the probe got ${outcome}`);
  if (await managerHolds(app, second) !== true) throw new Error("closing the sheet settled the request with the manager");
});

// The manager keeps two put-off requests per app, and each can be asked for again: the first is
// rejected, the second opened.
test("intents: Reject answers cancelled, the refusal intents_module passes on", async (app) => {
  const handle = first;
  const i = await offer(app, "keystore.accounts.open", { handle });
  await shownOn(app, handle);
  await press(app, "accessRejectButton");
  const outcome = await answerTo(app, i, "the ask");
  if (outcome !== "error: cancelled") throw new Error(`the probe got ${outcome}`);
  await sheetClosed(app);
  await app.waitFor(async () => {
    if (await managerHolds(app, handle) !== false) throw new Error("still held");
  }, { timeout: 10000, interval: 250, description: "the manager to settle it" });
});

test("intents: Open answers ok once the wallet is open for the app", async (app) => {
  const handle = second;
  const i = await offer(app, "keystore.accounts.open", { handle });
  await shownOn(app, handle);
  await view(app, `accessSheet.pickWallet(accessSheet.choices.filter(function (w) { return !w.device })[0].id)`);
  await field(app, "accessPasswordField", `(text = ${JSON.stringify(BTC_PASSWORD)}, true)`);
  await press(app, "accessApproveButton");
  const outcome = await answerTo(app, i, "the ask");
  if (outcome !== "ok") throw new Error(`the probe got ${outcome}; ${await view(app, "root.backend.lastError")}`);
  await sheetClosed(app);
});

// From Open's click until its call answers, the backend decides: a Reject, Not now or close
// meanwhile would read as declined while the wallet opens, so the sheet takes none.
test("intents: while Open's call runs, the sheet takes no Reject, Not now or close", async (app) => {
  const handle = await requestOpen(app);
  const i = await offer(app, "keystore.accounts.open", { handle });
  await readyToOpen(app, handle);
  // In one go, as a press that lands before the call answers.
  const during = JSON.parse(await evalOn(app, "accessApproveButton", `(function () {
    function find(o, n) {
      if (!o) return null
      if (o.objectName === n) return o
      var k = o.children || []
      for (var j = 0; j < k.length; ++j) { var f = find(k[j], n); if (f) return f }
      return null
    }
    clicked()
    return JSON.stringify({ reject: find(sheetRoot.contentItem, "accessRejectButton").enabled,
                            later: find(sheetRoot.contentItem, "accessLaterButton").enabled,
                            closes: sheetRoot.closePolicy !== Popup.NoAutoClose })
  })()`));
  if (during.reject || during.later || during.closes)
    throw new Error(`a decline was on offer while Open's call ran: ${JSON.stringify(during)}`);
  const outcome = await answerTo(app, i, "the ask");
  if (outcome !== "ok") throw new Error(`the probe got ${outcome}; ${await view(app, "root.backend.lastError")}`);
  await sheetClosed(app);
});

// intents_module doesn't tell a provider when the asker withdraws (its README's "Cancelling"): the
// sheet stays, and deciding it still settles the manager's request. Only the answer is refused
// then: logged once, and not sent again.
test("intents: an answer intents_module no longer waits for is logged, and not sent again", async (app) => {
  const handle = await requestOpen(app);
  const i = await offer(app, "keystore.accounts.open", { handle });
  await shownOn(app, handle);
  await probe(app, `(backend.withdraw(${i}), true)`);
  await outcomeIs(app, i, "withdrawn");
  await shownOn(app, handle);
  const refused = `${APP}: intents_module did not take the answer (cancelled) to keystore.accounts.open`;
  const before = logCount(refused);
  await press(app, "accessRejectButton");
  await sheetClosed(app);
  await logged(app, refused, before, "the backend to log the refused answer");
  await new Promise((r) => setTimeout(r, 4000));
  if (logCount(refused) !== before + 1) throw new Error(`refused ${logCount(refused) - before} times: sent again`);
  await app.waitFor(async () => {
    if (await managerHolds(app, handle) !== false) throw new Error("still held");
  }, { timeout: 10000, interval: 250, description: "the manager to settle it" });
});

// A view that connects after the backend's accessRequested went out gets only the backend's state:
// the sheet comes up from it.
test("intents: the sheet comes up from the backend's state when the view missed its signal", async (app) => {
  const handle = await requestOpen(app);
  // The view stops hearing the backend's signals, as one that connects after them.
  const toggle = (on) => view(app, `(function () {
    var n = 0
    for (var j = 0; j < root.data.length; ++j) {
      var o = root.data[j]
      if (o && String(o).indexOf("Connections") >= 0 && o.target === root.backend) { o.enabled = ${on}; ++n }
    }
    return n
  })()`);
  if (await toggle(false) < 1) throw new Error("no Connections on the backend");
  try {
    const i = await offer(app, "keystore.accounts.open", { handle });
    await shownOn(app, handle);
    await press(app, "accessRejectButton");
    const outcome = await answerTo(app, i, "the ask");
    if (outcome !== "error: cancelled") throw new Error(`the probe got ${outcome}`);
    await sheetClosed(app);
  } finally {
    await toggle(true);
  }
});

// ── wallets.unlock, which the backend asks for ──────────────────────────────────────────────

// The person clicks the locked-wallets notice's Unlock (shown whether or not a wallet is locked
// here); the ask's number once intents_module has it, and when the click was.
async function pressUnlock(app) {
  const before = (await unlockAsk(app)).ask ?? 0;
  await view(app, "(lockedNotice.shown = true, true)");
  await app.waitFor(async () => {
    if (await evalOn(app, "lockedUnlockButton", "visible && enabled") !== true) throw new Error("not yet");
  }, { timeout: 5000, interval: 250, description: "the notice's Unlock" });
  const at = Date.now();
  await clickOn(app, "lockedUnlockButton");
  let ask = null;
  await app.waitFor(async () => {
    ask = await unlockAsk(app);
    if (ask.ask !== before + 1 || ask.state !== "waiting") throw new Error(JSON.stringify(ask));
  }, { timeout: 20000, interval: 250, description: "intents_module to take the backend's wallets.unlock" });
  return { ask: ask.ask, at };
}
async function deliveredFromBackend(app, count) {
  let d = null;
  await app.waitFor(async () => {
    d = await delivered(app);
    if (d.count !== count || d.intent !== "wallets.unlock" || d.requester !== BACKEND) throw new Error(JSON.stringify(d));
  }, { timeout: 20000, interval: 250, description: "the probe to have the backend's wallets.unlock" });
  return d;
}
async function ended(app, ask, state) {
  let last = null;
  await app.waitFor(async () => {
    last = await unlockAsk(app);
    if (last.ask !== ask || last.state !== state) throw new Error(JSON.stringify(last));
  }, { timeout: 20000, interval: 250, description: `the view to see the unlock ${state}` });
  return last;
}

// Basecamp opens what the backend asks for only within 2 s of a click in this app's screen: with no
// click, the ask waits unseen. The next ask withdraws it.
test("intents: an Unlock with no click behind it is not opened", async (app) => {
  const before = (await unlockAsk(app)).ask ?? 0;
  await view(app, "(root.backend.askUnlock(), true)");
  await app.waitFor(async () => {
    const a = await unlockAsk(app);
    if (a.ask !== before + 1 || a.state !== "waiting") throw new Error(JSON.stringify(a));
  }, { timeout: 20000, interval: 250, description: "intents_module to take it" });
  await new Promise((r) => setTimeout(r, 4000));
  const c = await chooser(app);
  if (c.visible) throw new Error(`a chooser opened with no click: ${JSON.stringify(c)}`);
});

test("intents: Unlock asks for this keystore's wallets.unlock from the backend, and the view sees it met", async (app) => {
  const count = (await delivered(app)).count ?? 0;
  const { ask, at } = await pressUnlock(app);
  // Up at all means the request left the backend inside Basecamp's 2 s after the click.
  await chooserFor(app, "wallets.unlock", PROBE);
  console.log(`    the Signer's chooser came up ${Date.now() - at} ms after the click`);
  await pick(app, PROBE);
  const d = await deliveredFromBackend(app, count + 1);
  const seeds = JSON.parse(await view(app, "root.backend.lockedSeedsJson"));
  if (d.params.signer !== "keystore_module" || JSON.stringify(d.params.seeds) !== JSON.stringify(seeds))
    throw new Error(`asked for ${JSON.stringify(d.params)}`);
  await probe(app, `(backend.answer(true, ""), true)`);
  await ended(app, ask, "ok");
  if (!sessionLog().includes(`${APP}: wallets.unlock is met; reading the keystore again`))
    throw new Error("the backend did not read the keystore again");
});

test("intents: an unlock the person puts off reaches the view as cancelled", async (app) => {
  const count = (await delivered(app)).count ?? 0;
  const { ask } = await pressUnlock(app);
  await chooserFor(app, "wallets.unlock", PROBE);
  await pick(app, PROBE);
  await deliveredFromBackend(app, count + 1);
  await probe(app, `(backend.answer(false, "cancelled"), true)`);
  const last = await ended(app, ask, "cancelled");
  if (last.error !== "cancelled") throw new Error(JSON.stringify(last));
});

// Neither a yes nor a no: a timeout or a failure may cover an unlock the Signer app made, so the
// backend reads the keystore again rather than take its wallets as still locked, and asks no more.
const REREAD = (error) => `${APP}: wallets.unlock ended as ${error}, which may cover an unlock; reading the keystore again`;
test("intents: an unlock that ends unknown reads the keystore again, and is not asked again", async (app) => {
  const count = (await delivered(app)).count ?? 0;
  const { ask } = await pressUnlock(app);
  await chooserFor(app, "wallets.unlock", PROBE);
  await pick(app, PROBE);
  await deliveredFromBackend(app, count + 1);
  const rereads = { timeout: logCount(REREAD("timeout")), failed: logCount(REREAD("failed")) };
  await probe(app, `(backend.answer(false, "timeout"), true)`);
  const last = await ended(app, ask, "error");
  if (!(last.error in rereads)) throw new Error(`ended as ${JSON.stringify(last)}`);
  await logged(app, REREAD(last.error), rereads[last.error], "the backend to read the keystore again");
  await new Promise((r) => setTimeout(r, 3000));
  const d = await delivered(app);
  if (d.count !== count + 1) throw new Error(`asked again by itself: ${JSON.stringify(d)}`);
});

test("intents: a second Unlock withdraws the first, and only the second is delivered", async (app) => {
  const count = (await delivered(app)).count ?? 0;
  await pressUnlock(app);
  const firstChooser = await chooserFor(app, "wallets.unlock", PROBE);
  const { ask } = await pressUnlock(app);
  await chooserFor(app, "wallets.unlock", PROBE, firstChooser);
  await pick(app, PROBE);
  await deliveredFromBackend(app, count + 1);
  await probe(app, `(backend.answer(true, ""), true)`);
  await ended(app, ask, "ok");
  await new Promise((r) => setTimeout(r, 3000));
  const d = await delivered(app);
  if (d.count !== count + 1) throw new Error(`the probe had ${d.count - count} deliveries: ${JSON.stringify(d)}`);
  const c = await chooser(app);
  if (c.visible) throw new Error(`a chooser is still up: ${JSON.stringify(c)}`);
});

// intents_module's process, by the plugin it maps (Linux /proc), as Basecamp's own tests find it.
function intentsModulePid() {
  for (const entry of readdirSync("/proc")) {
    if (!/^\d+$/.test(entry)) continue;
    let maps = "";
    try { maps = readFileSync(`/proc/${entry}/maps`, "utf8"); } catch { continue; }
    if (maps.includes("intents_module_plugin")) return Number(entry);
  }
  return null;
}

// intents_module keeps nothing across a restart, so an ask open on it would wait for good: the
// backend ends it as failed, and asks again on the new instance.
test("intents: an unlock open when intents_module restarts ends as failed, and the next is answered", async (app) => {
  const count = (await delivered(app)).count ?? 0;
  const { ask } = await pressUnlock(app);
  await chooserFor(app, "wallets.unlock", PROBE);
  await pick(app, PROBE);
  await deliveredFromBackend(app, count + 1);
  const pid = intentsModulePid();
  if (!pid) throw new Error("no intents_module process");
  const rereads = logCount(REREAD("failed"));
  process.kill(pid, "SIGKILL");
  const last = await ended(app, ask, "error");
  if (last.error !== "failed") throw new Error(JSON.stringify(last));
  // The Signer app may have unlocked them before the restart.
  await logged(app, REREAD("failed"), rereads, "the backend to read the keystore again");
  await app.waitFor(async () => {
    if (!sessionLog().includes("intents_module: claimed again after it restarted")) throw new Error("not yet");
  }, { timeout: 30000, interval: 500, description: "Basecamp to claim intents_module again" });
  const next = await pressUnlock(app);
  await chooserFor(app, "wallets.unlock", PROBE);
  await pick(app, PROBE);
  await deliveredFromBackend(app, count + 2);
  await probe(app, `(backend.answer(true, ""), true)`);
  await ended(app, next.ask, "ok");
});

// Closing the app unloads its backend. A request waiting on the person is put off; an unlock still
// open is withdrawn (a separate close: the request's sheet is modal, so Unlock can't be clicked
// under it). Last: each reopens the app.
async function closeApp(app) {
  // Basecamp's own backend, in the chooser's context.
  await evalOn(app, "intentChooserConfirm", `(backend.unloadUiModule("${APP}"), true)`);
}
async function reopenApp(app) {
  await evalOn(app, "intentChooserConfirm", `(backend.loadUiModule("${APP}"), true)`);
  await app.waitFor(async () => {
    if (await view(app, "root.ready") !== true) throw new Error("not yet");
  }, { timeout: 60000, interval: 500, description: "the keystore to open again" });
}

test("intents: closing the app answers the request waiting on the person", async (app) => {
  const handle = await requestOpen(app);
  const i = await offer(app, "keystore.accounts.open", { handle });
  await shownOn(app, handle);
  try {
    await closeApp(app);
    const outcome = await answerTo(app, i, "the ask waiting on the closed app");
    if (outcome !== "error: cancelled") throw new Error(`the probe got ${outcome}`);
    if (!sessionLog().includes(`Module unloaded: ${BACKEND}`)) throw new Error("the backend was not unloaded");
  } finally {
    await reopenApp(app);
  }
});

test("intents: closing the app withdraws its open unlock", async (app) => {
  const count = (await delivered(app)).count ?? 0;
  await pressUnlock(app);
  const open = await chooserFor(app, "wallets.unlock", PROBE);
  try {
    await closeApp(app);
    await app.waitFor(async () => {
      const c = await chooser(app);
      if (c.visible && c.dispatch === open) throw new Error(JSON.stringify(c));
    }, { timeout: 20000, interval: 250, description: "the chooser for the closed app's unlock to go" });
    const d = await delivered(app);
    if ((d.count ?? 0) !== count) throw new Error(`the probe got a delivery: ${JSON.stringify(d)}`);
  } finally {
    await reopenApp(app);
  }
});

run();
