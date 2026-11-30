#include "apollohost.h"

#include <QCoreApplication>
#include <QXmlStreamReader>

namespace {

struct PermissionName {
    uint32_t bit;
    const char* name;
};

// Labels match Apollo's web UI so the user can find the matching toggle
const PermissionName k_InputPermissions[] = {
    { ApolloHostInfo::InputController, QT_TRANSLATE_NOOP("ApolloHostInfo", "Controller Input") },
    { ApolloHostInfo::InputKeyboard, QT_TRANSLATE_NOOP("ApolloHostInfo", "Keyboard Input") },
    { ApolloHostInfo::InputMouse, QT_TRANSLATE_NOOP("ApolloHostInfo", "Mouse Input") },
};

QString permissionName(uint32_t bit)
{
    switch (bit) {
    case ApolloHostInfo::ListApps:
        return QCoreApplication::translate("ApolloHostInfo", "List Apps");
    case ApolloHostInfo::ViewStreams:
        return QCoreApplication::translate("ApolloHostInfo", "View Streams");
    case ApolloHostInfo::LaunchApps:
        return QCoreApplication::translate("ApolloHostInfo", "Launch Apps");
    }

    for (const PermissionName& perm : k_InputPermissions) {
        if (perm.bit == bit) {
            return QCoreApplication::translate("ApolloHostInfo", perm.name);
        }
    }

    Q_UNREACHABLE();
}

bool readElement(const QString& xml, QLatin1String name, QString& value)
{
    QXmlStreamReader reader(xml);
    while (!reader.atEnd()) {
        if (reader.readNext() == QXmlStreamReader::StartElement && reader.name() == name) {
            value = reader.readElementText();
            return true;
        }
    }
    return false;
}

// From Apollo's src/process.h
const char* const k_UtilityAppUuids[] = {
    "8CB5C136-DA67-4F99-B4A1-F9CD35005CF4", // Remote Input
    "E16CBE1B-295D-4632-9A76-EC4180C857D3", // Terminate
};

}

ApolloHostInfo ApolloHostInfo::fromServerInfo(const QString& serverInfoXml, bool paired)
{
    ApolloHostInfo info;

    QString value;
    if (!paired || !readElement(serverInfoXml, QLatin1String("Permission"), value)) {
        return info;
    }

    bool ok;
    uint32_t permissions = value.toUInt(&ok);
    if (!ok) {
        return info;
    }

    info.m_IsApollo = true;
    info.m_Permissions = permissions;

    QString driverReady;
    if (readElement(serverInfoXml, QLatin1String("VirtualDisplayDriverReady"), driverReady)) {
        info.m_VirtualDisplayDriverReady = driverReady != QLatin1String("false");
    }

    return info;
}

bool ApolloHostInfo::isUtilityApp(const QString& appUuid)
{
    for (const char* uuid : k_UtilityAppUuids) {
        if (appUuid.compare(QLatin1String(uuid), Qt::CaseInsensitive) == 0) {
            return true;
        }
    }
    return false;
}

QStringList ApolloHostInfo::missingFor(Action action) const
{
    QStringList missing;
    if (!m_IsApollo) {
        return missing;
    }

    switch (action) {
    case Action::Launch:
    case Action::Quit:
        if (!has(LaunchApps)) {
            missing.append(permissionName(LaunchApps));
        }
        break;
    case Action::Resume:
        // Apollo lets a client with either permission join the app that's already running
        if (!hasAny(ViewStreams | LaunchApps)) {
            missing.append(permissionName(ViewStreams));
        }
        break;
    }

    return missing;
}

QStringList ApolloHostInfo::missingInput() const
{
    QStringList missing;
    if (!m_IsApollo) {
        return missing;
    }

    for (const PermissionName& perm : k_InputPermissions) {
        if (!has(perm.bit)) {
            missing.append(QCoreApplication::translate("ApolloHostInfo", perm.name));
        }
    }
    return missing;
}

QString ApolloHostInfo::permissionDeniedMessage(Action action, const QString& hostName) const
{
    if (!m_IsApollo) {
        return QString();
    }

    QString what;
    switch (action) {
    case Action::Launch:
        what = QCoreApplication::translate("ApolloHostInfo", "%1 won't let this device start apps.").arg(hostName);
        break;
    case Action::Resume:
        what = QCoreApplication::translate("ApolloHostInfo", "%1 won't let this device join the running app.").arg(hostName);
        break;
    case Action::Quit:
        what = QCoreApplication::translate("ApolloHostInfo", "%1 won't let this device quit apps.").arg(hostName);
        break;
    }

    QStringList missing = missingFor(action);
    QString fix = missing.isEmpty()
            ? QCoreApplication::translate("ApolloHostInfo", "Check this device's permissions")
            : QCoreApplication::translate("ApolloHostInfo", "Turn on %1 for this device").arg(missing.join(", "));

    return what + "\n\n" +
           QCoreApplication::translate("ApolloHostInfo", "%1 under PIN > Device Management in Apollo's web UI on the host.").arg(fix);
}
