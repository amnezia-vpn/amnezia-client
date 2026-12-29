import Darwin
import Foundation
import HevSocks5Tunnel
import os

final class XrayDiagnostics {
    static let shared = XrayDiagnostics()

    private struct Traffic {
        var sentPackets = 0
        var sentBytes = 0
        var receivedPackets = 0
        var receivedBytes = 0
    }

    private struct Memory {
        var used: UInt64 = 0
        var left: Int?
    }

    private struct Server {
        var connections = 0
        var roundTripSum = 0
        var sentBytes: UInt64 = 0
        var receivedBytes: UInt64 = 0
        var retransmittedPackets: UInt64 = 0
    }

    private struct Sockets {
        var open = 0
        var udp = 0
        var appSessions = 0
        var dialing = 0
        var dialingRetransmits: UInt64 = 0
        var closing = 0
        var servers = [String: Server]()
    }

    private enum TCPState {
        static let synSent: UInt8 = 2
        static let established: UInt8 = 4
        static let closing: ClosedRange<UInt8> = 5...10
    }

    private static let maxDescriptorGap = 256
    private static let detailsInterval = 5
    private static let maxListedServers = 5
    private static let maxListedGoroutines = 12
    private static let lowMemoryBytes = 10 * 1_048_576
    private static let stallSeconds = 5
    private static let maxCrashLogBytes = 1_048_576
    private static let maxCrashLines = 150
    private static let crashMarkers = ["panic:", "fatal error:", "Fatal error:", "SIG", "Terminating app due to"]

    private let sampleQueue = DispatchQueue(label: "org.amnezia.xray-diagnostics.sample")
    private let coreQueue = DispatchQueue(label: "org.amnezia.xray-diagnostics.core")
    private let sessionMarkerPath = Constants.cachesDirectory.appendingPathComponent("xray-session").path
    private let crashLogURL = Constants.cachesDirectory.appendingPathComponent("xray-crash.log", isDirectory: false)

    private var sampleTimer: DispatchSourceTimer?
    private var coreTimer: DispatchSourceTimer?
    private var memoryPressureSource: DispatchSourceMemoryPressure?
    private var socksPort = 0
    private var tick = 0
    private var lastTraffic = Traffic()
    private var peakMemory: UInt64 = 0
    private var isMemoryLow = false
    private var secondsWithoutReply = 0
    private var lastOutboundTraffic = [String: (sent: Int, received: Int)]()

    func addTo(xrayConfig: inout [String: Any], metricsPort: Int) {
        xrayConfig["log"] = ["loglevel": "debug", "error": Log.neLogURL.path, "access": "none"]
        xrayConfig["metrics"] = ["listen": "[::1]:\(metricsPort)"]
        xrayConfig["stats"] = xrayConfig["stats"] ?? [String: Any]()

        var policy = xrayConfig["policy"] as? [String: Any] ?? [:]
        var system = policy["system"] as? [String: Any] ?? [:]
        system["statsOutboundUplink"] = true
        system["statsOutboundDownlink"] = true
        policy["system"] = system
        xrayConfig["policy"] = policy
    }

    func logOutbounds(of xrayConfig: [String: Any]) {
        for outbound in xrayConfig["outbounds"] as? [[String: Any]] ?? [] {
            let settings = outbound["settings"] as? [String: Any] ?? [:]
            let stream = outbound["streamSettings"] as? [String: Any] ?? [:]
            let sockopt = stream["sockopt"] as? [String: Any] ?? [:]
            let mux = outbound["mux"] as? [String: Any] ?? [:]
            let fields: [(String, Any?)] = [
                ("tag", outbound["tag"]),
                ("protocol", outbound["protocol"]),
                ("network", stream["network"]),
                ("security", stream["security"]),
                ("flow", settings["flow"]),
                ("port", settings["port"]),
                ("dialerProxy", sockopt["dialerProxy"]),
                ("mux", mux["enabled"])
            ]
            let description = fields.compactMap { name, value in value.map { "\(name)=\($0)" } }.joined(separator: " ")
            xrayLog(.info, message: "Outbound: \(description)")
        }
    }

