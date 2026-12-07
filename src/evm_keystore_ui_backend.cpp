#include "evm_keystore_ui_backend.h"

#include <QDebug>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QTimer>
#include <QSet>
#include <QFile>
#include <QUrl>

// The generated umbrella carrying `struct LogosModules`.
#include "logos_sdk.h"

namespace {

QJsonObject parseObject(const QString &reply)
{
    return QJsonDocument::fromJson(reply.toUtf8()).object();
}

QString compact(const QJsonValue &v)
{
    if (v.isArray())
        return QString::fromUtf8(QJsonDocument(v.toArray()).toJson(QJsonDocument::Compact));
    if (v.isObject())
        return QString::fromUtf8(QJsonDocument(v.toObject()).toJson(QJsonDocument::Compact));
    return {};
}

QString params(const QJsonObject &o)
{
    return QString::fromUtf8(QJsonDocument(o).toJson(QJsonDocument::Compact));
}

const QString kIntentsModule = QStringLiteral("intents_module");
constexpr int kIntentsCallMs = 10000;
// Within the time logos_host gives a closing module to finish.
#ifndef EVM_KEYSTORE_UNLOAD_CALL_MS
#define EVM_KEYSTORE_UNLOAD_CALL_MS 2000
#endif
constexpr int kUnloadCallMs = EVM_KEYSTORE_UNLOAD_CALL_MS;
// The intent this app asks for (metadata.json `uses`), and the two it provides (`provides`).
const QString kUnlockIntent = QStringLiteral("wallets.unlock");
const QString kManageIntent = QStringLiteral("evm.accounts.manage");
const QString kOpenIntent = QStringLiteral("keystore.accounts.open");
// The signer manager drops a request nobody has acknowledged after 5 minutes, unannounced
// (ABANDONED_OFFER_TTL): how often the ones waiting behind the sheet are checked.
#ifndef EVM_KEYSTORE_WAITING_CHECK_MS
#define EVM_KEYSTORE_WAITING_CHECK_MS 15000
#endif
constexpr int kWaitingCheckMs = EVM_KEYSTORE_WAITING_CHECK_MS;

} // namespace

void EvmKeystoreUiBackend::say(const QString &line)
{
    setLastError(lastError().isEmpty() ? line : lastError() + QLatin1Char('\n') + line);
}

bool EvmKeystoreUiBackend::ok(const QString &reply, const QString &context)
{
    const QJsonObject o = parseObject(reply);
    if (o.value(QStringLiteral("ok")).toBool())
        return true;
    QString e = o.value(QStringLiteral("error")).toString();
    if (e.isEmpty())
        e = QStringLiteral("the keystore refused the request");
    // "not authorized" is what a non-custodian gets. Say what that means rather than
    // repeating a string that reads like a bug.
    if (e == QLatin1String("not authorized"))
        e = QStringLiteral("this build is not the keystore's configured custodian, so it may "
                           "not change accounts");
    say(context.isEmpty() ? e : QStringLiteral("%1: %2").arg(context, e));
    return false;
}

bool EvmKeystoreUiBackend::okManager(const QString &reply, const QString &context)
{
    const QJsonObject o = parseObject(reply);
    if (o.value(QStringLiteral("ok")).toBool())
        return true;
    QString e = o.value(QStringLiteral("error")).toString();
    if (e.isEmpty())
        e = QStringLiteral("the signer manager refused the request");
    if (e == QLatin1String("not authorized"))
        e = QStringLiteral("this build is not the signer manager's configured custodian, so it may "
                           "not open wallets for apps");
    say(context.isEmpty() ? e : QStringLiteral("%1: %2").arg(context, e));
    return false;
}

bool EvmKeystoreUiBackend::read(const QString &key, const QString &reply, const QString &context)
{
    const bool good = ok(reply, context);
    m_reads[key] = good;
    return good;
}

void EvmKeystoreUiBackend::publishReads()
{
    setReadsJson(QString::fromUtf8(QJsonDocument(m_reads).toJson(QJsonDocument::Compact)));
}

void EvmKeystoreUiBackend::onContextReady()
{
    m_clock.start();
    // The account list changes under us when this UI is not the only thing running.
    modules().keystore_module.onAccounts_changed([this](int) {
        QTimer::singleShot(0, [this] { refresh(); });
    });
    // Requests from apps. Handles only; re-read off the IPC stack.
    modules().signer_manager_module.onAccess_requested([this](QString) {
        QTimer::singleShot(0, this, [this] { refreshAccess(); });
    });
    modules().signer_manager_module.onAccess_settled([this](QString handle, QString state) {
        QTimer::singleShot(0, this, [this, handle, state] { accessSettled(handle, state); });
    });
    // A device plugged in or out, or a signer added: its accounts are re-read.
    modules().signer_manager_module.onAccounts_changed([this](auto) {
        QTimer::singleShot(0, this, [this] { refreshAccess(); });
    });
    // A request settled: every module hears it, so only the newest unlock ask's handle is read.
    modules().bind_intents(kIntentsModule).onSettled([this](const QString &handle) {
        QTimer::singleShot(0, this, [this, handle] { fetchUnlockResult(handle); });
    });
    // intents_module keeps no request across a restart: lost, or back at a new generation, what
    // was open on the old one is gone (its README's "Restarts").
    modules().bind_intents(kIntentsModule).onSubscriptionStatus(
        [this](logos::SubStatus status, std::uint64_t generation) {
            QMetaObject::invokeMethod(this, [this, status, generation] {
                const bool back = status == logos::SubStatus::Armed;
                const bool renewed = back && m_intentsGeneration != 0 && generation != m_intentsGeneration;
                if (back)
                    m_intentsGeneration = generation;
                if (renewed || status == logos::SubStatus::Lost || status == logos::SubStatus::Abandoned)
                    intentsLost();
            }, Qt::QueuedConnection);
        });
    refresh();
}

void EvmKeystoreUiBackend::loadPhrases()
{
    const QString reply = modules().keystore_module.list_phrases();
    setPhrasesJson(read(QStringLiteral("phrases"), reply, QStringLiteral("kept phrases"))
                       ? compact(parseObject(reply).value(QStringLiteral("phrases")))
                       : QStringLiteral("[]"));
    publishReads();
}

QString EvmKeystoreUiBackend::importBitcoinWith(QJsonObject p)
{
    setLastError(QString());
    QString body = params(p);
    for (const QString &k : { QStringLiteral("phrase"), QStringLiteral("passphrase"), QStringLiteral("password"),
                              QStringLiteral("phrasePassword") })
        p.remove(k);
    const QString reply = modules().keystore_module.import_bitcoin(body);
    body.fill(QChar(0));
    if (!ok(reply, QStringLiteral("Bitcoin wallet")))
        return QString();
    refresh();
    return parseObject(reply).value(QStringLiteral("group")).toString();
}

QString EvmKeystoreUiBackend::importBitcoin(QString phrase, QString bip39Passphrase, QString family, QString chain,
                                            QString password, QString label, QString keepPhrasePassword)
{
    QJsonObject p;
    p[QStringLiteral("phrase")] = phrase;
    p[QStringLiteral("passphrase")] = bip39Passphrase;
    p[QStringLiteral("family")] = family;
    p[QStringLiteral("chain")] = chain;
    p[QStringLiteral("password")] = password;
    p[QStringLiteral("label")] = label;
    if (!keepPhrasePassword.isEmpty())
        p[QStringLiteral("keepPhrase")] = QJsonObject{ { QStringLiteral("password"), keepPhrasePassword } };
    phrase.fill(QChar(0));
    bip39Passphrase.fill(QChar(0));
    password.fill(QChar(0));
    keepPhrasePassword.fill(QChar(0));
    return importBitcoinWith(p);
}

