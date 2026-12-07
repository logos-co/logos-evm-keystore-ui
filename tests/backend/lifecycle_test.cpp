// EvmKeystoreUiBackend itself, as intents_module delivers to it and the host unloads it, with
// fakes of the generated SDK (fakes/): the unload waits for every delivery deliver() took until
// its answer's reply, and for an unlock ask intents_module hasn't answered yet, starts nothing new,
// and refuses deliveries once it is done.

#include "evm_keystore_ui_backend.h"
#include "logos_sdk.h"

#include <QtTest>

#include <memory>

namespace {
const QString kManage = QStringLiteral("evm.accounts.manage");
const QString kOpen = QStringLiteral("keystore.accounts.open");

QString openParams(const QString &handle) { return QStringLiteral("{\"handle\":\"%1\"}").arg(handle); }
} // namespace

class LifecycleTest : public QObject {
    Q_OBJECT

    std::unique_ptr<LogosModules> m_modules;
    std::unique_ptr<EvmKeystoreUiBackend> m_backend;
    int m_finished = 0;

    SignerManagerModule &manager() { return m_modules->signer_manager_module; }
    Intents::State &intents() { return m_modules->intents; }

    void start() {
        m_backend = std::make_unique<EvmKeystoreUiBackend>();
        m_backend->_logosCoreSetLogosModulesPtr_(m_modules.get());
        m_backend->_logosCoreSetUnloadFinished_([this] { ++m_finished; });
        m_backend->_logosCoreSetContext_({}, {}, {});
    }
    LogosShutdown unload() { return m_backend->_logosCoreAboutToUnload_(); }
    QString deliver(const QString &dispatch, const QString &intent, const QString &params) {
        return m_backend->deliver(dispatch, intent, params, QStringLiteral("probe_backend"));
    }
    int respondsTo(const QString &dispatch) const {
        int n = 0;
        for (const Intents::Respond &r : m_modules->intents.responds)
            n += r.dispatch == dispatch;
        return n;
    }
    QString answerTo(const QString &dispatch) const {
        for (const Intents::Respond &r : m_modules->intents.responds)
            if (r.dispatch == dispatch) return r.ok ? QStringLiteral("ok") : r.error;
        return QString();
    }
    QString shown() const { return m_backend->accessShownJson(); }

private slots:
    void init() {
        m_modules = std::make_unique<LogosModules>();
        m_finished = 0;
    }

    void cleanup() {
        m_backend.reset();
        m_modules.reset();
    }

    // P1: the hand-off said ok, and the host unloads before its answer was sent. Before, nothing
    // waited, so the unload was synchronous and the answer could be lost. The app is closing, so
    // it can't show what the hand-off asked for: failed.
    void aHandOffRightBeforeTheUnloadIsWaitedFor() {
        start();
        QCOMPARE(deliver(QStringLiteral("m1"), kManage, QStringLiteral("{}")), QStringLiteral("{\"ok\":true}"));
        QCOMPARE(unload(), LogosShutdown::Asynchronous);
        QCOMPARE(m_finished, 0);
        QTRY_COMPARE(m_finished, 1);
        QCOMPARE(respondsTo(QStringLiteral("m1")), 1);
        QCOMPARE(answerTo(QStringLiteral("m1")), QStringLiteral("failed"));
    }

    // P1: an open deliver() took, not looked into yet when the unload begins: answered, waited
    // for, and not put on screen.
    void anOpenRightBeforeTheUnloadIsWaitedFor() {
        manager().requests = { QStringLiteral("a1") };
        start();
        deliver(QStringLiteral("d1"), kOpen, openParams(QStringLiteral("a1")));
        QCOMPARE(unload(), LogosShutdown::Asynchronous);
        QTRY_COMPARE(m_finished, 1);
        QCOMPARE(respondsTo(QStringLiteral("d1")), 1);
        QCOMPARE(answerTo(QStringLiteral("d1")), QStringLiteral("cancelled"));
        QCOMPARE(manager().count(QStringLiteral("acknowledge_access a1")), 0);
    }