    func start(socksPort: Int, metricsPort: Int) {
        stop()

        if FileManager.default.fileExists(atPath: sessionMarkerPath) {
            logPreviousCrash()
        }
        redirectStderrToCrashLog()
        FileManager.default.createFile(atPath: sessionMarkerPath, contents: nil)

        sampleQueue.sync {
            self.socksPort = socksPort
            tick = 0
            lastTraffic = Traffic()
            peakMemory = 0
            isMemoryLow = false
            secondsWithoutReply = 0
        }
        coreQueue.async { self.lastOutboundTraffic = [:] }

        sampleTimer = makeTimer(on: sampleQueue, interval: 1) { [weak self] in self?.sample() }
        coreTimer = makeTimer(on: coreQueue, interval: Self.detailsInterval) { [weak self] in
            self?.logCoreMemoryAndTraffic(metricsPort: metricsPort)
            self?.logGoroutines(metricsPort: metricsPort)
        }

        let source = DispatchSource.makeMemoryPressureSource(eventMask: [.warning, .critical], queue: sampleQueue)
        source.setEventHandler { [weak source] in
            let level = source?.data.contains(.critical) == true ? "critical" : "warning"
            xrayLog(.error, message: "Memory pressure: \(level)")
        }
        source.resume()
        memoryPressureSource = source
    }

    func stop() {
        guard sampleTimer != nil else { return }
        sampleTimer?.cancel()
        sampleTimer = nil
        coreTimer?.cancel()
        coreTimer = nil
        memoryPressureSource?.cancel()
        memoryPressureSource = nil
        sampleQueue.sync {
            sample()
            xrayLog(.info, title: "Summary ", message: "duration=\(tick)s sent=\(kilobytes(lastTraffic.sentBytes)) "
                + "received=\(kilobytes(lastTraffic.receivedBytes)) peakMem=\(megabytes(peakMemory))")
        }
        try? FileManager.default.removeItem(atPath: sessionMarkerPath)
    }

    private func logPreviousCrash() {
        xrayLog(.error, message: "Previous tunnel process ended without a stop, its last state is in the last Stats line above")

        let output = (try? Data(contentsOf: crashLogURL)).map { String(decoding: $0, as: UTF8.self) } ?? ""
        let lines = output.split(separator: "\n")
        guard let crashStart = lines.firstIndex(where: { line in Self.crashMarkers.contains { line.contains($0) } }) else {
            xrayLog(.error, message: "Previous tunnel process left no crash trace, iOS may have killed it for memory")
            return
        }
        for line in lines[crashStart...].prefix(Self.maxCrashLines) {
            xrayLog(.error, title: "Crash ", message: String(line))
        }
    }

    private func redirectStderrToCrashLog() {
        let fd = open(crashLogURL.path, O_WRONLY | O_APPEND | O_CREAT | O_TRUNC | O_CLOEXEC, 0o600)
        guard fd >= 0 else {
            xrayLog(.error, message: "Can't open crash log: \(String(cString: strerror(errno)))")
            return
        }
        dup2(fd, STDERR_FILENO)
        close(fd)
    }

    private func trimCrashLog() {
        var info = stat()
        guard fstat(STDERR_FILENO, &info) == 0, info.st_size > Self.maxCrashLogBytes else { return }
        ftruncate(STDERR_FILENO, 0)
    }

    private func makeTimer(on queue: DispatchQueue, interval: Int, handler: @escaping () -> Void) -> DispatchSourceTimer {
        let timer = DispatchSource.makeTimerSource(queue: queue)
        timer.schedule(deadline: .now() + .seconds(1), repeating: .seconds(interval))
        timer.setEventHandler(handler: handler)
        timer.resume()
        return timer
    }