QString EvmKeystoreUiBackend::importBitcoinFromKept(QString phraseId, QString phrasePassword, QString bip39Passphrase,
                                                    QString family, QString chain, QString password, QString label)
{
    QJsonObject p;
    p[QStringLiteral("keptPhrase")] = phraseId;
    p[QStringLiteral("phrasePassword")] = phrasePassword;
    p[QStringLiteral("passphrase")] = bip39Passphrase;
    p[QStringLiteral("family")] = family;
    p[QStringLiteral("chain")] = chain;
    p[QStringLiteral("password")] = password;
    p[QStringLiteral("label")] = label;
    phrasePassword.fill(QChar(0));
    bip39Passphrase.fill(QChar(0));
    password.fill(QChar(0));
    return importBitcoinWith(p);
}

QString EvmKeystoreUiBackend::showPhrase(QString phraseId, QString password)
{
    setLastError(QString());
    QJsonObject p;
    p[QStringLiteral("phrase")] = phraseId;
    p[QStringLiteral("password")] = password;
    QString body = params(p);
    password.fill(QChar(0));
    const QString reply = modules().keystore_module.show_phrase(body);
    body.fill(QChar(0));
    if (!ok(reply, QStringLiteral("show phrase")))
        return {};
    return parseObject(reply).value(QStringLiteral("words")).toString();
}

bool EvmKeystoreUiBackend::forgetPhrase(QString phraseId)
{
    setLastError(QString());
    QJsonObject p;
    p[QStringLiteral("phrase")] = phraseId;
    const bool good = ok(modules().keystore_module.forget_phrase(params(p)), QStringLiteral("forget phrase"));
    refresh();
    return good;
}

bool EvmKeystoreUiBackend::forgetDeviceWallet(QString signer, QString account)
{
    if (closing("forget_device_wallet"))
        return false;
    setLastError(QString());
    QJsonObject p;
    p[QStringLiteral("signer")] = signer;
    p[QStringLiteral("account")] = account;
    const bool good = ok(modules().keystore_module.forget_device_wallet(params(p)), QStringLiteral("forget device wallet"));
    refreshAccess();
    return good;
}

QString EvmKeystoreUiBackend::walletDescriptors(QString group)
{
    setLastError(QString());
    QJsonObject p;
    p[QStringLiteral("group")] = group;
    const QString reply = modules().keystore_module.account_descriptors(params(p));
    if (!ok(reply, QStringLiteral("descriptor")))
        return {};
    QJsonObject o = parseObject(reply);
    o.remove(QStringLiteral("ok"));
    return compact(o);
}

void EvmKeystoreUiBackend::refreshAccess()
{
    if (closing("signer manager read"))
        return;
    // Any named module may list accounts: the ones a signer other than the keystore offers.
    QJsonArray devices;
    for (const QJsonValue &a : parseObject(modules().signer_manager_module.accounts())
                                   .value(QStringLiteral("accounts")).toArray())
        if (a.toObject().value(QStringLiteral("signer")).toString() != QLatin1String("keystore_module"))
            devices.append(a);
    setDeviceAccountsJson(compact(devices));
    // One row per wallet for an app's open, whichever signers hold it. A failed read keeps the last.
    const QJsonObject roster = parseObject(modules().signer_manager_module.roster());
    if (roster.value(QStringLiteral("ok")).toBool()) {
        QJsonArray bitcoin;
        for (const QJsonValue &e : roster.value(QStringLiteral("accounts")).toArray()) {
            const QString family = e.toObject().value(QStringLiteral("family")).toString();
            if (family == QLatin1String("bitcoin") || family == QLatin1String("bitcoin_taproot"))
                bitcoin.append(e);
        }
        setBitcoinRosterJson(compact(bitcoin));
    }
    // Which of them have a database key here: the first open of one sets its password.
    setDeviceWalletsJson(compact(parseObject(modules().keystore_module.device_wallets())
                                     .value(QStringLiteral("wallets")).toArray()));

    const QJsonObject id = parseObject(modules().signer_manager_module.caller_identity());
    const QString me = id.value(QStringLiteral("identity")).toString();
    const bool custodian = !me.isEmpty()
        && id.value(QStringLiteral("custodians")).toArray().contains(QJsonValue(me));
    setIsManagerCustodian(custodian);
    if (!custodian) {
        setAccessJson(QStringLiteral("[]"));
        setOpenJson(QStringLiteral("[]"));
        // The manager answered, and not as a custodian: nothing here can decide them now. Every
        // ask waiting hears so, and the sheet closes.
        if (!me.isEmpty()) {
            for (const std::string &handle : m_access.handles())
                answerAccess(QString::fromStdString(handle), false, QStringLiteral("failed"));
            setAccessShownJson(QStringLiteral("{}"));
        }
        return;
    }
    const QJsonObject q = parseObject(modules().signer_manager_module.access_requests());
    setAccessJson(compact(q.value(QStringLiteral("requests")).toArray()));
    const QJsonObject o = parseObject(modules().signer_manager_module.open_accounts());
    setOpenJson(compact(o.value(QStringLiteral("open")).toArray()));
    // A request that settled elsewhere leaves the screen with it.
    const QString shown = parseObject(accessShownJson()).value(QStringLiteral("handle")).toString();
    if (!shown.isEmpty()) {
        bool still = false;
        for (const QJsonValue &r : q.value(QStringLiteral("requests")).toArray())
            still = still || r.toObject().value(QStringLiteral("handle")).toString() == shown;
        if (!still)
            setAccessShownJson(QStringLiteral("{}"));
    }
}

bool EvmKeystoreUiBackend::showAccess(QString handle)
{
    if (closing("acknowledge_access"))
        return false;
    setLastError(QString());
    const QString reply = modules().signer_manager_module.acknowledge_access(handle);
    if (!okManager(reply, QStringLiteral("open the request"))) {
        setAccessShownJson(QStringLiteral("{}"));
        return false;
    }
    QJsonObject shown = parseObject(reply);
    shown.remove(QStringLiteral("ok"));
    setAccessShownJson(compact(shown));
    return true;
}

bool EvmKeystoreUiBackend::approveAccess(QString handle, QString bundleId, QString group, QString password)
{
    if (closing("approve_access")) {
        password.fill(QChar(0));
        return false;
    }
    setLastError(QString());
    // Only what is on screen, and refused before the password is used for anything else.
    const QJsonObject shown = parseObject(accessShownJson());
    if (handle.isEmpty() || shown.value(QStringLiteral("handle")).toString() != handle
        || shown.value(QStringLiteral("bundle_id")).toString() != bundleId) {
        say(QStringLiteral("That is not the request on screen."));
        password.fill(QChar(0));
        return false;
    }
    QJsonObject p;
    p[QStringLiteral("handle")] = handle;
    p[QStringLiteral("bundle_id")] = bundleId;
    p[QStringLiteral("password")] = password;
    if (!group.isEmpty())
        p[QStringLiteral("group")] = group;
    QString body = params(p);
    password.fill(QChar(0));
    m_deciding.append(handle);
    const bool good = okManager(modules().signer_manager_module.approve_access(body), QString());
    m_deciding.removeOne(handle);
    body.fill(QChar(0));
    if (good) {
        setAccessShownJson(QStringLiteral("{}"));
        setStatusText(QStringLiteral("Done for %1").arg(shown.value(QStringLiteral("requester")).toString()));
        answerAccess(handle, true, QString());
    } else if (m_unloading) {
        // The app began closing meanwhile and left this one to the call: not opened, put off.
        answerAccess(handle, false, QStringLiteral("cancelled"));
    }
    refreshAccess();
    unloadStepDone();
    return good;
}

