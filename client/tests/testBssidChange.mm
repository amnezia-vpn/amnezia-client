#include "../platforms/macos/bssidchange.h"

#include <QTest>

class TestBssidChange : public QObject
{
    Q_OBJECT

private slots:
    void secondaryWifi()
    {
        NSDictionary *wired = @ { @"PrimaryInterface" : @"en5", @"PrimaryService" : @"wired" };
        NSMutableDictionary *snapshot = [NSMutableDictionary dictionary];
        snapshot[@"Setup:/Network/Service/wired/Interface"] = @ { @"Hardware" : @"Ethernet", @"DeviceName" : @"en5" };
        snapshot[@"State:/Network/Global/IPv4"] = wired;

        QVERIFY(!BssidChange::shouldReconnect(snapshot, BssidChange::primaryNetwork(snapshot), @"en0"));
        QVERIFY(BssidChange::shouldReconnect(snapshot, BssidChange::primaryNetwork(snapshot), @"en5"));
        QVERIFY(BssidChange::shouldReconnect(snapshot, BssidChange::primaryNetwork(snapshot), @""));
        QVERIFY(BssidChange::shouldReconnect(snapshot, nil, @"en0"));
        NSDictionary *previous = BssidChange::primaryNetwork(snapshot);
        snapshot[@"State:/Network/Global/IPv4"] = [NSDictionary dictionaryWithDictionary:wired];
        QVERIFY(!BssidChange::shouldReconnect(snapshot, previous, @"en0"));
        snapshot[@"Setup:/Network/Service/other/Interface"] = snapshot[@"Setup:/Network/Service/wired/Interface"];
        snapshot[@"State:/Network/Global/IPv4"] = @ { @"PrimaryInterface" : @"en5", @"PrimaryService" : @"other" };
        QVERIFY(BssidChange::shouldReconnect(snapshot, previous, @"en0"));
        snapshot[@"State:/Network/Global/IPv4"] = wired;

        snapshot[@"State:/Network/Global/IPv6"] = @ { @"PrimaryInterface" : @"en5" };
        QVERIFY(BssidChange::shouldReconnect(snapshot, BssidChange::primaryNetwork(snapshot), @"en0"));
        snapshot[@"State:/Network/Global/IPv6"] = wired;
        QVERIFY(!BssidChange::shouldReconnect(snapshot, BssidChange::primaryNetwork(snapshot), @"en0"));
        [snapshot removeObjectForKey:@"State:/Network/Global/IPv4"];
        QVERIFY(!BssidChange::shouldReconnect(snapshot, BssidChange::primaryNetwork(snapshot), @"en0"));
    }

    void otherPaths()
    {
        NSMutableDictionary *snapshot = [NSMutableDictionary dictionary];
        QVERIFY(BssidChange::shouldReconnect(snapshot, BssidChange::primaryNetwork(snapshot), @"en0"));
        snapshot[@"State:/Network/Global/IPv4"] = @ { @"PrimaryInterface" : @"en5", @"PrimaryService" : @"primary" };
        QVERIFY(BssidChange::shouldReconnect(snapshot, BssidChange::primaryNetwork(snapshot), @"en0"));
        NSString *key = @"Setup:/Network/Service/primary/Interface";
        snapshot[key] = @ { @"Hardware" : @"AirPort", @"DeviceName" : @"en5" };
        QVERIFY(BssidChange::shouldReconnect(snapshot, BssidChange::primaryNetwork(snapshot), @"en0"));
        snapshot[key] = @ { @"Hardware" : @"Ethernet", @"DeviceName" : @"en6" };
        QVERIFY(BssidChange::shouldReconnect(snapshot, BssidChange::primaryNetwork(snapshot), @"en0"));
        snapshot[key] = @ { @"Hardware" : @"Ethernet", @"DeviceName" : @"en5" };
        snapshot[@"State:/Network/Global/IPv6"] = @ { @"PrimaryInterface" : @"en0" };
        QVERIFY(BssidChange::shouldReconnect(snapshot, BssidChange::primaryNetwork(snapshot), @"en0"));
    }
};

QTEST_APPLESS_MAIN(TestBssidChange)
#include "testBssidChange.moc"
