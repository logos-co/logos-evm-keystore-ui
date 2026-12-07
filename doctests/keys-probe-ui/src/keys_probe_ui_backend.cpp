#include "keys_probe_ui_backend.h"

#include "logos_sdk.h"

#include <QJsonDocument>
#include <QJsonObject>
#include <QTimer>

namespace {
const QString kIntents = QStringLiteral("intents_module");
constexpr int kCallMs = 10000;

QJsonObject parse(const QString& v) { return QJsonDocument::fromJson(v.toUtf8()).object(); }
}

void KeysProbeUiBackend::onContextReady()
{
    modules().bind_intents(kIntents).onSettled([this](const QString& handle) {
        QTimer::singleShot(0, this, [this, handle] { fetchResult(handle); });
    });
}

void KeysProbeUiBackend::askOpen(QString handle)
{
    if (!m_handle.isEmpty() && isContextReady())
        modules().bind_intents(kIntents).cancelAsync(m_handle, m_receipt, [](QString) {}, Timeout(kCallMs));
    m_handle.clear();
    m_receipt.clear();
    const int ask = ++m_ask;
    setAnswer(QStringLiteral("asking"));
    if (!isContextReady()) {
        setAnswer(QStringLiteral("unavailable"));
        return;
    }
    const QJsonObject params{{QStringLiteral("handle"), handle}};
    modules().bind_intents(kIntents).requestAsyncResult(QStringLiteral("keystore.accounts.open"),
        QString::fromUtf8(QJsonDocument(params).toJson(QJsonDocument::Compact)),
        [this, ask](logos::AsyncResult<QString> reply) {
            const QJsonObject r = parse(reply.value);
            const bool taken = reply.ok() && r.value(QStringLiteral("ok")).toBool();
            if (ask != m_ask) {
                if (taken)
                    modules().bind_intents(kIntents).cancelAsync(r.value(QStringLiteral("handle")).toString(),
                        r.value(QStringLiteral("receipt")).toString(), [](QString) {}, Timeout(kCallMs));
                return;
            }
            if (!taken) {
                const QString error = r.value(QStringLiteral("error")).toString();
                setAnswer(error.isEmpty() ? QStringLiteral("failed") : error);
                return;
            }
            m_handle = r.value(QStringLiteral("handle")).toString();
            m_receipt = r.value(QStringLiteral("receipt")).toString();
            setAnswer(QStringLiteral("waiting"));
            fetchResult(m_handle);   // it may have settled before this reply
        },
        Timeout(kCallMs));
}

void KeysProbeUiBackend::fetchResult(const QString& handle)
{
    if (handle.isEmpty() || handle != m_handle || !isContextReady()) return;
    modules().bind_intents(kIntents).resultAsyncResult(handle, m_receipt,
        [this, handle](logos::AsyncResult<QString> reply) {
            if (handle != m_handle) return;
            const QJsonObject r = parse(reply.value);
            if (reply.ok() && r.value(QStringLiteral("state")).toString() != QStringLiteral("settled")) return;
            m_handle.clear();
            m_receipt.clear();
            const QJsonObject result = r.value(QStringLiteral("result")).toObject();
            setAnswer(result.value(QStringLiteral("ok")).toBool() ? QStringLiteral("ok")
                      : result.value(QStringLiteral("error")).toString(QStringLiteral("failed")));
        },
        Timeout(kCallMs));
}
