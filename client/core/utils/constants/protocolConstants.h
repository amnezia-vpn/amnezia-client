#ifndef PROTOCOLCONSTANTS_H
#define PROTOCOLCONSTANTS_H

namespace amnezia
{

    namespace protocols
    {

        namespace dns
        {
            constexpr char amneziaDnsIp[] = "172.29.172.254";
        }

        namespace openvpn
        {
            constexpr char defaultSubnetAddress[] = "10.8.0.0";
            constexpr char defaultSubnetMask[] = "255.255.255.0";
            constexpr char defaultSubnetCidr[] = "24";
            constexpr char defaultMtu[] = "1500";

            constexpr char serverConfigPath[] = "/opt/amnezia/openvpn/server.conf";
            constexpr char caCertPath[] = "/opt/amnezia/openvpn/pki/ca.crt";
            constexpr char clientCertPath[] = "/opt/amnezia/openvpn/pki/issued";
            constexpr char taKeyPath[] = "/opt/amnezia/openvpn/ta.key";
            constexpr char clientsDirPath[] = "/opt/amnezia/openvpn/clients";
            constexpr char defaultPort[] = "1194";
            constexpr char defaultTransportProto[] = "udp";
            constexpr char defaultCipher[] = "AES-256-GCM";
            constexpr char defaultHash[] = "SHA512";
            constexpr bool defaultBlockOutsideDns = true;
            constexpr bool defaultNcpDisable = false;
            constexpr bool defaultTlsAuth = true;
            constexpr char ncpDisableString[] = "ncp-disable";
            constexpr char tlsAuthString[] = "tls-auth /opt/amnezia/openvpn/ta.key 0";

            constexpr char defaultAdditionalClientConfig[] = "";
            constexpr char defaultAdditionalServerConfig[] = "";
        }

        namespace shadowsocks
        {
            constexpr char ssKeyPath[] = "/opt/amnezia/shadowsocks/shadowsocks.key";
            constexpr char defaultPort[] = "6789";
            constexpr char defaultLocalProxyPort[] = "8585";
            constexpr char defaultCipher[] = "chacha20-ietf-poly1305";
        }

        namespace xray
        {
            constexpr char dataDir[] = "/opt/amnezia/xray";
            constexpr char serverConfigPath[] = "/opt/amnezia/xray/server.json";
            constexpr char expectedServerXrayRelease[] = "v26.10.31";
            constexpr char uuidPath[] = "/opt/amnezia/xray/xray_uuid.key";
            constexpr char PublicKeyPath[] = "/opt/amnezia/xray/xray_public.key";
            constexpr char PrivateKeyPath[] = "/opt/amnezia/xray/xray_private.key";
            constexpr char shortidPath[] = "/opt/amnezia/xray/xray_short_id.key";
            constexpr char tlsCertPath[] = "/opt/amnezia/xray/tls_cert.pem";
            constexpr char tlsKeyPath[] = "/opt/amnezia/xray/tls_key.pem";
            constexpr const char *defaultSites[] = {
                "www.microsoft.com",
                "www.apple.com",
                "www.icloud.com",
                "dl.google.com",
                "www.bing.com",
                "www.samsung.com",
                "www.nvidia.com",
                "www.mozilla.org",
                "addons.mozilla.org",
            };

            constexpr char defaultPort[] = "443";
            constexpr char defaultLocalProxyPort[] = "10808";
            constexpr char defaultLocalAddr[] = "10.33.0.2";
            constexpr char defaultLocalListenAddr[] = "127.0.0.1";

            constexpr int settingsVersionCurrent = 2;

            constexpr char defaultSecurity[] = "reality";
            constexpr char defaultFlow[] = "xtls-rprx-vision";
            constexpr char defaultTransport[] = "raw";
            constexpr char defaultFingerprint[] = "firefox";
            constexpr char defaultRealityFingerprint[] = "chrome";
            constexpr char defaultAlpn[] = "h2";

            constexpr char defaultXhttpMode[] = "Stream-one";
            constexpr char defaultXhttpUplinkMethod[] = "POST";
            constexpr char defaultXhttpSessionPlacement[] = "Path";
            constexpr char defaultXhttpSessionKey[] = "";
            constexpr char defaultXhttpSeqPlacement[] = "Path";
            constexpr char defaultXhttpUplinkDataPlacement[] = "Body";

