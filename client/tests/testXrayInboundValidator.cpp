#include <QHostAddress>
#include <QTest>

#include <algorithm>

#include "core/models/protocols/xrayInboundValidator.h"
#include "core/models/protocols/xrayPresets.h"
#include "core/utils/networkUtilities.h"

using namespace amnezia;

namespace
{
    const char *realityRaw = R"({
  "port": 443,
  "protocol": "vless",
  "settings": {
    "clients": [{ "id": "@auto", "flow": "xtls-rprx-vision" }],
    "decryption": "none"
  },
  "streamSettings": {
    "network": "raw",
    "security": "reality",
    "realitySettings": {
      "target": "www.google.com:443",
      "serverNames": ["www.google.com"],
      "privateKey": "@auto",
      "shortIds": ["@auto"]
    }
  }
})";

    QString withReplaced(const QString &from, const QString &to)
    {
        QString text = QString::fromUtf8(realityRaw);
        text.replace(from, to);
        return text;
    }

    QList<int> errorLines(const XrayInboundValidation &validation)
    {
        QList<int> lines;
        for (const XrayInboundIssue &issue : validation.issues) {
            if (issue.level == XrayInboundIssue::Level::Error) {
                lines << issue.line;
            }
        }
        return lines;
    }
}

class TestXrayInboundValidator : public QObject
{
    Q_OBJECT

private slots:
    void validRealityRaw()
    {
        const XrayInboundValidation v = validateXrayInbound(QString::fromUtf8(realityRaw));
        QVERIFY(v.parsed);
        QVERIFY(v.isValid());
        QVERIFY(v.issues.isEmpty());
    }

    void builtinPresetsAreValid()
    {
        for (const XrayPreset &preset : xrayPresets::builtins(
                     QStringLiteral("www.apple.com"), QStringLiteral("vpn.example.com"), QStringLiteral("443"))) {
            const XrayInboundValidation v = validateXrayInbound(preset.inbound);
            QVERIFY2(v.isValid(), qPrintable(preset.id + QStringLiteral(": ")
                                             + (v.firstError() ? v.firstError()->message : QString())));
        }
    }

    void missingCommaPointsToPreviousValue()
    {
        const QString text = QStringLiteral("{\n  \"port\": 8443,\n  \"protocol\": \"vless\"\n  \"settings\": { \"clients\": [{ \"id\": \"@auto\" }] }\n}");
        const XrayInboundValidation v = validateXrayInbound(text);
        QVERIFY(!v.parsed);
        QCOMPARE(v.issues.size(), 1);
        QCOMPARE(v.issues.first().line, 3);
        QVERIFY(v.issues.first().message.contains(QStringLiteral("missing comma after \"vless\"")));
    }

    void syntaxErrors_data()
    {
        QTest::addColumn<QString>("text");
        QTest::addColumn<int>("line");
        QTest::addColumn<QString>("fragment");

        QTest::newRow("trailing comma") << QStringLiteral("{\n  \"port\": 443,\n}") << 2 << QStringLiteral("comma");
        QTest::newRow("duplicate key") << QStringLiteral("{\n  \"port\": 443,\n  \"port\": 444\n}") << 3 << QStringLiteral("duplicate");
        QTest::newRow("single quotes") << QStringLiteral("{\n  'port': 443\n}") << 2 << QStringLiteral("double quotes");
        QTest::newRow("unclosed string") << QStringLiteral("{\n  \"port\n}") << 2 << QStringLiteral("closing quote");
        QTest::newRow("unclosed object") << QStringLiteral("{\n  \"port\": 443") << 2 << QStringLiteral("closing");
        QTest::newRow("trailing text") << QStringLiteral("{}\nx") << 2 << QStringLiteral("after the end");
    }

    void syntaxErrors()
    {
        QFETCH(QString, text);
        QFETCH(int, line);
        QFETCH(QString, fragment);
        const XrayInboundValidation v = validateXrayInbound(text);
        QVERIFY(!v.parsed);
        QCOMPARE(v.issues.first().line, line);
        QVERIFY2(v.issues.first().message.contains(fragment), qPrintable(v.issues.first().message));
    }

