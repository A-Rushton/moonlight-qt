#include "nvapp.h"
#include "apollohost.h"

#define SER_APPNAME "name"
#define SER_APPID "id"
#define SER_APPUUID "uuid"
#define SER_APPHDR "hdr"
#define SER_APPCOLLECTOR "appcollector"
#define SER_HIDDEN "hidden"
#define SER_DIRECTLAUNCH "directlaunch"

NvApp::NvApp(QSettings& settings)
{
    name = settings.value(SER_APPNAME).toString();
    id = settings.value(SER_APPID).toInt();
    uuid = settings.value(SER_APPUUID).toString();
    hdrSupported = settings.value(SER_APPHDR).toBool();
    isAppCollectorGame = settings.value(SER_APPCOLLECTOR).toBool();
    hidden = settings.value(SER_HIDDEN).toBool();
    directLaunch = settings.value(SER_DIRECTLAUNCH).toBool();
}

void NvApp::serialize(QSettings& settings) const
{
    settings.setValue(SER_APPNAME, name);
    settings.setValue(SER_APPID, id);
    settings.setValue(SER_APPUUID, uuid);
    settings.setValue(SER_APPHDR, hdrSupported);
    settings.setValue(SER_APPCOLLECTOR, isAppCollectorGame);
    settings.setValue(SER_HIDDEN, hidden);
    settings.setValue(SER_DIRECTLAUNCH, directLaunch);
}

QVector<NvApp> NvApp::mergeClientAttributes(const QVector<NvApp>& known, QVector<NvApp> fresh)
{
    for (NvApp& freshApp : fresh) {
        const NvApp* knownApp = nullptr;
        for (const NvApp& candidate : known) {
            if (candidate.id == freshApp.id) {
                knownApp = &candidate;
                break;
            }
        }

        if (knownApp != nullptr) {
            freshApp.hidden = knownApp->hidden;
            freshApp.directLaunch = knownApp->directLaunch;
        }

        // Hide Apollo's utility entries the first time we can identify them, then respect
        // the user's choice. Apps saved before UUIDs were stored count as newly identified.
        bool newlyIdentified = knownApp == nullptr || knownApp->uuid.isEmpty();
        if (newlyIdentified && ApolloHostInfo::isUtilityApp(freshApp.uuid)) {
            freshApp.hidden = true;
        }
    }

    return fresh;
}