            constexpr char defaultXhttpHost[] = "www.googletagmanager.com";
            constexpr char defaultXhttpPath[] = "/";
            constexpr char defaultXhttpUplinkChunkSize[] = "0";
            constexpr char defaultXhttpScMaxEachPostBytesMin[] = "1000000";
            constexpr char defaultXhttpScMaxEachPostBytesMax[] = "1000000";
            constexpr char defaultXhttpScMinPostsIntervalMsMin[] = "100";
            constexpr char defaultXhttpScMinPostsIntervalMsMax[] = "800";
            constexpr char defaultXhttpScStreamUpServerSecsMin[] = "1";
            constexpr char defaultXhttpScStreamUpServerSecsMax[] = "100";

            constexpr char coreDefaultXhttpScMaxEachPostBytesMin[] = "1000000";
            constexpr char coreDefaultXhttpScMaxEachPostBytesMax[] = "1000000";
            constexpr char coreDefaultXhttpScMinPostsIntervalMsMin[] = "30";
            constexpr char coreDefaultXhttpScMinPostsIntervalMsMax[] = "30";
            constexpr char coreDefaultXhttpScStreamUpServerSecsMin[] = "20";
            constexpr char coreDefaultXhttpScStreamUpServerSecsMax[] = "80";

            constexpr char defaultXPaddingPlacement[] = "Cookie";
            constexpr char defaultXPaddingMethod[] = "Repeat-x";
            constexpr char defaultXPaddingKey[] = "x_padding";
            constexpr char defaultXPaddingHeader[] = "X-Padding";
            constexpr char defaultXPaddingBytesMin[] = "100";
            constexpr char defaultXPaddingBytesMax[] = "1000";

            constexpr char defaultMkcpTti[] = "50";
            constexpr char defaultMkcpUplinkCapacity[] = "5";
            constexpr char defaultMkcpDownlinkCapacity[] = "20";
            constexpr char defaultMkcpMtu[] = "1350";
            constexpr char defaultMkcpCwndMultiplier[] = "1";

            constexpr char outbounds[] = "outbounds";
            constexpr char inbounds[] = "inbounds";
            constexpr char settings[] = "settings";
            constexpr char streamSettings[] = "streamSettings";
            constexpr char tag[] = "tag";
            constexpr char sockopt[] = "sockopt";
            constexpr char dialerProxy[] = "dialerProxy";
            constexpr char vnext[] = "vnext";
            constexpr char users[] = "users";
            constexpr char servers[] = "servers";
            constexpr char clients[] = "clients";
            constexpr char id[] = "id";
            constexpr char port[] = "port";
            constexpr char address[] = "address";
            constexpr char flow[] = "flow";
            constexpr char encryption[] = "encryption";
            constexpr char network[] = "network";
            constexpr char security[] = "security";
            constexpr char realitySettings[] = "realitySettings";
            constexpr char serverNames[] = "serverNames";
            constexpr char serverName[] = "serverName";
            constexpr char publicKey[] = "publicKey";
            constexpr char shortId[] = "shortId";
            constexpr char fingerprint[] = "fingerprint";
            constexpr char spiderX[] = "spiderX";
            constexpr char user[] = "user";
            constexpr char pass[] = "pass";

            constexpr char logBlock[] = "log";
            constexpr char logLevel[] = "loglevel";
            constexpr char logLevelError[] = "error";
            constexpr char protocol[] = "protocol";
            constexpr char protocolVless[] = "vless";
            constexpr char protocolFreedom[] = "freedom";
            constexpr char finalRules[] = "finalRules";
            constexpr char action[] = "action";
            constexpr char actionAllow[] = "allow";
            constexpr char ip[] = "ip";
            constexpr char networkTcpUdp[] = "tcp,udp";
            constexpr char dnsPort[] = "53";
            constexpr char protocolSocks[] = "socks";
            constexpr char decryption[] = "decryption";
            constexpr char decryptionNone[] = "none";
            constexpr char listen[] = "listen";
            constexpr char udp[] = "udp";

            constexpr char tlsSettings[] = "tlsSettings";
            constexpr char xhttpSettings[] = "xhttpSettings";
            constexpr char kcpSettings[] = "kcpSettings";
            constexpr char alpn[] = "alpn";
            constexpr char certificates[] = "certificates";
            constexpr char certificateFile[] = "certificateFile";
            constexpr char keyFile[] = "keyFile";
            constexpr char allowInsecure[] = "allowInsecure";
            constexpr char pinnedPeerCertSha256[] = "pinnedPeerCertSha256";

            constexpr char dest[] = "dest";
            constexpr char target[] = "target";
            constexpr char privateKey[] = "privateKey";
            constexpr char shortIds[] = "shortIds";

