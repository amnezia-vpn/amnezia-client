package org.amnezia.vpn.protocol.wireguard

import java.io.ByteArrayOutputStream
import java.io.DataInputStream
import java.io.IOException
import java.io.OutputStream
import java.net.DatagramPacket
import java.net.DatagramSocket
import java.net.Inet4Address
import java.net.Inet6Address
import java.net.InetAddress
import java.net.InetSocketAddress
import java.net.Socket
import java.util.concurrent.atomic.AtomicBoolean
import java.util.concurrent.atomic.AtomicReference
import javax.net.SocketFactory
import org.amnezia.vpn.protocol.VpnStartException
import org.amnezia.vpn.util.Log

private const val TAG = "Socks5UdpRelay"
private const val SOCKS5_VERSION = 0x05
private const val SOCKS5_AUTH_NONE = 0x00
private const val SOCKS5_AUTH_USERPASS = 0x02
private const val SOCKS5_CMD_UDP_ASSOCIATE = 0x03
private const val SOCKS5_ATYP_IPV4 = 0x01
private const val SOCKS5_ATYP_DOMAIN = 0x03
private const val SOCKS5_ATYP_IPV6 = 0x04
private const val HANDSHAKE_TIMEOUT_MS = 5000
private const val MAX_UDP_PACKET_SIZE = 65536
private const val SOCKET_BUFFER_SIZE = 2 * 1024 * 1024
private const val INITIAL_RECONNECT_DELAY_MS = 500L
private const val MAX_RECONNECT_DELAY_MS = 3000L
private const val ERROR_LOG_INTERVAL_MS = 5000L

/**
 * Configuration for chaining WireGuard/AmneziaWG UDP packets through an upstream SOCKS5 proxy.
 */
data class Socks5ProxyConfig(
    val host: String,
    val port: Int,
    val username: String = "",
    val password: String = "",
    val excludedApp: String = "",
    val targetHost: String = "",
    val targetPort: Int = 0
)

/**
 * Local loopback UDP relay that forwards datagrams through an RFC 1928/1929 SOCKS5 UDP ASSOCIATE session.
 */
