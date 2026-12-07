#include "keys_probe_ui_backend.h"

#include "logos_sdk.h"

#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QTimer>

namespace {
const QString kIntents = QStringLiteral("intents_module");
constexpr int kCallMs = 10000;

QJsonObject parse(const QString& v) { return QJsonDocument::fromJson(v.toUtf8()).object(); }

// keys_probe's status, whether it comes as the object or as a JSON string of it.
QJsonObject parseStatus(const QString& v)
{
    const QJsonValue first = QJsonDocument::fromJson(("[" + v + "]").toUtf8()).array().at(0);
    return first.isString() ? parse(first.toString()) : first.toObject();
}
}

void KeysProbeUiBackend::onContextReady()
{
    modules().bind_intents(kIntents).onSettled([this](const QString& handle) {
        QTimer::singleShot(0, this, [this, handle] { fetchResult(handle); });
    });
    m_poll.setInterval(500);
    QObject::connect(&m_poll, &QTimer::timeout, this, [this] { poll(); });
    m_poll.start();
}

void KeysProbeUiBackend::poll()
{
    if (m_polling) return;
    m_polling = true;
    modules().keys_probe.statusAsync([this](QString reply) {
        QTimer::singleShot(0, this, [this, reply] {
            m_polling = false;
            const QJsonObject s = parseStatus(reply);
            const QString handle = s.value(QStringLiteral("handle")).toString();
            if (s.value(QStringLiteral("state")).toString() != QStringLiteral("asking") || handle.isEmpty()
                || handle == asked())
                return;
            setAsked(handle);
            askOpen(handle);
        });
    }, Timeout(5000));
}

void KeysProbeUiBackend::askNewWallet()
{
    if (isContextReady())
        modules().keys_probe.ask_new_walletAsync([](QString) {}, Timeout(5000));
}

void KeysProbeUiBackend::askOpen(const QString& handle)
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
