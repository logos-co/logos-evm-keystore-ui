#pragma once

#include "logos_module_context.h"
#include "rep_keys_probe_ui_source.h"

#include <QString>
#include <QTimer>

// Sends the person to the keys app with keys_probe's requests, through intents_module, as a wallet
// app's backend does: it reads keys_probe every 500 ms and asks once per request, the newest's
// answer in `answer`.
class KeysProbeUiBackend : public KeysProbeUiSimpleSource, public LogosModuleContext
{
public:
    void askNewWallet() override;

protected:
    void onContextReady() override;

private:
    void poll();
    void askOpen(const QString& handle);
    void fetchResult(const QString& handle);

    QTimer m_poll;
    bool m_polling = false;

    int m_ask = 0;
    QString m_handle;
    QString m_receipt;
};
