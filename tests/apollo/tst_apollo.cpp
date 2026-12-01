#include "backend/apollohost.h"
#include "backend/nvapp.h"
#include "streaming/clipboardsyncpolicy.h"

#include <QtTest>

namespace {

QString serverInfo(const QString& extra)
{
    return QStringLiteral("<?xml version=\"1.0\" encoding=\"utf-8\"?>"
                          "<root status_code=\"200\"><hostname>desk</hostname>"
                          "<state>SUNSHINE_SERVER_FREE</state><PairStatus>1</PairStatus>%1</root>").arg(extra);
}

QString permissionXml(uint32_t permissions)
{
    return QStringLiteral("<Permission>%1</Permission>").arg(permissions);
}

const QString k_VirtualDisplayUuid = "8902CB19-674A-403D-A587-41B092E900BA";
const QString k_RemoteInputUuid = "8CB5C136-DA67-4F99-B4A1-F9CD35005CF4";
const QString k_TerminateUuid = "E16CBE1B-295D-4632-9A76-EC4180C857D3";

NvApp app(int id, const QString& name, const QString& uuid)
{
    NvApp app;
    app.id = id;
    app.name = name;
    app.uuid = uuid;
    return app;
}

const NvApp* findApp(const QVector<NvApp>& apps, int id)
{
    for (const NvApp& app : apps) {
        if (app.id == id) {
            return &app;
        }
    }
    return nullptr;
}

// Apollo's PERM::_default for newly paired clients
const uint32_t k_ApolloDefault = ApolloHostInfo::ListApps | ApolloHostInfo::ViewStreams;

const uint32_t k_AllInput = ApolloHostInfo::InputController | ApolloHostInfo::InputTouch |
                            ApolloHostInfo::InputPen | ApolloHostInfo::InputMouse |
                            ApolloHostInfo::InputKeyboard;

const uint32_t k_ApolloAll = k_AllInput | ApolloHostInfo::ClipboardSet | ApolloHostInfo::ClipboardRead |
                             ApolloHostInfo::ServerCommand | (0x3u << 18) |
                             ApolloHostInfo::ListApps | ApolloHostInfo::ViewStreams | ApolloHostInfo::LaunchApps;

}

class ApolloTests : public QObject
{
    Q_OBJECT

private slots:
    void fromServerInfo_sunshineHostWithoutPermissionElement_isNotApollo()
    {
        ApolloHostInfo info = ApolloHostInfo::fromServerInfo(serverInfo(""), true);

        QVERIFY(!info.isApollo());
        QVERIFY(info.missingFor(ApolloHostInfo::Action::Launch).isEmpty());
        QVERIFY(info.missingInput().isEmpty());
        QVERIFY(info.permissionDeniedMessage(ApolloHostInfo::Action::Launch, "desk").isEmpty());
    }

    void fromServerInfo_unpairedClient_ignoresPlaceholderPermission()
    {
        // Apollo sends Permission 0 over HTTP, which says nothing about the client's real grants
        ApolloHostInfo info = ApolloHostInfo::fromServerInfo(serverInfo(permissionXml(0)), false);

        QVERIFY(!info.isApollo());
    }

    void fromServerInfo_pairedApolloClient_readsPermissionBits()
    {
        ApolloHostInfo info = ApolloHostInfo::fromServerInfo(serverInfo(permissionXml(k_ApolloDefault)), true);

        QVERIFY(info.isApollo());
        QCOMPARE(info.permissions(), k_ApolloDefault);
        QVERIFY(info.has(ApolloHostInfo::ListApps));
        QVERIFY(!info.has(ApolloHostInfo::LaunchApps));
    }

    void fromServerInfo_nonNumericPermission_isNotApollo()
    {
        ApolloHostInfo info = ApolloHostInfo::fromServerInfo(serverInfo("<Permission>all</Permission>"), true);

        QVERIFY(!info.isApollo());
    }