    // P1: an answer sent before the unload is still waiting for intents_module's reply.
    void anUnloadWaitsForAnAnswerInFlight() {
        intents().answers = { Intents::Answer::Held };
        start();
        deliver(QStringLiteral("m1"), kManage, QStringLiteral("{}"));
        QTRY_COMPARE(respondsTo(QStringLiteral("m1")), 1);
        QCOMPARE(answerTo(QStringLiteral("m1")), QStringLiteral("ok"));
        QCOMPARE(unload(), LogosShutdown::Asynchronous);
        QTest::qWait(100);
        QCOMPARE(m_finished, 0);
        QVERIFY(intents().release());
        QTRY_COMPARE(m_finished, 1);
    }

    // P1: an answer whose first call failed waits to be sent again: the unload waits for the retry.
    void anUnloadWaitsForAnAnswersRetry() {
        intents().answers = { Intents::Answer::CallFailed, Intents::Answer::Taken };
        start();
        deliver(QStringLiteral("d1"), kOpen, openParams(QStringLiteral("nobody")));
        QTRY_COMPARE(respondsTo(QStringLiteral("d1")), 1);
        QCOMPARE(answerTo(QStringLiteral("d1")), QStringLiteral("bad_request"));
        QTest::qWait(50);
        QCOMPARE(unload(), LogosShutdown::Asynchronous);
        QCOMPARE(m_finished, 0);
        QTRY_COMPARE(respondsTo(QStringLiteral("d1")), 2);
        QTRY_COMPARE(m_finished, 1);
    }

    // P1: a delivery that comes during an asynchronous unload is answered, and waited for too.
    void aDeliveryDuringAnUnloadIsAnsweredAndWaitedFor() {
        manager().requests = { QStringLiteral("a1") };
        intents().answers = { Intents::Answer::Held, Intents::Answer::Held };
        start();
        deliver(QStringLiteral("d1"), kOpen, openParams(QStringLiteral("a1")));
        QTRY_VERIFY(shown().contains(QStringLiteral("a1")));
        QCOMPARE(unload(), LogosShutdown::Asynchronous);
        QCOMPARE(answerTo(QStringLiteral("d1")), QStringLiteral("cancelled"));
        QCOMPARE(deliver(QStringLiteral("m2"), kManage, QStringLiteral("{}")), QStringLiteral("{\"ok\":true}"));
        QTRY_COMPARE(respondsTo(QStringLiteral("m2")), 1);
        QVERIFY(intents().release());
        QTest::qWait(100);
        QCOMPARE(m_finished, 0);
        QVERIFY(intents().release());
        QTRY_COMPARE(m_finished, 1);
    }

    // P1: an answer in flight, an open on screen, one waiting behind it and a hand-off not
    // answered yet: each is answered once, and the unload finishes once, after the last reply.
    void severalDeliveriesAtUnloadAreEachAnsweredOnce() {
        manager().requests = { QStringLiteral("a1"), QStringLiteral("a2") };
        intents().answers = { Intents::Answer::Held, Intents::Answer::Held, Intents::Answer::Held,
                              Intents::Answer::Held };
        start();
        deliver(QStringLiteral("m0"), kManage, QStringLiteral("{}"));
        QTRY_COMPARE(respondsTo(QStringLiteral("m0")), 1);
        deliver(QStringLiteral("d1"), kOpen, openParams(QStringLiteral("a1")));
        QTRY_VERIFY(shown().contains(QStringLiteral("a1")));
        deliver(QStringLiteral("d2"), kOpen, openParams(QStringLiteral("a2")));
        QTest::qWait(100);
        deliver(QStringLiteral("m3"), kManage, QStringLiteral("{}"));
        QCOMPARE(unload(), LogosShutdown::Asynchronous);
        QTRY_COMPARE(respondsTo(QStringLiteral("m3")), 1);
        for (int i = 0; i < 3; ++i) {
            QVERIFY(intents().release());
            QTest::qWait(50);
            QCOMPARE(m_finished, 0);
        }
        QVERIFY(intents().release());
        QTRY_COMPARE(m_finished, 1);
        QCOMPARE(intents().responds.size(), 4);
        QCOMPARE(answerTo(QStringLiteral("m0")), QStringLiteral("ok"));
        QCOMPARE(answerTo(QStringLiteral("d1")), QStringLiteral("cancelled"));
        QCOMPARE(answerTo(QStringLiteral("d2")), QStringLiteral("cancelled"));
        QCOMPARE(answerTo(QStringLiteral("m3")), QStringLiteral("failed"));
    }

