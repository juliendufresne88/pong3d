import AppKit
import CPong3D
import Darwin
import Foundation
import Network
import QuartzCore

/// Annonce Bonjour séparée de l'écoute UDP : un échec Bonjour ne ferme pas le port.
private final class BonjourAd: NSObject, NetServiceDelegate {
    private let service: NetService
    init(port: Int32) {
        service = NetService(domain: "local.", type: "_pong3d._udp.", name: "Pong 3D", port: port)
        super.init()
        service.delegate = self
        service.schedule(in: .main, forMode: .common)
        service.publish()
    }
    func stop() {
        service.stop()
        service.delegate = nil
    }
    func netService(_ sender: NetService, didNotPublish errorDict: [String: NSNumber]) {
        let code = errorDict[NetService.errorCode]?.intValue ?? -1
        fputs("Netplay : Bonjour non publié (\(code)). Le code et l'IP restent valides.\n", stderr)
    }
}

/// Multijoueur UDP. Pas de serveur public : le code de salon EST l'IPv4 locale + le port.
/// Internet : redirection UDP, ou plus tard le relais du serveur de classement (non déployé).
///
/// macOS 15 bloque le LAN en silence si Info.plist n'a pas NSLocalNetworkUsageDescription
/// et NSBonjourServices. Lancer le .app (pas le binaire nu). Après chaque signature ad hoc,
/// réautoriser le pare-feu et « Réseau local » : le cdhash change.
@MainActor
final class NetPlay {
    static let defaultPort: UInt16 = 47474
    private var listener: NWListener?
    private var browser: NWBrowser?
    private var conn: NWConnection?
    /// Candidats UDP pas encore validés : un paquet hors protocole ne doit pas occuper `conn`.
    private var pending: [ObjectIdentifier: NWConnection] = [:]
    private var bonjour: BonjourAd?
    private var lanEndpoints: [NWEndpoint] = []
    private var isHost = false
    private var connected = false
    private var lastSend: Double = 0
    private var lastSnap: Double = 0
    private var lastPing: Double = 0
    private var helloDue: Double = 0
    private var helloTries = 0
    private var seq: UInt32 = 1
    private var lastRx: Double = 0
    private var sharePort: UInt16 = NetPlay.defaultPort
    private var gameRef: UnsafeMutablePointer<PgGame>?
    private var nibRemoteKeys: UInt32 = 0
    private(set) var lastDisconnectReason: String?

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
        if !connected, conn != nil, role != Int(PG_NET_HOST) {
            var v = PgView()
            pg_view(game, &v)
            if v.phase == PG_PHASE_TITLE && pg_menu_page(game) != Int32(PG_PAGE_NET) {
                disconnect(game, reason: "Connexion annulée.")
                return
            }
        }
        if role == Int(PG_NET_OFF) { return }
        if connected, lastRx > 0, now - lastRx > 8 {
            disconnect(game, reason: "Plus de nouvelles de l'adversaire.")
            return
        }
        if role == Int(PG_NET_CLIENT), !connected, let c = conn {
            if helloTries >= 16 {
                disconnect(game, reason: "Pas de réponse. Pare-feu UDP \(sharePort), code, ou Réseau local.")
                return
            }
            if now >= helloDue {
                sendHello(c)
                helloTries += 1
                helloDue = now + 0.5
            }
        }
        if now - lastPing > 1, let c = conn, connected {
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
        if role == Int(PG_NET_HOST), connected, Nibbles3D.shared.isActive, nibRemoteKeys != 0 {
            Nibbles3D.shared.applyRemoteKeys(nibRemoteKeys)
        }
        if role == Int(PG_NET_HOST), connected, now - lastSnap > 1.0 / 45.0 {
            sendSnap(game)
            lastSnap = now
        }
    }