    void everyBrokenLineIsReported_data()
    {
        QTest::addColumn<QString>("text");
        QTest::addColumn<QList<int>>("lines");

        QTest::newRow("extra text on two lines")
                << QStringLiteral("{\n  \"port\": 443,d\n  \"protocol\": \"vless\",\n  \"settings\": {}d\n}")
                << QList<int> { 2, 4 };
        QTest::newRow("two missing commas")
                << QStringLiteral("{\n  \"port\": 443\n  \"protocol\": \"vless\"\n  \"settings\": {}\n}")
                << QList<int> { 2, 3 };
        QTest::newRow("comma after the last brace") << QStringLiteral("{\n  \"port\": 443\n},") << QList<int> { 3 };
        QTest::newRow("two broken rules") << withReplaced(QStringLiteral("443,"), QStringLiteral("70000,"))
                                                     .replace(QStringLiteral("\"vless\""), QStringLiteral("\"vmess\""))
                                          << QList<int> { 2, 3 };
        QTest::newRow("digits in key names")
                << withReplaced(QStringLiteral("\"port\""), QStringLiteral("\"port1\""))
                           .replace(QStringLiteral("\"protocol\""), QStringLiteral("\"protocol1\""))
                           .replace(QStringLiteral("\"settings\""), QStringLiteral("\"settings1\""))
                           .replace(QStringLiteral("\"network\""), QStringLiteral("\"network1\""))
                           .replace(QStringLiteral("\"serverNames\""), QStringLiteral("\"serverNames1\""))
                           .replace(QStringLiteral("\"shortIds\""), QStringLiteral("\"shortIds1\""))
                << QList<int> { 2, 3, 4, 9, 13, 15 };
        QTest::newRow("key in another case")
                << withReplaced(QStringLiteral("\"decryption\""), QStringLiteral("\"Decryption\"")) << QList<int> { 6 };
        QTest::newRow("key on a wrong level") << withReplaced(QStringLiteral("\"port\": 443,\n"), QString())
                                                         .replace(QStringLiteral("\"decryption\""),
                                                                  QStringLiteral("\"port\": 443,\n    \"decryption\""))
                                              << QList<int> { 5 };
        QTest::newRow("unknown key") << withReplaced(QStringLiteral("\"network\""),
                                                     QStringLiteral("\"abc\": 1,\n    \"network\""))
                                     << QList<int> { 9 };
        QTest::newRow("wrong value types")
                << withReplaced(QStringLiteral("443,"), QStringLiteral("\"443\","))
                           .replace(QStringLiteral("[\"www.google.com\"]"), QStringLiteral("\"www.google.com\""))
                << QList<int> { 2, 13 };
        QTest::newRow("object instead of array")
                << withReplaced(QStringLiteral("[{ \"id\": \"@auto\", \"flow\": \"xtls-rprx-vision\" }]"),
                                QStringLiteral("{ \"id\": \"@auto\" }"))
                << QList<int> { 5 };
        QTest::newRow("missing required keys")
                << withReplaced(QStringLiteral("\"port\": 443,\n"), QString())
                           .replace(QStringLiteral("\"privateKey\": \"@auto\",\n"), QString())
                << QList<int> { 1, 10 };
        QTest::newRow("empty target") << withReplaced(QStringLiteral("www.google.com:443"), QString())
                                      << QList<int> { 12 };
        QTest::newRow("target without a port")
                << withReplaced(QStringLiteral("www.google.com:443"), QStringLiteral("www.google.com"))
                << QList<int> { 12 };
        QTest::newRow("own private key") << withReplaced(QStringLiteral("\"privateKey\": \"@auto\""),
                                                         QStringLiteral("\"privateKey\": \"own\""))
                                         << QList<int> { 14 };
        QTest::newRow("own short id only")
                << withReplaced(QStringLiteral("[\"@auto\"]"), QStringLiteral("[\"ab\"]")) << QList<int> { 15 };
        QTest::newRow("extra is not applied") << withReplaced(
                QStringLiteral("\"network\""), QStringLiteral("\"xhttpSettings\": { \"extra\": {} },\n    \"network\""))
                                              << QList<int> { 9 };
        QTest::newRow("syntax and rule errors together")
                << withReplaced(QStringLiteral("443,"), QStringLiteral("443"))
                           .replace(QStringLiteral("\"vless\""), QStringLiteral("\"vmess\""))
                << QList<int> { 2, 3 };
        QTest::newRow("comments") << withReplaced(QStringLiteral("\"port\": 443,"),
                                                  QStringLiteral("// port\n  \"port\": 443, # text"))
                                  << QList<int> { 2, 3 };
        QTest::newRow("ideographic space")
                << withReplaced(QStringLiteral("  \"port\""), QStringLiteral("　\"port\"")) << QList<int> { 2 };
        QTest::newRow("missing value") << withReplaced(QStringLiteral("443,"), QStringLiteral(",")) << QList<int> { 2 };
        QTest::newRow("wrong closing bracket")
                << withReplaced(QStringLiteral("[\"@auto\"]"), QStringLiteral("[\"@auto\"}")) << QList<int> { 15 };
        QTest::newRow("missing closing bracket")
                << withReplaced(QStringLiteral("[\"@auto\"]"), QStringLiteral("[\"@auto\"")) << QList<int> { 15 };
        QTest::newRow("whole server.json")
                << QStringLiteral("{\n  \"log\": {},\n  \"inbounds\": [],\n  \"outbounds\": []\n}") << QList<int> { 3 };
        QTest::newRow("digit after a quoted key")
                << withReplaced(QStringLiteral("\"protocol\""), QStringLiteral("\"protocol1\""))
                           .replace(QStringLiteral("\"settings\":"), QStringLiteral("\"settings\"1:"))
                << QList<int> { 3, 4 };
        QTest::newRow("two colons") << withReplaced(QStringLiteral("443,"), QStringLiteral("70000,"))
                                               .replace(QStringLiteral("\"settings\":"), QStringLiteral("\"settings\"::"))
                                    << QList<int> { 2, 4 };
        QTest::newRow("three syntax errors")
                << withReplaced(QStringLiteral("443,"), QStringLiteral("443 1,"))
                           .replace(QStringLiteral("\"protocol\":"), QStringLiteral("\"protocol\"; :"))
                           .replace(QStringLiteral("\"network\":"), QStringLiteral("\"network\" ="))
                << QList<int> { 2, 3, 9 };
        QTest::newRow("text before the first brace")
                << withReplaced(QStringLiteral("{\n  \"port\""), QStringLiteral("abc\n{\n  \"port\""))
                           .replace(QStringLiteral("\"vless\""), QStringLiteral("\"vless1\""))
                << QList<int> { 1, 4 };
        QTest::newRow("text after the last brace")
                << withReplaced(QStringLiteral("443,"), QStringLiteral("70000,"))
                           .replace(QStringLiteral("    }\n  }\n}"), QStringLiteral("    }\n  }\n};"))
                << QList<int> { 2, 18 };
        QTest::newRow("missing opening brace")
                << withReplaced(QStringLiteral("\"settings\": {"), QStringLiteral("\"settings\":"))
                           .replace(QStringLiteral("\"none\""), QStringLiteral("\"aes\""))
                << QList<int> { 4, 6 };
        QTest::newRow("missing opening bracket")
                << withReplaced(QStringLiteral("[{"), QStringLiteral("{"))
                           .replace(QStringLiteral("\"raw\""), QStringLiteral("\"tcpp\""))
                << QList<int> { 5, 9 };
        QTest::newRow("missing closing brace")
                << withReplaced(QStringLiteral("\"none\"\n  },"), QStringLiteral("\"none\","))
                           .replace(QStringLiteral("www.google.com:443"), QStringLiteral("www.google.com"))
                << QList<int> { 6, 11 };
        QTest::newRow("extra closing brace")
                << withReplaced(QStringLiteral("\"none\"\n  },"), QStringLiteral("\"none\"\n  }\n  },"))
                           .replace(QStringLiteral("\"raw\""), QStringLiteral("\"qwerty\""))
                << QList<int> { 8, 10 };
        QTest::newRow("wrong closing bracket and a key")
                << withReplaced(QStringLiteral("\"protocol\""), QStringLiteral("\"protocol1\""))
                           .replace(QStringLiteral("[\"@auto\"]"), QStringLiteral("[\"@auto\"}"))
                << QList<int> { 3, 15 };
        QTest::newRow("text is cut off") << withReplaced(QStringLiteral("443,"), QStringLiteral("0,"))
                                                    .replace(QStringLiteral("\n    }\n  }\n}"), QString())
                                         << QList<int> { 2, 15 };
        QTest::newRow("missing opening quote of a block")
                << withReplaced(QStringLiteral("\"settings\""), QStringLiteral("settings\""))
                           .replace(QStringLiteral("\"none\""), QStringLiteral("\"aes\""))
                << QList<int> { 4, 6 };
        QTest::newRow("misspelled block is still checked")
                << withReplaced(QStringLiteral("\"settings\""), QStringLiteral("\"setitngs\""))
                           .replace(QStringLiteral("\"none\""), QStringLiteral("\"aes\""))
                << QList<int> { 4, 6 };
        QTest::newRow("unknown security keeps the block checked")
                << withReplaced(QStringLiteral("\"reality\""), QStringLiteral("\"realty\""))
                           .replace(QStringLiteral("www.google.com:443"), QStringLiteral("www.google.com"))
                << QList<int> { 10, 12 };
    }