    void fromServerInfo_fullPermissions_reportsNothingMissing()
    {
        ApolloHostInfo info = ApolloHostInfo::fromServerInfo(serverInfo(permissionXml(k_ApolloAll)), true);

        QVERIFY(info.missingFor(ApolloHostInfo::Action::Launch).isEmpty());
        QVERIFY(info.missingFor(ApolloHostInfo::Action::Resume).isEmpty());
        QVERIFY(info.missingFor(ApolloHostInfo::Action::Quit).isEmpty());
        QVERIFY(info.missingInput().isEmpty());
        QVERIFY(info.canSetHostClipboard());
        QVERIFY(info.canReadHostClipboard());
    }

    void missingFor_launchWithDefaultPermissions_namesLaunchApps()
    {
        ApolloHostInfo info = ApolloHostInfo::fromServerInfo(serverInfo(permissionXml(k_ApolloDefault)), true);

        QCOMPARE(info.missingFor(ApolloHostInfo::Action::Launch), QStringList { "Launch Apps" });
        QCOMPARE(info.missingFor(ApolloHostInfo::Action::Quit), QStringList { "Launch Apps" });
    }

    void missingFor_resumeWithViewOnly_isAllowed()
    {
        // Apollo lets View Streams join an app another client started
        ApolloHostInfo info = ApolloHostInfo::fromServerInfo(serverInfo(permissionXml(k_ApolloDefault)), true);

        QVERIFY(info.missingFor(ApolloHostInfo::Action::Resume).isEmpty());
    }

    void missingFor_resumeWithNoStreamPermission_namesViewStreams()
    {
        ApolloHostInfo info = ApolloHostInfo::fromServerInfo(serverInfo(permissionXml(ApolloHostInfo::ListApps)), true);

        QCOMPARE(info.missingFor(ApolloHostInfo::Action::Resume), QStringList { "View Streams" });
    }

    void missingInput_defaultPermissions_namesControllerKeyboardAndMouse()
    {
        ApolloHostInfo info = ApolloHostInfo::fromServerInfo(serverInfo(permissionXml(k_ApolloDefault)), true);

        QCOMPARE(info.missingInput(), (QStringList { "Controller Input", "Keyboard Input", "Mouse Input" }));
    }

    void missingInput_controllerOnly_namesKeyboardAndMouse()
    {
        uint32_t permissions = k_ApolloDefault | ApolloHostInfo::LaunchApps | ApolloHostInfo::InputController;
        ApolloHostInfo info = ApolloHostInfo::fromServerInfo(serverInfo(permissionXml(permissions)), true);

        QCOMPARE(info.missingInput(), (QStringList { "Keyboard Input", "Mouse Input" }));
    }

    void permissionDeniedMessage_launch_namesHostMissingPermissionAndWhereToFixIt()
    {
        ApolloHostInfo info = ApolloHostInfo::fromServerInfo(serverInfo(permissionXml(k_ApolloDefault)), true);

        QString message = info.permissionDeniedMessage(ApolloHostInfo::Action::Launch, "Office PC");

        QVERIFY(message.contains("Office PC"));
        QVERIFY(message.contains("Launch Apps"));
        QVERIFY(message.contains("Device Management"));
    }

    void permissionDeniedMessage_noKnownMissingPermission_stillPointsToDeviceManagement()
    {
        // A 403 can come from a permission change made after our last serverinfo poll
        ApolloHostInfo info = ApolloHostInfo::fromServerInfo(serverInfo(permissionXml(k_ApolloAll)), true);

        QString message = info.permissionDeniedMessage(ApolloHostInfo::Action::Quit, "Office PC");

        QVERIFY(message.contains("Check this device's permissions"));
        QVERIFY(message.contains("Device Management"));
    }

    void canSetHostClipboard_withoutStreamPermission_isFalse()
    {
        // Apollo also requires View Streams or Launch Apps for the clipboard endpoints
        uint32_t permissions = ApolloHostInfo::ClipboardSet | ApolloHostInfo::ClipboardRead | ApolloHostInfo::ListApps;
        ApolloHostInfo info = ApolloHostInfo::fromServerInfo(serverInfo(permissionXml(permissions)), true);

        QVERIFY(!info.canSetHostClipboard());
        QVERIFY(!info.canReadHostClipboard());
    }