    private func handleAction(_ act: Int, game: UnsafeMutablePointer<PgGame>) {
        switch act {
        case Int(PG_NET_ACT_HOST): startHost(game)
        case Int(PG_NET_ACT_LAN): startBrowse(game)
        case Int(PG_NET_ACT_CODE): joinFromText(game)
        case Int(PG_NET_ACT_CANCEL): disconnect(game, reason: "Hébergement annulé.")
        default:
            if act >= Int(PG_NET_ACT_JOIN), act < Int(PG_NET_ACT_JOIN) + 8 {
                let idx = act - Int(PG_NET_ACT_JOIN)
                if idx >= 0, idx < lanEndpoints.count {
                    let name = String(cString: pg_net_lan_addr(game, Int32(idx)))
                    let label = name.isEmpty ? "partie locale" : name
                    connect(to: lanEndpoints[idx], label: label, game: game)
                } else {
                    let addr = String(cString: pg_net_lan_addr(game, Int32(act - Int(PG_NET_ACT_JOIN))))
                    join(addr, game: game)
                }
            }
        }
    }

    /// Écoute UDP sur toutes les interfaces (pas de requiredLocalEndpoint → 0.0.0.0 et ::).
    private func startHost(_ game: UnsafeMutablePointer<PgGame>) {
        stopBrowse()
        tearDown(sendBye: false)
        isHost = true
        connected = false
        pg_net_set_role(game, Int32(PG_NET_HOST))
        pg_net_set_public(game, "")
        pg_net_set_status(game, "Ouverture du port UDP…")
        let params = NWParameters.udp
        params.allowLocalEndpointReuse = true
        params.includePeerToPeer = true
        var lastError = "port indisponible"
        for port in UInt16(47474)...UInt16(47480) {
            guard let nwPort = NWEndpoint.Port(rawValue: port) else { continue }
            do {
                let l = try NWListener(using: params, on: nwPort)
                wire(l, game: game, port: port)
                return
            } catch {
                lastError = NetPlay.describe(error)
            }
        }
        isHost = false
        pg_net_set_role(game, Int32(PG_NET_OFF))
        pg_net_set_status(game, "Échec : \(lastError)")
        fputs("Netplay : \(lastError)\n", stderr)
    }

    private func wire(_ l: NWListener, game: UnsafeMutablePointer<PgGame>, port: UInt16) {
        sharePort = port
        l.newConnectionHandler = { [weak self] c in
            Task { @MainActor in
                guard let self, let g = self.gameRef else { c.cancel(); return }
                self.accept(c, game: g)
            }
        }
        l.stateUpdateHandler = { [weak self] st in
            Task { @MainActor in
                guard let self, let g = self.gameRef else { return }
                self.onListen(st, game: g, planned: port)
            }
        }
        listener = l
        l.start(queue: .main)
        publishShare(game, port: port, waiting: true)
    }

    private func onListen(_ st: NWListener.State, game: UnsafeMutablePointer<PgGame>, planned: UInt16) {
        switch st {
        case .ready:
            let port = listener?.port?.rawValue ?? planned
            sharePort = port
            publishShare(game, port: port, waiting: false)
            bonjour?.stop()
            bonjour = BonjourAd(port: Int32(port))
            fetchPublicIP()
            fputs("Netplay : écoute UDP \(port) sur toutes les interfaces\n", stderr)
        case .waiting(let err):
            let why = NetPlay.describe(err)
            pg_net_set_status(game, "En attente : \(why). Acceptez Réseau local.")
            fputs("Netplay : écoute en attente \(why)\n", stderr)
        case .failed(let err):
            let why = NetPlay.describe(err)
            fputs("Netplay : écoute échouée \(why)\n", stderr)
            tearDown(sendBye: false)
            pg_net_set_role(game, Int32(PG_NET_OFF))
            pg_net_set_status(game, "Échec : \(why)")
        case .cancelled:
            break
        default:
            break
        }
    }

    private func publishShare(_ game: UnsafeMutablePointer<PgGame>, port: UInt16, waiting: Bool) {
        let lan = bestLanIPv4()
        let shareIP = lan?.ip ?? "127.0.0.1"
        var raw = [CChar](repeating: 0, count: 16)
        var code = ""
        let ok = raw.withUnsafeMutableBufferPointer { pg_net_room_encode(shareIP, Int32(port), $0.baseAddress, 16) }
        if ok != 0 { code = raw.withUnsafeBufferPointer { String(cString: $0.baseAddress!) } }
        pg_net_menu_set_host_info(game, shareIP, Int32(port), code)
        if let lan {
            pg_net_set_status(game, waiting
                ? "Ouverture UDP \(port) (\(lan.iface))…"
                : "En écoute UDP \(port) sur \(lan.iface), toutes interfaces.")
        } else {
            pg_net_set_status(game, "Écoute sur 127.0.0.1:\(port) seulement. Aucune IP Wi-Fi.")
        }
    }

