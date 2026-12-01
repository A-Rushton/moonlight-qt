#include "clipboardsync.h"

#include "backend/nvcomputer.h"
#include "backend/nvhttp.h"

#include "SDL_compat.h"

namespace {

const int k_PullTimeoutMs = 5000;

// Short so a slow host doesn't hold the stream window open
const int k_FinalPullTimeoutMs = 1500;

QString readLocalClipboard()
{
    if (!SDL_HasClipboardText()) {
        return QString();
    }

    char* text = SDL_GetClipboardText();
    if (text == nullptr) {
        return QString();
    }

    QString result = QString::fromUtf8(text);
    SDL_free(text);
    return result;
}

}

ClipboardSync* ClipboardSync::create(NvComputer* computer, int hostTextReadyEventCode)
{
    QReadLocker lock(&computer->lock);

    bool canPush = computer->apolloHost.canSetHostClipboard();
    bool canPull = computer->apolloHost.canReadHostClipboard();
    if (!canPush && !canPull) {
        return nullptr;
    }

    return new ClipboardSync(computer, canPush, canPull, hostTextReadyEventCode);
}

ClipboardSync::ClipboardSync(NvComputer* computer, bool canPush, bool canPull, int hostTextReadyEventCode)
    : m_Address(computer->activeAddress),
      m_HttpsPort(computer->activeHttpsPort),
      m_ServerCert(computer->serverCert),
      m_CanPush(canPush),
      m_CanPull(canPull),
      m_HostTextReadyEventCode(hostTextReadyEventCode)
{
    // One thread keeps a push and the following pull in order
    m_Pool.setMaxThreadCount(1);

    SDL_LogInfo(SDL_LOG_CATEGORY_APPLICATION,
                "Apollo clipboard sync enabled (send: %d, receive: %d)",
                canPush, canPull);
}

ClipboardSync::~ClipboardSync()
{
    m_Pool.clear();
    m_Pool.waitForDone();
}

void ClipboardSync::onFocusGained()
{
    if (!m_CanPush) {
        return;
    }

    QString text = readLocalClipboard();
    if (!m_Policy.shouldPush(text)) {
        return;
    }

    m_Pool.start([this, text]() {
        try {
            NvHTTP http(m_Address, m_HttpsPort, m_ServerCert, true);
            http.setClipboardText(text);
            m_Policy.noteSynced(text);
        } catch (const std::exception& e) {
            SDL_LogWarn(SDL_LOG_CATEGORY_APPLICATION,
                        "Failed to send clipboard to host: %s",
                        e.what());
        }
    });
}

void ClipboardSync::onFocusLost()
{
    if (!m_CanPull) {
        return;
    }

    startPull(k_PullTimeoutMs, true);
}

void ClipboardSync::onStreamEnding()
{
    if (!m_CanPull) {
        return;
    }

    // A queued send would be pointless now and would delay the final read
    m_Pool.clear();
    startPull(k_FinalPullTimeoutMs, false);
    m_Pool.waitForDone();

    applyHostText();
}

void ClipboardSync::startPull(int timeoutMs, bool notifyEventLoop)
{
    m_Pool.start([this, timeoutMs, notifyEventLoop]() {
        QString text;
        try {
            NvHTTP http(m_Address, m_HttpsPort, m_ServerCert, true);
            text = http.getClipboardText(timeoutMs);
        } catch (const std::exception& e) {
            SDL_LogWarn(SDL_LOG_CATEGORY_APPLICATION,
                        "Failed to read clipboard from host: %s",
                        e.what());
            return;
        }

        {
            std::lock_guard<std::mutex> lock(m_PendingLock);
            m_PendingHostText = text;
        }

        if (!notifyEventLoop) {
            return;
        }

        SDL_Event event = {};
        event.type = SDL_USEREVENT;
        event.user.code = m_HostTextReadyEventCode;
        SDL_PushEvent(&event);
    });
}

void ClipboardSync::applyHostText()
{
    QString text;
    {
        std::lock_guard<std::mutex> lock(m_PendingLock);
        text.swap(m_PendingHostText);
    }

    if (!m_Policy.shouldApplyFromHost(text, readLocalClipboard())) {
        return;
    }

    m_Policy.noteSynced(text);
    SDL_SetClipboardText(text.toUtf8().constData());
}