bool EvmKeystoreUiBackend::rejectAccess(QString handle)
{
    if (closing("reject_access"))
        return false;
    setLastError(QString());
    const bool good = modules().signer_manager_module.reject_access(handle);
    if (good)
        setAccessShownJson(QStringLiteral("{}"));
    // The person said no, whatever the manager answered: `cancelled`, the refusal intents_module
    // passes on (it turns any other into `failed`), as the Signer app answers one.
    answerAccess(handle, false, QStringLiteral("cancelled"));
    refreshAccess();
    return good;
}

void EvmKeystoreUiBackend::dismissAccess(QString handle)
{
    // Closed undecided (Not now, Escape, a tap outside, a drag down): the request stays with the
    // manager, and its asker hears it was put off.
    if (!handle.isEmpty() && handle == parseObject(accessShownJson()).value(QStringLiteral("handle")).toString()) {
        answerAccess(handle, false, QStringLiteral("cancelled"));
        setAccessShownJson(QStringLiteral("{}"));
    }
    // One being chosen meanwhile is its chooser's to finish.
    if (m_sheet == Sheet::Choosing)
        return;
    m_sheet = Sheet::Free;
    showNextAccess();
}

// ── intents_module ──────────────────────────────────────────────────────────────────────

QString EvmKeystoreUiBackend::deliver(const QString &dispatch, const QString &intent,
                                      const QString &paramsJson, const QString &requester)
{
    // The unload is done: nothing waits for an answer now, so one taken might never go out.
    if (m_unloadDone) {
        qInfo().noquote() << "evm_keystore_ui: the app has closed;" << intent << dispatch << "is refused";
        return QStringLiteral("{\"ok\":false}");
    }
    if (intent == QLatin1String("evm.accounts.manage")) {
        // Arriving is the request: Basecamp brings this app forward. Answered ok even when this
        // build is not the custodian; what can change here is the view's to say.
        qInfo().noquote() << "evm_keystore_ui: evm.accounts.manage for" << requester;
        // Counted until its answer has ended, so an unload waits for it, from here on.
        ++m_open;
        // A hand-off: one try, its failure logged. The app closing by then shows nothing: failed.
        QTimer::singleShot(0, this, [this, dispatch] {
            if (m_unloading)
                respondIntent(dispatch, kManageIntent, false, QStringLiteral("failed"), 1, kUnloadCallMs);
            else
                respondIntent(dispatch, kManageIntent, true, QString(), 1);
        });
        return QStringLiteral("{\"ok\":true}");
    }
    if (intent == QLatin1String("keystore.accounts.open")) {
        const QString handle = parseObject(paramsJson).value(QStringLiteral("handle")).toString();
        // Taken at once; the manager is asked after this call returns. Counted as above.
        ++m_open;
        QTimer::singleShot(0, this, [this, dispatch, handle, requester] {
            openDelivered(dispatch, handle, requester);
        });
        return QStringLiteral("{\"ok\":true}");
    }
    return QStringLiteral("{\"ok\":false}");
}

void EvmKeystoreUiBackend::openDelivered(const QString &dispatch, const QString &handle,
                                         const QString &requester)
{
    // The app is closing, or began to while the manager was asked: answered as the asks waiting
    // were, not put on screen.
    const auto closed = [&] {
        qInfo().noquote() << "evm_keystore_ui: the app is closing; keystore.accounts.open for" << requester
                          << "is answered cancelled";
        respondIntent(dispatch, kOpenIntent, false, QStringLiteral("cancelled"), 1, kUnloadCallMs);
    };
    if (m_unloading) {
        closed();
        return;
    }
    expireAccess();
    const bool held = !handle.isEmpty() && heldAccess(handle);
    if (m_unloading) {
        closed();
        return;
    }
    // A handle the manager doesn't hold is refused before anything on screen changes: no app
    // ends another's request by naming a wrong one.
    if (!held) {
        qInfo().noquote() << "evm_keystore_ui: keystore.accounts.open for" << requester
                          << "names no request the manager holds";
        respondIntent(dispatch, kOpenIntent, false, QStringLiteral("bad_request"));
        return;
    }
    // Asked for again while an earlier ask waits on it: the earlier one is answered when the
    // request is decided, and this one is refused, so it disturbs nothing.
    if (m_access.contains(handle.toStdString())) {
        qInfo().noquote() << "evm_keystore_ui: keystore.accounts.open for" << requester << "is already asked for";
        respondIntent(dispatch, kOpenIntent, false, QStringLiteral("bad_request"));
        return;
    }
    m_access.add(handle.toStdString(), dispatch.toStdString(), m_clock.elapsed());
    // Never swapped under the person: it waits until the sheet on screen closes.
    if (accessShowing()) {
        qInfo().noquote() << "evm_keystore_ui: keystore.accounts.open for" << requester
                          << "waits behind the request on screen";
        watchWaitingAccess();
        return;
    }
    // Claimed before the manager is asked: one delivered during that call waits behind it.
    m_sheet = Sheet::Choosing;
    if (presentAccess(handle)) {
        qInfo().noquote() << "evm_keystore_ui: keystore.accounts.open for" << requester << "is on screen";
        return;
    }
    m_sheet = Sheet::Free;
    showNextAccess();
}

bool EvmKeystoreUiBackend::presentAccess(const QString &handle)
{
    if (!showAccess(handle)) {
        qInfo().noquote() << "evm_keystore_ui: the manager won't show" << handle;
        answerAccess(handle, false, QStringLiteral("bad_request"));
        return false;
    }
    m_sheet = Sheet::Up;
    emit accessRequested(handle);
    return true;
}

void EvmKeystoreUiBackend::showNextAccess()
{
    if (closing("acknowledge_access"))
        return;
    expireAccess();
    if (accessShowing())
        return;
    // Claimed while the next is picked: the manager's calls run the event loop, and one
    // delivered meanwhile waits its turn.
    m_sheet = Sheet::Choosing;
    while (!m_access.empty()) {
        const QString next = QString::fromStdString(m_access.handles().front());
        // Settled while it waited, and not heard of yet: put off, as far as this app knows. A read
        // the manager doesn't answer leaves it to the acknowledgement below.
        const std::optional<QSet<QString>> held = heldAccessHandles();
        if (held && !held->contains(next)) {
            answerAccess(next, false, QStringLiteral("cancelled"));
            continue;
        }
        // Answered during that call.
        if (!m_access.contains(next.toStdString()))
            continue;
        if (presentAccess(next)) {
            qInfo().noquote() << "evm_keystore_ui: the next keystore.accounts.open is on screen";
            watchWaitingAccess();
            return;
        }
    }
    m_sheet = Sheet::Free;
}

void EvmKeystoreUiBackend::watchWaitingAccess()
{
    if (m_watchingWaiting || m_unloading)
        return;
    m_watchingWaiting = true;
    QTimer::singleShot(kWaitingCheckMs, this, [this] {
        m_watchingWaiting = false;
        checkWaitingAccess();
    });
}