    void canSetHostClipboard_setOnly_cannotRead()
    {
        uint32_t permissions = k_ApolloDefault | ApolloHostInfo::ClipboardSet;
        ApolloHostInfo info = ApolloHostInfo::fromServerInfo(serverInfo(permissionXml(permissions)), true);

        QVERIFY(info.canSetHostClipboard());
        QVERIFY(!info.canReadHostClipboard());
    }

    void equality_differentPermissions_isNotEqual()
    {
        ApolloHostInfo a = ApolloHostInfo::fromServerInfo(serverInfo(permissionXml(k_ApolloDefault)), true);
        ApolloHostInfo b = ApolloHostInfo::fromServerInfo(serverInfo(permissionXml(k_ApolloAll)), true);

        QVERIFY(a != b);
        QVERIFY(a == ApolloHostInfo::fromServerInfo(serverInfo(permissionXml(k_ApolloDefault)), true));
    }

    void virtualDisplayDriverReady_hostReportsFalse_isFalse()
    {
        QString xml = serverInfo(permissionXml(k_ApolloAll) + "<VirtualDisplayDriverReady>false</VirtualDisplayDriverReady>");

        QVERIFY(!ApolloHostInfo::fromServerInfo(xml, true).virtualDisplayDriverReady());
    }

    void virtualDisplayDriverReady_hostReportsTrue_isTrue()
    {
        QString xml = serverInfo(permissionXml(k_ApolloAll) + "<VirtualDisplayDriverReady>true</VirtualDisplayDriverReady>");

        QVERIFY(ApolloHostInfo::fromServerInfo(xml, true).virtualDisplayDriverReady());
    }

    void virtualDisplayDriverReady_nonWindowsHostOmitsIt_isTrue()
    {
        QVERIFY(ApolloHostInfo::fromServerInfo(serverInfo(permissionXml(k_ApolloAll)), true).virtualDisplayDriverReady());
    }

    void virtualDisplayDriverReady_sunshineHost_isTrue()
    {
        QString xml = serverInfo("<VirtualDisplayDriverReady>false</VirtualDisplayDriverReady>");

        QVERIFY(ApolloHostInfo::fromServerInfo(xml, true).virtualDisplayDriverReady());
    }

    void equality_differentDriverState_isNotEqual()
    {
        ApolloHostInfo ready = ApolloHostInfo::fromServerInfo(serverInfo(permissionXml(k_ApolloAll)), true);
        ApolloHostInfo notReady = ApolloHostInfo::fromServerInfo(
                    serverInfo(permissionXml(k_ApolloAll) + "<VirtualDisplayDriverReady>false</VirtualDisplayDriverReady>"), true);

        QVERIFY(ready != notReady);
    }

    void isUtilityApp_remoteInputAndTerminate_isTrue()
    {
        QVERIFY(ApolloHostInfo::isUtilityApp(k_RemoteInputUuid));
        QVERIFY(ApolloHostInfo::isUtilityApp(k_TerminateUuid));
        QVERIFY(ApolloHostInfo::isUtilityApp(k_TerminateUuid.toLower()));
    }

    void isUtilityApp_virtualDisplay_isFalse()
    {
        // Streaming the Virtual Display entry is the usual way to reach the host's desktop
        QVERIFY(!ApolloHostInfo::isUtilityApp(k_VirtualDisplayUuid));
    }

    void isUtilityApp_userAppOrMissingUuid_isFalse()
    {
        QVERIFY(!ApolloHostInfo::isUtilityApp("EAAC6159-089A-46A9-9E24-6436885F6610"));
        QVERIFY(!ApolloHostInfo::isUtilityApp(QString()));
    }

    void mergeClientAttributes_newUtilityApp_isHidden()
    {
        QVector<NvApp> merged = NvApp::mergeClientAttributes({}, {
            app(1, "Terminate", k_TerminateUuid),
            app(2, "Virtual Display", k_VirtualDisplayUuid),
            app(3, "Playnite", "11111111-1111-1111-1111-111111111111"),
        });

        QVERIFY(findApp(merged, 1)->hidden);
        QVERIFY(!findApp(merged, 2)->hidden);
        QVERIFY(!findApp(merged, 3)->hidden);
    }