    private func fetchPublicIP() {
        guard let url = URL(string: "https://api.ipify.org") else { return }
        var req = URLRequest(url: url, timeoutInterval: 3)
        req.cachePolicy = .reloadIgnoringLocalCacheData
        URLSession.shared.dataTask(with: req) { [weak self] data, _, _ in
            let s = data.flatMap { String(data: $0, encoding: .utf8) }?
                .trimmingCharacters(in: .whitespacesAndNewlines) ?? ""
            let ok = !s.isEmpty && s.count < 40 && s.allSatisfy { $0 == "." || $0.isNumber }
            guard ok else { return }
            Task { @MainActor in
                guard let self, let g = self.gameRef, Int(pg_net_role(g)) == Int(PG_NET_HOST) else { return }
                pg_net_set_public(g, s)
            }
        }.resume()
    }

    private func startBrowse(_ game: UnsafeMutablePointer<PgGame>) {
        stopBrowse()
        lanEndpoints.removeAll()
        pg_net_menu_clear_lan(game)
        pg_net_set_status(game, "Recherche des parties sur le réseau local…")
        let params = NWParameters.udp
        params.includePeerToPeer = true
        let b = NWBrowser(for: .bonjour(type: "_pong3d._udp", domain: nil), using: params)
        b.browseResultsChangedHandler = { [weak self] results, _ in
            Task { @MainActor in
                guard let self, let game = self.gameRef else { return }
                self.applyBrowse(results, game: game)
            }
        }
        b.stateUpdateHandler = { [weak self] st in
            Task { @MainActor in
                guard let self, let game = self.gameRef else { return }
                if case .failed(let err) = st {
                    pg_net_set_status(game, "Recherche impossible : \(NetPlay.describe(err))")
                } else if case .waiting(let err) = st {
                    pg_net_set_status(game, "Recherche en attente : \(NetPlay.describe(err))")
                }
            }
        }
        b.start(queue: .main)
        browser = b
    }

    private func applyBrowse(_ results: Set<NWBrowser.Result>, game: UnsafeMutablePointer<PgGame>) {
        pg_net_menu_clear_lan(game)
        lanEndpoints.removeAll()
        let rows = results.compactMap { r -> (String, NWEndpoint)? in
            if case .service(let name, _, _, _) = r.endpoint { return (name, r.endpoint) }
            return nil
        }.sorted { $0.0 < $1.0 }
        var i: Int32 = 0
        for (name, endpoint) in rows {
            lanEndpoints.append(endpoint)
            pg_net_menu_set_lan(game, i, name, name)
            i += 1
            if i >= 8 { break }
        }
        if rows.isEmpty {
            pg_net_set_status(game, "Aucune partie annoncée. Utilisez le code ou l'IP.")
        } else {
            pg_net_set_status(game, "\(rows.count) partie(s) sur le réseau local.")
        }
    }

    private func stopBrowse() {
        browser?.cancel()
        browser = nil
    }

    private func joinFromText(_ game: UnsafeMutablePointer<PgGame>) {
        var text = String(cString: pg_net_join_text(game))
            .trimmingCharacters(in: .whitespacesAndNewlines)
        if text.isEmpty, let pb = NSPasteboard.general.string(forType: .string) {
            text = pb.trimmingCharacters(in: .whitespacesAndNewlines)
            if !text.isEmpty { pg_net_set_join_text(game, text) }
        }
        var ip = [CChar](repeating: 0, count: 48)
        var err = [CChar](repeating: 0, count: 160)
        var port: Int32 = 0
        let ok = ip.withUnsafeMutableBufferPointer { ib in
            err.withUnsafeMutableBufferPointer { eb in
                pg_net_join_target(text, ib.baseAddress, 48, &port, eb.baseAddress, 160)
            }
        }
        if ok == 0 {
            let msg = err.withUnsafeBufferPointer { String(cString: $0.baseAddress!) }
            pg_net_set_status(game, msg.isEmpty ? "Code ou adresse illisible." : msg)
            fputs("Netplay : \(msg)\n", stderr)
            return
        }
        let host = ip.withUnsafeBufferPointer { String(cString: $0.baseAddress!) }
        pg_net_set_status(game, "Connexion à \(host):\(port)…")
        join("\(host):\(port)", game: game)
    }