    void everyBrokenLineIsReported()
    {
        QFETCH(QString, text);
        QFETCH(QList<int>, lines);
        QCOMPARE(errorLines(validateXrayInbound(text)), lines);
    }

    void keysWithoutEffectAreAccepted_data()
    {
        QTest::addColumn<QString>("text");

        QTest::newRow("comment key") << withReplaced(QStringLiteral("\"port\""),
                                                     QStringLiteral("\"_comment\": \"text\",\n  \"port\""));
        QTest::newRow("tag and sniffing")
                << withReplaced(QStringLiteral("\"port\""),
                                QStringLiteral("\"tag\": \"in\",\n  \"sniffing\": { \"enabled\": true, "
                                               "\"destOverride\": [\"http\", \"tls\"] },\n  \"port\""));
        QTest::newRow("client email and level")
                << withReplaced(QStringLiteral("\"id\""), QStringLiteral("\"email\": \"user\", \"level\": 0, \"id\""));
        QTest::newRow("null value") << withReplaced(QStringLiteral("\"port\""),
                                                    QStringLiteral("\"listen\": null,\n  \"port\""));
        QTest::newRow("extra short id") << withReplaced(QStringLiteral("[\"@auto\"]"),
                                                        QStringLiteral("[\"@auto\", \"\", \"0123abcd\"]"));
    }

