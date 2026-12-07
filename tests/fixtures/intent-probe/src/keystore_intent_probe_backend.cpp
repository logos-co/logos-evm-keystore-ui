#include "keystore_intent_probe_backend.h"

#include "logos_sdk.h"

#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>

namespace {

const QString kIntents = QStringLiteral("intents_module");

QJsonObject parse(const QString& v)
{
    return QJsonDocument::fromJson(v.toUtf8()).object();
}

} // namespace

void KeystoreIntentProbeBackend::onContextReady()
{
    modules().bind_intents(kIntents).onSettled([this](const QString& handle) { fetchResult(handle); });
}

void KeystoreIntentProbeBackend::ask(QString intent, QString paramsJson)
{
    const int i = m_asks.size();
    m_asks.append(Ask{});
    setOutcomeOf(i, QStringLiteral("asking"));
    if (!isContextReady()) {
        setOutcomeOf(i, QStringLiteral("refused: no intents_module"));
        return;
    }
    modules().bind_intents(kIntents).requestAsyncResult(intent, paramsJson,
        [this, i](logos::AsyncResult<QString> reply) {
            const QJsonObject r = parse(reply.value);
            if (!reply.ok() || !r.value(QStringLiteral("ok")).toBool()) {
                const QString why = r.value(QStringLiteral("error")).toString();
                setOutcomeOf(i, QStringLiteral("refused: ") + (why.isEmpty() ? QStringLiteral("call failed") : why));
                return;
            }
            m_asks[i].handle = r.value(QStringLiteral("handle")).toString();
            m_asks[i].receipt = r.value(QStringLiteral("receipt")).toString();
            setOutcomeOf(i, QStringLiteral("waiting"));
            fetchResult(m_asks[i].handle);   // it may have settled before this reply
        },
        Timeout(10000));
}

void KeystoreIntentProbeBackend::withdraw(int ask)
{
    if (ask < 0 || ask >= m_asks.size() || m_asks[ask].handle.isEmpty() || !isContextReady()) return;
    const QString handle = m_asks[ask].handle;
    modules().bind_intents(kIntents).cancelAsync(handle, m_asks[ask].receipt,
        [this, ask](const QString& reply) {
            const QJsonObject r = parse(reply);
            setOutcomeOf(ask, r.value(QStringLiteral("ok")).toBool()
                                  ? QStringLiteral("withdrawn")
                                  : QStringLiteral("withdraw refused: ") + r.value(QStringLiteral("error")).toString());
        },
        Timeout(10000));
    m_asks[ask].handle.clear();   // its settled event, if any, is no longer read
}

void KeystoreIntentProbeBackend::fetchResult(const QString& handle)
{
    int i = -1;
    for (int k = 0; k < m_asks.size(); ++k)
        if (!handle.isEmpty() && m_asks[k].handle == handle) i = k;
    if (!isContextReady() || i < 0) return;
    modules().bind_intents(kIntents).resultAsyncResult(handle, m_asks[i].receipt,
        [this, i](logos::AsyncResult<QString> reply) {
            const QJsonObject r = parse(reply.value);
            if (r.value(QStringLiteral("state")).toString() != QStringLiteral("settled")) return;
            const QJsonObject result = r.value(QStringLiteral("result")).toObject();
            setOutcomeOf(i, result.value(QStringLiteral("ok")).toBool()
                                ? QStringLiteral("ok")
                                : QStringLiteral("error: ") + result.value(QStringLiteral("error")).toString());
        },
        Timeout(10000));
}

void KeystoreIntentProbeBackend::setOutcomeOf(int ask, const QString& outcome)
{
    m_asks[ask].outcome = outcome;
    if (ask == m_asks.size() - 1) setOutcome(outcome);
    QJsonArray all;
    for (const Ask& a : m_asks) all.append(a.outcome);
    setOutcomesJson(QString::fromUtf8(QJsonDocument(all).toJson(QJsonDocument::Compact)));
}

void KeystoreIntentProbeBackend::call(QString method, QString argJson)
{
    setReply(QStringLiteral("calling"));
    QString r;
    if (!isContextReady())
        r = QStringLiteral("{\"ok\":false,\"error\":\"no context\"}");
    else if (method == QStringLiteral("request_open"))
        r = modules().signer_manager_module.request_open(argJson);
    else
        r = QStringLiteral("{\"ok\":false,\"error\":\"no such method\"}");
    setReply(r.isEmpty() ? QStringLiteral("{\"ok\":false,\"error\":\"no answer\"}") : r);
    setReplies(replies() + 1);
}

QString KeystoreIntentProbeBackend::deliver(const QString& dispatch, const QString& intent,
                                            const QString& paramsJson, const QString& requester)
{
    if (intent != QStringLiteral("wallets.unlock")) return QStringLiteral("{\"ok\":false}");
    m_dispatch = dispatch;
    const QJsonObject delivered{{QStringLiteral("count"), ++m_deliveries},
                                {QStringLiteral("intent"), intent},
                                {QStringLiteral("params"), parse(paramsJson)},
                                {QStringLiteral("requester"), requester}};
    setDeliveredJson(QString::fromUtf8(QJsonDocument(delivered).toJson(QJsonDocument::Compact)));
    return QStringLiteral("{\"ok\":true}");
}

void KeystoreIntentProbeBackend::answer(bool ok, QString error)
{
    if (m_dispatch.isEmpty() || !isContextReady()) return;
    modules().bind_intents(kIntents).respondAsync(m_dispatch, ok, QStringLiteral("{}"), error,
                                                  [](const QString&) {}, Timeout(10000));
    m_dispatch.clear();
}