            constexpr char xhttpHost[] = "host";
            constexpr char xhttpPath[] = "path";
            constexpr char xhttpMode[] = "mode";
            constexpr char noGrpcHeader[] = "noGRPCHeader";
            constexpr char noSseHeader[] = "noSSEHeader";
            constexpr char sessionIdPlacement[] = "sessionIDPlacement";
            constexpr char sessionIdKey[] = "sessionIDKey";
            constexpr char seqPlacement[] = "seqPlacement";
            constexpr char seqKey[] = "seqKey";
            constexpr char uplinkDataPlacement[] = "uplinkDataPlacement";
            constexpr char uplinkDataKey[] = "uplinkDataKey";
            constexpr char uplinkHttpMethod[] = "uplinkHTTPMethod";
            constexpr char uplinkChunkSize[] = "uplinkChunkSize";
            constexpr char scMaxBufferedPosts[] = "scMaxBufferedPosts";
            constexpr char scMaxEachPostBytes[] = "scMaxEachPostBytes";
            constexpr char scMinPostsIntervalMs[] = "scMinPostsIntervalMs";
            constexpr char scStreamUpServerSecs[] = "scStreamUpServerSecs";
            constexpr char xPaddingObfsMode[] = "xPaddingObfsMode";
            constexpr char xPaddingBytes[] = "xPaddingBytes";
            constexpr char xPaddingKey[] = "xPaddingKey";
            constexpr char xPaddingHeader[] = "xPaddingHeader";
            constexpr char xPaddingPlacement[] = "xPaddingPlacement";
            constexpr char xPaddingMethod[] = "xPaddingMethod";

            constexpr char xmux[] = "xmux";
            constexpr char xmuxMaxConcurrency[] = "maxConcurrency";
            constexpr char xmuxMaxConnections[] = "maxConnections";
            constexpr char xmuxCMaxReuseTimes[] = "cMaxReuseTimes";
            constexpr char xmuxHMaxRequestTimes[] = "hMaxRequestTimes";
            constexpr char xmuxHMaxReusableSecs[] = "hMaxReusableSecs";
            constexpr char xmuxHKeepAlivePeriod[] = "hKeepAlivePeriod";

            constexpr char kcpTti[] = "tti";
            constexpr char kcpMtu[] = "mtu";
            constexpr char kcpUplinkCapacity[] = "uplinkCapacity";
            constexpr char kcpDownlinkCapacity[] = "downlinkCapacity";
            constexpr char kcpCwndMultiplier[] = "cwndMultiplier";
            constexpr char kcpMaxSendingWindow[] = "maxSendingWindow";

            constexpr char legacyXhttpMethod[] = "method";
            constexpr char legacySessionPlacement[] = "sessionPlacement";
            constexpr char legacyScSessionPlacement[] = "scSessionPlacement";
            constexpr char legacyScSeqPlacement[] = "scSeqPlacement";
            constexpr char legacyScUplinkDataPlacement[] = "scUplinkDataPlacement";
            constexpr char legacySessionKey[] = "sessionKey";
            constexpr char legacyUplinkChunkSize[] = "xhttpUplinkChunkSize";
            constexpr char legacyXPaddingBlock[] = "xPadding";
            constexpr char legacyRangeFrom[] = "from";
            constexpr char legacyRangeTo[] = "to";

            constexpr char networkTcp[] = "tcp";
            constexpr char networkXhttp[] = "xhttp";
            constexpr char networkKcp[] = "kcp";
            constexpr char transportRaw[] = "raw";
            constexpr char transportXhttp[] = "xhttp";
            constexpr char transportMkcp[] = "mkcp";
            constexpr char securityNone[] = "none";
            constexpr char securityTls[] = "tls";
            constexpr char securityReality[] = "reality";
        }

        namespace cloak
        {
            constexpr char ckPublicKeyPath[] = "/opt/amnezia/cloak/cloak_public.key";
            constexpr char ckBypassUidKeyPath[] = "/opt/amnezia/cloak/cloak_bypass_uid.key";
            constexpr char ckAdminKeyPath[] = "/opt/amnezia/cloak/cloak_admin_uid.key";
            constexpr char defaultPort[] = "443";
            constexpr char defaultRedirSite[] = "tile.openstreetmap.org";
            constexpr char defaultCipher[] = "chacha20-poly1305";
        }