    private func sample() {
        let traffic = tunnelTraffic()
        let sockets = scanSockets()
        let memory = currentMemory()
        let sentPackets = traffic.sentPackets - lastTraffic.sentPackets
        let receivedPackets = traffic.receivedPackets - lastTraffic.receivedPackets
        peakMemory = max(peakMemory, memory.used)

        xrayLog(.info, title: "Stats ", message: [
            "mem=\(megabytes(memory.used))",
            "memLeft=\(memory.left.map { megabytes($0) } ?? "unknown")",
            "out=\(kilobytes(traffic.sentBytes - lastTraffic.sentBytes))/\(sentPackets)pkt",
            "in=\(kilobytes(traffic.receivedBytes - lastTraffic.receivedBytes))/\(receivedPackets)pkt",
            "totalOut=\(kilobytes(traffic.sentBytes))",
            "totalIn=\(kilobytes(traffic.receivedBytes))",
            "appTcp=\(sockets.appSessions)",
            "dialing=\(sockets.dialing)",
            "synRetransmits=\(sockets.dialingRetransmits)",
            "established=\(sockets.servers.values.reduce(0) { $0 + $1.connections })",
            "closing=\(sockets.closing)",
            "udp=\(sockets.udp)",
            "fds=\(sockets.open)/\(getdtablesize())"
        ].joined(separator: " "))
        lastTraffic = traffic

        logLowMemory(memory)
        logStall(sentPackets: sentPackets, receivedPackets: receivedPackets)
        if tick % Self.detailsInterval == 0 {
            logServers(sockets.servers)
            logUnansweredDials(sockets)
            trimCrashLog()
        }
        tick += 1
    }

    private func logLowMemory(_ memory: Memory) {
        guard let left = memory.left else { return }
        let isLow = left < Self.lowMemoryBytes
        if isLow && !isMemoryLow {
            xrayLog(.error, message: "Memory is running out: used=\(megabytes(memory.used)) left=\(megabytes(left))")
        }
        isMemoryLow = isLow
    }

    private func logStall(sentPackets: Int, receivedPackets: Int) {
        if receivedPackets > 0 {
            if secondsWithoutReply >= Self.stallSeconds {
                xrayLog(.info, message: "Incoming traffic is back after \(secondsWithoutReply)s")
            }
            secondsWithoutReply = 0
            return
        }

        guard sentPackets > 0 || secondsWithoutReply > 0 else { return }
        secondsWithoutReply += 1
        if secondsWithoutReply % Self.stallSeconds == 0 && sentPackets > 0 {
            xrayLog(.error, message: "No incoming traffic for \(secondsWithoutReply)s while apps keep sending")
        }
    }

    private func logUnansweredDials(_ sockets: Sockets) {
        guard sockets.dialingRetransmits > 0 else { return }
        xrayLog(.error, message: "Server does not answer: dialing=\(sockets.dialing) synRetransmits=\(sockets.dialingRetransmits)")
    }

    private func logServers(_ servers: [String: Server]) {
        let busiest = servers.sorted { $0.value.connections > $1.value.connections }.prefix(Self.maxListedServers)
        for (address, server) in busiest {
            xrayLog(.info, title: "Server ", message: [
                address,
                "established=\(server.connections)",
                "rtt=\(server.roundTripSum / server.connections)ms",
                "sent=\(kilobytes(server.sentBytes))",
                "received=\(kilobytes(server.receivedBytes))",
                "retransmits=\(server.retransmittedPackets)"
            ].joined(separator: " "))
        }
    }

    private func currentMemory() -> Memory {
        var info = task_vm_info_data_t()
        var count = mach_msg_type_number_t(MemoryLayout<task_vm_info_data_t>.size / MemoryLayout<integer_t>.size)
        let result = withUnsafeMutablePointer(to: &info) {
            $0.withMemoryRebound(to: integer_t.self, capacity: Int(count)) {
                task_info(mach_task_self_, task_flavor_t(TASK_VM_INFO), $0, &count)
            }
        }

        var memory = Memory()
        if result == KERN_SUCCESS {
            memory.used = info.phys_footprint
        }
        #if os(iOS)
        memory.left = os_proc_available_memory()
        #endif
        return memory
    }

    private func tunnelTraffic() -> Traffic {
        var sentPackets = 0, sentBytes = 0, receivedPackets = 0, receivedBytes = 0
        hev_socks5_tunnel_stats(&sentPackets, &sentBytes, &receivedPackets, &receivedBytes)
        return Traffic(sentPackets: sentPackets,
                       sentBytes: sentBytes,
                       receivedPackets: receivedPackets,
                       receivedBytes: receivedBytes)
    }