void EvmKeystoreUiBackend::checkWaitingAccess()
{
    if (m_unloading)
        return;
    expireAccess();
    const QString shown = parseObject(accessShownJson()).value(QStringLiteral("handle")).toString();
    QStringList waiting;
    for (const std::string &h : m_access.handles())
        if (QString::fromStdString(h) != shown)
            waiting << QString::fromStdString(h);
    if (waiting.isEmpty())
        return;
    // Unanswered, the manager says nothing about them: this check doesn't count.
    const std::optional<QSet<QString>> held = heldAccessHandles();
    if (!held) {
        watchWaitingAccess();
        return;
    }
    QSet<QString> missing;
    for (const QString &h : waiting) {
        if (held->contains(h))
            continue;
        if (!m_missingOnce.contains(h)) {
            missing.insert(h);
            continue;
        }
        qInfo().noquote() << "evm_keystore_ui: the manager dropped" << h << "while it waited; it is put off";
        answerAccess(h, false, QStringLiteral("cancelled"));
    }
    m_missingOnce = missing;
    watchWaitingAccess();
}

void EvmKeystoreUiBackend::expireAccess()
{
    for (const std::string &gone : m_access.expire(m_clock.elapsed())) {
        qInfo().noquote() << "evm_keystore_ui: a keystore.accounts.open delivery passed intents_module's backstop"
                          << QString::fromStdString(gone);
        deliveryEnded();
    }
}

bool EvmKeystoreUiBackend::accessShowing() const
{
    return m_sheet != Sheet::Free || !parseObject(accessShownJson()).value(QStringLiteral("handle")).toString().isEmpty();
}

void EvmKeystoreUiBackend::accessSettled(const QString &handle, const QString &state)
{
    // Opened by another custodian too: the asker hears what the manager did.
    if (state == QLatin1String("approved"))
        answerAccess(handle, true, QString());
    else
        answerAccess(handle, false, QStringLiteral("cancelled"));
    refreshAccess();
}

bool EvmKeystoreUiBackend::heldAccess(const QString &handle)
{
    const std::optional<QSet<QString>> held = heldAccessHandles();
    return held && held->contains(handle);
}

std::optional<QSet<QString>> EvmKeystoreUiBackend::heldAccessHandles()
{
    const QJsonObject q = parseObject(modules().signer_manager_module.access_requests());
    if (!q.value(QStringLiteral("ok")).toBool())
        return std::nullopt;
    QSet<QString> held;
    for (const QJsonValue &r : q.value(QStringLiteral("requests")).toArray())
        held.insert(r.toObject().value(QStringLiteral("handle")).toString());
    return held;
}

void EvmKeystoreUiBackend::answerAccess(const QString &handle, bool ok, const QString &error)
{
    const QString dispatch = QString::fromStdString(m_access.take(handle.toStdString()));
    if (m_unloading)
        respondIntent(dispatch, kOpenIntent, ok, error, 1, kUnloadCallMs);
    else
        respondIntent(dispatch, kOpenIntent, ok, error);
}

bool EvmKeystoreUiBackend::respondIntent(const QString &dispatch, const QString &intent, bool ok,
                                         const QString &error, int attempts, int timeoutMs)
{
    if (dispatch.isEmpty())
        return false;
    if (!isContextReady()) {
        deliveryEnded();
        return false;
    }
    const QString why = ok ? QString() : error;
    const int callMs = timeoutMs > 0 ? timeoutMs : kIntentsCallMs;
    // The answer stays here, in these calls, until intents_module has replied (intent_answer.h).
    intent_answer::send(
        [this, dispatch, ok, why, callMs](int, intent_answer::Reply reply) {
            modules().bind_intents(kIntentsModule).respondAsyncResult(dispatch, ok, QStringLiteral("{}"), why,
                [reply](logos::AsyncResult<QString> r) {
                    const bool answered = r.ok() && !r.value.isEmpty();
                    reply(answered, answered && parseObject(r.value).value(QStringLiteral("ok")).toBool());
                },
                Timeout(callMs));
        },
        [this](int delayMs, std::function<void()> fn) { QTimer::singleShot(delayMs, this, std::move(fn)); },
        [this, dispatch, intent, ok, why](intent_answer::Outcome outcome, int calls) {
            const QString answer = ok ? QStringLiteral("ok") : why;
            if (outcome == intent_answer::Outcome::Refused)
                qInfo().noquote() << QStringLiteral("evm_keystore_ui: intents_module did not take the answer "
                                                    "(%1) to %2 %3; not sent again").arg(answer, intent, dispatch);
            else if (outcome == intent_answer::Outcome::Unanswered)
                qWarning().noquote() << QStringLiteral("evm_keystore_ui: intents_module did not reply to the "
                                                       "answer (%1) to %2 %3 after %4 tries")
                                            .arg(answer, intent, dispatch).arg(calls);
            deliveryEnded();
        },
        attempts);
    return true;
}

// ── wallets.unlock, asked of the Signer app ─────────────────────────────────────────────

void EvmKeystoreUiBackend::askUnlock()
{
    if (closing("wallets.unlock request"))
        return;
    withdrawUnlock();
    const int ask = ++m_unlockAsk;
    setUnlockAsk(QStringLiteral("asking"));
    if (!isContextReady()) {
        setUnlockAsk(QStringLiteral("refused"), QStringLiteral("unavailable"));
        return;
    }
    // This keystore's wallets only: the Signer app takes them one after another.
    const QJsonObject p{ { QStringLiteral("seeds"), QJsonDocument::fromJson(lockedSeedsJson().toUtf8()).array() },
                         { QStringLiteral("signer"), QStringLiteral("keystore_module") } };
    ++m_asksOut;
    modules().bind_intents(kIntentsModule).requestAsyncResult(kUnlockIntent, params(p),
        [this, ask](logos::AsyncResult<QString> reply) {
            --m_asksOut;
            const QJsonObject r = parseObject(reply.value);
            const bool taken = reply.ok() && r.value(QStringLiteral("ok")).toBool();
            const QString handle = r.value(QStringLiteral("handle")).toString();
            const QString receipt = r.value(QStringLiteral("receipt")).toString();
            if (m_unloading || ask != m_unlockAsk) {
                // The app is closing, or a newer ask replaced it before intents_module answered:
                // withdraw it too.
                if (taken)
                    withdraw(handle, receipt);
                unloadStepDone();
                return;
            }
            if (!taken) {
                const QString error = r.value(QStringLiteral("error")).toString();
                setUnlockAsk(QStringLiteral("refused"), error.isEmpty() ? QStringLiteral("failed") : error);
                return;
            }
            m_unlockHandle = handle;
            m_unlockReceipt = receipt;
            setUnlockAsk(QStringLiteral("waiting"));
            fetchUnlockResult(handle);   // it may have settled before this reply
        },
        Timeout(kIntentsCallMs));
}

void EvmKeystoreUiBackend::fetchUnlockResult(const QString &handle)
{
    if (handle.isEmpty() || handle != m_unlockHandle || !isContextReady())
        return;
    modules().bind_intents(kIntentsModule).resultAsyncResult(handle, m_unlockReceipt,
        [this, handle](logos::AsyncResult<QString> reply) {
            // Withdrawn, replaced or already read meanwhile: this one has had its outcome.
            if (handle != m_unlockHandle)
                return;
            const QJsonObject r = parseObject(reply.value);
            const bool read = reply.ok() && r.value(QStringLiteral("ok")).toBool();
            if (read && r.value(QStringLiteral("state")).toString() != QStringLiteral("settled"))
                return;   // still open: settled() comes later
            if (!read) {
                // intents_module lost it (a restart answers unknown_handle) or didn't answer.
                const QString error = r.value(QStringLiteral("error")).toString();
                withdrawUnlock();
                unlockEndedUnknown(error.isEmpty() ? QStringLiteral("failed") : error);
                return;
            }
            m_unlockHandle.clear();
            m_unlockReceipt.clear();
            const QJsonObject result = r.value(QStringLiteral("result")).toObject();
            if (result.value(QStringLiteral("ok")).toBool()) {
                qInfo().noquote() << "evm_keystore_ui: wallets.unlock is met; reading the keystore again";
                setUnlockAsk(QStringLiteral("ok"));
                refresh();
                return;
            }
            const QString error = result.value(QStringLiteral("error")).toString();
            if (error == QStringLiteral("cancelled"))
                setUnlockAsk(error, error);
            else
                unlockEndedUnknown(error.isEmpty() ? QStringLiteral("failed") : error);
        },
        Timeout(kIntentsCallMs));
}

