import AppKit
import CPong3D
import Darwin
import Foundation
import Network
import QuartzCore

/// Multijoueur UDP (Network.framework), sans serveur public.
/// LAN : Bonjour _pong3d._udp. Internet : IP:port ou code de salon (base32).
@MainActor
final class NetPlay {
    static let defaultPort: UInt16 = 47474
    private var listener: NWListener?
    private var browser: NWBrowser?
    private var conn: NWConnection?
    private var isHost = false
    private var lastSend: Double = 0
    private var lastSnap: Double = 0
    private var lastPing: Double = 0
    private var seq: UInt32 = 1
    private var lastRx: Double = 0
    private var gameRef: UnsafeMutablePointer<PgGame>?

    func tick(game: UnsafeMutablePointer<PgGame>, dt: Float, keys: UInt32 = 0) {
        gameRef = game
        _ = dt
        let act = Int(pg_net_menu_action(game))
        if act >= 0 {
            handleAction(act, game: game)
            pg_net_menu_ack(game)
        }
        let now = CACurrentMediaTime()
        let role = Int(pg_net_role(game))
        if role == Int(PG_NET_OFF) { return }
        if role != Int(PG_NET_OFF), lastRx > 0, now - lastRx > 5 {
            disconnect(game, reason: "Délai dépassé")
            return
        }
        if now - lastPing > 1, let c = conn {
            var buf = [UInt8](repeating: 0, count: 16)
            let n = buf.withUnsafeMutableBytes { raw in
                pg_net_pack_ping(raw.bindMemory(to: UInt8.self).baseAddress, 16, NetPlay.clockMs(now), 0)
            }
            if n > 0 { send(c, buf, Int(n)) }
            lastPing = now
        }
        if role == Int(PG_NET_CLIENT), now - lastSend > 1.0 / 60.0 {
            sendInput(game, keys: keys)
            lastSend = now
        }
        if role == Int(PG_NET_HOST), now - lastSnap > 1.0 / 45.0 {
            sendSnap(game)
            lastSnap = now
        }
    }

    private func handleAction(_ act: Int, game: UnsafeMutablePointer<PgGame>) {
        switch act {
        case Int(PG_NET_ACT_HOST): startHost(game)
        case Int(PG_NET_ACT_LAN): startBrowse(game)
        case Int(PG_NET_ACT_CODE): joinFromText(game)
        case Int(PG_NET_ACT_CANCEL): disconnect(game, reason: nil)
        default:
            if act >= Int(PG_NET_ACT_JOIN), act < Int(PG_NET_ACT_JOIN) + 8 {
                let addr = String(cString: pg_net_lan_addr(game, Int32(act - Int(PG_NET_ACT_JOIN))))
                join(addr, game: game)
            }
        }
    }

    private func startHost(_ game: UnsafeMutablePointer<PgGame>) {
        stopBrowse()
        guard let port = NWEndpoint.Port(rawValue: NetPlay.defaultPort) else {
            pg_net_set_role(game, Int32(PG_NET_OFF))
            return
        }
        let params = NWParameters.udp
        params.includePeerToPeer = true
        do {
            let l = try NWListener(using: params, on: port)
            l.service = NWListener.Service(name: "Pong 3D", type: "_pong3d._udp")
            l.newConnectionHandler = { [weak self] c in
                Task { @MainActor in
                    if let self, let g = self.gameRef { self.accept(c, game: g) }
                }
            }
            l.stateUpdateHandler = { st in
                if case .failed = st { /* le pare-feu macOS peut bloquer le premier hébergement */ }
            }
            l.start(queue: .main)
            listener = l
            isHost = true
            pg_net_set_role(game, Int32(PG_NET_HOST))
            let ip = localIPv4() ?? "127.0.0.1"
            var code = [CChar](repeating: 0, count: 16)
            _ = code.withUnsafeMutableBufferPointer { pg_net_room_encode(ip, Int32(NetPlay.defaultPort), $0.baseAddress, 16) }
            let cs = code.withUnsafeBufferPointer { String(cString: $0.baseAddress!) }
            pg_net_menu_set_host_info(game, ip, Int32(NetPlay.defaultPort), cs)
        } catch {
            pg_net_set_role(game, Int32(PG_NET_OFF))
        }
    }

    private func startBrowse(_ game: UnsafeMutablePointer<PgGame>) {
        stopBrowse()
        pg_net_menu_clear_lan(game)
        let b = NWBrowser(for: .bonjour(type: "_pong3d._udp", domain: nil), using: .udp)
        b.browseResultsChangedHandler = { [weak self] results, _ in
            Task { @MainActor in
                guard let self, let game = self.gameRef else { return }
                pg_net_menu_clear_lan(game)
                var i: Int32 = 0
                for r in results {
                    if case let .service(name, _, _, _) = r.endpoint {
                        pg_net_menu_set_lan(game, i, name, name)
                        i += 1
                        if i >= 8 { break }
                    }
                    _ = self
                }
            }
        }
        b.start(queue: .main)
        browser = b
    }

