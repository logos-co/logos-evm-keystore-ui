#pragma once

#include "rep_keystore_intent_probe_source.h"
#include "logos_module_context.h"

#include <QString>
#include <QVector>

// Asks intents_module for intents, as itself, and publishes each outcome; asks the signer manager
// to open a wallet for it. Provides wallets.unlock: a delivery waits for the test to answer it.
class KeystoreIntentProbeBackend : public KeystoreIntentProbeSimpleSource,
                                   public LogosModuleContext
{
public:
    void ask(QString intent, QString paramsJson) override;
    void withdraw(int ask) override;
    void call(QString method, QString argJson) override;
    void answer(bool ok, QString error) override;

    // intents_module's delivery (the generated glue lets no one else call it).
    QString deliver(const QString& dispatch, const QString& intent, const QString& paramsJson,
                    const QString& requester);

protected:
    void onContextReady() override;

private:
    struct Ask {
        QString handle;
        QString receipt;
        QString outcome;
    };
    void fetchResult(const QString& handle);
    void setOutcomeOf(int ask, const QString& outcome);

    QVector<Ask> m_asks;
    QString m_dispatch;
    int m_deliveries = 0;
};