void EvmKeystoreUiBackend::unlockEndedUnknown(const QString &error)
{
    setUnlockAsk(QStringLiteral("error"), error);
    qInfo().noquote() << QStringLiteral("evm_keystore_ui: wallets.unlock ended as %1, which may cover an "
                                        "unlock; reading the keystore again").arg(error);
    refresh();
}

bool EvmKeystoreUiBackend::withdrawUnlock()
{
    if (m_unlockHandle.isEmpty() || !isContextReady())
        return false;
    // The provider isn't told: what it shows stays up, and its answer is dropped.
    withdraw(m_unlockHandle, m_unlockReceipt);
    m_unlockHandle.clear();
    m_unlockReceipt.clear();
    return true;
}

void EvmKeystoreUiBackend::withdraw(const QString &handle, const QString &receipt)
{
    ++m_asksOut;
    modules().bind_intents(kIntentsModule).cancelAsync(handle, receipt,
        [this](QString) {
            --m_asksOut;
            unloadStepDone();
        },
        Timeout(m_unloading ? kUnloadCallMs : kIntentsCallMs));
}

void EvmKeystoreUiBackend::intentsLost()
{
    // Its dispatches went with it: nobody is left to hear an answer. A request on screen stays
    // there, the manager's to decide.
    for (const std::string &handle : m_access.handles()) {
        m_access.take(handle);
        deliveryEnded();
    }
    if (m_unlockHandle.isEmpty())
        return;
    qInfo().noquote() << "evm_keystore_ui: intents_module restarted; the open wallets.unlock ask ends as failed";
    m_unlockHandle.clear();
    m_unlockReceipt.clear();
    unlockEndedUnknown(QStringLiteral("failed"));
}

void EvmKeystoreUiBackend::setUnlockAsk(const QString &state, const QString &error)
{
    QJsonObject o{ { QStringLiteral("ask"), m_unlockAsk }, { QStringLiteral("state"), state } };
    if (!error.isEmpty())
        o.insert(QStringLiteral("error"), error);
    setUnlockAskJson(params(o));
}

LogosShutdown EvmKeystoreUiBackend::aboutToUnload()
{
    // Nothing new starts. The asks waiting on the person hear the app closed, as with Not now; an
    // unlock still open is withdrawn.
    m_unloading = true;
    // Except one being opened: that call's outcome is its answer (approveAccess).
    for (const std::string &handle : m_access.handles())
        if (!m_deciding.contains(QString::fromStdString(handle)))
            respondIntent(QString::fromStdString(m_access.take(handle)), kOpenIntent, false,
                          QStringLiteral("cancelled"), 1, kUnloadCallMs);
    withdrawUnlock();
    // An approve_access still under way then has an outcome nobody knows: failed, and not waited for.
    if (!m_deciding.isEmpty())
        QTimer::singleShot(kUnloadCallMs, this, [this] {
            if (m_deciding.isEmpty() || m_unloadDone)
                return;
            m_decidingAbandoned = true;
            for (const QString &handle : m_deciding)
                answerAccess(handle, false, QStringLiteral("failed"));
            unloadStepDone();
        });
    // Every delivery taken counts until its answer has ended: those just sent, answers sent before
    // and their retries, one deliver() took whose turn hasn't come, and one whose call to the
    // manager is under way. So does an unlock ask intents_module hasn't replied to: withdrawn once
    // it has, if it was taken, and an approve_access under way, for up to kUnloadCallMs.
    if (m_open == 0 && m_asksOut == 0 && m_deciding.isEmpty()) {
        m_unloadDone = true;
        return LogosShutdown::Synchronous;
    }
    qInfo().noquote() << "evm_keystore_ui: the app is closing; it waits for" << m_open << "answers and"
                      << m_asksOut << "unlock asks";
    m_unloadWaits = true;
    return LogosShutdown::Asynchronous;
}

void EvmKeystoreUiBackend::deliveryEnded()
{
    if (m_open > 0)
        --m_open;
    unloadStepDone();
}

void EvmKeystoreUiBackend::unloadStepDone()
{
    if (m_unloadWaits && m_open == 0 && m_asksOut == 0 && (m_deciding.isEmpty() || m_decidingAbandoned)) {
        m_unloadWaits = false;
        m_unloadDone = true;
        unloadFinished();
    }
}

bool EvmKeystoreUiBackend::closing(const char *what) const
{
    if (m_unloading)
        qInfo().noquote() << "evm_keystore_ui: the app is closing; no" << what << "is started";
    return m_unloading;
}

bool EvmKeystoreUiBackend::closeWallet(QString module, QString group)
{
    if (closing("close_account"))
        return false;
    setLastError(QString());
    QJsonObject p;
    p[QStringLiteral("group")] = group;
    p[QStringLiteral("module")] = module;
    const bool good =
        okManager(modules().signer_manager_module.close_account(params(p)), QStringLiteral("close"));
    refreshAccess();
    return good;
}

void EvmKeystoreUiBackend::loadIdentity()
{
    const QString reply = modules().keystore_module.caller_identity();
    const QJsonObject o = parseObject(reply);
    setIdentityJson(QString::fromUtf8(QJsonDocument(o).toJson(QJsonDocument::Compact)));

    // Say plainly whether we hold the role, instead of letting every mutation fail
    // mysteriously one screen later.
    const QString me = o.value(QStringLiteral("identity")).toString();
    const QJsonArray custodians = o.value(QStringLiteral("custodians")).toArray();
    setIsCustodian(!me.isEmpty() && custodians.contains(QJsonValue(me)));
}

void EvmKeystoreUiBackend::loadAccounts()
{
    // A refused read clears what it feeds, like the wallet reads below. The listing can now
    // fail — an unreadable keystore directory refuses instead of answering "no accounts" —
    // and leaving the previous list on screen would show accounts with a confidence the
    // keystore has just withdrawn, next to an error saying it could not read them.
    const QString accounts = modules().keystore_module.list_accounts();
    setAccountsJson(read(QStringLiteral("accounts"), accounts, QStringLiteral("accounts"))
                        ? compact(parseObject(accounts).value(QStringLiteral("accounts")))
                        : QStringLiteral("[]"));

    const QString labels = modules().keystore_module.get_labels();
    setLabelsJson(read(QStringLiteral("labels"), labels, QStringLiteral("labels"))
                      ? compact(parseObject(labels).value(QStringLiteral("labels")))
                      : QStringLiteral("{}"));
    publishReads();
}