        namespace wireguard
        {
            // Config file keys ([Interface] / [Peer] sections) - case-sensitive
            constexpr char PrivateKey[] = "PrivateKey";
            constexpr char Address[] = "Address";
            constexpr char PublicKey[] = "PublicKey";
            constexpr char PresharedKey[] = "PresharedKey";
            constexpr char PreSharedKey[] = "PreSharedKey";
            constexpr char AllowedIPs[] = "AllowedIPs";
            constexpr char Endpoint[] = "Endpoint";
            constexpr char PersistentKeepalive[] = "PersistentKeepalive";
            constexpr char MTU[] = "MTU";

            constexpr char defaultSubnetAddress[] = "10.8.1.0";
            constexpr char defaultSubnetMask[] = "255.255.255.0";
            constexpr char defaultSubnetCidr[] = "24";

            constexpr char defaultPort[] = "51820";
            constexpr char defaultPersistentKeepAlive[] = "25";

#if defined(Q_OS_ANDROID) || defined(Q_OS_IOS) || defined(MACOS_NE)
            constexpr char defaultMtu[] = "1280";
#else
            constexpr char defaultMtu[] = "1376";
#endif
            constexpr char serverConfigPath[] = "/opt/amnezia/wireguard/wg0.conf";
            constexpr char serverPublicKeyPath[] = "/opt/amnezia/wireguard/wireguard_server_public_key.key";
            constexpr char serverPskKeyPath[] = "/opt/amnezia/wireguard/wireguard_psk.key";

        }

        namespace sftp
        {
            constexpr char defaultUserName[] = "sftp_user";

        } // namespace sftp

        namespace awg
        {
            constexpr char defaultPort[] = "55424";
#if defined(Q_OS_ANDROID) || defined(Q_OS_IOS) || defined(MACOS_NE)
            constexpr char defaultMtu[] = "1280";
#else
            constexpr char defaultMtu[] = "1376";
#endif

            constexpr char serverConfigPath[] = "/opt/amnezia/awg/awg0.conf";
            constexpr char serverLegacyConfigPath[] = "/opt/amnezia/awg/wg0.conf";
            constexpr char serverPublicKeyPath[] = "/opt/amnezia/awg/wireguard_server_public_key.key";
            constexpr char serverPskKeyPath[] = "/opt/amnezia/awg/wireguard_psk.key";

            constexpr char defaultJunkPacketCount[] = "3";
            constexpr char defaultJunkPacketMinSize[] = "10";
            constexpr char defaultJunkPacketMaxSize[] = "30";
            constexpr int junkPacketSizeMin = 12;
            constexpr int initPacketJunkSizeMax = 150;
            constexpr int responsePacketJunkSizeMax = 150;
            constexpr int cookieReplyPacketJunkSizeMax = 64;

            constexpr char defaultInitPacketMagicHeader[] = "1";
            constexpr char defaultResponsePacketMagicHeader[] = "2";
            constexpr char defaultUnderloadPacketMagicHeader[] = "3";
            constexpr char defaultTransportPacketMagicHeader[] = "4";
            constexpr char defaultSpecialJunk1[] = "<r 2><b 0x858000010001000000000669636c6f756403636f6d0000010001c00c000100010000105a00044d583737>";
            constexpr char defaultSpecialJunk2[] = "";
            constexpr char defaultSpecialJunk3[] = "";
            constexpr char defaultSpecialJunk4[] = "";
            constexpr char defaultSpecialJunk5[] = "";
            constexpr char defaultPadding[] = "12";

            constexpr char awgV1_5[] = "1.5";
            constexpr char awgV2[] = "2";
            constexpr char awgV3[] = "3.1";

            constexpr char defaultContentPaddingAddition[] = "10-100";
            constexpr char defaultRekeyAfterTime[] = "100-120";
            constexpr char defaultRekeyTimeout[] = "3-7";
            constexpr char defaultRejectAfterTime[] = "150-180";
            constexpr char defaultKeepaliveTimeout[] = "5-15";
            constexpr char defaultMaxHandshakeAttempts[] = "15-20";
            constexpr char defaultPersistentKeepAlive[] = "25-35";
            constexpr char defaultRandomTrailers[] = "on";
            constexpr char defaultDisableCookies[] = "on";
            constexpr char awgBoolOn[] = "on";
            constexpr char awgBoolOff[] = "off";


        }

        namespace socks5Proxy
        {
            constexpr char defaultUserName[] = "proxy_user";
            constexpr char defaultPort[] = "38080";

            constexpr char proxyConfigPath[] = "/usr/local/3proxy/conf/3proxy.cfg";
        }