class Socks5UdpRelay(
    private val config: Socks5ProxyConfig,
    private val protectTcp: (Socket) -> Boolean,
    private val protectUdp: (DatagramSocket) -> Boolean,
    private val preResolvedProxyAddress: InetAddress? = null
) {
    private class RelaySession(
        val tcpSocket: Socket,
        val udpSocket: DatagramSocket,
        val relayEndpoint: InetSocketAddress
    ) {
        fun close() {
            runCatching { udpSocket.close() }
            runCatching { tcpSocket.close() }
        }
    }

    private val running = AtomicBoolean(false)
    private val sessionRef = AtomicReference<RelaySession?>(null)
    private val lastClientRef = AtomicReference<InetSocketAddress?>(null)
    private val sessionMonitorLock = Object()
    private val loggedFirstUpstream = AtomicBoolean(false)
    private val loggedFirstDownstream = AtomicBoolean(false)

    private var localSocket: DatagramSocket? = null
    private var upstreamThread: Thread? = null
    private var downstreamThread: Thread? = null
    private var controlThread: Thread? = null

    /** Local loopback UDP port listening for WireGuard/AmneziaWG packets, or -1 if stopped. */
    val localPort: Int
        get() = localSocket?.localPort ?: -1

    /**
     * Binds the local loopback UDP socket, establishes the SOCKS5 UDP ASSOCIATE session,
     * and starts relay worker threads. Returns the bound local loopback UDP port.
     */
    fun start(): Int {
        if (!running.compareAndSet(false, true)) {
            return localPort
        }

        try {
            val loopback = InetAddress.getByName("127.0.0.1")
            val local = DatagramSocket(0, loopback).apply {
                runCatching { receiveBufferSize = SOCKET_BUFFER_SIZE }
                runCatching { sendBufferSize = SOCKET_BUFFER_SIZE }
            }
            localSocket = local

            val initialSession = establishSession()
            sessionRef.set(initialSession)

            val targetHeader = buildSocks5UdpHeader(config.targetHost, config.targetPort)
            upstreamThread = startDaemonThread("AwgSocks5Upstream") { runUpstreamLoop(local, targetHeader) }
            downstreamThread = startDaemonThread("AwgSocks5Downstream") { runDownstreamLoop(local) }
            controlThread = startDaemonThread("AwgSocks5Control") { runControlLoop() }

            Log.i(
                TAG,
                "SOCKS5 UDP relay started on 127.0.0.1:${local.localPort} -> " +
                    "proxy ${config.host}:${config.port} (relay ${initialSession.relayEndpoint}) -> " +
                    "target ${config.targetHost}:${config.targetPort}"
            )
            return local.localPort
        } catch (e: IOException) {
            return failStart(e)
        } catch (e: IllegalArgumentException) {
            return failStart(e)
        } catch (e: SecurityException) {
            return failStart(e)
        }
    }

    /** Stops relay threads and closes the local socket and active SOCKS5 session. */
    fun stop() {
        running.set(false)
        sessionRef.getAndSet(null)?.close()
        runCatching { localSocket?.close() }
        localSocket = null
        synchronized(sessionMonitorLock) {
            sessionMonitorLock.notifyAll()
        }
        upstreamThread?.interrupt()
        downstreamThread?.interrupt()
        controlThread?.interrupt()
        upstreamThread = null
        downstreamThread = null
        controlThread = null
    }

    private fun failStart(e: Exception): Nothing {
        Log.e(TAG, "SOCKS5 UDP relay start failed for proxy ${config.host}:${config.port}: ${e.message}")
        stop()
        throw VpnStartException("SOCKS5 UDP relay failed: ${e.message}")
    }

    private fun startDaemonThread(name: String, block: () -> Unit): Thread =
        Thread(block, name).apply {
            isDaemon = true
            start()
        }

    private fun establishSession(): RelaySession {
        val proxyAddress = preResolvedProxyAddress ?: InetAddress.getByName(config.host)
        val tcp = openControlSocket(proxyAddress)
        try {
            val input = DataInputStream(tcp.getInputStream())
            val output = tcp.getOutputStream()
            performSocks5Auth(input, output)
            val boundEndpoint = requestUdpAssociate(input, output, proxyAddress)
            val udp = openProtectedUdpSocket(boundEndpoint.address)

            Log.i(
                TAG,
                "SOCKS5 UDP ASSOCIATE ok: using relay=${boundEndpoint.address.hostAddress}:${boundEndpoint.port}, " +
                    "localUdpPort=${udp.localPort}"
            )
            tcp.soTimeout = 0
            return RelaySession(tcp, udp, boundEndpoint)
        } catch (e: IOException) {
            runCatching { tcp.close() }
            throw e
        } catch (e: SecurityException) {
            runCatching { tcp.close() }
            throw e
        }
    }

    private fun openControlSocket(proxyAddress: InetAddress): Socket {
        val tcp = SocketFactory.getDefault().createSocket()
        try {
            tcp.bind(InetSocketAddress(0))
            if (!proxyAddress.isLoopbackAddress && !protectTcp(tcp)) {
                throw IOException("Failed to protect SOCKS5 TCP socket")
            }
            tcp.soTimeout = HANDSHAKE_TIMEOUT_MS
            tcp.tcpNoDelay = true
            tcp.keepAlive = true
            tcp.connect(InetSocketAddress(proxyAddress, config.port), HANDSHAKE_TIMEOUT_MS)
            return tcp
        } catch (e: IOException) {
            runCatching { tcp.close() }
            throw e
        }
    }

    private fun performSocks5Auth(input: DataInputStream, output: OutputStream) {
        val hasAuth = config.username.isNotEmpty()
        val methods = if (hasAuth) {
            byteArrayOf(SOCKS5_VERSION.toByte(), 0x02, SOCKS5_AUTH_NONE.toByte(), SOCKS5_AUTH_USERPASS.toByte())
        } else {
            byteArrayOf(SOCKS5_VERSION.toByte(), 0x01, SOCKS5_AUTH_NONE.toByte())
        }
        output.write(methods)
        output.flush()

        val ver = input.readUnsignedByte()
        val chosenMethod = input.readUnsignedByte()
        if (ver != SOCKS5_VERSION) {
            throw IOException("Invalid SOCKS version: $ver")
        }
        when (chosenMethod) {
            SOCKS5_AUTH_NONE -> Unit
            SOCKS5_AUTH_USERPASS -> authenticateUserPass(input, output)
            else -> throw IOException("SOCKS5 authentication method rejected: $chosenMethod")
        }
    }

    private fun authenticateUserPass(input: DataInputStream, output: OutputStream) {
        val userBytes = config.username.toByteArray(Charsets.UTF_8)
        val passBytes = config.password.toByteArray(Charsets.UTF_8)
        if (userBytes.size > 255 || passBytes.size > 255) {
            throw IOException("SOCKS5 credentials exceed 255 bytes")
        }
        val authPacket = ByteArray(3 + userBytes.size + passBytes.size)
        authPacket[0] = 0x01
        authPacket[1] = userBytes.size.toByte()
        System.arraycopy(userBytes, 0, authPacket, 2, userBytes.size)
        authPacket[2 + userBytes.size] = passBytes.size.toByte()
        System.arraycopy(passBytes, 0, authPacket, 3 + userBytes.size, passBytes.size)
        output.write(authPacket)
        output.flush()

        input.readUnsignedByte()
        val status = input.readUnsignedByte()
        if (status != 0x00) {
            throw IOException("SOCKS5 authentication failed: $status")
        }
    }

    private fun requestUdpAssociate(
        input: DataInputStream,
        output: OutputStream,
        proxyAddress: InetAddress
    ): InetSocketAddress {
        output.write(
            byteArrayOf(
                SOCKS5_VERSION.toByte(),
                SOCKS5_CMD_UDP_ASSOCIATE.toByte(),
                0x00,
                SOCKS5_ATYP_IPV4.toByte(),
                0x00, 0x00, 0x00, 0x00,
                0x00, 0x00
            )
        )
        output.flush()

        val repVer = input.readUnsignedByte()
        val repCode = input.readUnsignedByte()
        input.readUnsignedByte()
        val atyp = input.readUnsignedByte()
        if (repVer != SOCKS5_VERSION || repCode != 0x00) {
            throw IOException("SOCKS5 UDP ASSOCIATE failed with code $repCode")
        }

        val bndAddr = readBoundAddress(input, atyp)
        val bndPort = input.readUnsignedShort()
        if (bndPort <= 0) {
            throw IOException("Invalid SOCKS5 UDP relay port: $bndPort")
        }
        val relayAddress = resolveRelayAddress(proxyAddress, bndAddr)
        return InetSocketAddress(relayAddress, bndPort)
    }

    private fun readBoundAddress(input: DataInputStream, atyp: Int): InetAddress = when (atyp) {
        SOCKS5_ATYP_IPV4 -> {
            val bytes = ByteArray(4)
            input.readFully(bytes)
            InetAddress.getByAddress(bytes)
        }
        SOCKS5_ATYP_IPV6 -> {
            val bytes = ByteArray(16)
            input.readFully(bytes)
            InetAddress.getByAddress(bytes)
        }
        SOCKS5_ATYP_DOMAIN -> {
            val len = input.readUnsignedByte()
            val domainBytes = ByteArray(len)
            input.readFully(domainBytes)
            InetAddress.getByName(String(domainBytes, Charsets.UTF_8))
        }
        else -> throw IOException("Unsupported SOCKS5 ATYP: $atyp")
    }

    private fun openProtectedUdpSocket(relayAddress: InetAddress): DatagramSocket {
        val udp = DatagramSocket().apply {
            runCatching { receiveBufferSize = SOCKET_BUFFER_SIZE }
            runCatching { sendBufferSize = SOCKET_BUFFER_SIZE }
        }
        if (!relayAddress.isLoopbackAddress && !protectUdp(udp)) {
            udp.close()
            throw IOException("Failed to protect SOCKS5 UDP socket")
        }
        return udp
    }

    private fun runUpstreamLoop(local: DatagramSocket, targetHeader: ByteArray) {
        val recvBuf = ByteArray(MAX_UDP_PACKET_SIZE)
        val sendBuf = ByteArray(targetHeader.size + MAX_UDP_PACKET_SIZE)
        System.arraycopy(targetHeader, 0, sendBuf, 0, targetHeader.size)
        val recvPacket = DatagramPacket(recvBuf, recvBuf.size)
        var lastErrorLogMs = 0L

        while (running.get()) {
            try {
                forwardUpstreamPacket(local, targetHeader, recvBuf, sendBuf, recvPacket)
            } catch (e: IOException) {
                if (!running.get()) break
                lastErrorLogMs = logRateLimitedWarning(lastErrorLogMs, "Upstream UDP relay error: ${e.message}")
            }
        }
    }

    private fun forwardUpstreamPacket(
        local: DatagramSocket,
        targetHeader: ByteArray,
        recvBuf: ByteArray,
        sendBuf: ByteArray,
        recvPacket: DatagramPacket
    ) {
        recvPacket.setData(recvBuf, 0, recvBuf.size)
        local.receive(recvPacket)
        val senderAddr = recvPacket.address ?: return
        if (!senderAddr.isLoopbackAddress || recvPacket.length <= 0) return

        lastClientRef.set(InetSocketAddress(senderAddr, recvPacket.port))
        val session = sessionRef.get() ?: return
        val payloadLen = recvPacket.length
        System.arraycopy(recvBuf, 0, sendBuf, targetHeader.size, payloadLen)
        val outPacket = DatagramPacket(sendBuf, targetHeader.size + payloadLen, session.relayEndpoint)
        session.udpSocket.send(outPacket)
        if (loggedFirstUpstream.compareAndSet(false, true)) {
            Log.i(
                TAG,
                "Forwarded first upstream UDP packet ($payloadLen bytes) from ${senderAddr.hostAddress}:${recvPacket.port} " +
                    "to ${session.relayEndpoint}"
            )
        }
    }

    private fun runDownstreamLoop(local: DatagramSocket) {
        val recvBuf = ByteArray(MAX_UDP_PACKET_SIZE)
        val recvPacket = DatagramPacket(recvBuf, recvBuf.size)
        var lastErrorLogMs = 0L

        while (running.get()) {
            val session = waitForSession() ?: continue
            try {
                lastErrorLogMs = forwardDownstreamPacket(local, session, recvBuf, recvPacket, lastErrorLogMs)
            } catch (e: IOException) {
                if (!running.get()) break
                lastErrorLogMs = logRateLimitedWarning(lastErrorLogMs, "Downstream UDP relay error: ${e.message}")
            }
        }
    }

    private fun waitForSession(): RelaySession? {
        val current = sessionRef.get()
        if (current != null) return current
        synchronized(sessionMonitorLock) {
            if (running.get() && sessionRef.get() == null) {
                runCatching { sessionMonitorLock.wait(250) }
            }
        }
        return null
    }

    private fun forwardDownstreamPacket(
        local: DatagramSocket,
        session: RelaySession,
        recvBuf: ByteArray,
        recvPacket: DatagramPacket,
        lastErrorLogMs: Long
    ): Long {
        recvPacket.setData(recvBuf, 0, recvBuf.size)
        session.udpSocket.receive(recvPacket)
        val client = lastClientRef.get() ?: return lastErrorLogMs
        val payloadOffset = parseSocks5UdpHeaderLength(recvBuf, recvPacket.length)
        if (payloadOffset < 0 || payloadOffset >= recvPacket.length) {
            return logRateLimitedWarning(lastErrorLogMs, "Dropped malformed SOCKS5 UDP reply (${recvPacket.length} bytes)")
        }

        val payloadLen = recvPacket.length - payloadOffset
        val outPacket = DatagramPacket(recvBuf, payloadOffset, payloadLen, client)
        local.send(outPacket)
        if (loggedFirstDownstream.compareAndSet(false, true)) {
            Log.i(TAG, "Delivered first downstream UDP reply ($payloadLen bytes) to $client")
        }
        return lastErrorLogMs
    }

    private fun runControlLoop() {
        var reconnectDelayMs = INITIAL_RECONNECT_DELAY_MS
        while (running.get()) {
            val session = sessionRef.get()
            if (session != null && awaitControlClose(session)) {
                break
            }
            if (!running.get() || !sleepBeforeReconnect(reconnectDelayMs)) {
                break
            }
            reconnectDelayMs = attemptReconnect(reconnectDelayMs)
        }
    }

    private fun awaitControlClose(session: RelaySession): Boolean {
        try {
            while (running.get() && session.tcpSocket.getInputStream().read() >= 0) {
                // Keep monitoring TCP control channel until EOF or error.
            }
        } catch (_: IOException) {
            // Expected when control channel drops or closes.
        }
        if (!running.get()) return true
        Log.w(TAG, "SOCKS5 control connection closed, reconnecting")
        if (sessionRef.compareAndSet(session, null)) {
            session.close()
        }
        return false
    }

    private fun sleepBeforeReconnect(delayMs: Long): Boolean {
        return try {
            Thread.sleep(delayMs)
            running.get()
        } catch (_: InterruptedException) {
            false
        }
    }

    private fun attemptReconnect(currentDelayMs: Long): Long {
        return try {
            val newSession = establishSession()
            if (running.get()) {
                sessionRef.set(newSession)
                synchronized(sessionMonitorLock) {
                    sessionMonitorLock.notifyAll()
                }
                Log.i(TAG, "SOCKS5 UDP session re-established")
            } else {
                newSession.close()
            }
            INITIAL_RECONNECT_DELAY_MS
        } catch (e: IOException) {
            Log.w(TAG, "SOCKS5 reconnect failed: ${e.message}")
            (currentDelayMs * 2).coerceAtMost(MAX_RECONNECT_DELAY_MS)
        } catch (e: SecurityException) {
            Log.w(TAG, "SOCKS5 reconnect failed: ${e.message}")
            (currentDelayMs * 2).coerceAtMost(MAX_RECONNECT_DELAY_MS)
        }
    }

    private fun logRateLimitedWarning(lastErrorLogMs: Long, message: String): Long {
        val now = System.currentTimeMillis()
        if (now - lastErrorLogMs >= ERROR_LOG_INTERVAL_MS) {
            Log.w(TAG, message)
            return now
        }
        return lastErrorLogMs
    }

    /** Utility methods for SOCKS5 UDP encapsulation and relay endpoint resolution. */
    companion object {
        internal fun resolveRelayAddress(proxyAddress: InetAddress, bndAddr: InetAddress): InetAddress =
            if (bndAddr.isAnyLocalAddress || (bndAddr.isLoopbackAddress && !proxyAddress.isLoopbackAddress)) {
                proxyAddress
            } else {
                bndAddr
            }

        internal fun buildSocks5UdpHeader(host: String, port: Int): ByteArray {
            val out = ByteArrayOutputStream()
            out.write(0x00)
            out.write(0x00)
            out.write(0x00)

            val numericAddr = parseNumericAddressOrNull(host)
            when (numericAddr) {
                is Inet4Address -> {
                    out.write(SOCKS5_ATYP_IPV4)
                    out.write(numericAddr.address)
                }
                is Inet6Address -> {
                    out.write(SOCKS5_ATYP_IPV6)
                    out.write(numericAddr.address)
                }
                else -> {
                    val hostBytes = host.toByteArray(Charsets.UTF_8)
                    require(hostBytes.isNotEmpty() && hostBytes.size <= 255) {
                        "Invalid SOCKS5 target host length: ${hostBytes.size}"
                    }
                    out.write(SOCKS5_ATYP_DOMAIN)
                    out.write(hostBytes.size)
                    out.write(hostBytes)
                }
            }

            out.write((port ushr 8) and 0xFF)
            out.write(port and 0xFF)
            return out.toByteArray()
        }

        internal fun parseSocks5UdpHeaderLength(data: ByteArray, length: Int): Int {
            if (length < 4) return -1
            if (data[0].toInt() != 0 || data[1].toInt() != 0 || data[2].toInt() != 0) return -1
            val atyp = data[3].toInt() and 0xFF
            val headerLen = when (atyp) {
                SOCKS5_ATYP_IPV4 -> 4 + 4 + 2
                SOCKS5_ATYP_IPV6 -> 4 + 16 + 2
                SOCKS5_ATYP_DOMAIN -> {
                    if (length < 5) return -1
                    5 + (data[4].toInt() and 0xFF) + 2
                }
                else -> return -1
            }
            return if (length >= headerLen) headerLen else -1
        }

        private fun parseNumericAddressOrNull(host: String): InetAddress? {
            val trimmed = host.trim().removePrefix("[").removeSuffix("]")
            val isIpv4 = trimmed.all { it in '0'..'9' || it == '.' } && trimmed.count { it == '.' } == 3
            val isIpv6 = trimmed.contains(':')
            if (!isIpv4 && !isIpv6) return null
            return runCatching { InetAddress.getByName(trimmed) }.getOrNull()
        }
    }
}
