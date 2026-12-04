#pragma once

#include "logos_module_context.h"
#include "rep_keys_probe_ui_source.h"

#include <QString>

// Sends the person to the keys app with keys_probe's requests, through intents_module, as a wallet
// app's backend does: one ask at a time, the newest's answer in `answer`.
class KeysProbeUiBackend : public KeysProbeUiSimpleSource, public LogosModuleContext
{
public:
    void askOpen(QString handle) override;

protected:
    void onContextReady() override;

private:
    void fetchResult(const QString& handle);

    int m_ask = 0;
    QString m_handle;
    QString m_receipt;
};
