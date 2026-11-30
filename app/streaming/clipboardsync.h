#pragma once

#include "clipboardsyncpolicy.h"
#include "backend/nvaddress.h"

#include <QSslCertificate>
#include <QThreadPool>

#include <mutex>

class NvComputer;

// Syncs text with an Apollo host's clipboard: the client clipboard is sent when the stream
// window gains focus and the host clipboard is fetched when it loses focus. HTTP runs on a
// private single-thread pool; SDL clipboard calls stay on the session (main) thread.
class ClipboardSync
{
public:
    // Returns nullptr when the host isn't Apollo or grants no clipboard permission
    static ClipboardSync* create(NvComputer* computer, int hostTextReadyEventCode);

    ~ClipboardSync();

    void onFocusGained();
    void onFocusLost();

    // Fetches the host clipboard one last time, blocking briefly. Call while still connected:
    // ending the stream from the keyboard or gamepad never produces a focus-lost event.
    void onStreamEnding();

    // Call on the main thread when hostTextReadyEventCode arrives
    void applyHostText();

private:
    void startPull(int timeoutMs, bool notifyEventLoop);

    ClipboardSync(NvComputer* computer, bool canPush, bool canPull, int hostTextReadyEventCode);

    NvAddress m_Address;
    uint16_t m_HttpsPort;
    QSslCertificate m_ServerCert;
    bool m_CanPush;
    bool m_CanPull;
    int m_HostTextReadyEventCode;

    ClipboardSyncPolicy m_Policy;
    QThreadPool m_Pool;

    std::mutex m_PendingLock;
    QString m_PendingHostText;
};
