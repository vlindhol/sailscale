#include <QtTest>

#include "appstate.h"

namespace {

QList<Effect::Type> types(const Transition &t)
{
    QList<Effect::Type> out;
    for (const Effect &e : t.effects) out << e.type;
    return out;
}

int count(const Transition &t, Effect::Type type)
{
    return types(t).count(type);
}

Event failed(const QString &command, const QString &stderrText)
{
    return Event::commandFinished(command, false, 1, QByteArray(), stderrText, QDateTime());
}

Event succeeded(const QString &command, const QByteArray &output)
{
    return Event::commandFinished(command, true, 0, output, QString(),
                                  QDateTime::currentDateTime());
}

// Apply events in order and return the last transition.
Transition run(AppState &s, const QList<Event> &events)
{
    Transition t;
    for (const Event &e : events) {
        t = reduce(s, e);
        s = t.state;
    }
    return t;
}

} // namespace

class TestAppState : public QObject
{
    Q_OBJECT

private slots:
    void errorShowsOneNotification()
    {
        AppState s;
        Transition t = run(s, {Event::setHostname("a"), failed("set", "boom")});
        QCOMPARE(s.error, QStringLiteral("boom"));
        QCOMPARE(count(t, Effect::ShowError), 1);

        // The same error again, without a user action: no new notification.
        t = run(s, {failed("set", "boom")});
        QCOMPARE(count(t, Effect::ShowError), 0);
    }

    // Issue #21
    void sameErrorAfterUserActionShowsAgain()
    {
        AppState s;
        run(s, {Event::setHostname("a"), failed("set", "boom")});

        Transition t = reduce(s, Event::setHostname("b"));
        s = t.state;
        QVERIFY(s.error.isEmpty());

        t = run(s, {failed("set", "boom")});
        QCOMPARE(count(t, Effect::ShowError), 1);
    }

    void everyUserActionClearsError()
    {
        const QList<Event> actions = {
            Event::connect(), Event::disconnect(), Event::login(), Event::logout(true),
            Event::setExitNode("n"), Event::setAcceptRoutes(true), Event::setMagicDNS(false),
            Event::setHostname("h"), Event::setLoginServer("example.com"),
        };
        for (const Event &action : actions) {
            QVERIFY(action.isUserAction());
            AppState s;
            s.error = QStringLiteral("old");
            QVERIFY(reduce(s, action).state.error != QStringLiteral("old"));
        }
    }

    void systemEventsDoNotClearError()
    {
        AppState s;
        s.error = QStringLiteral("old");
        const QList<Event> events = {
            Event::started(), Event::connManState("idle"), Event::connManState("ready"),
            succeeded("status", "{\"state\":\"Running\"}"), succeeded("conflict", "{}"),
            failed("status", "x"),
        };
        for (const Event &e : events) {
            QVERIFY(!e.isUserAction());
            QCOMPARE(reduce(s, e).state.error, QStringLiteral("old"));
        }
    }

    void pollFailuresAreNotErrors()
    {
        AppState s;
        Transition t = run(s, {failed("status", "down"), failed("conflict", "down")});
        QVERIFY(s.error.isEmpty());
        QCOMPARE(count(t, Effect::ShowError), 0);
    }

    // A failed start repeats on every poll. It must show one notification only.
    void repeatedStartFailureShowsOnce()
    {
        AppState s;
        int shown = 0;
        for (int i = 0; i < 100; i++) {
            Transition t = reduce(s, Event::commandStartFailed("status", "missing"));
            s = t.state;
            shown += count(t, Effect::ShowError);
        }
        QCOMPARE(shown, 1);
    }

    // ConnMan stays in "failure" for many polls. One notification only.
    void connManFailureShowsOnce()
    {
        AppState s;
        int shown = 0;
        for (int i = 0; i < 100; i++) {
            Transition t = reduce(s, Event::connManState("failure"));
            s = t.state;
            shown += count(t, Effect::ShowError);
        }
        QCOMPARE(shown, 1);
    }

    // ConnMan bounces between failure and ready by itself. No user action,
    // so the same error shows one notification only.
    void flappingConnectionShowsOnce()
    {
        AppState s;
        int shown = 0;
        for (int i = 0; i < 50; i++) {
            for (const char *state : {"failure", "ready"}) {
                Transition t = reduce(s, Event::connManState(state));
                s = t.state;
                shown += count(t, Effect::ShowError);
            }
        }
        QCOMPARE(shown, 1);
    }

    void connectWithOtherTailscaleDoesNotCallConnMan()
    {
        AppState s;
        s.otherTailscale = true;
        Transition t = reduce(s, Event::connect());
        QVERIFY(!t.state.error.isEmpty());
        QCOMPARE(types(t), QList<Effect::Type>() << Effect::ShowError);
    }

