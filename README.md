# evm_keystore_ui

The one place accounts are created, imported, exported and deleted.

Every other surface only reads which accounts exist. Wallets request signatures and render an
account picker; `evm_signer_ui` shows what is being signed and takes the password to authorise it.
Neither can change the keystore, and that is enforced by the keystore itself — this module's
backend, the core module `evm_keystore_ui_backend`, is its configured **custodian**, and Tier D
admits nobody else, this module's view included.

## Create and import

The home screen lists keystore files, grouped by their verified recovery source. It has two
entry points: **Create** and **Import**. Keycard/device inventory, global unlocked-account lists,
and open-wallet lists are not part of this screen.

It is laid out as the Keycard and Signer apps are: a full-width title row over a centred column at
most 560 px wide, and one primary action per state: **Create wallet** when there is nothing yet,
**Unlock** while a wallet is locked (the locked banner is then the whole message), and **Add
accounts** on each wallet card. Create and Import are secondary otherwise.

Create is four steps, as the Keycard app's add flow: a centred "Step N of 4" header, one concern
a step, **Cancel** on every step and **Back** beside it after the first, the forward action as the
primary button.

1. **Recovery phrase.** A new phrase is generated but not shown: a warning (no one watching,
   nothing recording the screen, paper ready) and **Show recovery phrase** come first. Then the
   words as a numbered grid, with the length (12, 18 or 24 words) and **New phrase**. After
   **I've written it down**, three words picked at random are typed back, each checked as it is
   left; **Continue** needs all three. If the phrase can't be generated, the error shows with
   **Try again**.
2. **Choose accounts** (below).
3. **Name them:** the wallet's optional name, and one optional name per chosen account.
4. **Set a password** (below).

The phrase lives only in the sheet: closing it, a new phrase, and Back to an open request's
picker clear it and the three typed words.

Import offers a keystore file (native file picker or pasted JSON), a recovery phrase, or a private
key. Recovery phrase import types the phrase on step 1 and then takes the same three steps.

The chooser previews five rows at a time without saving keys or contacting a network.
Selections survive pagination and changes between Ethereum and Bitcoin. Ethereum defaults to
`m/44'/60'/0'/0/i`; Advanced changes the hardened account branch. Bitcoin defaults to mainnet
native SegWit, with test networks and Taproot available. A Bitcoin row represents an entire
account at `m/purpose'/coin'/account'`, previewing its first receive address, not a single-address
wallet. Existing accounts are marked **Already saved** and cannot be selected.

**Set a password** asks for one password, typed twice. Each Ethereum
account is independently encrypted as a standard Web3 V3 JSON file. Bitcoin retains its existing
encrypted account-key/descriptor format, including both receive and change branches. The optional
**Keep an encrypted recovery source** writes one separate phrase vault under the same password,
reused by all selected accounts. A BIP39 passphrase remains separate and is never retained.

**Add accounts** on a wallet verifies the saved or re-entered phrase against that wallet before
previewing, and the new files take the wallet's password: it is asked once, checked with
`opens_wallet` before anything is written, and never chosen again. An open request that reuses a
saved recovery source joins that source's wallet the same way. Existing files, paths and legacy
derivation keys remain usable; an older file that keeps a derivation key offers **Add account…**
on its wallet's card.

## One card per wallet