    private func join(_ addr: String, game: UnsafeMutablePointer<PgGame>) {
        let parts = addr.split(separator: ":")
        let host = parts.first.map(String.init) ?? addr
        let rawPort = UInt16(parts.dropFirst().first.map(String.init) ?? "") ?? NetPlay.defaultPort
        guard !host.isEmpty, rawPort > 0, let port = NWEndpoint.Port(rawValue: rawPort) else {
            pg_net_set_status(game, "Adresse ou port invalide.")
            fputs("Netplay : adresse ou port invalide « \(addr) »\n", stderr)
            return
        }
        sharePort = rawPort
        let c = NWConnection(host: NWEndpoint.Host(host), port: port, using: .udp)
        armClient(c, game: game, label: "\(host):\(rawPort)")
    }

    private func connect(to endpoint: NWEndpoint, label: String, game: UnsafeMutablePointer<PgGame>) {
        pg_net_set_status(game, "Connexion à \(label)…")
        let c = NWConnection(to: endpoint, using: .udp)
        armClient(c, game: game, label: label)
    }

    private func armClient(_ c: NWConnection, game: UnsafeMutablePointer<PgGame>, label: String) {
        tearDown(sendBye: false)
        isHost = false
        connected = false
        helloTries = 0
        helloDue = 0
        conn = c
        c.stateUpdateHandler = { [weak self] st in
            Task { @MainActor in
                guard let self, let game = self.gameRef else { return }
                if case .ready = st {
                    /* UDP « prêt » ne veut pas dire que l'hôte a répondu. */
                    self.conn = c
                    pg_net_set_role(game, Int32(PG_NET_CLIENT))
                    pg_net_set_peer(game, 0)
                    pg_net_set_status(game, "Connexion à \(label)…")
                    self.receive(c)
                    self.sendHello(c)
                    self.helloTries = 1
                    self.helloDue = CACurrentMediaTime() + 0.5
                } else if case .waiting(let err) = st {
                    pg_net_set_status(game, "Connexion en attente : \(NetPlay.describe(err))")
                } else if case .failed(let err) = st {
                    self.disconnect(game, reason: "Connexion impossible : \(NetPlay.describe(err))")
                }
            }
        }
        c.start(queue: .main)
    }

    private func accept(_ c: NWConnection, game: UnsafeMutablePointer<PgGame>) {
        _ = game
        if conn != nil { c.cancel(); return }
        pending[ObjectIdentifier(c)] = c
        c.stateUpdateHandler = { [weak self] st in
            Task { @MainActor in
                guard let self else { return }
                if case .ready = st {
                    /* On n'attache `conn` qu'après un paquet du protocole. */
                    self.receive(c)
                } else if case .failed(let err) = st {
                    if self.conn === c, let game = self.gameRef {
                        self.disconnect(game, reason: "Adversaire déconnecté : \(NetPlay.describe(err))")
                    } else {
                        self.dropPending(c)
                    }
                } else if case .cancelled = st {
                    self.pending.removeValue(forKey: ObjectIdentifier(c))
                }
            }
        }
        c.start(queue: .main)
    }

    /// Un candidat invalide est fermé ; l'hôte continue d'écouter.
    private func dropPending(_ c: NWConnection) {
        let id = ObjectIdentifier(c)
        guard pending.removeValue(forKey: id) != nil else { return }
        c.cancel()
    }

    /// Premier paquet valide : ce pair devient l'adversaire, les autres candidats sont fermés.
    private func promote(_ c: NWConnection) {
        pending.removeValue(forKey: ObjectIdentifier(c))
        conn = c
        let others = pending
        pending.removeAll()
        for (_, other) in others { other.cancel() }
        lastRx = CACurrentMediaTime()
    }

    private func cancelPending() {
        let all = pending
        pending.removeAll()
        for (_, c) in all { c.cancel() }
    }

    private func markConnected(_ game: UnsafeMutablePointer<PgGame>, _ msg: String) {
        if !connected {
            connected = true
            pg_net_set_peer(game, 1)
            pg_net_set_status(game, msg)
        }
        lastRx = CACurrentMediaTime()
    }