    // Once the last answer's reply has come and unloadFinished() has run, the host may tear the
    // backend down before it acts on that: a delivery then is refused, not taken and lost.
    void aDeliveryAfterTheLastAnswerIsRefused() {
        manager().requests = { QStringLiteral("a1") };
        intents().answers = { Intents::Answer::Held };
        start();
        deliver(QStringLiteral("m1"), kManage, QStringLiteral("{}"));
        QTRY_COMPARE(respondsTo(QStringLiteral("m1")), 1);
        QCOMPARE(unload(), LogosShutdown::Asynchronous);
        QVERIFY(intents().release());
        QTRY_COMPARE(m_finished, 1);
        QCOMPARE(deliver(QStringLiteral("m2"), kManage, QStringLiteral("{}")), QStringLiteral("{\"ok\":false}"));
        QCOMPARE(deliver(QStringLiteral("d3"), kOpen, openParams(QStringLiteral("a1"))), QStringLiteral("{\"ok\":false}"));
        QTest::qWait(200);
        QCOMPARE(respondsTo(QStringLiteral("m2")) + respondsTo(QStringLiteral("d3")), 0);
        QCOMPARE(m_finished, 1);
    }

    // The same after a Synchronous unload: nothing waits for an answer any more.
    void aDeliveryAfterASynchronousUnloadIsRefused() {
        manager().requests = { QStringLiteral("a1") };
        start();
        QCOMPARE(unload(), LogosShutdown::Synchronous);
        QCOMPARE(deliver(QStringLiteral("m1"), kManage, QStringLiteral("{}")), QStringLiteral("{\"ok\":false}"));
        QCOMPARE(deliver(QStringLiteral("d2"), kOpen, openParams(QStringLiteral("a1"))), QStringLiteral("{\"ok\":false}"));
        QTest::qWait(200);
        QCOMPARE(respondsTo(QStringLiteral("m1")) + respondsTo(QStringLiteral("d2")), 0);
        QCOMPARE(m_finished, 0);
        QCOMPARE(manager().count(QStringLiteral("acknowledge_access a1")), 0);
    }

    // N1: the host unloads while an open's own call to the manager waits. Before, the open was put
    // on screen after the unload had answered everything, and never answered.
    void anUnloadWhileAnOpenIsLookedIntoAnswersIt() {
        manager().requests = { QStringLiteral("a1") };
        start();
        LogosShutdown shutdown = LogosShutdown::Synchronous;
        manager().during.insert(QStringLiteral("access_requests"), [&] { shutdown = unload(); });
        deliver(QStringLiteral("d1"), kOpen, openParams(QStringLiteral("a1")));
        QTRY_COMPARE(respondsTo(QStringLiteral("d1")), 1);
        QCOMPARE(shutdown, LogosShutdown::Asynchronous);
        QCOMPARE(answerTo(QStringLiteral("d1")), QStringLiteral("cancelled"));
        QTRY_COMPARE(m_finished, 1);
        QCOMPARE(manager().count(QStringLiteral("acknowledge_access a1")), 0);
    }

    // The host unloads while the person's Open waits on approve_access: the unload leaves that
    // request to the call, which opened it, and waits for its answer. Before, it was answered
    // cancelled while the wallet opened.
    void anUnloadDuringAnApproveAnswersWhatTheManagerDid() {
        manager().requests = { QStringLiteral("a1") };
        start();
        deliver(QStringLiteral("d1"), kOpen, openParams(QStringLiteral("a1")));
        QTRY_VERIFY(shown().contains(QStringLiteral("a1")));
        LogosShutdown shutdown = LogosShutdown::Synchronous;
        manager().during.insert(QStringLiteral("approve_access"), [&] {
            shutdown = unload();
            QTest::qWait(50);
            QCOMPARE(respondsTo(QStringLiteral("d1")), 0);
            QCOMPARE(m_finished, 0);
        });
        QVERIFY(m_backend->approveAccess(QStringLiteral("a1"), QStringLiteral("b-a1"), QString(), QStringLiteral("pw")));
        QCOMPARE(shutdown, LogosShutdown::Asynchronous);
        QTRY_COMPARE(m_finished, 1);
        QCOMPARE(respondsTo(QStringLiteral("d1")), 1);
        QCOMPARE(answerTo(QStringLiteral("d1")), QStringLiteral("ok"));
    }