void EvmKeystoreUiBackend::loadGroups()
{
    // A refused read clears what it feeds. Leaving the previous answer on screen would say
    // "no wallets" or "these wallets" with the same confidence the keystore just withdrew.
    const QString groups = modules().keystore_module.list_groups();
    const bool groupsRead = read(QStringLiteral("groups"), groups, QStringLiteral("wallets"));
    setGroupsJson(groupsRead ? compact(parseObject(groups).value(QStringLiteral("groups")))
                             : QStringLiteral("[]"));
    setLockedWallets(groupsRead ? parseObject(groups).value(QStringLiteral("lockedWallets")).toInt() : 0);
    setLockedSeedsJson(groupsRead ? compact(parseObject(groups).value(QStringLiteral("lockedSeeds")))
                                  : QStringLiteral("[]"));
    // An older keystore names none: an array either way.
    setAddAgainJson(groupsRead ? compact(parseObject(groups).value(QStringLiteral("addAgain")).toArray())
                               : QStringLiteral("[]"));
    setEmptyWalletsJson(groupsRead ? compact(parseObject(groups).value(QStringLiteral("emptyWallets")).toArray())
                                   : QStringLiteral("[]"));

    const QString provenance = modules().keystore_module.get_provenance();
    setProvenanceJson(read(QStringLiteral("provenance"), provenance, QStringLiteral("provenance"))
                          ? compact(parseObject(provenance).value(QStringLiteral("accounts")))
                          : QStringLiteral("{}"));

    // Its own document, so a wallet whose record is gone keeps its name — and an unreadable
    // one refuses here rather than answering that nothing is named.
    const QString names = modules().keystore_module.get_group_labels();
    setWalletNamesJson(read(QStringLiteral("walletNames"), names, QStringLiteral("wallet names"))
                           ? compact(parseObject(names).value(QStringLiteral("labels")))
                           : QStringLiteral("{}"));

    // Read from the key directory alone, so it survives an unreadable groups.json. Without
    // it a whole-wallet key whose record is gone could not be named, and so never deleted.
    // The whole reply is carried: `staged` and `unexplained` are what the keystore can't explain,
    // and what can't be named can't be checked or removed.
    const QString keys = modules().keystore_module.list_derivation_keys();
    QJsonObject dir;
    if (read(QStringLiteral("derivationKeys"), keys, QStringLiteral("derivation keys"))) {
        const QJsonObject r = parseObject(keys);
        for (const QString &k : { QStringLiteral("groups"), QStringLiteral("staged"),
                                  QStringLiteral("unexplained") })
            dir[k] = r.value(k).toArray();
    }
    setKeyDirectoryJson(compact(dir));

    // Not a read that refuses the screen: a keystore with no answer offers nothing to move, and
    // one that refuses carries its reason to the notice.
    const QJsonObject older = parseObject(modules().keystore_module.older_keystore());
    setOlderKeystoreJson(older.isEmpty() ? QStringLiteral("{}") : compact(older));
    publishReads();
}

void EvmKeystoreUiBackend::refresh()
{
    if (closing("keystore read"))
        return;
    setBusy(true);
    setLastError(QString());
    loadIdentity();
    loadAccounts();
    loadGroups();
    loadPhrases();
    refreshAccess();
    setStatusText(isCustodian() ? QStringLiteral("Ready")
                                : QStringLiteral("Not the configured custodian"));
    setBusy(false);
}

QString EvmKeystoreUiBackend::generateMnemonic(int words)
{
    setLastError(QString());
    const QString reply = modules().keystore_module.create_mnemonic(words);
    if (!ok(reply, QStringLiteral("generate")))
        return {};
    return parseObject(reply).value(QStringLiteral("phrase")).toString();
}

bool EvmKeystoreUiBackend::importMnemonicWith(QJsonObject p, QString accountPassword, QString groupPassword,
                                              bool derivable, QString groupLabel)
{
    setLastError(QString());
    p[QStringLiteral("password")] = accountPassword;
    // The wallet's name, kept whichever storage is chosen: a group record is written for both,
    // and this is the only moment the keystore accepts one.
    p[QStringLiteral("groupLabel")] = groupLabel;
    // An import always creates the wallet's FIRST account; further ones come from
    // deriveNextAccount, which is the only thing that knows which indices are taken.
    p[QStringLiteral("storage")] = derivable ? QStringLiteral("extkey") : QStringLiteral("plain");
    if (derivable)
        p[QStringLiteral("groupPassword")] = groupPassword;
    QString body = params(p);
    for (const QString &k : { QStringLiteral("phrase"), QStringLiteral("passphrase"), QStringLiteral("password"),
                              QStringLiteral("phrasePassword"), QStringLiteral("keepPhrase"),
                              QStringLiteral("groupPassword") })
        p.remove(k);
    accountPassword.fill(QChar(0));
    groupPassword.fill(QChar(0));
    const bool good = ok(modules().keystore_module.import_mnemonic(body), QString());
    body.fill(QChar(0));
    if (good)
        refresh();
    return good;
}

QString EvmKeystoreUiBackend::previewSource(QString paramsJson)
{
    setLastError(QString());
    const auto reply = modules().keystore_module.preview_mnemonic(paramsJson);
    paramsJson.fill(QChar(0));
    if (!ok(reply, QStringLiteral("preview"))) return {};
    return compact(parseObject(reply).value(QStringLiteral("addresses")));
}

QString EvmKeystoreUiBackend::saveAccounts(QString paramsJson)
{
    setLastError(QString());
    auto p = parseObject(paramsJson);
    paramsJson.fill(QChar(0));
    const auto rows = p.take(QStringLiteral("selected")).toArray();
    const bool keep = p.take(QStringLiteral("keepRecovery")).toBool();
    auto password = p.value(QStringLiteral("password")).toString();
    auto source = p.value(QStringLiteral("source")).toObject();
    // The wallet's name, kept for a new phrase; each account file has its own, empty by default.
    const auto walletName = p.value(QStringLiteral("walletName")).toString().trimmed();
    QJsonArray saved;
    QJsonArray groups;
    QString keptId = source.value(QStringLiteral("keptPhrase")).toString();
    auto result = [&]() {
        password.fill(QChar(0)); source = {}; p = {};
        const auto error = lastError();
        refresh();
        if (!error.isEmpty()) say(error);
        return compact(QJsonObject{{"saved", saved}, {"groups", groups}, {"keptPhrase", keptId}, {"error", error}});
    };
    if (rows.isEmpty() || rows.size() > 20 || password.isEmpty()) {
        say(QStringLiteral("Choose 1–20 accounts and a password for the new files."));
        return result();
    }
    // Added to a wallet, new files take its password: one that opens none of its files is refused.
    const QString wallet = p.take(QStringLiteral("wallet")).toString();
    if (!wallet.isEmpty()) {
        QString body = params(QJsonObject{{"seed", wallet}, {"password", password}});
        const QString reply = modules().keystore_module.opens_wallet(body);
        body.fill(QChar(0));
        if (!ok(reply, QStringLiteral("check the wallet's password")))
            return result();
        if (!parseObject(reply).value(QStringLiteral("opens")).toBool()) {
            say(QStringLiteral("That isn't this wallet's password. New accounts take the password "
                               "its other accounts use."));
            return result();
        }
    }
    // Validate the entire selection before writing. In particular, existing files must
    // never be overwritten or re-encrypted just because the same phrase was imported.
    QSet<QString> seen;
    for (const auto &value : rows) {
        const auto row = value.toObject();
        const auto key = row.value("key").toString();
        auto request = source;
        request["family"] = row.value("family"); request["chain"] = row.value("chain");
        request["account"] = row.value("account"); request["from"] = row.value("index"); request["count"] = 1;
        auto body = params(request);
        const auto reply = modules().keystore_module.preview_mnemonic(body);
        body.fill(QChar(0)); request = {};
        if (!ok(reply, QStringLiteral("check selection"))) return result();
        const auto checked = parseObject(reply).value("addresses").toArray();
        if (checked.size() != 1 || checked.first().toObject().value("address") != row.value("address")
            || checked.first().toObject().value("path") != row.value("path")
            || checked.first().toObject().value("present").toBool() || key.isEmpty() || seen.contains(key)) {
            say(QStringLiteral("An account is already saved or the selection changed. Return to Choose accounts and refresh it."));
            return result();
        }
        seen.insert(key);
    }
    for (const auto &value : rows) {
        const auto row = value.toObject();
        auto request = source;
        request["password"] = password;
        request["storage"] = "plain";
        const auto name = row.value(QStringLiteral("name")).toString().trimmed();
        const bool bitcoin = row.value("family").toString() != "evm";
        // A Bitcoin account's name is its file's; an EVM account's is its address's, set below.
        if (bitcoin) request["label"] = name;
        request["walletName"] = walletName;
        request["family"] = row.value("family"); request["chain"] = row.value("chain");
        request["account"] = row.value("account"); request["bip44Account"] = row.value("account");
        request["accountIndex"] = row.value("index");
        if (keep && keptId.isEmpty()) request["keepPhrase"] = QJsonObject{{"password", password}};
        auto body = params(request);
        const auto reply = bitcoin ? modules().keystore_module.import_bitcoin(body)
                                   : modules().keystore_module.import_mnemonic(body);
        body.fill(QChar(0)); request = {};
        if (!ok(reply, QStringLiteral("save account"))) break;
        saved.append(row.value("key"));
        // The label the card and the Signer app show; a refusal leaves the account saved, unnamed.
        if (!bitcoin && !name.isEmpty())
            ok(modules().keystore_module.set_label(parseObject(reply).value("address").toString(), name, password),
               QStringLiteral("name the account"));
        const auto group = parseObject(reply).value("group").toString();
        if (!group.isEmpty()) groups.append(group);
        if (keep && keptId.isEmpty()) {
            keptId = parseObject(reply).value("phrase").toString();
            if (!keptId.isEmpty()) {
                source.remove("phrase"); source["keptPhrase"] = keptId; source["phrasePassword"] = password;
            }
        }
    }
    return result();
}