    private func sendHello(_ c: NWConnection) {
        var buf = [UInt8](repeating: 0, count: 32)
        let n = buf.withUnsafeMutableBytes { pg_net_pack_hello($0.bindMemory(to: UInt8.self).baseAddress, 32, pg_net_feat_local()) }
        if n > 0 { send(c, buf, Int(n)) }
    }

    private func sendInput(_ game: UnsafeMutablePointer<PgGame>, keys: UInt32) {
        guard let c = conn else { return }
        var inp = PgNetInput()
        if Nibbles3D.shared.isActive {
            inp.keys = keys
            Nibbles3D.shared.consumeActionPulse()
        } else {
            pg_net_local_input(game, keys, &inp)
        }
        inp.seq = seq; seq &+= 1
        var buf = [UInt8](repeating: 0, count: 64)
        let n = withUnsafePointer(to: &inp) { p in
            buf.withUnsafeMutableBytes { pg_net_pack_input($0.bindMemory(to: UInt8.self).baseAddress, 64, p) }
        }
        if n > 0 { send(c, buf, Int(n)) }
    }

    private func sendSnap(_ game: UnsafeMutablePointer<PgGame>) {
        guard let c = conn else { return }
        var buf = [UInt8](repeating: 0, count: 512)
        if Nibbles3D.shared.isActive {
            var nib = Nibbles3D.shared.state
            let n = withUnsafePointer(to: &nib) { p in
                buf.withUnsafeMutableBytes { pg_nibbles_pack_snap($0.bindMemory(to: UInt8.self).baseAddress, 512, p) }
            }
            if n > 0 { send(c, buf, Int(n)) }
            var sent = Int(nib.len)
            if sent < 0 { sent = 0 }
            let first = Int(pg_nibbles_payload_max_len())
            if sent > first { sent = first }
            let maxLen = Int(PG_NIBBLES_MAX_LEN)
            while sent < Int(nib.len) && sent < maxLen {
                var chunk = Int(nib.len) - sent
                let cap = Int(pg_nibbles_ext_max_count())
                if chunk > cap { chunk = cap }
                let k = withUnsafePointer(to: &nib) { p in
                    buf.withUnsafeMutableBytes {
                        pg_nibbles_pack_ext($0.bindMemory(to: UInt8.self).baseAddress, 512, p, Int32(sent), Int32(chunk))
                    }
                }
                if k <= 0 { break }
                send(c, buf, Int(k))
                sent += chunk
            }
            return
        }
        var snap = PgNetSnap()
        pg_net_capture_snap(game, &snap)
        let n = withUnsafePointer(to: &snap) { p in
            buf.withUnsafeMutableBytes { pg_net_pack_snap($0.bindMemory(to: UInt8.self).baseAddress, 512, p) }
        }
        if n > 0 { send(c, buf, Int(n)) }
    }

    private func receive(_ c: NWConnection) {
        c.receiveMessage { [weak self] data, _, _, err in
            Task { @MainActor in
                guard let self else { return }
                if let err {
                    if self.conn === c, let game = self.gameRef {
                        self.disconnect(game, reason: "Réception UDP interrompue : \(NetPlay.describe(err))")
                    } else {
                        self.dropPending(c)
                    }
                    return
                }
                if let data, let game = self.gameRef {
                    self.handlePacket(data, game: game, conn: c)
                } else if self.conn !== c {
                    self.dropPending(c)
                    return
                }
                if self.conn === c || self.pending[ObjectIdentifier(c)] != nil {
                    self.receive(c)
                }
            }
        }
    }

