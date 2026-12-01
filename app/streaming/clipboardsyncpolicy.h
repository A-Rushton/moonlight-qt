#pragma once

#include <QString>

#include <mutex>

// Decides when clipboard text should cross between client and host. Remembering the last text
// that crossed stops a pulled host clipboard from being pushed straight back.
class ClipboardSyncPolicy
{
public:
    // Large clipboards would stall the request thread; plain text this size covers real copy/paste
    static constexpr int k_MaxBytes = 256 * 1024;

    bool shouldPush(const QString& localText) const
    {
        std::lock_guard<std::mutex> lock(m_Lock);
        return isTransferable(localText) && localText != m_LastSynced;
    }

    bool shouldApplyFromHost(const QString& hostText, const QString& localText) const
    {
        std::lock_guard<std::mutex> lock(m_Lock);
        return isTransferable(hostText) && hostText != localText;
    }

    void noteSynced(const QString& text)
    {
        std::lock_guard<std::mutex> lock(m_Lock);
        m_LastSynced = text;
    }

private:
    static bool isTransferable(const QString& text)
    {
        return !text.isEmpty() && text.toUtf8().size() <= k_MaxBytes;
    }

    mutable std::mutex m_Lock;
    QString m_LastSynced;
};