    void keysWithoutEffectAreAccepted()
    {
        QFETCH(QString, text);
        const XrayInboundValidation v = validateXrayInbound(text);
        QVERIFY2(v.isValid(), qPrintable(v.firstError() ? v.firstError()->message : QString()));
    }

    void misspelledKeySuggestsTheRightOne()
    {
        const XrayInboundValidation v =
                validateXrayInbound(withReplaced(QStringLiteral("\"port\""), QStringLiteral("\"port111\"")));
        QVERIFY(v.parsed);
        QCOMPARE(v.issues.size(), 1);
        QCOMPARE(v.issues.first().message, QStringLiteral("unknown key \"port111\", did you mean \"port\"?"));
    }

    void singleFixRepairsTheText_data()
    {
        QTest::addColumn<QString>("from");
        QTest::addColumn<QString>("to");

        QTest::newRow("missing comma") << "443," << "443";
        QTest::newRow("extra comma") << "\"none\"" << "\"none\",";
        QTest::newRow("stray character before a colon") << "\"settings\":" << "\"settings\"1:";
        QTest::newRow("equals sign instead of a colon") << "\"port\":" << "\"port\"=";
        QTest::newRow("single quotes") << "\"port\"" << "'port'";
        QTest::newRow("key without quotes") << "\"port\"" << "port";
        QTest::newRow("misspelled key") << "\"network\"" << "\"netwrk\"";
        QTest::newRow("wrong protocol") << "\"vless\"" << "\"vmess\"";
        QTest::newRow("port in quotes") << "443," << "\"443\",";
        QTest::newRow("extra closing bracket") << "[\"@auto\"]" << "[\"@auto\"]]";
    }

    void singleFixRepairsTheText()
    {
        QFETCH(QString, from);
        QFETCH(QString, to);
        QString text = withReplaced(from, to);
        const XrayInboundValidation v = validateXrayInbound(text);
        QCOMPARE(v.issues.size(), 1);
        const std::optional<XrayInboundFix> fix = v.issues.first().fix;
        QVERIFY(fix);
        text.replace(fix->offset, fix->length, fix->text);
        QCOMPARE(text, QString::fromUtf8(realityRaw));
    }