    private func handlePacket(_ data: Data, game: UnsafeMutablePointer<PgGame>, conn c: NWConnection) {
        let n = Int32(data.count)
        data.withUnsafeBytes { raw in
            guard let p = raw.bindMemory(to: UInt8.self).baseAddress else {
                if self.conn !== c { self.dropPending(c) }
                return
            }
            let problem = Int(pg_net_header_problem(p, n))
            if problem == 3 {
                disconnect(game, reason: "Version de protocole différente. Mettez les deux jeux à jour.")
                return
            }
            if problem != 0 {
                if self.conn !== c { dropPending(c) }
                return
            }
            if isHost, conn == nil {
                promote(c)
            } else if conn !== c {
                dropPending(c)
                return
            }
            let typ = Int(pg_net_pkt_type(p, n))
            if typ == 4 {
                if pg_nibbles_is_snap(p, n) != 0 {
                    /* Charge NIB1 : ne pas l'interpréter comme un SNAP Pong. */
                    if !isHost, Nibbles3D.shared.applySnap(p, n) {
                        markConnected(game, "Nibbles 3D LAN : plateau synchronisé.")
                    }
                } else if pg_nibbles_is_ext(p, n) != 0 {
                    /* NIB2 : suite du serpent. Avant NIB1, applyExt ne touche pas le plateau. */
                    if !isHost, Nibbles3D.shared.applyExt(p, n) {
                        markConnected(game, "Nibbles 3D LAN : plateau synchronisé.")
                    }
                } else {
                    var s = PgNetSnap()
                    if pg_net_unpack_snap(p, n, &s) != 0 {
                        if !isHost { Nibbles3D.shared.leaveRemote() }
                        pg_net_apply_snap(game, &s)
                        markConnected(game, "Connecté. L'hôte lance la partie (Retour, puis Jouer).")
                    }
                }
            } else if typ == 3 {
                var inp = PgNetInput()
                if pg_net_unpack_input(p, n, &inp) != 0 {
                    if isHost, Nibbles3D.shared.isActive {
                        nibRemoteKeys = inp.keys
                        Nibbles3D.shared.applyRemoteKeys(inp.keys)
                    } else {
                        pg_net_set_remote_input(game, &inp)
                    }
                    markConnected(game, "Adversaire connecté. Retour, puis Jouer.")
                }
            } else if typ == 5 {
                var tms: UInt32 = 0, pong: Int32 = 0
                if pg_net_unpack_ping(p, n, &tms, &pong) != 0, pong == 0 {
                    var buf = [UInt8](repeating: 0, count: 16)
                    let k = buf.withUnsafeMutableBytes { pg_net_pack_ping($0.bindMemory(to: UInt8.self).baseAddress, 16, tms, 1) }
                    if k > 0 { self.send(c, buf, Int(k)) }
                    markConnected(game, isHost ? "Adversaire connecté. Retour, puis Jouer." : "Connecté.")
                }
            } else if typ == 6 {
                var tms: UInt32 = 0, pong: Int32 = 0
                if pg_net_unpack_ping(p, n, &tms, &pong) != 0 {
                    let now = NetPlay.clockMs(CACurrentMediaTime())
                    pg_net_set_ping(game, Int32(clamping: now &- tms))
                    lastRx = CACurrentMediaTime()
                }
            } else if typ == 1, isHost {
                var feat: UInt32 = 0
                _ = pg_net_unpack_hello(p, n, &feat)
                pg_net_set_peer_feat(game, feat)
                var w = PgNetWelcome()
                w.ok = 1
                w.side = Int32(PG_SIDE_RIGHT)
                w.arena = -1
                if (feat & UInt32(PG_NET_FEAT_ARENA)) != 0 {
                    w.arena = Int32(pg_arena_current(game))
                }
                var buf = [UInt8](repeating: 0, count: 160)
                let k = withUnsafePointer(to: &w) { p in
                    buf.withUnsafeMutableBytes { pg_net_pack_welcome($0.bindMemory(to: UInt8.self).baseAddress, 160, p) }
                }
                if k > 0 { send(c, buf, Int(k)) }
                markConnected(game, "Adversaire connecté. Retour, puis Jouer.")
            } else if typ == 2, !isHost {
                var w = PgNetWelcome()
                if pg_net_unpack_welcome(p, n, &w) != 0, w.ok != 0 {
                    pg_net_apply_welcome(game, &w)
                    markConnected(game, "Connecté. L'hôte lance la partie (Retour, puis Jouer).")
                } else {
                    pg_net_set_status(game, "L'hôte a refusé la connexion.")
                }
            } else if typ == 7 {
                disconnect(game, reason: "L'adversaire a quitté.")
            }
        }
    }

    private func send(_ c: NWConnection, _ buf: [UInt8], _ n: Int) {
        guard n > 0 else { return }
        c.send(content: Data(buf.prefix(n)), completion: .contentProcessed { _ in })
    }