    private func stopBrowse() {
        browser?.cancel()
        browser = nil
    }

    private func joinFromText(_ game: UnsafeMutablePointer<PgGame>) {
        /* Colle le presse-papiers si le champ est vide. */
        var text = String(cString: pg_net_join_text(game))
        if text.isEmpty, let pb = NSPasteboard.general.string(forType: .string) {
            text = pb.trimmingCharacters(in: .whitespacesAndNewlines)
            pg_net_set_join_text(game, text)
        }
        var ip = [CChar](repeating: 0, count: 32)
        var port: Int32 = 0
        let ok = ip.withUnsafeMutableBufferPointer { buf in
            pg_net_room_decode(text, buf.baseAddress, 32, &port)
        }
        if ok != 0 {
            let s = ip.withUnsafeBufferPointer { String(cString: $0.baseAddress!) }
            join("\(s):\(port)", game: game)
        }
    }

    private func join(_ addr: String, game: UnsafeMutablePointer<PgGame>) {
        let parts = addr.split(separator: ":")
        let host = parts.first.map(String.init) ?? addr
        let rawPort = UInt16(parts.dropFirst().first.map(String.init) ?? "") ?? NetPlay.defaultPort
        guard !host.isEmpty, rawPort > 0, let port = NWEndpoint.Port(rawValue: rawPort) else {
            fputs("Netplay : adresse ou port invalide « \(addr) »\n", stderr)
            return
        }
        let c = NWConnection(host: NWEndpoint.Host(host), port: port, using: .udp)
        c.stateUpdateHandler = { [weak self] st in
            Task { @MainActor in
                guard let self, let game = self.gameRef else { return }
                if case .ready = st {
                    self.conn = c
                    self.isHost = false
                    pg_net_set_role(game, Int32(PG_NET_CLIENT))
                    pg_net_set_peer(game, 1)
                    self.lastRx = CACurrentMediaTime()
                    self.receive(c)
                    self.sendHello(c)
                }
                if case .failed = st { self.disconnect(game, reason: "Connexion perdue") }
            }
        }
        c.start(queue: .main)
        conn = c
    }

    private func accept(_ c: NWConnection, game: UnsafeMutablePointer<PgGame>) {
        if conn != nil { c.cancel(); return }
        conn = c
        c.stateUpdateHandler = { [weak self] st in
            Task { @MainActor in
                guard let self, let game = self.gameRef else { return }
                if case .ready = st {
                    pg_net_set_peer(game, 1)
                    self.lastRx = CACurrentMediaTime()
                    self.receive(c)
                }
                if case .failed = st { self.disconnect(game, reason: "Adversaire déconnecté") }
            }
        }
        c.start(queue: .main)
    }

    private func sendHello(_ c: NWConnection) {
        var buf = [UInt8](repeating: 0, count: 32)
        let n = buf.withUnsafeMutableBytes { pg_net_pack_hello($0.bindMemory(to: UInt8.self).baseAddress, 32, 1) }
        if n > 0 { send(c, buf, Int(n)) }
    }

    private func sendInput(_ game: UnsafeMutablePointer<PgGame>, keys: UInt32) {
        guard let c = conn else { return }
        var inp = PgNetInput()
        pg_net_local_input(game, keys, &inp)
        inp.seq = seq; seq &+= 1
        var buf = [UInt8](repeating: 0, count: 64)
        let n = withUnsafePointer(to: &inp) { p in
            buf.withUnsafeMutableBytes { pg_net_pack_input($0.bindMemory(to: UInt8.self).baseAddress, 64, p) }
        }
        if n > 0 { send(c, buf, Int(n)) }
    }

    private func sendSnap(_ game: UnsafeMutablePointer<PgGame>) {
        guard let c = conn else { return }
        var snap = PgNetSnap()
        pg_net_capture_snap(game, &snap)
        var buf = [UInt8](repeating: 0, count: 512)
        let n = withUnsafePointer(to: &snap) { p in
            buf.withUnsafeMutableBytes { pg_net_pack_snap($0.bindMemory(to: UInt8.self).baseAddress, 512, p) }
        }
        if n > 0 { send(c, buf, Int(n)) }
    }

    private func receive(_ c: NWConnection) {
        c.receiveMessage { [weak self] data, _, _, err in
            Task { @MainActor in
                guard let self else { return }
                if let data, let game = self.gameRef {
                    self.lastRx = CACurrentMediaTime()
                    self.handlePacket(data, game: game, conn: c)
                }
                if err == nil { self.receive(c) }
            }
        }
    }

