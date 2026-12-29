import Darwin
import Foundation
import NetworkExtension

enum XrayErrors: Error {
    case noXrayConfig
    case xrayConfigIsWrong
    case cantSaveXrayConfig
    case cantParseListenAndPort
    case cantAcquireLocalPort
    case cantSaveHevSocksConfig
}

extension Constants {
    static let cachesDirectory: URL = {
        if let cachesDirectoryURL = FileManager.default.urls(for: .cachesDirectory,
                                                             in: .userDomainMask).first {
            return cachesDirectoryURL
        } else {
            fatalError("Unable to retrieve caches directory.")
        }
    }()

    static let xrayConnectTimeoutSeconds = 5
    static let xrayUdpSessionsPerConnection = 128
    static let hevUdpIdleTimeoutMilliseconds = 20000
    #if os(iOS)
    static let hevMaxSessionCount = 120
    #else
    static let hevMaxSessionCount = 0
    #endif
}

extension PacketTunnelProvider {
    /// TCP port chosen by the OS on IPv6 loopback (::1), matching inbound listen address.
    private func acquireFreeLocalPort() throws -> Int {
        let fd = socket(AF_INET6, SOCK_STREAM, IPPROTO_TCP)
        guard fd != -1 else {
            throw XrayErrors.cantAcquireLocalPort
        }
        defer { close(fd) }
        var reuse: Int32 = 1
        _ = setsockopt(fd, SOL_SOCKET, SO_REUSEADDR, &reuse, socklen_t(MemoryLayout<Int32>.size))
        var addr = sockaddr_in6()
        addr.sin6_len = UInt8(MemoryLayout<sockaddr_in6>.size)
        addr.sin6_family = sa_family_t(AF_INET6)
        addr.sin6_port = in_port_t(0).bigEndian
        addr.sin6_addr = in6addr_loopback
        addr.sin6_scope_id = 0
        let bindResult = withUnsafePointer(to: &addr) { ptr in
            ptr.withMemoryRebound(to: sockaddr.self, capacity: 1) { p in
                bind(fd, p, socklen_t(MemoryLayout<sockaddr_in6>.size))
            }
        }
        guard bindResult == 0 else {
            throw XrayErrors.cantAcquireLocalPort
        }
        var bound = sockaddr_in6()
        var len = socklen_t(MemoryLayout<sockaddr_in6>.size)
        let gr = withUnsafeMutablePointer(to: &bound) { p in
            p.withMemoryRebound(to: sockaddr.self, capacity: 1) { bp in
                getsockname(fd, bp, &len)
            }
        }
        guard gr == 0 else {
            throw XrayErrors.cantAcquireLocalPort
        }
        return Int(bound.sin6_port.byteSwapped)
    }

    private func applyXraySplitTunnel(_ xrayConfig: XrayConfig,
                                      settings: NEPacketTunnelNetworkSettings) {
        guard let splitTunnelType = xrayConfig.splitTunnelType else {
            return
        }

        guard let splitTunnelSites = xrayConfig.splitTunnelSites else {
            xrayLog(.error, message: "Split tunnel sites are not set")
            return
        }

        if splitTunnelType == 1 {
            var ipv4IncludedRoutes = [NEIPv4Route]()

            for allowedIPString in splitTunnelSites {
                if let allowedIP = IPAddressRange(from: allowedIPString) {
                    ipv4IncludedRoutes.append(NEIPv4Route(
                        destinationAddress: "\(allowedIP.address)",
                        subnetMask: "\(allowedIP.subnetMask())"))
                }
            }

            settings.ipv4Settings?.includedRoutes = ipv4IncludedRoutes
        } else if splitTunnelType == 2 {
            var ipv4ExcludedRoutes = [NEIPv4Route]()

            for excludedIPString in splitTunnelSites {
                if let excludedIP = IPAddressRange(from: excludedIPString) {
                    ipv4ExcludedRoutes.append(NEIPv4Route(
                        destinationAddress: "\(excludedIP.address)",
                        subnetMask: "\(excludedIP.subnetMask())"))
                }
            }

            settings.ipv4Settings?.excludedRoutes = ipv4ExcludedRoutes
        }
    }