    // Issue #15: each reason gets its own message.
    void connectFailureReasons()
    {
        AppState conflict;
        conflict.otherTailscale = true;
        AppState login;
        login.vpnState = QStringLiteral("configuration");
        login.backendState = QStringLiteral("NeedsLogin");
        AppState other;

        const Event failedCall = Event::connManCallFailed(
            "Connect", "net.connman.Error.Failed", "Input/output error");
        const Event failureState = Event::connManState("failure");

        QStringList messages;
        for (const AppState &s : {conflict, login, other}) {
            const QString fromCall = reduce(s, failedCall).state.error;
            const QString fromState = reduce(s, failureState).state.error;
            QVERIFY(!fromCall.isEmpty());
            QVERIFY(!fromState.isEmpty());
            messages << fromCall << fromState;
        }

        QVERIFY(messages[0].contains("Another Tailscale app is running"));
        QCOMPARE(messages[1], messages[0]);
        QVERIFY(messages[2].contains("login is not complete"));
        QCOMPARE(messages[3], messages[2]);
        QVERIFY(messages[4].contains("net.connman.Error.Failed: Input/output error"));
        QVERIFY(!messages[4].contains("login"));
        QVERIFY(messages[0] != messages[4]);

        const QString denied = reduce(other, Event::connManCallFailed(
            "Connect", "net.connman.Error.PermissionDenied", "Permission denied")).state.error;
        QVERIFY(denied.contains("did not let Sailscale connect"));
    }

    void connectCallsConnMan()
    {
        Transition t = reduce(AppState(), Event::connect());
        QCOMPARE(t.effects.size(), 1);
        QCOMPARE(t.effects[0].type, Effect::CallConnMan);
        QCOMPARE(t.effects[0].text, QStringLiteral("Connect"));
    }

    void activeVpnPollsStatusIdlePollsConflict()
    {
        Transition t = reduce(AppState(), Event::connManState("ready"));
        QCOMPARE(t.effects[0].text, QStringLiteral("status"));
        t = reduce(AppState(), Event::connManState("idle"));
        QCOMPARE(t.effects[0].text, QStringLiteral("conflict"));
    }

    void statusParsesPeersAndFinishesLogin()
    {
        AppState s;
        run(s, {Event::login()});
        QVERIFY(s.waitingForAuth);

        Transition t = run(s, {succeeded("status",
            "{\"state\":\"Running\",\"tailscaleIPs\":[\"100.1.2.3\"],"
            "\"self\":{\"name\":\"phone.tail.ts.net\",\"online\":true},"
            "\"peers\":[{\"name\":\"laptop\",\"online\":true,\"ips\":[\"100.4.5.6\"]}]}")});
        QCOMPARE(s.backendState, QStringLiteral("Running"));
        QCOMPARE(s.tailscaleIPs, QStringList() << "100.1.2.3");
        QCOMPARE(s.hostname, QStringLiteral("phone"));
        QCOMPARE(s.peers.size(), 1);
        QVERIFY(!s.waitingForAuth);
        QCOMPARE(count(t, Effect::LoginSucceeded), 1);
        QCOMPARE(count(t, Effect::PeersChanged), 1);

        // The same status again changes nothing.
        t = run(s, {succeeded("status",
            "{\"state\":\"Running\",\"tailscaleIPs\":[\"100.1.2.3\"],"
            "\"self\":{\"name\":\"phone.tail.ts.net\",\"online\":true},"
            "\"peers\":[{\"name\":\"laptop\",\"online\":true,\"ips\":[\"100.4.5.6\"]}]}")});
        QVERIFY(t.effects.isEmpty());
    }

    void loginOutputGivesAuthURL()
    {
        AppState s;
        Transition t = run(s, {Event::login(),
                               succeeded("login", "Go to https://login.example/abc to log in\n")});
        QCOMPARE(s.authURL, QStringLiteral("https://login.example/abc"));
        QCOMPARE(count(t, Effect::AuthURLReceived), 1);
    }

    void loginUsesServer()
    {
        AppState s;
        Transition t = run(s, {Event::setLoginServer(" headscale.example.com/ ")});
        QCOMPARE(s.loginServer, QStringLiteral("https://headscale.example.com"));
        QCOMPARE(count(t, Effect::SaveLoginServer), 1);

        t = run(s, {Event::login()});
        QCOMPARE(t.effects[0].args,
                 QStringList() << "--login-server" << "https://headscale.example.com");
    }

    void settingsRunSetOnlyOnChange()
    {
        AppState s;
        Transition t = run(s, {Event::setExitNode("node1")});
        QCOMPARE(t.effects[0].args, QStringList() << "--exit-node" << "node1");
        t = run(s, {Event::setExitNode("node1")});
        QVERIFY(t.effects.isEmpty());
    }

    void keyExpiryWarnsOnce()
    {
        AppState s;
        s.keyExpiry = QDateTime::currentDateTime().addDays(3).toString(Qt::ISODate);
        int shown = 0;
        for (int i = 0; i < 10; i++) {
            Transition t = reduce(s, succeeded("status", "{\"state\":\"Running\"}"));
            s = t.state;
            shown += count(t, Effect::ShowKeyExpiry);
        }
        QCOMPARE(shown, 1);
    }
};

QTEST_GUILESS_MAIN(TestAppState)
#include "tst_appstate.moc"