bool EvmKeystoreUiBackend::importMnemonic(QString phrase, QString bip39Passphrase,
                                          QString accountPassword, QString groupPassword,
                                          bool derivable, QString groupLabel, QString keepPhrasePassword)
{
    QJsonObject p;
    p[QStringLiteral("phrase")] = phrase;
    p[QStringLiteral("passphrase")] = bip39Passphrase;
    if (!keepPhrasePassword.isEmpty())
        p[QStringLiteral("keepPhrase")] = QJsonObject{ { QStringLiteral("password"), keepPhrasePassword } };
    phrase.fill(QChar(0));
    bip39Passphrase.fill(QChar(0));
    keepPhrasePassword.fill(QChar(0));
    return importMnemonicWith(p, accountPassword, groupPassword, derivable, groupLabel);
}

bool EvmKeystoreUiBackend::importMnemonicFromKept(QString phraseId, QString phrasePassword, QString bip39Passphrase,
                                                  QString accountPassword, QString groupPassword, bool derivable,
                                                  QString groupLabel)
{
    QJsonObject p;
    p[QStringLiteral("keptPhrase")] = phraseId;
    p[QStringLiteral("phrasePassword")] = phrasePassword;
    p[QStringLiteral("passphrase")] = bip39Passphrase;
    phrasePassword.fill(QChar(0));
    bip39Passphrase.fill(QChar(0));
    return importMnemonicWith(p, accountPassword, groupPassword, derivable, groupLabel);
}

bool EvmKeystoreUiBackend::importPrivateKey(QString privHex, QString accountPassword)
{
    setLastError(QString());
    const bool good =
        ok(modules().keystore_module.import_private_key(privHex, accountPassword), QString());
    if (good)
        refresh();
    return good;
}

bool EvmKeystoreUiBackend::importVaultJson(QString vaultJson, QString oldPassword, QString newPassword)
{
    setLastError(QString());
    const bool good = ok(
        modules().keystore_module.import_keystore_json(vaultJson, oldPassword, newPassword),
        QString());
    if (good)
        refresh();
    return good;
}

bool EvmKeystoreUiBackend::importVaultFile(QString fileUrl, QString oldPassword, QString newPassword)
{
    setLastError(QString());
    const QUrl url(fileUrl);
    QFile file(url.toLocalFile());
    if (!url.isLocalFile() || !file.open(QIODevice::ReadOnly) || file.size() > 1024 * 1024) {
        say(QStringLiteral("Choose a readable local keystore JSON file smaller than 1 MB."));
        return false;
    }
    auto data = file.read(1024 * 1024 + 1);
    if (data.size() > 1024 * 1024) return false;
    const bool good = importVaultJson(QString::fromUtf8(data), oldPassword, newPassword);
    data.fill(0);
    return good;
}

bool EvmKeystoreUiBackend::deriveNextAccount(QString group, QString groupPassword,
                                             QString accountPassword)
{
    setLastError(QString());
    QJsonObject p;
    // Omitted, not empty: the keystore reads an absent group as "the only one that can
    // derive", and refuses by name when several can.
    if (!group.isEmpty())
        p[QStringLiteral("group")] = group;
    p[QStringLiteral("groupPassword")] = groupPassword;
    p[QStringLiteral("password")] = accountPassword;
    const bool good = ok(modules().keystore_module.derive_next_account(params(p)), QString());
    if (good)
        refresh();
    return good;
}

bool EvmKeystoreUiBackend::deriveAccountAt(QString group, QString groupPassword,
                                           QString accountPassword, int bip44Account, int change,
                                           int index)
{
    setLastError(QString());
    // The keystore's path levels are unsigned; a negative would come back as an opaque
    // parse failure instead of something the person typing it can act on.
    if (bip44Account < 0 || change < 0 || index < 0) {
        say(QStringLiteral("account, change and index must not be negative"));
        return false;
    }
    QJsonObject p;
    p[QStringLiteral("group")] = group;
    p[QStringLiteral("groupPassword")] = groupPassword;
    p[QStringLiteral("password")] = accountPassword;
    p[QStringLiteral("bip44Account")] = bip44Account;
    p[QStringLiteral("change")] = change;
    p[QStringLiteral("index")] = index;
    const bool good = ok(modules().keystore_module.derive_account_at(params(p)), QString());
    if (good)
        refresh();
    return good;
}

QString EvmKeystoreUiBackend::previewAddresses(QString group, QString groupPassword, int change,
                                               int from, int count)
{
    setLastError(QString());
    if (change < 0 || from < 0 || count < 0) {
        say(QStringLiteral("change, start and count must not be negative"));
        return {};
    }
    QJsonObject p;
    p[QStringLiteral("group")] = group;
    p[QStringLiteral("groupPassword")] = groupPassword;
    p[QStringLiteral("change")] = change;
    p[QStringLiteral("from")] = from;
    p[QStringLiteral("count")] = count;
    const QString reply = modules().keystore_module.preview_addresses(params(p));
    if (!ok(reply, QStringLiteral("preview")))
        return {};
    return compact(parseObject(reply).value(QStringLiteral("addresses")));
}

bool EvmKeystoreUiBackend::forgetDerivation(QString group)
{
    setLastError(QString());
    QJsonObject p;
    p[QStringLiteral("group")] = group;
    const QString reply = modules().keystore_module.forget_derivation(params(p));
    const bool good = ok(reply, QStringLiteral("stop keeping the derivation key"));
    if (good)
        refresh();
    // The key is gone either way. A stranded key had no record to update; anything else
    // means groups.json is unreadable, and the wallet may still read as derivable. Appended,
    // because refresh() above may have just recorded refusals of its own.
    const QJsonObject r = parseObject(reply);
    if (good && !r.value(QStringLiteral("recordUpdated")).toBool()
        && !r.value(QStringLiteral("stranded")).toBool())
        say(QStringLiteral("the derivation key is deleted, but this wallet's record could not "
                           "be updated — it may still read as derivable"));
    return good;
}

