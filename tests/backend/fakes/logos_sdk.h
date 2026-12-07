#pragma once

// The logos_sdk.h logos-module-builder generates for evm_keystore_ui_backend, faked: the calls
// EvmKeystoreUiBackend makes, with the generated signatures (`nix build .#generate`).
//
// keystore_module answers every call ok. signer_manager_module holds the open requests from apps,
// answers at once, and counts this backend as its custodian. A synchronous call waits in a nested
// event loop, where anything else can run: a test puts that in `during`, and it runs once inside
// the named call. intents_module records each call; it answers a respond with the next of the
// test's answers (taken, once they run out), and a request with `requestReply`, from the event
// loop; a held one waits for release() or releaseRequest().

#include <QCoreApplication>
#include <QHash>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QList>
#include <QObject>
#include <QString>
#include <QStringList>

#include <cstdint>
#include <functional>
#include <string>
#include <utility>

#include "logos_module_context.h"

struct Timeout {
    Timeout() = default;
    explicit Timeout(int ms) : ms(ms) {}
    int ms = 0;
};

namespace logos {
struct CallError {
    std::string code;
    std::string message;
    std::string origin;
    bool ok() const { return code.empty(); }
};
template <typename T>
struct AsyncResult {
    T value{};
    CallError error;
    bool ok() const { return error.ok(); }
};
enum class SubStatus { Armed = 1, Lost = 2, Abandoned = 3, Held = 4 };
} // namespace logos

namespace fake {
inline QString json(const QJsonObject &o) { return QString::fromUtf8(QJsonDocument(o).toJson(QJsonDocument::Compact)); }
inline QString ok() { return json({ { QStringLiteral("ok"), true } }); }
// Run once inside the named call, as the nested event loop it waits in would.
inline void inside(QHash<QString, std::function<void()>> &during, const QString &method) {
    if (const std::function<void()> f = during.take(method)) f();
}
} // namespace fake