    void fixAfterAnUnclosedBracketKeepsItsPlace()
    {
        const QString text = withReplaced(QStringLiteral("\"@auto\"]"), QStringLiteral("\"@auto\""))
                                     .replace(QStringLiteral("\"flow\": \"xtls-rprx-vision\" }]"),
                                              QStringLiteral("\"flow\": \"xtls-rprx-vision\" }"))
                                     .replace(QStringLiteral("\"network\""), QStringLiteral("\"netwrk\""));
        const XrayInboundValidation v = validateXrayInbound(text);
        const auto issue = std::find_if(v.issues.begin(), v.issues.end(),
                                        [](const XrayInboundIssue &other) { return other.line == 9; });
        QVERIFY(issue != v.issues.end());
        QVERIFY(issue->fix);
        QCOMPARE(text.mid(issue->fix->offset, issue->fix->length), QStringLiteral("\"netwrk\""));
        QCOMPARE(issue->fix->text, QStringLiteral("\"network\""));
    }

    void noFixWithoutTheOnlyVariant_data()
    {
        QTest::addColumn<QString>("text");

        QTest::newRow("missing closing brace") << QString::fromUtf8(realityRaw).chopped(1);
        QTest::newRow("long stray text") << withReplaced(QStringLiteral("\"settings\":"), QStringLiteral("\"settings\"abc:"));
        QTest::newRow("duplicate key") << withReplaced(QStringLiteral("443,"), QStringLiteral("443,\n  \"port\": 444,"));
        QTest::newRow("unsupported network") << withReplaced(QStringLiteral("\"raw\""), QStringLiteral("\"ws\""));
        QTest::newRow("port out of range") << withReplaced(QStringLiteral("443,"), QStringLiteral("70000,"));
        QTest::newRow("two keys are equally close")
                << withReplaced(QStringLiteral("\"shortIds\": [\"@auto\"]"), QStringLiteral("\"shortIs\": null"));
    }

    void noFixWithoutTheOnlyVariant()
    {
        QFETCH(QString, text);
        const XrayInboundValidation v = validateXrayInbound(text);
        QVERIFY(!v.issues.isEmpty());
        QVERIFY(std::none_of(v.issues.begin(), v.issues.end(),
                             [](const XrayInboundIssue &issue) { return issue.fix.has_value(); }));
    }

    void ruleErrors_data()
    {
        QTest::addColumn<QString>("text");
        QTest::addColumn<int>("line");
        QTest::addColumn<QString>("fragment");

        QTest::newRow("vision on xhttp") << withReplaced(QStringLiteral("\"raw\""), QStringLiteral("\"xhttp\"")) << 9
                                         << QStringLiteral("xtls-rprx-vision works only");
        QTest::newRow("reality on mkcp") << withReplaced(QStringLiteral("\"raw\""), QStringLiteral("\"kcp\"")) << 10
                                         << QStringLiteral("Reality works only");
        QTest::newRow("port out of range") << withReplaced(QStringLiteral("443,"), QStringLiteral("70000,")) << 2
                                           << QStringLiteral("port");
        QTest::newRow("not vless") << withReplaced(QStringLiteral("\"vless\""), QStringLiteral("\"vmess\"")) << 3
                                   << QStringLiteral("Protocol must be vless, not vmess");
        QTest::newRow("no decryption") << withReplaced(QStringLiteral(",\n    \"decryption\": \"none\""), QString())
                                       << 4 << QStringLiteral("decryption");
        QTest::newRow("removed transport") << withReplaced(QStringLiteral("\"raw\""), QStringLiteral("\"h2\"")) << 9
                                           << QStringLiteral("removed");
        QTest::newRow("no private key") << withReplaced(QStringLiteral("\"privateKey\": \"@auto\","), QString()) << 11
                                        << QStringLiteral("privateKey");
        QTest::newRow("short id not hex") << withReplaced(QStringLiteral("[\"@auto\"]"), QStringLiteral("[\"zz\"]")) << 15
                                          << QStringLiteral("shortId");
        QTest::newRow("unknown flow") << withReplaced(QStringLiteral("xtls-rprx-vision"), QStringLiteral("xtls-rprx-direct")) << 5
                                      << QStringLiteral("unknown flow");
        QTest::newRow("client id not auto") << withReplaced(QStringLiteral("\"id\": \"@auto\""), QStringLiteral("\"id\": \"@auto1\"")) << 5
                                            << QStringLiteral("clients id");
        QTest::newRow("client id missing") << withReplaced(QStringLiteral("\"id\": \"@auto\", "), QString()) << 5
                                           << QStringLiteral("clients id");
        QTest::newRow("client flow on the server") << withReplaced(QStringLiteral("\"xtls-rprx-vision\""), QStringLiteral("\"xtls-rprx-vision-udp443\"")) << 5
                                                   << QStringLiteral("client flow");
        QTest::newRow("unsupported network") << withReplaced(QStringLiteral("\"raw\""), QStringLiteral("\"ws\"")) << 9
                                             << QStringLiteral("not supported");
        QTest::newRow("no security") << withReplaced(QStringLiteral("\"security\": \"reality\""), QStringLiteral("\"security\": \"none\"")) << 10
                                     << QStringLiteral("security none");
        QTest::newRow("reality ip server name") << withReplaced(QStringLiteral("[\"www.google.com\"]"), QStringLiteral("[\"1.2.3.4\"]")) << 13
                                                << QStringLiteral("not an IP address");
        QTest::newRow("reality wildcard server name") << withReplaced(QStringLiteral("[\"www.google.com\"]"), QStringLiteral("[\"*.example.com\"]")) << 13
                                                      << QStringLiteral("valid domain name");
    }