    // The same, and the manager refuses: not opened, so put off.
    void anUnloadDuringARefusedApproveAnswersCancelled() {
        manager().requests = { QStringLiteral("a1") };
        manager().approveError = QStringLiteral("wrong password");
        start();
        deliver(QStringLiteral("d1"), kOpen, openParams(QStringLiteral("a1")));
        QTRY_VERIFY(shown().contains(QStringLiteral("a1")));
        manager().during.insert(QStringLiteral("approve_access"), [&] { unload(); });
        QVERIFY(!m_backend->approveAccess(QStringLiteral("a1"), QStringLiteral("b-a1"), QString(), QStringLiteral("pw")));
        QTRY_COMPARE(m_finished, 1);
        QCOMPARE(respondsTo(QStringLiteral("d1")), 1);
        QCOMPARE(answerTo(QStringLiteral("d1")), QStringLiteral("cancelled"));
    }

    // An approve with no delivery waiting on it (opened from the list) holds the unload until
    // its call returns. Before, the unload was done at once.
    void anUnloadWaitsForAnApproveWithoutADelivery() {
        manager().requests = { QStringLiteral("a1") };
        start();
        QVERIFY(m_backend->showAccess(QStringLiteral("a1")));
        LogosShutdown shutdown = LogosShutdown::Synchronous;
        manager().during.insert(QStringLiteral("approve_access"), [&] { shutdown = unload(); });
        QVERIFY(m_backend->approveAccess(QStringLiteral("a1"), QStringLiteral("b-a1"), QString(), QStringLiteral("pw")));
        QCOMPARE(shutdown, LogosShutdown::Asynchronous);
        QCOMPARE(m_finished, 1);
    }

    // A second open delivered while the first's acknowledge_access runs the event loop waits
    // behind it. Before, it was put on screen, then replaced by the first.
    void anOpenDuringTheFirstsAcknowledgeWaits() {
        manager().requests = { QStringLiteral("a1"), QStringLiteral("a2") };
        start();
        manager().during.insert(QStringLiteral("acknowledge_access"), [&] {
            deliver(QStringLiteral("d2"), kOpen, openParams(QStringLiteral("a2")));
            QTest::qWait(50);
        });
        deliver(QStringLiteral("d1"), kOpen, openParams(QStringLiteral("a1")));
        QTRY_VERIFY(shown().contains(QStringLiteral("a1")));
        QTest::qWait(50);
        QCOMPARE(manager().count(QStringLiteral("acknowledge_access a2")), 0);
        QVERIFY(shown().contains(QStringLiteral("a1")));
        QCOMPARE(respondsTo(QStringLiteral("d2")), 0);
        // Its turn comes when the sheet closes.
        m_backend->dismissAccess(QStringLiteral("a1"));
        QTRY_VERIFY(shown().contains(QStringLiteral("a2")));
        QCOMPARE(answerTo(QStringLiteral("d1")), QStringLiteral("cancelled"));
        QCOMPARE(respondsTo(QStringLiteral("d2")), 0);
    }

    // The same while the next is being picked: one delivered during that call to the manager
    // waits behind it, and the order holds.
    void anOpenWhileTheNextIsPickedWaitsItsTurn() {
        manager().requests = { QStringLiteral("a1"), QStringLiteral("a2"), QStringLiteral("a3") };
        start();
        deliver(QStringLiteral("d1"), kOpen, openParams(QStringLiteral("a1")));
        QTRY_VERIFY(shown().contains(QStringLiteral("a1")));
        deliver(QStringLiteral("d2"), kOpen, openParams(QStringLiteral("a2")));
        QTest::qWait(20);
        manager().during.insert(QStringLiteral("access_requests"), [&] {
            deliver(QStringLiteral("d3"), kOpen, openParams(QStringLiteral("a3")));
            QTest::qWait(20);
        });
        m_backend->dismissAccess(QStringLiteral("a1"));
        QTRY_VERIFY(shown().contains(QStringLiteral("a2")));
        QTest::qWait(50);
        QVERIFY(shown().contains(QStringLiteral("a2")));
        QCOMPARE(manager().count(QStringLiteral("acknowledge_access a3")), 0);
        QCOMPARE(respondsTo(QStringLiteral("d3")), 0);
    }