#define FAKE_KEYSTORE_CALL(name) \
    template <typename... A> QString name(A &&...) { calls << QStringLiteral(#name); return fake::ok(); }

struct KeystoreModule {
    QStringList calls;
    std::function<void(int)> accountsChanged;

    template <typename F> bool onAccounts_changed(F f) { accountsChanged = f; return true; }

    FAKE_KEYSTORE_CALL(caller_identity)
    FAKE_KEYSTORE_CALL(list_accounts)
    FAKE_KEYSTORE_CALL(get_labels)
    FAKE_KEYSTORE_CALL(list_groups)
    FAKE_KEYSTORE_CALL(get_provenance)
    FAKE_KEYSTORE_CALL(get_group_labels)
    FAKE_KEYSTORE_CALL(list_derivation_keys)
    FAKE_KEYSTORE_CALL(older_keystore)
    FAKE_KEYSTORE_CALL(list_phrases)
    FAKE_KEYSTORE_CALL(device_wallets)
    FAKE_KEYSTORE_CALL(account_descriptors)
    FAKE_KEYSTORE_CALL(change_password)
    FAKE_KEYSTORE_CALL(change_wallet_password)
    FAKE_KEYSTORE_CALL(create_mnemonic)
    FAKE_KEYSTORE_CALL(delete_bitcoin_account)
    FAKE_KEYSTORE_CALL(derive_account_at)
    FAKE_KEYSTORE_CALL(derive_next_account)
    FAKE_KEYSTORE_CALL(export_keystore_json)
    FAKE_KEYSTORE_CALL(forget_derivation)
    FAKE_KEYSTORE_CALL(forget_device_wallet)
    FAKE_KEYSTORE_CALL(forget_phrase)
    FAKE_KEYSTORE_CALL(import_bitcoin)
    FAKE_KEYSTORE_CALL(import_keystore_json)
    FAKE_KEYSTORE_CALL(import_mnemonic)
    FAKE_KEYSTORE_CALL(import_private_key)
    FAKE_KEYSTORE_CALL(import_seed_wallet)
    FAKE_KEYSTORE_CALL(move_older_keystore)
    FAKE_KEYSTORE_CALL(opens_wallet)
    FAKE_KEYSTORE_CALL(preview_addresses)
    FAKE_KEYSTORE_CALL(preview_mnemonic)
    FAKE_KEYSTORE_CALL(remove_group)
    FAKE_KEYSTORE_CALL(remove_wallet)
    FAKE_KEYSTORE_CALL(restore_unlock_root)
    FAKE_KEYSTORE_CALL(set_group_label)
    FAKE_KEYSTORE_CALL(set_label)
    FAKE_KEYSTORE_CALL(set_wallet_name)
    FAKE_KEYSTORE_CALL(show_phrase)
    template <typename... A> bool delete_account(A &&...) { calls << QStringLiteral("delete_account"); return true; }
};

struct SignerManagerModule {
    // The open requests from apps this custodian decides, by handle.
    QStringList requests;
    QHash<QString, std::function<void()>> during;
    // approve_access refuses with this, when set.
    QString approveError;
    // The next this many access_requests calls fail, as a call with no reply returns nothing.
    int failingReads = 0;
    // Every call, as "method" or "method handle".
    QStringList calls;
    std::function<void(const QString &)> accessRequested;
    std::function<void(const QString &, const QString &)> accessSettled;

    int count(const QString &call) const { return int(calls.count(call)); }

    template <typename F> bool onAccess_requested(F f) { accessRequested = f; return true; }
    template <typename F> bool onAccess_settled(F f) { accessSettled = f; return true; }
    template <typename F> bool onAccounts_changed(F) { return true; }

    QString caller_identity(logos::CallError * = nullptr, Timeout = Timeout()) {
        calls << QStringLiteral("caller_identity");
        const QString me = QStringLiteral("evm_keystore_ui_backend");
        return fake::json({ { QStringLiteral("ok"), true }, { QStringLiteral("identity"), me },
                            { QStringLiteral("custodians"), QJsonArray{ me } } });
    }
    QString access_requests(logos::CallError * = nullptr, Timeout = Timeout()) {
        calls << QStringLiteral("access_requests");
        if (failingReads > 0) {
            --failingReads;
            return QString();
        }
        QJsonArray listed;
        for (const QString &h : requests)
            listed.append(QJsonObject{ { QStringLiteral("handle"), h }, { QStringLiteral("kind"), QStringLiteral("open") } });
        fake::inside(during, QStringLiteral("access_requests"));
        return fake::json({ { QStringLiteral("ok"), true }, { QStringLiteral("requests"), listed } });
    }
    QString acknowledge_access(const QString &handle, logos::CallError * = nullptr, Timeout = Timeout()) {
        calls << QStringLiteral("acknowledge_access ") + handle;
        fake::inside(during, QStringLiteral("acknowledge_access"));
        if (!requests.contains(handle))
            return fake::json({ { QStringLiteral("ok"), false }, { QStringLiteral("error"), QStringLiteral("no such request") } });
        return fake::json({ { QStringLiteral("ok"), true }, { QStringLiteral("handle"), handle },
                            { QStringLiteral("bundle_id"), QStringLiteral("b-") + handle },
                            { QStringLiteral("requester"), QStringLiteral("probe") } });
    }
    QString approve_access(const QString &, logos::CallError * = nullptr, Timeout = Timeout()) {
        calls << QStringLiteral("approve_access");
        fake::inside(during, QStringLiteral("approve_access"));
        if (!approveError.isEmpty())
            return fake::json({ { QStringLiteral("ok"), false }, { QStringLiteral("error"), approveError } });
        return fake::ok();
    }
    bool reject_access(const QString &handle, logos::CallError * = nullptr, Timeout = Timeout()) {
        calls << QStringLiteral("reject_access ") + handle;
        requests.removeAll(handle);
        return true;
    }
    QString accounts(logos::CallError * = nullptr, Timeout = Timeout()) {
        calls << QStringLiteral("accounts");
        return fake::json({ { QStringLiteral("ok"), true }, { QStringLiteral("accounts"), QJsonArray() } });
    }
    QString roster(logos::CallError * = nullptr, Timeout = Timeout()) {
        calls << QStringLiteral("roster");
        return fake::json({ { QStringLiteral("ok"), true }, { QStringLiteral("accounts"), QJsonArray() } });
    }
    QString open_accounts(logos::CallError * = nullptr, Timeout = Timeout()) {
        calls << QStringLiteral("open_accounts");
        return fake::json({ { QStringLiteral("ok"), true }, { QStringLiteral("open"), QJsonArray() } });
    }
    QString close_account(const QString &, logos::CallError * = nullptr, Timeout = Timeout()) {
        calls << QStringLiteral("close_account");
        return fake::ok();
    }
};

struct Intents {
    // How intents_module answers a respond: it takes it, refuses it (it no longer holds the
    // delivery), the call fails (no reply within its timeout), or the reply waits for release().
    enum class Answer { Taken, Refused, CallFailed, Held };
    struct Respond {
        QString dispatch;
        bool ok;
        QString error;
    };
    struct State {
        QList<Answer> answers;  // for the next responds, in order
        QList<Respond> responds;
        QList<std::function<void()>> held;
        // request(): its reply, and whether it waits for releaseRequest().
        QString requestReply = QStringLiteral("{\"ok\":true,\"handle\":\"u1\",\"receipt\":\"r1\"}");
        bool holdRequests = false;
        QList<std::function<void()>> heldRequests;
        // request, result and cancel calls, as "request intent", "result handle", "cancel handle".
        QStringList calls;
        // The answers still to come when a test ends go with it.
        QObject events;
        bool release() {
            if (held.isEmpty()) return false;
            held.takeFirst()();
            return true;
        }
        bool releaseRequest() {
            if (heldRequests.isEmpty()) return false;
            heldRequests.takeFirst()();
            return true;
        }
        void post(std::function<void()> f) { QMetaObject::invokeMethod(&events, std::move(f), Qt::QueuedConnection); }
    };
    State *state;

    template <typename F> bool onSettled(F) { return true; }
    void onSubscriptionStatus(std::function<void(logos::SubStatus, std::uint64_t)>) {}

    void respondAsyncResult(const QString &dispatch, bool ok, const QString &, const QString &error,
                            std::function<void(logos::AsyncResult<QString>)> callback, Timeout = Timeout()) {
        state->responds.append({ dispatch, ok, error });
        const Answer a = state->answers.isEmpty() ? Answer::Taken : state->answers.takeFirst();
        logos::AsyncResult<QString> r;
        if (a == Answer::CallFailed) r.error = { "call_failed", "timed out", "intents_module" };
        else r.value = a == Answer::Refused ? QStringLiteral("{\"ok\":false}") : QStringLiteral("{\"ok\":true}");
        if (a == Answer::Held) {
            state->held.append([callback, r] { callback(r); });
            return;
        }
        state->post([callback, r] { callback(r); });
    }
    void requestAsyncResult(const QString &intent, const QString &,
                            std::function<void(logos::AsyncResult<QString>)> callback, Timeout = Timeout()) {
        state->calls << QStringLiteral("request ") + intent;
        logos::AsyncResult<QString> r;
        r.value = state->requestReply;
        if (state->holdRequests) {
            state->heldRequests.append([callback, r] { callback(r); });
            return;
        }
        state->post([callback, r] { callback(r); });
    }
    void resultAsyncResult(const QString &handle, const QString &,
                           std::function<void(logos::AsyncResult<QString>)> callback, Timeout = Timeout()) {
        state->calls << QStringLiteral("result ") + handle;
        logos::AsyncResult<QString> r;
        r.value = QStringLiteral("{\"ok\":true,\"state\":\"open\"}");
        state->post([callback, r] { callback(r); });
    }
    void cancelAsync(const QString &handle, const QString &, std::function<void(QString)> callback,
                     Timeout = Timeout()) {
        state->calls << QStringLiteral("cancel ") + handle;
        state->post([callback] { callback(QStringLiteral("{\"ok\":true}")); });
    }
};

struct LogosModules {
    KeystoreModule keystore_module;
    SignerManagerModule signer_manager_module;
    Intents::State intents;

    Intents bind_intents(const QString &) { return Intents{ &intents }; }
};