    private func scanSockets() -> Sockets {
        var sockets = Sockets()
        var gap = 0

        for fd in 0..<Int32(getdtablesize()) {
            guard fcntl(fd, F_GETFD) != -1 else {
                gap += 1
                if gap > Self.maxDescriptorGap { break }
                continue
            }
            gap = 0
            sockets.open += 1

            var info = tcp_connection_info()
            var infoLength = socklen_t(MemoryLayout<tcp_connection_info>.size)
            guard getsockopt(fd, IPPROTO_TCP, TCP_CONNECTION_INFO, &info, &infoLength) == 0 else {
                if isUDPSocket(fd) { sockets.udp += 1 }
                continue
            }

            switch info.tcpi_state {
            case TCPState.synSent:
                sockets.dialing += 1
                sockets.dialingRetransmits += info.tcpi_txretransmitpackets
            case TCPState.established:
                guard let peer = peerAddress(fd) else { continue }
                if peer.isLoopback {
                    sockets.appSessions += peer.port == socksPort ? 1 : 0
                    continue
                }
                var server = sockets.servers[peer.description] ?? Server()
                server.connections += 1
                server.roundTripSum += Int(info.tcpi_srtt)
                server.sentBytes += info.tcpi_txbytes
                server.receivedBytes += info.tcpi_rxbytes
                server.retransmittedPackets += info.tcpi_txretransmitpackets
                sockets.servers[peer.description] = server
            case TCPState.closing:
                sockets.closing += 1
            default:
                break
            }
        }
        return sockets
    }

    private func isUDPSocket(_ fd: Int32) -> Bool {
        var address = sockaddr_storage()
        var addressLength = socklen_t(MemoryLayout<sockaddr_storage>.size)
        let isNamed = withUnsafeMutablePointer(to: &address) {
            $0.withMemoryRebound(to: sockaddr.self, capacity: 1) { getsockname(fd, $0, &addressLength) == 0 }
        }
        guard isNamed, [AF_INET, AF_INET6].contains(Int32(address.ss_family)) else { return false }

        var type: Int32 = 0
        var typeLength = socklen_t(MemoryLayout<Int32>.size)
        return getsockopt(fd, SOL_SOCKET, SO_TYPE, &type, &typeLength) == 0 && type == SOCK_DGRAM
    }

    private func peerAddress(_ fd: Int32) -> (description: String, port: Int, isLoopback: Bool)? {
        var address = sockaddr_storage()
        var length = socklen_t(MemoryLayout<sockaddr_storage>.size)
        var host = [CChar](repeating: 0, count: Int(NI_MAXHOST))
        var service = [CChar](repeating: 0, count: Int(NI_MAXSERV))

        let isResolved = withUnsafeMutablePointer(to: &address) {
            $0.withMemoryRebound(to: sockaddr.self, capacity: 1) {
                getpeername(fd, $0, &length) == 0
                    && getnameinfo($0, length, &host, socklen_t(host.count), &service, socklen_t(service.count),
                                   NI_NUMERICHOST | NI_NUMERICSERV) == 0
            }
        }
        guard isResolved, let port = Int(String(cString: service)) else { return nil }

        let name = String(cString: host)
        return ("\(name):\(port)", port, name == "::1" || name.hasPrefix("127."))
    }

    private func logCoreMemoryAndTraffic(metricsPort: Int) {
        guard let data = requestMetrics("vars", port: metricsPort),
              let root = try? JSONSerialization.jsonObject(with: data) as? [String: Any] else {
            xrayLog(.error, title: "Core ", message: "metrics are unavailable")
            return
        }

        if let memory = root["memstats"] as? [String: Any] {
            func value(_ key: String) -> Int { (memory[key] as? NSNumber)?.intValue ?? 0 }
            let goMemory = value("Sys") - value("HeapReleased")
            xrayLog(.info, title: "Core ", message: [
                "goMem=\(megabytes(goMemory))",
                "otherMem=\(megabytes(Int(currentMemory().used) - goMemory))",
                "heapAlloc=\(megabytes(value("HeapAlloc")))",
                "heapInuse=\(megabytes(value("HeapInuse")))",
                "stacks=\(megabytes(value("StackInuse")))",
                "objects=\(value("HeapObjects"))",
                "gc=\(value("NumGC"))"
            ].joined(separator: " "))
        }

        let stats = root["stats"] as? [String: Any]
        let outbounds = stats?["outbound"] as? [String: [String: NSNumber]] ?? [:]
        for (tag, counters) in outbounds.sorted(by: { $0.key < $1.key }) {
            let sent = counters["uplink"]?.intValue ?? 0
            let received = counters["downlink"]?.intValue ?? 0
            let last = lastOutboundTraffic[tag] ?? (sent: 0, received: 0)
            lastOutboundTraffic[tag] = (sent: sent, received: received)
            xrayLog(.info, title: "Core ", message: [
                "outbound=\(tag)",
                "sentPerSec=\(kilobytes((sent - last.sent) / Self.detailsInterval))",
                "receivedPerSec=\(kilobytes((received - last.received) / Self.detailsInterval))",
                "sent=\(kilobytes(sent))",
                "received=\(kilobytes(received))"
            ].joined(separator: " "))
        }
    }