    // A request waiting behind the sheet that the manager drops unacknowledged (its 5-minute
    // ABANDONED_OFFER_TTL) is answered then, not when its turn comes; one it still holds waits on.
    void aWaitingRequestTheManagerDropsIsAnsweredThen() {
        manager().requests = { QStringLiteral("a1"), QStringLiteral("a2"), QStringLiteral("a3") };
        start();
        deliver(QStringLiteral("d1"), kOpen, openParams(QStringLiteral("a1")));
        QTRY_VERIFY(shown().contains(QStringLiteral("a1")));
        deliver(QStringLiteral("d2"), kOpen, openParams(QStringLiteral("a2")));
        deliver(QStringLiteral("d3"), kOpen, openParams(QStringLiteral("a3")));
        QTest::qWait(200);
        QCOMPARE(intents().responds.size(), 0);
        manager().requests.removeAll(QStringLiteral("a2"));
        QTRY_COMPARE(respondsTo(QStringLiteral("d2")), 1);
        QCOMPARE(answerTo(QStringLiteral("d2")), QStringLiteral("cancelled"));
        QTest::qWait(200);
        QCOMPARE(respondsTo(QStringLiteral("d3")), 0);
        QVERIFY(shown().contains(QStringLiteral("a1")));
        QCOMPARE(manager().count(QStringLiteral("acknowledge_access a2")), 0);
    }

    // A second Open of the same request during the first's call (the view's watch gave up on
    // it), refused by the manager, leaves the first protected: an unload then still leaves the
    // request to the first call's outcome.
    void aNestedApproveLeavesTheFirstProtected() {
        manager().requests = { QStringLiteral("a1") };
        start();
        deliver(QStringLiteral("d1"), kOpen, openParams(QStringLiteral("a1")));
        QTRY_VERIFY(shown().contains(QStringLiteral("a1")));
        manager().during.insert(QStringLiteral("approve_access"), [&] {
            manager().approveError = QStringLiteral("busy");
            QVERIFY(!m_backend->approveAccess(QStringLiteral("a1"), QStringLiteral("b-a1"), QString(),
                                              QStringLiteral("pw")));
            manager().approveError.clear();
            QCOMPARE(unload(), LogosShutdown::Asynchronous);
            QCOMPARE(respondsTo(QStringLiteral("d1")), 0);
        });
        QVERIFY(m_backend->approveAccess(QStringLiteral("a1"), QStringLiteral("b-a1"), QString(), QStringLiteral("pw")));
        QTRY_COMPARE(m_finished, 1);
        QCOMPARE(respondsTo(QStringLiteral("d1")), 1);
        QCOMPARE(answerTo(QStringLiteral("d1")), QStringLiteral("ok"));
    }

    // An approve_access that hasn't returned within the unload's call time is answered failed (its
    // outcome unknown), and the unload finishes without it; its late outcome isn't sent again.
    void aSlowApproveAtUnloadIsAnsweredFailed() {
        manager().requests = { QStringLiteral("a1") };
        start();
        deliver(QStringLiteral("d1"), kOpen, openParams(QStringLiteral("a1")));
        QTRY_VERIFY(shown().contains(QStringLiteral("a1")));
        manager().during.insert(QStringLiteral("approve_access"), [&] {
            QCOMPARE(unload(), LogosShutdown::Asynchronous);
            QTRY_COMPARE(m_finished, 1);
            QCOMPARE(answerTo(QStringLiteral("d1")), QStringLiteral("failed"));
        });
        QVERIFY(m_backend->approveAccess(QStringLiteral("a1"), QStringLiteral("b-a1"), QString(), QStringLiteral("pw")));
        QTest::qWait(100);
        QCOMPARE(respondsTo(QStringLiteral("d1")), 1);
        QCOMPARE(m_finished, 1);
    }

    // A waiting request another custodian approved is gone from the manager's list before its
    // access_settled is heard: a check then doesn't answer it cancelled, the event answers ok.
    void aWaitingRequestApprovedElsewhereIsAnsweredOk() {
        manager().requests = { QStringLiteral("a1"), QStringLiteral("a2") };
        start();
        deliver(QStringLiteral("d1"), kOpen, openParams(QStringLiteral("a1")));
        QTRY_VERIFY(shown().contains(QStringLiteral("a1")));
        deliver(QStringLiteral("d2"), kOpen, openParams(QStringLiteral("a2")));
        QTest::qWait(20);
        // Settled between the manager's answer to a check and the event being heard.
        manager().requests.removeAll(QStringLiteral("a2"));
        manager().during.insert(QStringLiteral("access_requests"), [&] {
            manager().accessSettled(QStringLiteral("a2"), QStringLiteral("approved"));
        });
        QTRY_COMPARE(respondsTo(QStringLiteral("d2")), 1);
        QCOMPARE(answerTo(QStringLiteral("d2")), QStringLiteral("ok"));
        QTest::qWait(200);
        QCOMPARE(respondsTo(QStringLiteral("d2")), 1);
    }