    nonisolated static func clockMs(_ t: Double) -> UInt32 {
        UInt32(truncatingIfNeeded: Int64(t * 1000))
    }

    private static func describe(_ error: NWError) -> String {
        switch error {
        case .posix(let c) where c == .EADDRINUSE:
            return "port déjà utilisé"
        case .posix(let c) where c == .EACCES || c == .EPERM:
            return "accès refusé (pare-feu)"
        case .dns(let code) where code < 0:
            return "réseau local refusé (\(code))"
        default:
            let s = "\(error)"
            return s.count > 72 ? String(s.prefix(72)) : s
        }
    }

    private static func describe(_ error: Error) -> String {
        if let nw = error as? NWError { return describe(nw) }
        let s = error.localizedDescription
        return s.count > 72 ? String(s.prefix(72)) : s
    }

    func disconnect(_ game: UnsafeMutablePointer<PgGame>, reason: String?) {
        lastDisconnectReason = reason
        if let reason { fputs("Netplay : \(reason)\n", stderr) }
        tearDown(sendBye: true)
        stopBrowse()
        pg_net_set_role(game, Int32(PG_NET_OFF))
        pg_net_set_peer(game, 0)
        Nibbles3D.shared.leaveRemote()
        if let reason, !reason.isEmpty { pg_net_set_status(game, reason) }
        if pg_phase_of(game) != Int32(PG_PHASE_TITLE) {
            pg_debug_set_phase(game, Int32(PG_PHASE_TITLE))
        }
    }

    private func pg_phase_of(_ game: UnsafeMutablePointer<PgGame>) -> Int32 {
        var v = PgView()
        pg_view(game, &v)
        return v.phase
    }

    private func tearDown(sendBye: Bool) {
        if let c = conn {
            if sendBye {
                var buf = [UInt8](repeating: 0, count: 16)
                let k = buf.withUnsafeMutableBytes { pg_net_pack_bye($0.bindMemory(to: UInt8.self).baseAddress, 16) }
                if k > 0 {
                    c.send(content: Data(buf.prefix(Int(k))), completion: .contentProcessed { _ in c.cancel() })
                } else {
                    c.cancel()
                }
            } else {
                c.cancel()
            }
        }
        conn = nil
        cancelPending()
        listener?.cancel()
        listener = nil
        bonjour?.stop()
        bonjour = nil
        connected = false
        isHost = false
        helloTries = 0
        nibRemoteKeys = 0
    }

    private struct LanIP { var ip: String; var iface: String }

    /// en0 (Wi-Fi) de préférence. Jamais 127.0.0.0/8 ni 169.254.0.0/16.
    private func bestLanIPv4() -> LanIP? {
        var ifaddr: UnsafeMutablePointer<ifaddrs>?
        guard getifaddrs(&ifaddr) == 0, let first = ifaddr else { return nil }
        defer { freeifaddrs(ifaddr) }
        var best: (score: Int, ip: String, iface: String)?
        var p: UnsafeMutablePointer<ifaddrs>? = first
        while let q = p {
            if let sa = q.pointee.ifa_addr, sa.pointee.sa_family == UInt8(AF_INET) {
                let name = String(cString: q.pointee.ifa_name)
                let skip = name == "lo0" || name.hasPrefix("awdl") || name.hasPrefix("llw")
                    || name.hasPrefix("utun") || name.hasPrefix("bridge") || name.hasPrefix("gif")
                    || name.hasPrefix("stf")
                if !skip {
                    var host = [CChar](repeating: 0, count: Int(NI_MAXHOST))
                    if getnameinfo(sa, socklen_t(sa.pointee.sa_len), &host, socklen_t(host.count), nil, 0, NI_NUMERICHOST) == 0 {
                        let ip = host.withUnsafeBufferPointer { String(cString: $0.baseAddress!) }
                        if !ip.hasPrefix("127.") && !ip.hasPrefix("169.254.") {
                            var score = 10
                            if name == "en0" { score = 100 }
                            else if name == "en1" { score = 90 }
                            else if name.hasPrefix("en") { score = 80 }
                            if best == nil || score > best!.score { best = (score, ip, name) }
                        }
                    }
                }
            }
            p = q.pointee.ifa_next
        }
        if let b = best { return LanIP(ip: b.ip, iface: b.iface) }
        return nil
    }
}