    void mergeClientAttributes_utilitySavedBeforeUuidsWereStored_isHiddenOnce()
    {
        // Lists saved by earlier builds have no UUIDs, so the first fresh list identifies them
        NvApp saved = app(1, "Remote Input", QString());
        saved.directLaunch = true;

        QVector<NvApp> merged = NvApp::mergeClientAttributes({ saved }, { app(1, "Remote Input", k_RemoteInputUuid) });

        QVERIFY(findApp(merged, 1)->hidden);
        QVERIFY(findApp(merged, 1)->directLaunch);
    }

    void mergeClientAttributes_utilityUserUnhid_staysVisible()
    {
        NvApp unhidden = app(1, "Remote Input", k_RemoteInputUuid);
        unhidden.hidden = false;

        QVector<NvApp> merged = NvApp::mergeClientAttributes({ unhidden }, { app(1, "Remote Input", k_RemoteInputUuid) });

        QVERIFY(!findApp(merged, 1)->hidden);
    }

    void mergeClientAttributes_userApp_keepsHiddenAndDirectLaunch()
    {
        NvApp known = app(7, "Steam Big Picture", QString());
        known.hidden = true;
        known.directLaunch = true;

        QVector<NvApp> merged = NvApp::mergeClientAttributes({ known }, { app(7, "Steam Big Picture", QString()) });

        QVERIFY(findApp(merged, 7)->hidden);
        QVERIFY(findApp(merged, 7)->directLaunch);
    }

    void mergeClientAttributes_appGoneFromHost_isDropped()
    {
        QVector<NvApp> merged = NvApp::mergeClientAttributes({ app(1, "Old", QString()) }, { app(2, "New", QString()) });

        QCOMPARE(merged.size(), 1);
        QVERIFY(findApp(merged, 1) == nullptr);
    }

    void equality_uuidLearned_isNotEqual()
    {
        // The app list must count as changed so the newly learned UUID gets saved
        QVERIFY(app(1, "Remote Input", QString()) != app(1, "Remote Input", k_RemoteInputUuid));
    }

    void shouldPush_newText_isTrue()
    {
        ClipboardSyncPolicy policy;

        QVERIFY(policy.shouldPush("hello"));
    }

    void shouldPush_emptyText_isFalse()
    {
        ClipboardSyncPolicy policy;

        QVERIFY(!policy.shouldPush(QString()));
    }

    void shouldPush_textAlreadySynced_isFalse()
    {
        ClipboardSyncPolicy policy;
        policy.noteSynced("hello");

        QVERIFY(!policy.shouldPush("hello"));
        QVERIFY(policy.shouldPush("hello again"));
    }

    void shouldPush_textOverSizeLimit_isFalse()
    {
        ClipboardSyncPolicy policy;

        QVERIFY(policy.shouldPush(QString(ClipboardSyncPolicy::k_MaxBytes, 'a')));
        QVERIFY(!policy.shouldPush(QString(ClipboardSyncPolicy::k_MaxBytes + 1, 'a')));
    }

    void shouldPush_multibyteTextOverByteLimit_isFalse()
    {
        // The limit is on encoded bytes, not characters: each of these is 3 bytes in UTF-8
        ClipboardSyncPolicy policy;

        QVERIFY(!policy.shouldPush(QString(ClipboardSyncPolicy::k_MaxBytes / 2, QChar(0x20AC))));
    }

    void shouldApplyFromHost_differentText_isTrue()
    {
        ClipboardSyncPolicy policy;

        QVERIFY(policy.shouldApplyFromHost("from host", "local"));
    }

    void shouldApplyFromHost_sameAsLocal_isFalse()
    {
        ClipboardSyncPolicy policy;

        QVERIFY(!policy.shouldApplyFromHost("same", "same"));
    }

    void shouldApplyFromHost_emptyHostClipboard_doesNotClearLocal()
    {
        ClipboardSyncPolicy policy;

        QVERIFY(!policy.shouldApplyFromHost(QString(), "local"));
    }

    void noteSynced_afterApplyingHostText_isNotPushedBack()
    {
        ClipboardSyncPolicy policy;
        QVERIFY(policy.shouldApplyFromHost("from host", "local"));
        policy.noteSynced("from host");

        QVERIFY(!policy.shouldPush("from host"));
    }
};

QTEST_GUILESS_MAIN(ApolloTests)
#include "tst_apollo.moc"