    func startXray(completionHandler: @escaping (Error?) -> Void) {

        // Xray configuration
        guard let protocolConfiguration = self.protocolConfiguration as? NETunnelProviderProtocol,
              let providerConfiguration = protocolConfiguration.providerConfiguration,
              let configData = providerConfiguration[Constants.xrayConfigKey] as? Data else {
            xrayLog(.error, message: "Can't get xray configuration")
            completionHandler(XrayErrors.noXrayConfig)
            return
        }

        // Tunnel settings
        let ipv6Enabled = false
        let hideVPNIcon = false

        let settings = NEPacketTunnelNetworkSettings(tunnelRemoteAddress: "254.1.1.1")
        settings.mtu = 9000

        settings.ipv4Settings = {
            let settings = NEIPv4Settings(addresses: ["198.18.0.1"], subnetMasks: ["255.255.0.0"])
            settings.includedRoutes = [NEIPv4Route.default()]
            return settings
        }()

        settings.ipv6Settings = {
            guard ipv6Enabled else {
                return nil
            }
            let settings = NEIPv6Settings(addresses: ["fd6e:a81b:704f:1211::1"], networkPrefixLengths: [64])
            settings.includedRoutes = [NEIPv6Route.default()]
            if hideVPNIcon {
                settings.excludedRoutes = [NEIPv6Route(destinationAddress: "::", networkPrefixLength: 128)]
            }
            return settings
        }()

        do {
            let xrayConfig = try JSONDecoder().decode(XrayConfig.self,
                                                      from: configData)

            var dnsArray = [String]()
            if let dns1 = xrayConfig.dns1 {
                dnsArray.append(dns1)
            }
            if let dns2 = xrayConfig.dns2 {
                dnsArray.append(dns2)
            }

            settings.dnsSettings = !dnsArray.isEmpty
            ? NEDNSSettings(servers: dnsArray)
            : NEDNSSettings(servers: ["1.1.1.1"])
            applyXraySplitTunnel(xrayConfig, settings: settings)
            xrayLog(.info, message: "Tunnel settings: mtu=9000 dns=\(settings.dnsSettings?.servers ?? []) "
                + "splitTunnelType=\(xrayConfig.splitTunnelType ?? 0) splitTunnelSites=\(xrayConfig.splitTunnelSites?.count ?? 0)")
            xrayLog(.info, message: "Network path: \(currentPathSignature ?? "unknown") interface=\(activeIfaceIdx)")

            let xrayConfigData = xrayConfig.config.data(using: .utf8)

            guard let xrayConfigData else {
                xrayLog(.error, message: "Can't encode config to data")
                completionHandler(XrayErrors.xrayConfigIsWrong)
                return
            }

            let jsonDict = try JSONSerialization.jsonObject(with: xrayConfigData,
                                                            options: []) as? [String: Any]

            guard var jsonDict else {
                xrayLog(.error, message: "Can't parse address and port for hevSocks")
                completionHandler(XrayErrors.cantParseListenAndPort)
                return
            }

            let port = try acquireFreeLocalPort()
            let address = "::1"

            // Extract existing SOCKS5 credentials or generate new ones per session.
            let socksCredentials = ensureInboundAuth(jsonDict: &jsonDict, port: port, address: address)

            limitConnectTimeout(in: &jsonDict)
            shareUdpConnections(in: &jsonDict)

            let diagnosticsPort = try Log.isLoggingEnabled ? acquireFreeLocalPort() : nil
            if let diagnosticsPort {
                XrayDiagnostics.shared.logOutbounds(of: jsonDict)
                XrayDiagnostics.shared.addTo(xrayConfig: &jsonDict, metricsPort: diagnosticsPort)
            }

            let updatedData = try JSONSerialization.data(withJSONObject: jsonDict, options: [])
            xrayLog(.info, message: "Applying tunnel settings: configBytes=\(updatedData.count) socksPort=\(port)")

            setTunnelNetworkSettings(settings) { [weak self] error in
                if let error {
                    xrayLog(.error, message: "Can't apply tunnel settings: \(error)")
                    completionHandler(error)
                    return
                }

                xrayLog(.info, message: "Tunnel settings applied")
                if let diagnosticsPort {
                    XrayDiagnostics.shared.start(socksPort: port, metricsPort: diagnosticsPort)
                }

                self?.updateActiveInterfaceIndexForCurrentPath()

                // Launch xray
                self?.setupAndStartXray(configData: updatedData) { xrayError in
                    if let xrayError {
                        completionHandler(xrayError)
                        return
                    }

                    // Launch hevSocks
                    self?.setupAndRunTun2socks(configData: updatedData,
                                               address: address,
                                               port: port,
                                               username: socksCredentials.username,
                                               password: socksCredentials.password,
                                               completionHandler: completionHandler)
                }
            }
        } catch {
            xrayLog(.error, message: "Can't prepare xray configuration: \(error)")
            completionHandler(error)
            return
        }
    }