        namespace mtProxy
        {
            constexpr char secretKey[]            = "mtproxy_secret";
            constexpr char tagKey[]               = "mtproxy_tag";
            constexpr char tgLinkKey[]            = "mtproxy_tg_link";
            constexpr char tmeLinkKey[]           = "mtproxy_tme_link";
            constexpr char isEnabledKey[]         = "mtproxy_is_enabled";
            constexpr char publicHostKey[]        = "mtproxy_public_host";
            constexpr char transportModeKey[]     = "mtproxy_transport_mode";
            constexpr char tlsDomainKey[]         = "mtproxy_tls_domain";
            constexpr char additionalSecretsKey[] = "mtproxy_additional_secrets";
            constexpr char workersKey[]           = "mtproxy_workers";
            constexpr char workersModeKey[]       = "mtproxy_workers_mode";
            constexpr char natEnabledKey[]        = "mtproxy_nat_enabled";
            constexpr char natInternalIpKey[]     = "mtproxy_nat_internal_ip";
            constexpr char natExternalIpKey[]     = "mtproxy_nat_external_ip";

            constexpr char transportModeStandard[] = "standard";
            constexpr char transportModeFakeTLS[]  = "faketls";

            constexpr char workersModeAuto[]       = "auto";
            constexpr char workersModeManual[]     = "manual";

            constexpr char defaultPort[]           = "443";
            constexpr char defaultWorkers[]        = "2";
            // mtproto-proxy loses connectivity with -M >= 20; keep the cap at the highest known-good value.
            constexpr int  maxWorkers              = 19;
            constexpr int  botTagHexLength         = 32;
            constexpr char defaultTlsDomain[]      = "googletagmanager.com";
        }

        namespace telemt
        {
            constexpr char secretKey[]            = "telemt_secret";
            constexpr char tagKey[]               = "telemt_tag";
            constexpr char tgLinkKey[]            = "telemt_tg_link";
            constexpr char tmeLinkKey[]           = "telemt_tme_link";
            constexpr char isEnabledKey[]         = "telemt_is_enabled";
            constexpr char publicHostKey[]        = "telemt_public_host";
            constexpr char transportModeKey[]     = "telemt_transport_mode";
            constexpr char tlsDomainKey[]         = "telemt_tls_domain";
            constexpr char maskEnabledKey[]       = "telemt_mask_enabled";
            constexpr char tlsEmulationKey[]      = "telemt_tls_emulation";
            constexpr char useMiddleProxyKey[]    = "telemt_use_middle_proxy";
            constexpr char userNameKey[]          = "telemt_user_name";
            constexpr char additionalSecretsKey[] = "telemt_additional_secrets";
            constexpr char workersKey[]           = "telemt_workers";
            constexpr char workersModeKey[]       = "telemt_workers_mode";
            constexpr char natEnabledKey[]        = "telemt_nat_enabled";
            constexpr char natInternalIpKey[]     = "telemt_nat_internal_ip";
            constexpr char natExternalIpKey[]     = "telemt_nat_external_ip";

            constexpr char transportModeStandard[] = "standard";
            constexpr char transportModeFakeTLS[]  = "faketls";

            constexpr char defaultPort[]           = "443";
            constexpr char defaultTlsDomain[]      = "googletagmanager.com";
            constexpr char defaultUserName[]       = "amnezia";
            constexpr char defaultWorkers[]        = "2";
            constexpr char workersModeAuto[]       = "auto";
            constexpr char workersModeManual[]     = "manual";
            constexpr int  maxWorkers              = 32;
            constexpr int  botTagHexLength         = 32;
        }

        namespace tProxy
        {
            constexpr char secretKey[]        = "tproxy_secret";
            constexpr char hostnameKey[]      = "tproxy_hostname";
            constexpr char acmeEmailKey[]     = "tproxy_acme_email";
            constexpr char carrierModeKey[]   = "tproxy_carrier_mode";
            constexpr char tgLinkKey[]        = "tproxy_tg_link";
            constexpr char tmeLinkKey[]       = "tproxy_tme_link";
            constexpr char isEnabledKey[]     = "tproxy_is_enabled";
            constexpr char workersKey[]       = "tproxy_workers";
            constexpr char httpPortKey[]      = "tproxy_http_port";

            constexpr char carrierModeHttps[]          = "https";
            constexpr char carrierModeHttpsLanes[]     = "https-lanes";
            constexpr char carrierModeWebsocket[]      = "websocket";
            constexpr char carrierModeWebsocketLanes[] = "websocket-lanes";

            constexpr char defaultHttpPort[] = "80";
            constexpr char defaultPort[]     = "443";
            constexpr char defaultWorkers[] = "1";
            constexpr int  maxWorkers       = 32;
        }

    } // namespace protocols
}

#endif // PROTOCOLCONSTANTS_H