    private func logGoroutines(metricsPort: Int) {
        guard let data = requestMetrics("pprof/goroutine?debug=1", port: metricsPort) else { return }

        let groups = String(decoding: data, as: UTF8.self).components(separatedBy: "\n\n")
        var total = 0
        var counts = [String: Int]()
        for group in groups {
            let lines = group.split(separator: "\n")
            guard let header = lines.first(where: { $0.contains(" @ ") }),
                  let count = header.split(separator: " ").first.flatMap({ Int($0) }) else { continue }
            let frames = lines.compactMap(functionName)
            let frame = frames.first { $0.contains("xtls/xray-core") } ?? frames.last ?? "unknown"
            let name = frame.split(separator: "/").last.map(String.init) ?? frame
            total += count
            counts[name, default: 0] += count
        }

        let largest = counts.sorted { $0.value > $1.value }.prefix(Self.maxListedGoroutines)
        let description = largest.map { "\($0.key)=\($0.value)" }.joined(separator: " ")
        xrayLog(.info, title: "Goroutines ", message: "total=\(total) \(description)")
    }

    private func functionName(_ line: Substring) -> String? {
        let columns = line.split(separator: "\t")
        guard columns.first == "#", columns.count >= 3 else { return nil }
        return columns[2].split(separator: "+").first.map(String.init)
    }

    private func requestMetrics(_ path: String, port: Int) -> Data? {
        let fd = socket(AF_INET6, SOCK_STREAM, IPPROTO_TCP)
        guard fd != -1 else { return nil }
        defer { close(fd) }

        var noSignal: Int32 = 1
        setsockopt(fd, SOL_SOCKET, SO_NOSIGPIPE, &noSignal, socklen_t(MemoryLayout<Int32>.size))
        var timeout = timeval(tv_sec: 3, tv_usec: 0)
        setsockopt(fd, SOL_SOCKET, SO_RCVTIMEO, &timeout, socklen_t(MemoryLayout<timeval>.size))

        var address = sockaddr_in6()
        address.sin6_len = UInt8(MemoryLayout<sockaddr_in6>.size)
        address.sin6_family = sa_family_t(AF_INET6)
        address.sin6_port = in_port_t(port).bigEndian
        address.sin6_addr = in6addr_loopback
        let isConnected = withUnsafePointer(to: &address) {
            $0.withMemoryRebound(to: sockaddr.self, capacity: 1) {
                connect(fd, $0, socklen_t(MemoryLayout<sockaddr_in6>.size)) == 0
            }
        }
        let request = "GET /debug/\(path) HTTP/1.0\r\n\r\n"
        guard isConnected, send(fd, request, request.utf8.count, 0) == request.utf8.count else { return nil }

        var response = Data()
        var buffer = [UInt8](repeating: 0, count: 16384)
        while true {
            let count = recv(fd, &buffer, buffer.count, 0)
            guard count >= 0 else { return nil }
            if count == 0 { break }
            response.append(buffer, count: count)
        }

        guard let headerEnd = response.range(of: Data("\r\n\r\n".utf8)) else { return nil }
        return response.subdata(in: headerEnd.upperBound..<response.endIndex)
    }

    private func megabytes<T: BinaryInteger>(_ bytes: T) -> String {
        String(format: "%.1fMB", Double(bytes) / 1_048_576)
    }

    private func kilobytes<T: BinaryInteger>(_ bytes: T) -> String {
        String(format: "%.1fKB", Double(bytes) / 1024)
    }
}