    void ruleErrors()
    {
        QFETCH(QString, text);
        QFETCH(int, line);
        QFETCH(QString, fragment);
        const XrayInboundValidation v = validateXrayInbound(text);
        QVERIFY(v.parsed);
        QVERIFY(!v.isValid());
        const XrayInboundIssue *match = nullptr;
        for (const XrayInboundIssue &issue : v.issues) {
            if (issue.level == XrayInboundIssue::Level::Error && issue.message.contains(fragment)) {
                match = &issue;
                break;
            }
        }
        QVERIFY2(match, qPrintable(v.firstError()->message));
        QCOMPARE(match->line, line);
    }

    void xhttpRules()
    {
        const QString base = QStringLiteral(R"({
  "port": 443,
  "protocol": "vless",
  "settings": { "clients": [{ "id": "@auto" }], "decryption": "none" },
  "streamSettings": {
    "network": "xhttp",
    "security": "tls",
    "tlsSettings": { "serverName": "a.com", "certificates": [{ "certificateFile": "@auto", "keyFile": "@auto" }] },
    "xhttpSettings": %1
  }
})");
        QVERIFY(validateXrayInbound(base.arg(QStringLiteral(R"({ "mode": "auto", "xPaddingBytes": "0-0" })"))).isValid());
        QVERIFY(!validateXrayInbound(base.arg(QStringLiteral(R"({ "mode": "Auto" })"))).isValid());
        QVERIFY(!validateXrayInbound(base.arg(QStringLiteral(R"({ "headers": { "Host": "x" } })"))).isValid());
        QVERIFY(!validateXrayInbound(base.arg(QStringLiteral(R"({ "xPaddingBytes": "0-100" })"))).isValid());
        QVERIFY(!validateXrayInbound(base.arg(QStringLiteral(R"({ "uplinkDataPlacement": "header" })"))).isValid());
        QVERIFY(validateXrayInbound(base.arg(QStringLiteral(R"({ "mode": "packet-up", "uplinkDataPlacement": "header" })"))).isValid());
        QVERIFY(!validateXrayInbound(base.arg(QStringLiteral(R"({ "xmux": { "maxConnections": 1, "maxConcurrency": 2 } })"))).isValid());
        QVERIFY(validateXrayInbound(base.arg(QStringLiteral(R"({ "xmux": { "maxConnections": 0, "maxConcurrency": "16-32" } })"))).isValid());
        QVERIFY(!validateXrayInbound(base.arg(QStringLiteral(R"({ "xmux": { "maxConcurrency": "a-b" } })"))).isValid());
        QVERIFY(!validateXrayInbound(base.arg(QStringLiteral(R"({ "host": "*.example.com" })"))).isValid());
        QVERIFY(!validateXrayInbound(base.arg(QStringLiteral(R"({ "host": "::1" })"))).isValid());
        QVERIFY(validateXrayInbound(base.arg(QStringLiteral(R"({ "host": "cdn.example.com" })"))).isValid());
        QVERIFY(!validateXrayInbound(base.arg(QStringLiteral(R"({ "sessionIDPlacement": "none" })"))).isValid());
        QVERIFY(!validateXrayInbound(base.arg(QStringLiteral(R"({ "seqKey": "bad key" })"))).isValid());
        QVERIFY(!validateXrayInbound(base.arg(QStringLiteral(R"({ "uplinkHTTPMethod": "GET" })"))).isValid());
        QVERIFY(validateXrayInbound(base.arg(QStringLiteral(R"({ "mode": "packet-up", "uplinkHTTPMethod": "GET" })"))).isValid());
        QVERIFY(!validateXrayInbound(base.arg(QStringLiteral(R"({ "uplinkDataPlacement": "query" })"))).isValid());
        QVERIFY(!validateXrayInbound(base.arg(QStringLiteral(R"({ "xPaddingObfsMode": true, "xPaddingMethod": "random" })"))).isValid());
        QVERIFY(!validateXrayInbound(base.arg(QStringLiteral(R"({ "xPaddingObfsMode": false, "xPaddingMethod": "random" })"))).isValid());
        QVERIFY(!validateXrayInbound(base.arg(QStringLiteral(R"({ "xPaddingBytes": "100-0" })"))).isValid());
        QVERIFY(!validateXrayInbound(base.arg(QStringLiteral(R"({ "xPaddingBytes": "1-2147483648" })"))).isValid());
        QVERIFY(validateXrayInbound(base.arg(QStringLiteral(R"({ "xPaddingBytes": "400-200" })"))).isValid());
        QVERIFY(!validateXrayInbound(base.arg(QStringLiteral(R"({ "mode": "packet-up", "uplinkDataPlacement": "Body" })"))).isValid());
        QVERIFY(!validateXrayInbound(base.arg(QStringLiteral(R"({ "scMaxBufferedPosts": "5" })"))).isValid());
        QVERIFY(!validateXrayInbound(base.arg(QStringLiteral(R"({ "xmux": { "hKeepAlivePeriod": "30" } })"))).isValid());
        QVERIFY(validateXrayInbound(base.arg(QStringLiteral(R"({ "mode": "packet-up", "sessionIDPlacement": "header", "sessionIDKey": "" })"))).isValid());
        QVERIFY(!validateXrayInbound(base.arg(QStringLiteral(R"({ "mode": "packet-up", "scMaxEachPostBytes": "0-1000" })"))).isValid());
        QVERIFY(!validateXrayInbound(base.arg(QStringLiteral(R"({ "mode": "packet-up", "scMaxEachPostBytes": 500 })"))).isValid());
        QVERIFY(validateXrayInbound(base.arg(QStringLiteral(R"({ "mode": "packet-up", "scMaxEachPostBytes": "0-0" })"))).isValid());
        QVERIFY(validateXrayInbound(base.arg(QStringLiteral(R"({ "mode": "stream-one", "scMaxEachPostBytes": 500 })"))).isValid());
        QVERIFY(!validateXrayInbound(base.arg(QStringLiteral(R"({ "scMaxBufferedPosts": 100001 })"))).isValid());
        QVERIFY(!validateXrayInbound(base.arg(QStringLiteral(R"({ "mode": "stream-up", "scStreamUpServerSecs": "0-80" })"))).isValid());
        QVERIFY(validateXrayInbound(base.arg(QStringLiteral(R"({ "mode": "stream-up", "scStreamUpServerSecs": "20-80" })"))).isValid());
    }

    void tlsRules()
    {
        const QString base = QStringLiteral(R"({
  "port": 443,
  "protocol": "vless",
  "settings": { "clients": [{ "id": "@auto" }], "decryption": "none" },
  "streamSettings": {
    "network": "raw",
    "security": "tls",
    "tlsSettings": { "certificates": [{ "certificateFile": "@auto", "keyFile": "@auto" }], %1 }
  }
})");
        QVERIFY(validateXrayInbound(base.arg(QStringLiteral(R"("serverName": "1.2.3.4", "alpn": ["h2", "http/1.1"])")))
                        .isValid());
        QVERIFY(validateXrayInbound(base.arg(QStringLiteral(R"("serverName": "2001:db8::1")"))).isValid());
        QVERIFY(!validateXrayInbound(base.arg(QStringLiteral(R"("serverName": "a.com", "alpn": ["h3"])"))).isValid());
        QVERIFY(!validateXrayInbound(base.arg(QStringLiteral(R"("serverName": "*.example.com")"))).isValid());
        QVERIFY(!validateXrayInbound(base.arg(QStringLiteral(R"("alpn": ["h2"])"))).isValid());
        QVERIFY(!validateXrayInbound(base.arg(QStringLiteral(R"("serverName": "a.com", "rejectUnknownSni": true)")))
                         .isValid());
    }

    void kcpRules()
    {
        const QString base = QStringLiteral(R"({
  "port": 443,
  "protocol": "vless",
  "settings": { "clients": [{ "id": "@auto" }], "decryption": "none" },
  "streamSettings": {
    "network": "kcp",
    "security": "tls",
    "tlsSettings": { "serverName": "a.com", "certificates": [{ "certificateFile": "@auto", "keyFile": "@auto" }] },
    "kcpSettings": %1
  }
})");
        QVERIFY(validateXrayInbound(base.arg(QStringLiteral(R"({ "mtu": 1350, "tti": 50, "uplinkCapacity": 5, "downlinkCapacity": 20, "cwndMultiplier": 1 })"))).isValid());
        QVERIFY(!validateXrayInbound(base.arg(QStringLiteral(R"({ "mtu": 500 })"))).isValid());
        QVERIFY(!validateXrayInbound(base.arg(QStringLiteral(R"({ "tti": 200 })"))).isValid());
        QVERIFY(!validateXrayInbound(base.arg(QStringLiteral(R"({ "uplinkCapacity": 5000 })"))).isValid());
        QVERIFY(!validateXrayInbound(base.arg(QStringLiteral(R"({ "cwndMultiplier": 0 })"))).isValid());
        QVERIFY(!validateXrayInbound(base.arg(QStringLiteral(R"({ "mtu": 1400, "maxSendingWindow": 1000 })"))).isValid());
        QVERIFY(validateXrayInbound(base.arg(QStringLiteral(R"({ "mtu": 1400, "maxSendingWindow": 1400 })"))).isValid());
    }

    void serverNames_data()
    {
        QTest::addColumn<QString>("name");
        QTest::addColumn<bool>("site");
        QTest::addColumn<bool>("domain");
        QTest::newRow("domain") << "www.example.com" << true << true;
        QTest::newRow("IPv4") << "203.0.113.10" << false << true;
        QTest::newRow("IPv6") << "2001:db8::1" << false << true;
        QTest::newRow("wildcard") << "*.example.com" << false << false;
        QTest::newRow("one label") << "example" << false << false;
        QTest::newRow("with port") << "www.example.com:443" << false << false;
        QTest::newRow("with scheme") << "https://www.example.com" << false << false;
        QTest::newRow("empty") << "" << false << false;
    }

    void serverNames()
    {
        QFETCH(QString, name);
        QFETCH(bool, site);
        QFETCH(bool, domain);
        QCOMPARE(isValidXraySite(name), site);
        QCOMPARE(isValidXrayDomain(name), domain);
    }

    void cloudflareAddresses_data()
    {
        QTest::addColumn<QString>("address");
        QTest::addColumn<bool>("cloudflare");
        QTest::newRow("first of a range") << "104.16.0.0" << true;
        QTest::newRow("last of a range") << "104.27.255.255" << true;
        QTest::newRow("after a range") << "104.28.0.0" << false;
        QTest::newRow("another range") << "172.64.0.1" << true;
        QTest::newRow("IPv6") << "2606:4700::1111" << true;
        QTest::newRow("other IPv6") << "2001:db8::1" << false;
        QTest::newRow("other IPv4") << "203.0.113.10" << false;
    }

    void cloudflareAddresses()
    {
        QFETCH(QString, address);
        QFETCH(bool, cloudflare);
        QCOMPARE(NetworkUtilities::isCloudflareAddress(QHostAddress(address)), cloudflare);
    }

    void realityXhttpAnyModeIsValid()
    {
        QString text = withReplaced(QStringLiteral("\"raw\""), QStringLiteral("\"xhttp\""));
        text.replace(QStringLiteral(", \"flow\": \"xtls-rprx-vision\""), QString());
        text.replace(QStringLiteral("\"security\": \"reality\","), QStringLiteral("\"security\": \"reality\",\n    \"xhttpSettings\": { \"mode\": \"auto\" },"));
        const XrayInboundValidation v = validateXrayInbound(text);
        QVERIFY2(v.isValid(), qPrintable(v.firstError() ? v.firstError()->message : QString()));
        QVERIFY(v.issues.isEmpty());
    }
};

QTEST_GUILESS_MAIN(TestXrayInboundValidator)

#include "testXrayInboundValidator.moc"