    // Checks whose read of the manager fails say nothing about the requests waiting: two in a row
    // don't answer one the manager still holds.
    void failedChecksDontAnswerAWaitingRequest() {
        manager().requests = { QStringLiteral("a1"), QStringLiteral("a2") };
        start();
        deliver(QStringLiteral("d1"), kOpen, openParams(QStringLiteral("a1")));
        QTRY_VERIFY(shown().contains(QStringLiteral("a1")));
        deliver(QStringLiteral("d2"), kOpen, openParams(QStringLiteral("a2")));
        QTest::qWait(20);
        const int reads = manager().count(QStringLiteral("access_requests"));
        manager().failingReads = 2;
        QTRY_COMPARE(manager().failingReads, 0);
        QTest::qWait(150);
        QCOMPARE(respondsTo(QStringLiteral("d2")), 0);
        // Both failed, and the checks since read it held.
        QVERIFY(manager().count(QStringLiteral("access_requests")) >= reads + 4);
        QVERIFY(shown().contains(QStringLiteral("a1")));
    }

    // The same when the sheet closes: a failed read doesn't put off the next one waiting; it
    // comes up if the manager acknowledges it.
    void aFailedReadDoesntPutOffTheNext() {
        manager().requests = { QStringLiteral("a1"), QStringLiteral("a2") };
        start();
        deliver(QStringLiteral("d1"), kOpen, openParams(QStringLiteral("a1")));
        QTRY_VERIFY(shown().contains(QStringLiteral("a1")));
        deliver(QStringLiteral("d2"), kOpen, openParams(QStringLiteral("a2")));
        QTest::qWait(20);
        manager().failingReads = 1;
        m_backend->dismissAccess(QStringLiteral("a1"));
        QCOMPARE(manager().failingReads, 0);
        QVERIFY(shown().contains(QStringLiteral("a2")));
        QTest::qWait(50);
        QCOMPARE(respondsTo(QStringLiteral("d2")), 0);
    }

    // P2b: once unloading, an event from the keystore or the manager reads nothing.
    void eventsAfterTheUnloadStartNothing() {
        start();
        QCOMPARE(unload(), LogosShutdown::Synchronous);
        const int keystore = m_modules->keystore_module.calls.size();
        const int before = manager().calls.size();
        m_modules->keystore_module.accountsChanged(1);
        manager().accessRequested(QStringLiteral("a9"));
        manager().accessSettled(QStringLiteral("a8"), QStringLiteral("approved"));
        QTest::qWait(200);
        QCOMPARE(m_modules->keystore_module.calls.mid(keystore), QStringList());
        QCOMPARE(manager().calls.mid(before), QStringList());
    }

    // P2b: an unlock ask intents_module hasn't answered when the unload begins is waited for, and
    // withdrawn once it was taken; its result isn't read.
    void anUnlockAskInFlightAtUnloadIsWithdrawn() {
        intents().holdRequests = true;
        start();
        m_backend->askUnlock();
        QCOMPARE(intents().calls, QStringList{ QStringLiteral("request wallets.unlock") });
        QCOMPARE(unload(), LogosShutdown::Asynchronous);
        QVERIFY(intents().releaseRequest());
        QTRY_COMPARE(m_finished, 1);
        QCOMPARE(intents().calls, (QStringList{ QStringLiteral("request wallets.unlock"), QStringLiteral("cancel u1") }));
    }

    // P2b: the person's Unlock once unloading asks nothing.
    void anUnlockAfterTheUnloadAsksNothing() {
        start();
        QCOMPARE(unload(), LogosShutdown::Synchronous);
        m_backend->askUnlock();
        QTest::qWait(100);
        QCOMPARE(intents().calls, QStringList());
    }
};

QTEST_GUILESS_MAIN(LifecycleTest)
#include "lifecycle_test.moc"