    func stopXray(completionHandler: @escaping () -> Void) {
        XrayDiagnostics.shared.stop()
        Socks5Tunnel.quit()
        let stopError = takeString(LibXrayStopXray())
        xrayLog(.info, message: stopError.isEmpty ? "Xray stopped" : "Xray stopped with error: \(stopError)")
        hevSocksTunnelGroup.notify(queue: .main, execute: completionHandler)
    }

    func sockCallback(fd: uintptr_t) {
        guard activeIfaceIdx != 0 else {
            xrayLog(.error, message: "Socket is not bound: no active interface")
            return
        }

        withUnsafePointer(to: activeIfaceIdx) { ptr in
            let length = socklen_t(MemoryLayout<UInt32>.size)
            let ipv4Result = setsockopt(Int32(fd), IPPROTO_IP, IP_BOUND_IF, ptr, length)
            let ipv6Result = setsockopt(Int32(fd), IPPROTO_IPV6, IPV6_BOUND_IF, ptr, length)
            if ipv4Result != 0 && ipv6Result != 0 {
                xrayLog(.error, message: "Can't bind socket to interface \(activeIfaceIdx): \(String(cString: strerror(errno)))")
            }
        }
    }

    private struct SocksCredentials {
        let username: String
        let password: String
    }

    private func indexOfSocksInbound(in inboundsArray: [[String: Any]]) -> Int? {
        for (i, inbound) in inboundsArray.enumerated() {
            guard let proto = inbound["protocol"] as? String else { continue }
            if proto.caseInsensitiveCompare("socks") == .orderedSame {
                return i
            }
        }
        return nil
    }

    // Returns existing SOCKS5 credentials from the inbound config, or generates and injects
    // new random ones. Also sets port and address on the socks inbound entry.
    private func ensureInboundAuth(jsonDict: inout [String: Any], port: Int, address: String) -> SocksCredentials {
        var inboundsArray = jsonDict["inbounds"] as? [[String: Any]] ?? []

        if let socksIdx = indexOfSocksInbound(in: inboundsArray) {
            var inbound = inboundsArray[socksIdx]
            inbound["port"] = port
            inbound["listen"] = address

            var settings = inbound["settings"] as? [String: Any] ?? [:]
            if let accounts = settings["accounts"] as? [[String: Any]],
               let first = accounts.first,
               let user = first["user"] as? String, !user.isEmpty,
               let pass = first["pass"] as? String, !pass.isEmpty {
                // Re-use existing credentials, but always enforce auth mode in case the
                // imported config had accounts but auth: "noauth" (or no auth field).
                settings["auth"] = "password"
                inbound["settings"] = settings
                inboundsArray[socksIdx] = inbound
                jsonDict["inbounds"] = inboundsArray
                return SocksCredentials(username: user, password: pass)
            }

            // Generate new random credentials for this session
            let user = UUID().uuidString.replacingOccurrences(of: "-", with: "").lowercased().prefix(16)
            let pass = UUID().uuidString.replacingOccurrences(of: "-", with: "").lowercased()
            settings["auth"] = "password"
            settings["accounts"] = [["user": String(user), "pass": pass]]
            inbound["settings"] = settings
            inboundsArray[socksIdx] = inbound
            jsonDict["inbounds"] = inboundsArray
            return SocksCredentials(username: String(user), password: pass)
        }

        // Fallback: no socks inbound — generate credentials but can't inject
        let user = UUID().uuidString.replacingOccurrences(of: "-", with: "").lowercased().prefix(16)
        let pass = UUID().uuidString.replacingOccurrences(of: "-", with: "").lowercased()
        return SocksCredentials(username: String(user), password: pass)
    }

    private func limitConnectTimeout(in jsonDict: inout [String: Any]) {
        guard let outbounds = jsonDict["outbounds"] as? [[String: Any]] else { return }

        jsonDict["outbounds"] = outbounds.map { outbound -> [String: Any] in
            guard var streamSettings = outbound["streamSettings"] as? [String: Any] else { return outbound }

            var sockopt = streamSettings["sockopt"] as? [String: Any] ?? [:]
            var customSockopt = sockopt["customSockopt"] as? [[String: Any]] ?? []
            customSockopt.append([
                "network": "tcp",
                "level": String(IPPROTO_TCP),
                "opt": String(TCP_CONNECTIONTIMEOUT),
                "type": "int",
                "value": String(Constants.xrayConnectTimeoutSeconds)
            ])
            sockopt["customSockopt"] = customSockopt
            streamSettings["sockopt"] = sockopt

            var limitedOutbound = outbound
            limitedOutbound["streamSettings"] = streamSettings
            return limitedOutbound
        }
    }