    private func handlePacket(_ data: Data, game: UnsafeMutablePointer<PgGame>, conn c: NWConnection) {
        let n = Int32(data.count)
        data.withUnsafeBytes { raw in
            guard let p = raw.bindMemory(to: UInt8.self).baseAddress else { return }
            let typ = Int(pg_net_pkt_type(p, n))
            if typ == 4 { /* SNAP */
                var s = PgNetSnap()
                if pg_net_unpack_snap(p, n, &s) != 0 { pg_net_apply_snap(game, &s) }
            } else if typ == 3 { /* INPUT */
                var inp = PgNetInput()
                if pg_net_unpack_input(p, n, &inp) != 0 { pg_net_set_remote_input(game, &inp) }
            } else if typ == 5 { /* PING */
                var tms: UInt32 = 0, pong: Int32 = 0
                if pg_net_unpack_ping(p, n, &tms, &pong) != 0, pong == 0 {
                    var buf = [UInt8](repeating: 0, count: 16)
                    let k = buf.withUnsafeMutableBytes { pg_net_pack_ping($0.bindMemory(to: UInt8.self).baseAddress, 16, tms, 1) }
                    if k > 0 { self.send(c, buf, Int(k)) }
                }
            } else if typ == 6 {
                var tms: UInt32 = 0, pong: Int32 = 0
                if pg_net_unpack_ping(p, n, &tms, &pong) != 0 {
                    let now = NetPlay.clockMs(CACurrentMediaTime())
                    pg_net_set_ping(game, Int32(clamping: now &- tms))
                }
            } else if typ == 1, isHost { /* HELLO */
                var w = PgNetWelcome()
                w.ok = 1
                w.side = Int32(PG_SIDE_RIGHT)
                var buf = [UInt8](repeating: 0, count: 128)
                let k = withUnsafePointer(to: &w) { p in
                    buf.withUnsafeMutableBytes { pg_net_pack_welcome($0.bindMemory(to: UInt8.self).baseAddress, 128, p) }
                }
                if k > 0 { send(c, buf, Int(k)) }
                pg_net_set_peer(game, 1)
            } else if typ == 7 {
                disconnect(game, reason: "L'adversaire a quitté")
            }
        }
    }

    private func send(_ c: NWConnection, _ buf: [UInt8], _ n: Int) {
        c.send(content: Data(buf.prefix(n)), completion: .contentProcessed { _ in })
    }

    /// Horloge en millisecondes tronquée sur 32 bits (le paquet de ping n'en porte pas plus) : jamais de trap, soustraction modulaire côté appelant.
    nonisolated static func clockMs(_ t: Double) -> UInt32 {
        UInt32(truncatingIfNeeded: Int64(t * 1000))
    }

    /// Dernier motif de déconnexion (affiché par l'interface au besoin).
    private(set) var lastDisconnectReason: String?

    func disconnect(_ game: UnsafeMutablePointer<PgGame>, reason: String?) {
        lastDisconnectReason = reason
        if let reason { fputs("Netplay : \(reason)\n", stderr) }
        if let c = conn {
            var buf = [UInt8](repeating: 0, count: 16)
            let k = buf.withUnsafeMutableBytes { pg_net_pack_bye($0.bindMemory(to: UInt8.self).baseAddress, 16) }
            if k > 0 {
                /* Le BYE doit partir avant l'annulation : on ferme à la fin de l'envoi. */
                c.send(content: Data(buf.prefix(Int(k))), completion: .contentProcessed { _ in c.cancel() })
            } else {
                c.cancel()
            }
        }
        conn = nil
        listener?.cancel(); listener = nil
        stopBrowse()
        pg_net_set_role(game, Int32(PG_NET_OFF))
        pg_net_set_peer(game, 0)
        /* Retour au menu, plein écran inchangé. */
        pg_debug_set_phase(game, Int32(PG_PHASE_TITLE))
    }

    private func localIPv4() -> String? {
        var addr: String?
        var ifaddr: UnsafeMutablePointer<ifaddrs>?
        guard getifaddrs(&ifaddr) == 0, let first = ifaddr else { return nil }
        defer { freeifaddrs(ifaddr) }
        var p: UnsafeMutablePointer<ifaddrs>? = first
        while let q = p {
            if let sa = q.pointee.ifa_addr, sa.pointee.sa_family == UInt8(AF_INET) {
                let name = String(cString: q.pointee.ifa_name)
                if name != "lo0" {
                    var host = [CChar](repeating: 0, count: Int(NI_MAXHOST))
                    getnameinfo(sa, socklen_t(sa.pointee.sa_len),
                                &host, socklen_t(host.count), nil, 0, NI_NUMERICHOST)
                    let ip = host.withUnsafeBufferPointer { String(cString: $0.baseAddress!) }
                    if !ip.hasPrefix("127.") { addr = ip; break }
                }
            }
            p = q.pointee.ifa_next
        }
        return addr
    }
}