bool EvmKeystoreUiBackend::removeWallet(QString group)
{
    setLastError(QString());
    QJsonObject p;
    p[QStringLiteral("group")] = group;
    const QString reply = modules().keystore_module.remove_group(params(p));
    const QJsonObject r = parseObject(reply);
    // Already gone is not a refusal to report: another surface removed it, and the row this
    // was pressed on is stale. Match on the tail — the keystore prefixes the variant.
    if (!r.value(QStringLiteral("ok")).toBool()
        && r.value(QStringLiteral("error")).toString().contains(QLatin1String("no such group"))) {
        refresh();
        return true;
    }
    const bool good = ok(reply, QStringLiteral("remove wallet"));
    if (good)
        refresh();
    return good;
}

bool EvmKeystoreUiBackend::removeSeedWallet(QString seed, QString password)
{
    setLastError(QString());
    QJsonObject p;
    p[QStringLiteral("seed")] = seed;
    p[QStringLiteral("password")] = password;
    password.fill(QChar(0));
    QString body = params(p);
    p = {};
    const bool good = ok(modules().keystore_module.remove_wallet(body), QStringLiteral("remove wallet"));
    body.fill(QChar(0));
    if (good)
        refresh();
    return good;
}

QString EvmKeystoreUiBackend::exportVaultJson(QString address, QString password)
{
    setLastError(QString());
    const QString reply = modules().keystore_module.export_keystore_json(address, password);
    if (!ok(reply, QStringLiteral("export")))
        return {};
    return parseObject(reply).value(QStringLiteral("keystore")).toString();
}

bool EvmKeystoreUiBackend::setLabel(QString address, QString label, QString password)
{
    setLastError(QString());
    // The keystore decides which of the two this is; it ignores the password when the label
    // is blank, and no KDF runs. Passing it either way keeps that rule in one place.
    const bool good = ok(modules().keystore_module.set_label(address, label, password),
                         QStringLiteral("rename"));
    if (good)
        loadAccounts();
    return good;
}

bool EvmKeystoreUiBackend::setWalletName(QString group, QString name, QString address,
                                         QString password)
{
    setLastError(QString());
    QJsonObject p;
    p[QStringLiteral("group")] = group;
    p[QStringLiteral("label")] = name;
    // Omitted rather than empty: a present address is what tells the keystore an ACCOUNT is
    // being offered, so sending a blank one would turn a wallet with none into a failed
    // lookup. The password travels on its own, because a wallet with no accounts and a key
    // on disk is proved against that key instead.
    if (!address.isEmpty())
        p[QStringLiteral("address")] = address;
    if (!password.isEmpty())
        p[QStringLiteral("password")] = password;
    const bool good = ok(modules().keystore_module.set_group_label(params(p)),
                         QStringLiteral("rename wallet"));
    if (good)
        loadGroups();
    return good;
}

bool EvmKeystoreUiBackend::setSeedWalletName(QString group, QString name, QString address,
                                             QString password)
{
    setLastError(QString());
    QJsonObject p;
    p[QStringLiteral("group")] = group;
    p[QStringLiteral("label")] = name;
    if (!address.isEmpty())
        p[QStringLiteral("address")] = address;
    if (!password.isEmpty())
        p[QStringLiteral("password")] = password;
    const bool good = ok(modules().keystore_module.set_wallet_name(params(p)),
                         QStringLiteral("rename wallet"));
    if (good)
        loadGroups();
    return good;
}

bool EvmKeystoreUiBackend::changePassword(QString address, QString oldPassword, QString newPassword)
{
    setLastError(QString());
    return ok(modules().keystore_module.change_password(address, oldPassword, newPassword),
              QStringLiteral("change password"));
}

bool EvmKeystoreUiBackend::deleteAccount(QString address, QString password)
{
    setLastError(QString());
    // The file it was derived into, read before the provenance entry goes with it.
    const QJsonObject prov = parseObject(modules().keystore_module.get_provenance())
                                 .value(QStringLiteral("accounts")).toObject();
    QString group;
    for (auto it = prov.begin(); it != prov.end(); ++it)
        if (it.key().compare(address, Qt::CaseInsensitive) == 0)
            group = it.value().toObject().value(QStringLiteral("group")).toString();
    // delete_account answers a bare bool: a refusal and a wrong password are indistinguishable
    // there by construction, so there is no message to surface beyond this.
    const bool good = modules().keystore_module.delete_account(address, password);
    if (!good) {
        say(QStringLiteral("could not delete the account — wrong password, or this build is "
                           "not the configured custodian"));
        return false;
    }
    // Its file goes with its last account. The keystore refuses while the file holds another
    // account or a key, so a refusal here only means the file stays, and is not reported.
    if (!group.isEmpty()) {
        QJsonObject p;
        p[QStringLiteral("group")] = group;
        modules().keystore_module.remove_group(params(p));
    }
    refresh();
    return true;
}

bool EvmKeystoreUiBackend::deleteBitcoinAccount(QString group, QString password)
{
    setLastError(QString());
    QJsonObject p;
    p[QStringLiteral("group")] = group;
    p[QStringLiteral("password")] = password;
    password.fill(QChar(0));
    QString body = params(p);
    p = {};
    const bool good = ok(modules().keystore_module.delete_bitcoin_account(body), QStringLiteral("remove account"));
    body.fill(QChar(0));
    if (good)
        refresh();
    return good;
}

QString EvmKeystoreUiBackend::changeWalletPassword(QString seed, QString passwordsJson, QString newPassword)
{
    setLastError(QString());
    QJsonObject p;
    p[QStringLiteral("seed")] = seed;
    p[QStringLiteral("passwords")] = QJsonDocument::fromJson(passwordsJson.toUtf8()).array();
    p[QStringLiteral("newPassword")] = newPassword;
    passwordsJson.fill(QChar(0));
    newPassword.fill(QChar(0));
    QString body = params(p);
    p = {};
    const QString reply = modules().keystore_module.change_wallet_password(body);
    body.fill(QChar(0));
    if (!ok(reply, QStringLiteral("change the wallet's password")))
        return {};
    QJsonObject o = parseObject(reply);
    o.remove(QStringLiteral("ok"));
    refresh();
    return compact(o);
}

// Add an older build's wallet again. The phrase and the password go to the keystore only.
bool EvmKeystoreUiBackend::restoreUnlockRoot(QString paramsJson)
{
    setLastError(QString());
    const bool good = ok(modules().keystore_module.restore_unlock_root(paramsJson), QString());
    paramsJson.fill(QChar(0));
    if (good) refresh();
    return good;
}

// Move an older build's keystore in. What stays there is read again with the rest.
bool EvmKeystoreUiBackend::moveOlderKeystore()
{
    setLastError(QString());
    const bool good = ok(modules().keystore_module.move_older_keystore(), QStringLiteral("move the older keystore"));
    if (good) refresh();
    return good;
}

// Derive another branch from a verified seed source. Secret fields are sent only to the keystore.
bool EvmKeystoreUiBackend::addSeedWallet(QString paramsJson)
{
    setLastError(QString());
    const bool good = ok(modules().keystore_module.import_seed_wallet(paramsJson), QString());
    paramsJson.fill(QChar(0));
    if (good) refresh();
    return good;
}
