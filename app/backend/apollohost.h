#pragma once

#include <QString>
#include <QStringList>

#include <cstdint>

// Per-client permissions and extensions that Apollo (a Sunshine fork) reports in /serverinfo.
// Bit values mirror crypto::PERM in Apollo's src/crypto.h.
class ApolloHostInfo
{
public:
    enum Permission : uint32_t {
        InputController = 1u << 8,
        InputTouch      = 1u << 9,
        InputPen        = 1u << 10,
        InputMouse      = 1u << 11,
        InputKeyboard   = 1u << 12,
        ClipboardSet    = 1u << 16,
        ClipboardRead   = 1u << 17,
        ServerCommand   = 1u << 20,
        ListApps        = 1u << 24,
        ViewStreams     = 1u << 25,
        LaunchApps      = 1u << 26,
    };

    enum class Action {
        Launch,
        Resume,
        Quit,
    };

    // Apollo only reports real permissions over HTTPS to a paired client; over HTTP it sends 0
    static ApolloHostInfo fromServerInfo(const QString& serverInfoXml, bool paired);

    bool isApollo() const { return m_IsApollo; }
    uint32_t permissions() const { return m_Permissions; }
    bool has(uint32_t permission) const { return m_IsApollo && (m_Permissions & permission) == permission; }

    bool canSetHostClipboard() const { return has(ClipboardSet) && hasAny(ViewStreams | LaunchApps); }
    bool canReadHostClipboard() const { return has(ClipboardRead) && hasAny(ViewStreams | LaunchApps); }

    // Remote Input and Terminate: tools Apollo adds to the app list, not things to stream.
    // Its Virtual Display entry is excluded because it's the usual way to stream the desktop.
    static bool isUtilityApp(const QString& appUuid);

    // Apollo only reports this on Windows hosts, so absence means ready
    bool virtualDisplayDriverReady() const { return m_VirtualDisplayDriverReady; }

    // Human-readable names of the permissions an action needs that this client lacks
    QStringList missingFor(Action action) const;

    // Input permissions this client lacks, for warning before a stream starts
    QStringList missingInput() const;

    // Message for a 403 from the host, or an empty string if the host isn't Apollo
    QString permissionDeniedMessage(Action action, const QString& hostName) const;

    bool operator==(const ApolloHostInfo& other) const
    {
        return m_IsApollo == other.m_IsApollo &&
               m_Permissions == other.m_Permissions &&
               m_VirtualDisplayDriverReady == other.m_VirtualDisplayDriverReady;
    }
    bool operator!=(const ApolloHostInfo& other) const { return !(*this == other); }

private:
    bool hasAny(uint32_t permissions) const { return m_IsApollo && (m_Permissions & permissions) != 0; }

    bool m_IsApollo = false;
    uint32_t m_Permissions = 0;
    bool m_VirtualDisplayDriverReady = true;
};