    private func shareUdpConnections(in jsonDict: inout [String: Any]) {
        guard let outbounds = jsonDict["outbounds"] as? [[String: Any]] else { return }

        jsonDict["outbounds"] = outbounds.map { outbound -> [String: Any] in
            guard outbound["protocol"] as? String == "vless",
                  var settings = outbound["settings"] as? [String: Any],
                  let flow = settings["flow"] as? String, flow.hasPrefix("xtls-rprx-vision"),
                  settings["multiplex"] == nil else { return outbound }

            settings["multiplex"] = [
                "xudpMaxInnerConns": Constants.xrayUdpSessionsPerConnection,
                "xudpProxyUDP443": "skip"
            ] as [String: Any]

            var sharedOutbound = outbound
            sharedOutbound["settings"] = settings
            return sharedOutbound
        }
    }

    private func setupAndStartXray(configData: Data,
                                   completionHandler: @escaping (Error?) -> Void) {
        let path = Constants.cachesDirectory.appendingPathComponent("config.json", isDirectory: false).path
        guard FileManager.default.createFile(atPath: path, contents: configData) else {
            xrayLog(.error, message: "Can't save xray configuration")
            completionHandler(XrayErrors.cantSaveXrayConfig)
            return
        }

        updateActiveInterfaceIndexForCurrentPath()

        let ctx = Unmanaged.passUnretained(self).toOpaque()
        let cb: libxray_sockcallback = { (fd, ctx) in
            guard let ctx = ctx else { return }
            let instance = Unmanaged<PacketTunnelProvider>.fromOpaque(ctx).takeUnretainedValue()

            instance.sockCallback(fd: fd)
        }
        LibXraySetSockCallback(cb, ctx)

        xrayLog(.info, message: "Xray version: \(takeString(LibXrayXrayVersion()))")
        let startTime = Date()
        let runError = takeString(LibXrayRunXray(nil,
                                                 path,
                                                 Int64.max))

        completionHandler(nil)
        if runError.isEmpty {
            xrayLog(.info, message: "Xray started in \(Int(Date().timeIntervalSince(startTime) * 1000))ms")
        } else {
            let safeError = runError.replacingOccurrences(of: #"((?:invalid|too long) [^:>]+: ).*"#,
                                                          with: "$1<hidden>",
                                                          options: .regularExpression)
            xrayLog(.error, message: "Xray failed to start: \(safeError)")
        }
    }

    private func takeString(_ cString: UnsafeMutablePointer<CChar>?) -> String {
        guard let cString else { return "" }
        defer { free(cString) }
        return String(cString: cString)
    }

    private func hevSocksLogFile() -> String {
        guard Log.isLoggingEnabled else { return "stderr" }

        let path = Log.neLogURL.path
        let fd = open(path, O_WRONLY | O_APPEND | O_CREAT | O_CLOEXEC, 0o644)
        guard fd >= 0 else { return "stderr" }
        close(fd)
        return path
    }

    private func setupAndRunTun2socks(configData: Data,
                                      address: String,
                                      port: Int,
                                      username: String,
                                      password: String,
                                      completionHandler: @escaping (Error?) -> Void) {
        let config = """
        tunnel:
          mtu: 9000
        socks5:
          port: \(port)
          address: \(address)
          username: \(username)
          password: \(password)
          udp: 'udp'
        misc:
          task-stack-size: 20480
          tcp-buffer-size: 24576
          udp-copy-buffer-nums: 2
          connect-timeout: 5000
          read-write-timeout: 60000
          udp-read-write-timeout: \(Constants.hevUdpIdleTimeoutMilliseconds)
          max-session-count: \(Constants.hevMaxSessionCount)
          log-file: '\(hevSocksLogFile())'
          log-level: \(Log.isLoggingEnabled ? "info" : "warn")
          limit-nofile: 65535
        """

        let configurationFilePath = Constants.cachesDirectory.appendingPathComponent("config.yml", isDirectory: false).path
        guard FileManager.default.createFile(atPath: configurationFilePath, contents: config.data(using: .utf8)!) else {
            xrayLog(.info, message: "Cant save hevSocks configuration")
            completionHandler(XrayErrors.cantSaveHevSocksConfig)
            return
        }

        hevSocksTunnelGroup.enter()
        DispatchQueue.global().async { [hevSocksTunnelGroup] in
            xrayLog(.info, message: "Hev socks started")
            completionHandler(nil)
            let result = Socks5Tunnel.run(withConfig: configurationFilePath)
            xrayLog(result == 0 ? .info : .error, message: "Hev socks stopped: \(result)")
            hevSocksTunnelGroup.leave()
        }
    }
}