A wallet is drawn as the Signer and Keycard apps draw it, with
[logos-account-kit](https://github.com/logos-co/logos-account-kit)'s `WalletCard`: its name, its
**Wallet ID** (the master fingerprint, from `list_groups`' `fingerprint`, passed as `walletId`), and
one row per account with its name, derivation path and address (a Bitcoin account's first address).
An unnamed account reads as what it is plus its number, "Ethereum 0" or "Bitcoin 0"; the path
carries the index, so no separate number shows. Signers holding an account are short tags
("Keystore", "Keycard"). The app opts into the kit's Keycard-style layout: `primaryAdd` makes
**Add accounts** the card's full-width primary button (`wallet<N>_Action_add`), and `editIcon` /
`trashIcon` turn rename and remove into a pencil beside the name and a trash icon, on the card and
on each row. The icons, and the password icon, are Status's (StatusQ, MPL-2.0), in
`src/qml/assets/`.
What only this app knows sits on the card as strips: a kept recovery phrase (**Show or forget…**),
an older derivation key (**Add account…**, **Stop keeping…**), an empty Ethereum file
(**Remove…**), and a wallet whose phrase has to come again.

- **Each row:** **Rename…**, **Remove…**, and **Export keystore file…** (Ethereum) or
  **Descriptor…** (Bitcoin). Actions with an icon show the icon, with the label as its tooltip.
  Removing a Bitcoin account uses `delete_bitcoin_account`; an Ethereum file left with no account
  is removed with it.
- **The wallet:** **Add accounts** under its rows; **Rename…** (pencil), **Change password…** and
  **Remove wallet…** (trash) beside its name. One password opens every file of a wallet: `change_wallet_password` moves each
  file the given password opens, and names what is still under another one, so each of those is
  asked for once.
- **Removing a wallet** (`remove_wallet`) takes its password and removes every account and file
  of it, its kept phrase and its name; the Signer app forgets it too. Removing its last account
  does not: the card stays with "No accounts yet", **Add accounts…** (its phrase links it again)
  and **Remove wallet…** (`list_groups`' `emptyWallets`).
- **Renaming** asks for no password while the Signer app has the wallet unlocked. The sheets try
  without one first and ask only when the keystore refuses.
- **An unnamed wallet** goes by the keystore's default name (`walletDefaultName`, usually
  `Keystore wallet`), the one the Signer app shows, not by its position. Clearing a name brings
  that default back in every app.
- **An account's name** is the one the Signer app shows too: an Ethereum account's is its
  address's label (`set_label`, also when it is named while being added), a Bitcoin account's
  is its file's.
- An account no wallet holds (imported, or from a wallet not listed here) keeps its own row and
  its own password: **Rename…**, **Remove…**, **Export keystore file…** and **Change password…**.

The backend checks the entire selection before saving, refuses duplicates, and reports the
successful subset on an I/O failure. The UI removes saved selections before retrying, so a
partial result is never presented as an all-or-nothing failure. Secrets are method arguments
or dialog-local state, never replica properties; closing the wizard clears them.

This package continues servicing the signer manager's open requests through
`keystore.accounts.open`. Its request dialog remains available to wallet apps; the home screen
no longer acts as the manager's inventory dashboard. Signing without the password is set aside
for now: `keystore.accounts.unlock` and the sheet behind it are gone, an app's request for it can
only be rejected, and an open that asks for it too opens without it.
**Add a wallet…** inside an open request uses this same account wizard, with the requested
Bitcoin address type and network fixed. It offers a new phrase, an existing phrase, or a saved
encrypted recovery source. Saving selects the first new account back in the pending request;
it does not approve access. Cancelling returns to that request without answering it.
The retired Bitcoin-only import dialog is no longer packaged.

An open request lists each Bitcoin wallet once, from the signer manager's `roster()`, however many
signers hold it. Its row names the wallet as
[logos-account-kit](https://github.com/logos-co/logos-account-kit)'s `roster.js` does, then every
signer holding it. The kit is vendored in `src/qml/accountkit`.
- A wallet the keystore holds opens under the keystore's id.
- Otherwise it opens under a device whose data key is already here, else the first device.
- An app that names a wallet by any holder's id opens it as that holder.
- From an older manager without `roster()`, the rows are one per holder, as before.

| Operation | Keystore API |
|---|---|
| Generate recovery phrase | `create_mnemonic` |
| Preview typed/saved recovery source | `preview_mnemonic` |
| Save selected Ethereum / Bitcoin accounts | `import_mnemonic` / `import_bitcoin` |
| Import / export standard Ethereum JSON | `import_keystore_json` / `export_keystore_json` |
| Legacy derivation key preview / add | `preview_addresses` / `derive_account_at` / `derive_next_account` |
| Rename an account / a wallet | `set_label` / `set_wallet_name` |
| Remove an Ethereum / Bitcoin account | `delete_account` (then `remove_group`) / `delete_bitcoin_account` |
| Remove a whole wallet | `remove_wallet` |
| Change a wallet's password | `change_wallet_password`; a loose account's: `change_password` |
| Manage encrypted recovery sources | `list_phrases`, `show_phrase`, `forget_phrase` |

## The tree

Accounts are shown nested under the thing they came from, not as a flat list with a line of
wallet metadata above it. Six kinds of top-level node, in a fixed order:

| Node | Source |
|---|---|
| A wallet | `list_groups`, `stranded: false` |
| A key no wallet record accounts for | the key directory — see below |
| A key whose record could not be read | the key directory, with `list_groups` refused |
| Imported | `origin` is `imported-key` or `imported-json` |
| Created here, not from a phrase | `origin` is `random` |
| Derived from a wallet not listed here | `origin` is `derived`, and its group is in neither list |
| Origin not recorded | `origin` is `unknown` |

The last four are separate because each is a different truth, and folding any of them together
would state something about recoverability that is not known. `unknown` means exactly that
nothing on record says: `provenance_view` falls back to `Provenance::of("unknown")` for any
account with no entry, so a vault copied into the directory by hand lands there beside one that
predates the record. The keystore never guesses which, and neither does this.

**Each account shows its full derivation path and copyable address.** On a wallet's card each
row puts the account's name and number above the full path and address, as every app does. A missing path is shown as “Not recorded”. Ethereum and Bitcoin details
share the same left alignment; the full path carries the account index without an extra badge.

**The address is copyable, and what gets copied is the whole one.** The row shows
`0x1234…abcd`; `LogosCopyableText` carries the full 42 characters as `copyText`. The name beside
it is a separate item because it is a separate string — the name is user-typed and elides, the
short address is a fixed 13 characters and does not. In the Export sheet, where the whole
address is shown and wrapped, a `LogosCopyButton` is added beside the text instead:
`LogosSelectableText` cannot wrap, it clips.

**A wallet is identified by its name, and otherwise by its position here.** A name is set at
import (`groupLabel`) or changed afterwards with `set_group_label`, and is read back from
`get_group_labels` — its own document, so a wallet whose record is gone keeps its name. An
unnamed wallet is `Wallet 1`, `Wallet 2`, numbered down the list of wallet frames.

It was the wallet's first account, which is where the name went wrong: `delete_account` retires
that account's provenance entry, so deleting account #0 silently renamed the wallet in the node
header, in both sheets and in every origin line at once. An ordinal cannot move for anything an
account does. It *can* move when another wallet is imported, which is what the Rename sheet says
where the name is typed — the shipped pattern elsewhere is exactly this, an editable placeholder
over a stable ordinal.

**Two wallets may carry one name**, deliberately: `set_group_label` has no uniqueness rule. A
name that names two wallets is not a name, so when it is shared both frames show the first eight
characters of their id beside it — the one fact that separates them for good. `usedPassphrase`
stays a badge and is part of a wallet's identity: it is what tells two wallets from the same
phrase apart.

**"Add account" sits on the wallet it adds to.** With two derivable wallets a global button
cannot say which one it means, and a picker inside the sheet adds a step to answer a question
the layout answers for free. A wallet that cannot derive says so where its button would be.

**A refused read is a screen state, not a finding about the accounts.** It used to render as
`UNKNOWN` on every row while the error line above said provenance could not be read. Now the
wallets still render from their own read, without a count, and the accounts appear as one flat
node that says the grouping could not be worked out.

**Stranded is a claim about the wallet list, so it needs that list to have answered.** Which
keys on disk no record accounts for was decided by absence from `list_groups` — which a refused
read empties, so every healthy wallet became a frame badged `NO RECORD` offering to delete its
live key. The frames still appear when that read fails (the key must stay deletable) and say
`RECORD NOT READ` instead. The empty screen draws the same line: only `list_accounts`,
`list_groups` and `list_derivation_keys` decide whether there is anything at all, so a refused
`get_labels` alone no longer turns an empty keystore into one that could not be read.

The same distinction covers every read behind this screen, because each one empties what it
feeds and each of those empty answers is *also* a truthful screen for some keystore. Only the
reader knows which, so `readsJson` says outright which reads answered rather than leaving the
view to infer a refusal from an absence. `list_accounts` can fail while `list_groups` succeeds —
it goes through `settle()` and the vault scan — and every wallet frame then claimed "No
accounts", which is the read failing stated as a fact about the wallet. A frame whose count was
not read says so in its own line, and the empty screen says which of the two it is.

**Only recorded derivation paths are shown.** `PRIVATE KEY` and `VAULT FILE` describe how
an account arrived, and imported keys have no derivation path. Their rows say “Not recorded”;
no parent prefix or account index is used to invent one.

**Two hazards the QML is written around.** A `.rep` SLOT with a return type answers a
`QRemoteObjectPendingReply`, not the value — using the return directly compiles, runs and is
always truthy, so a failed import looks like a successful one; every such call goes through
`logos.watch(...)`. And `LogosText` is a bare `Text`, i.e. Qt `AutoText`: every string this view
did not author sets `textFormat: Text.PlainText`, and a wallet's name — the one user-typed
string here — never reaches a badge, a combo box or a dialog title, all of which render through
a bare `LogosText`.

**The rules live in `src/qml/tree.js`, not in bindings.** Which node an account belongs to,
what its badge claims and what names a wallet are pure functions, so `doctests/tree_table.mjs`
runs them against a case table with no app, no inspector and no Qt — it loads the view's own
file, not a copy. `doctests/assert_ui.py --grep-only` adds the claims a source file can answer
for, including that every `Theme` token used actually exists: `Theme.palette` is a `var`, so a
misspelt token is invisible until load.

## Eight deliberate choices

**Secrets are returned from methods, never published as properties.** A generated phrase, an
exported vault and a list of previewed addresses come back from a SLOT and are cleared when the
sheet closes. A PROP would be cached in the shell process and broadcast to every connected
replica — strictly worse than the thing it would be carrying. Provenance and the wallet list
*are* PROPs, correctly: a derivation path is public the moment its address is.

**Creating an account requires confirming three words of the phrase** before anything is
stored. An unwritten phrase is an unrecoverable account, and the moment to catch that is
before the account exists, not after.

**New Ethereum accounts use independent standard files.** The wizard does not create an
additional Ethereum derivation-key vault. Keeping an encrypted recovery source is optional;
without one, adding accounts requires the phrase again. Existing derivation-key vaults remain
usable and manageable, including the ability to stop retaining them.

**A derivation key with no wallet record is shown, not hidden.** It is a node of the tree like
any other wallet, with whatever accounts still name it nested inside. `list_derivation_keys`
reads the key directory alone, so the node still appears when `groups.json` is unreadable and
`list_groups` answers nothing. Such a key cannot add accounts — there is no recorded path to derive against —
but it still opens a whole wallet, and hiding it is what would make it undeletable. The strip
says what deleting it costs: the accounts already derived **keep working exactly as they do
now**; they simply stop being extendable without the recovery phrase.

**Deleting a derivation key asks for a confirmation, not its password.** A key whose password
is lost, or whose bytes are corrupt, is exactly the key worth removing — and while it sits on
disk it goes on refusing every new account, so requiring the password to delete it left the
user unable to derive *and* unable to stop being derivable. The custodian gate is the
authorisation; the checkbox is the intent. A wallet is offered the control whenever a key for
it exists in the key directory, which is a different question from `derivable` (that one is a
promise about *adding* accounts, and it is false for a key nobody can open). Two states get
their own words: **INTERRUPTED IMPORT** for a copy left at the staging path — it cannot add
accounts but opens the whole wallet — and a strip naming any file in the key directory this
keystore did not write, because that also refuses a new account and a refusal whose cause is
invisible is a wedge.

**A name is a claim of custody, so setting one proves it.** Neither `set_label` nor
`set_group_label` took a password: renaming was the one mutation on this screen with no proof
behind it, while delete, export and change-password each ask for one. A name is also the one
string here that an attacker chooses and a human reads, and a wallet renders it *in place of*
an address in its account picker. Setting an account name now needs that account's own vault
password. Setting a wallet name needs the password of **one of its accounts** — any one: holding
an account is exactly the claim the header makes about the accounts beneath it, and the group
password would prove only that you can *make* accounts, not that you own the ones it names.
A wallet the Signer app has unlocked this session is named with no password at all, which is
why both rename sheets ask first without one.

Where the wallet has **no** accounts but still keeps a derivation key, that rejection has
nothing to reach — there are no accounts to own, and the only thing the name will come to stand
for is the ones that key mints — so the **key's own password** is what proves it. The sheet asks
for it by that name, and the view looks for the key at both paths, the live one and the copy an
interrupted import leaves, exactly as removal does.

Two exemptions, both said on screen rather than left silent. **Clearing a name asks for
nothing**: it can only move the display toward the raw address, which is ground truth, and it is
the one way to strip a stale name off an account whose password is lost. **A wallet that holds
nothing asks for nothing either** — no accounts *and* no key — because it names nothing and,
with no key, can never gain anything for the name to come to stand over. That is the same
precondition removal refuses on, and it replaced "has no accounts", which was true of a
derivable wallet that had simply not been used yet. Against the caller Tier D is about this is
defence in depth, not a boundary: anything that can call `set_label` at all *is* the custodian
UI. What it buys is parity with the other three mutations, against a human at an unlocked
machine.

**A wallet that holds nothing can be removed.** `forget_derivation` removes the *key* and
answers `NotFound` when there is none, so a wallet with a record, no key and no accounts had
nothing anywhere that would remove it — the row was permanent by construction, and the Manage
sheet's "there is nothing stored here to remove" was true about the key and useless to someone
who wanted the row gone. `remove_group` removes the record and the name, and refuses while the
wallet holds a derivation key (live or staged) or an account. Refusing rather than re-parenting
is the point: dropping the record would push those accounts into *Derived from a wallet not
listed here*, and rewriting their provenance to `unknown` would delete a true fact to make a row
disappear. Because the precondition is "holds nothing", removal can never destroy anything
signable — which is why it needs no password, and the confirmation says so. It also says what
*is* lost (the name, the path prefix, the index bookkeeping) and that re-importing the phrase
makes a new wallet rather than bringing this one back. The button is offered only where the view
can show the precondition holds; every part of that is a read that can fail, and an unread
answer is not a yes.

**Paths and wallet ids are re-rendered from their parsed parts.** `m/44'/60'/…` and `g_…`
arrive from the keystore; this view matches them against the shape it expects and rebuilds the
string it shows, so a hand-edited `accounts.json` cannot put anything on screen this view did
not author. Purpose `44'` and coin `60'` are shown fixed and are not editable — a path whose
coin type can be changed is a way to make funds unrecoverable, dressed as a feature.

If this build is not the configured custodian it says so once, plainly, instead of letting
every button fail one screen later — and if `keystore.json` could not be read at all it says
*that* instead, because an unreadable config empties both roles rather than reverting to the
defaults, and blaming the deployment for a torn file is a different bug to go looking for.

## Intents

The app provides `evm.accounts.manage`, a hand-off where arriving is the request, and
`keystore.accounts.open`, an app's open request to the signer manager named by its `handle`. It
asks for `wallets.unlock` when its wallets are locked.

Intents go through its backend, `evm_keystore_ui_backend`, and `intents_module` only. The view
makes no intent calls, and `doctests/assert_ui.py --grep-only` (CI) fails if `src/qml` uses
Basecamp's QML intent path (`logos.request(`, `logos.respond(`, `onIntentRequested`).

`deliver()` takes both intents. An open is answered when the person opens the wallet (`ok`); when
they reject it, or put it off with **Not now** or by closing the sheet (`cancelled`, the refusal
`intents_module` passes on); when another custodian settles it (`ok` if it opened, else
`cancelled`); or when this app closes (`cancelled`). A handle the manager doesn't hold is a
`bad_request`, and so is another ask for a request already asked for, until `intents_module` drops
the first at its 10-minute backstop. One request is on screen at a time: one delivered meanwhile
waits until the sheet closes, then comes up on a clean sheet. The manager drops a request nobody has
acknowledged after 5 minutes without saying so; one missing from the manager's answer to two checks 15
seconds apart while it waits is answered `cancelled` (a check it doesn't answer doesn't count) (one approved elsewhere is answered `ok` first). The sheet comes up from the request
the backend has on screen, so a view that connects after the backend said so still shows it. From
**Open**'s click until its call answers, the sheet takes no **Reject**, **Not now** or close: the
backend decides then. An open's answer goes again while `intents_module` doesn't reply to it, up to
three calls (`src/intent_answer.h`; a second copy of one that did arrive is refused, so a repeat is
safe); the hand-off's goes once, and one not taken is logged. A refusal (`intents_module` no longer waits for it: answered, withdrawn by its asker, or past its
backstop) is logged and not sent again. `intents_module` doesn't tell this app when an asker
withdraws: the sheet stays up, and deciding it still settles the manager's request.

When the app closes, an open that comes meanwhile, or one still being looked into when it began
closing, is answered `cancelled` too, and a hand-off not answered yet `failed`. One whose **Open**
is under way is answered with what the manager did: `ok` if it opened, else `cancelled`; `failed`
if the call hasn't returned within 2 seconds. The unload waits for that call that long, and until every delivery taken has its answer's reply, answers sent before and their retries included,
and until an Unlock `intents_module` hasn't answered has its reply, withdrawn if it was taken; every
call has its timeout. From then on nothing new starts: no read of the keystore or the manager, no
request shown or decided, no Unlock asked. Once the unload is done (the last reply came, or there
was nothing to wait for), a delivery is refused: the host may take the app down before an answer
to it could go out.

**Unlock** asks for `wallets.unlock` from the backend (`askUnlock()`) with this keystore's locked
wallets, and the keystore is read again once the Signer app has met it, and once the ask ends with
neither a yes nor a no (a timeout or a failure may cover an unlock); it never asks again by itself.
A newer Unlock withdraws
the ask still open, and so does closing the app; one open when `intents_module` restarts ends as
failed, as the restart takes it (and the deliveries waiting here). The view gets each step in
`unlockAskJson`. So
this app needs a Signer app that answers `wallets.unlock` through its backend, and reaches only
apps that ask for its intents from theirs.

## Testing

```bash
nix run .#ui-tests                          # tests/*.mjs, in Basecamp's standalone mode, beside
                                            # tests/fixtures/intent-probe, which asks for its intents
                                            # and answers wallets.unlock
nix build .#checks.aarch64-darwin.intent-provider   # the backend takes deliveries (your system)
nix build .#checks.aarch64-darwin.access-deliveries # the open requests waiting, as a table
nix build .#checks.aarch64-darwin.intent-answer     # an answer sent until intents_module has it
nix build .#checks.aarch64-darwin.backend-tests     # tests/backend: the backend against a fake SDK,
                                                    # what an unload waits for and answers
python3 doctests/assert_ui.py --grep-only   # no app, no socket
node doctests/tree_table.mjs                # the tree rules, as a table
python3 doctests/assert_ui.py               # the rest, against an app on port 3768
./doctests/run.sh                           # the e2e spec: an app's opens, decided here
```

`doctests/evm-keystore-ui-e2e.test.yaml` runs the keys app in Basecamp's standalone mode beside
the `keys_probe` fixture and its app, `keys_probe_ui`, whose backend sends each of the fixture's
requests to the keys app through `intents_module`'s `keystore.accounts.open` intent. The fixture asks to open any
native segwit wallet on regtest before one exists, so the person adds one from the request,
keeping its phrase, and opens it. The fixture then asks to sign two confirmed signatures with it
without the password, which the person can only reject, and to open a mock device's wallet, which
they grant. Then the person shows the descriptor, adds an EVM account from the kept phrase without
typing it (under the wallet's password, asked once), renames the wallet without a password, and
shows and forgets the phrase. Last, the fixture asks for a taproot wallet, and the
person creates one. The spec checks what the fixture was handed: the descriptors, a 32-byte
database key, and that its request to sign without the password was rejected.

## Building

```bash
nix build .#lgx-portable   # for Basecamp / logosctl
nix build .#install        # the dev variant, for Basecamp's standalone mode (--module)
```

### Account-flow regression

Run `python3 doctests/account_flow_ui.py` with an **empty isolated profile** and
`QML_INSPECTOR_PORT=3769`. It covers cancellation without writes, invalid phrases, paginated
selection across Ethereum and Bitcoin, password confirmation, one shared optional phrase vault,
reusing the saved source for Taproot, duplicate protection, and mismatched BIP39 passphrases.
`node doctests/tree_table.mjs` checks legacy and seed-group organization.

Account rows show the derivation path and a copyable address, matching Keycard. Imported keys
without derivation metadata say “Not recorded”. Bitcoin groups show their account path and first
receiving address (0/0), derived from the saved public account key without unlocking a vault.
Test-chain previews use the testnet/signet address prefix.
