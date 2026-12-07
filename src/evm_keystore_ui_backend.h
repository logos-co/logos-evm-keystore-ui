#pragma once

#include <QElapsedTimer>
#include <QJsonObject>
#include <QObject>
#include <QSet>
#include <QString>
#include <QStringList>

#include <optional>

#include "access_deliveries.h"
#include "intent_answer.h"
#include "rep_evm_keystore_ui_source.h"
#include "logos_module_context.h"

// The keystore UI backend.
//
// Every keystore call is made here over the generated typed client; the QML half renders and
// collects passwords. This module is the configured CUSTODIAN — the one caller the keystore's
// Tier D admits — which is why the mutating calls below exist here and nowhere else.
//
// Secrets are returned from methods, never published as properties: a property is cached in
// the shell process and broadcast to every connected replica.
class EvmKeystoreUiBackend : public EvmKeystoreUiSimpleSource,
                             public LogosModuleContext
{
public:
    void refresh() override;
    void refreshAccess() override;
    bool showAccess(QString handle) override;
    bool approveAccess(QString handle, QString bundleId, QString group, QString password) override;
    bool forgetDeviceWallet(QString signer, QString account) override;
    bool rejectAccess(QString handle) override;
    void dismissAccess(QString handle) override;
    bool closeWallet(QString module, QString group) override;

    QString generateMnemonic(int words) override;
    QString previewSource(QString paramsJson) override;
    QString saveAccounts(QString paramsJson) override;
    bool importMnemonic(QString phrase, QString bip39Passphrase, QString accountPassword,
                        QString groupPassword, bool derivable, QString groupLabel,
                        QString keepPhrasePassword) override;
    bool addSeedWallet(QString paramsJson) override;
    bool restoreUnlockRoot(QString paramsJson) override;
    bool moveOlderKeystore() override;
    bool importMnemonicFromKept(QString phraseId, QString phrasePassword, QString bip39Passphrase,
                                QString accountPassword, QString groupPassword, bool derivable,
                                QString groupLabel) override;
    bool importPrivateKey(QString privHex, QString accountPassword) override;
    bool importVaultJson(QString vaultJson, QString oldPassword, QString newPassword) override;
    bool importVaultFile(QString fileUrl, QString oldPassword, QString newPassword) override;

    bool deriveNextAccount(QString group, QString groupPassword, QString accountPassword) override;
    bool deriveAccountAt(QString group, QString groupPassword, QString accountPassword,
                         int bip44Account, int change, int index) override;
    QString previewAddresses(QString group, QString groupPassword, int change, int from,
                             int count) override;
    bool forgetDerivation(QString group) override;
    bool removeWallet(QString group) override;
    bool removeSeedWallet(QString seed, QString password) override;

    QString exportVaultJson(QString address, QString password) override;

    bool setLabel(QString address, QString label, QString password) override;
    bool setWalletName(QString group, QString name, QString address, QString password) override;
    bool setSeedWalletName(QString group, QString name, QString address, QString password) override;
    bool changePassword(QString address, QString oldPassword, QString newPassword) override;

    QString importBitcoin(QString phrase, QString bip39Passphrase, QString family, QString chain,
                          QString password, QString label, QString keepPhrasePassword) override;
    QString importBitcoinFromKept(QString phraseId, QString phrasePassword, QString bip39Passphrase,
                                  QString family, QString chain, QString password, QString label) override;
    QString showPhrase(QString phraseId, QString password) override;
    bool forgetPhrase(QString phraseId) override;
    QString walletDescriptors(QString group) override;
    bool deleteAccount(QString address, QString password) override;
    bool deleteBitcoinAccount(QString group, QString password) override;
    QString changeWalletPassword(QString seed, QString passwordsJson, QString newPassword) override;

    /// intents_module's delivery, through the generated glue, which takes it from
    /// intents_module only. `evm.accounts.manage` is answered on arrival;
    /// `keystore.accounts.open` once the person decides the manager's request. Refused once the
    /// unload is done (m_unloadDone).
    QString deliver(const QString &dispatch, const QString &intent, const QString &paramsJson,
                    const QString &requester);

    void askUnlock() override;

protected:
    void onContextReady() override;
    /// The app is closing: what waits here is answered, and an unlock still open is withdrawn. The
    /// unload waits until every delivery taken has been answered (m_open) and every unlock ask has
    /// intents_module's reply, withdrawn if it was taken (m_asksOut); every call has its timeout.
    /// Nothing new is started (closing()).
    LogosShutdown aboutToUnload() override;

private:
    /// Append one message to what is on screen. NEVER overwritten: one refresh makes six
    /// reads, and an overwrite left only the last refusal showing.
    void say(const QString &line);
    /// Surface a keystore refusal verbatim and report whether the call succeeded. The rule
    /// that produced the message lives in the keystore; restating it here would be a copy
    /// free to drift from the one that actually governs.
    bool ok(const QString &reply, const QString &context);
    /// `ok`, and record whether that read answered under `key`. A refused read empties what
    /// it feeds; the view cannot tell that from an empty keystore unless it is told.
    bool read(const QString &key, const QString &reply, const QString &context);
    /// `ok` for the signer manager, whose refusal names its own role.
    bool okManager(const QString &reply, const QString &context);
    void publishReads();
    void loadAccounts();
    void loadGroups();
    void loadIdentity();
    void loadPhrases();
    QString importBitcoinWith(QJsonObject p);
    bool importMnemonicWith(QJsonObject p, QString accountPassword, QString groupPassword, bool derivable,
                            QString groupLabel);

    /// Put the manager's request on screen for the delivery waiting on it, or queue it behind
    /// the one there.
    void openDelivered(const QString &dispatch, const QString &handle, const QString &requester);
    /// Put `handle` on the sheet its caller has claimed (Sheet::Choosing) and tell the view;
    /// answered bad_request when the manager won't show it, the claim left to the caller.
    bool presentAccess(const QString &handle);
    /// Nothing on screen: the oldest request still waiting comes up.
    void showNextAccess();
    /// Requests waiting behind the sheet are checked while any are: one the manager dropped
    /// unacknowledged is answered then, not when its turn comes.
    void watchWaitingAccess();
    void checkWaitingAccess();
    /// Drop the deliveries intents_module has dropped at its backstop.
    void expireAccess();
    /// A request is on screen, or its sheet hasn't closed yet.
    bool accessShowing() const;
    /// The manager settled `handle`, here or elsewhere: its asker hears how.
    void accessSettled(const QString &handle, const QString &state);
    /// The manager holds `handle` among the requests this custodian decides; false when it
    /// doesn't answer.
    bool heldAccess(const QString &handle);
    /// Every request the manager holds for this custodian; none when it doesn't answer.
    std::optional<QSet<QString>> heldAccessHandles();
    /// Answer the delivery waiting on `handle`, once.
    void answerAccess(const QString &handle, bool ok, const QString &error);
    /// Answer `dispatch` (of `intent`): sent again while intents_module doesn't reply, up to
    /// `attempts` calls, and logged unless it is taken. The delivery ends (deliveryEnded()) once its
    /// answer has. False when there was nothing to send.
    bool respondIntent(const QString &dispatch, const QString &intent, bool ok, const QString &error,
                       int attempts = intent_answer::kAttempts, int timeoutMs = 0);
    /// A delivery deliver() took has been answered (its last call replied or gave up), or dropped
    /// unanswered.
    void deliveryEnded();
    /// Something the unload waits for has ended: the last one finishes it.
    void unloadStepDone();
    /// The app is closing: `what` isn't started, and that is logged.
    bool closing(const char *what) const;

    /// Read the newest unlock ask's result, once intents_module has settled it.
    void fetchUnlockResult(const QString &handle);
    /// Withdraw the unlock ask still open, if any.
    bool withdrawUnlock();
    /// Withdraw an ask intents_module took; counted in m_asksOut until it has answered.
    void withdraw(const QString &handle, const QString &receipt);
    /// intents_module went away, or came back as a new instance: what it held is gone. An ask still
    /// open will never settle and ends as failed; the deliveries waiting here can't be answered.
    void intentsLost();
    /// The unlock ask ended with neither a yes nor a no (a timeout, a failure, a restart): the
    /// Signer app may have unlocked the wallets all the same, so the keystore is read again.
    void unlockEndedUnknown(const QString &error);
    void setUnlockAsk(const QString &state, const QString &error = QString());

    QJsonObject m_reads;
    // keystore.accounts.open deliveries waiting for the person, on the manager's handles.
    AccessDeliveries m_access;
    QElapsedTimer m_clock;
    // Free; Choosing, while a request is picked and acknowledged (a call that runs the event
    // loop); Up, until the view's sheet closes (dismissAccess). The next waits unless Free.
    enum class Sheet { Free, Choosing, Up };
    Sheet m_sheet = Sheet::Free;
    bool m_watchingWaiting = false;
    // Waiting requests the manager didn't hold at the last check: answered if still missing at the
    // next, by when an access_settled from another custodian has been heard.
    QSet<QString> m_missingOnce;
    // Requests whose approve_access is under way, once per call: the unload leaves them to its
    // outcome, for up to kUnloadCallMs (m_decidingAbandoned after that).
    QStringList m_deciding;
    bool m_decidingAbandoned = false;
    int m_unlockAsk = 0;
    // The establishment of intents_module the asks and deliveries are on; 0 before the first.
    quint64 m_intentsGeneration = 0;
    QString m_unlockHandle;
    QString m_unlockReceipt;
    // aboutToUnload() has run: nothing new starts, and a delivery is answered as it is taken.
    bool m_unloading = false;
    // Deliveries deliver() took whose answer hasn't ended, or that weren't dropped yet.
    int m_open = 0;
    // Unlock asks intents_module hasn't replied to (replaced ones too), and withdrawals under way.
    int m_asksOut = 0;
    // aboutToUnload() returned Asynchronous: unloadFinished() runs once, when both reach 0.
    bool m_unloadWaits = false;
    // The unload is done (unloadFinished() called, or aboutToUnload() returned Synchronous): the
    // host may tear this down before an answer goes out, so deliver() refuses from then on.
    bool m_unloadDone = false;
};
