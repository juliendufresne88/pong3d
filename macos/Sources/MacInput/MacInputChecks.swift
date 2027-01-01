import Foundation

/// Jeu de contrôles pur (sans AppKit). `run` renvoie le nombre d'échecs.
public enum MacInputChecks {
    public static func run() -> Int {
        var failed = 0
        func say(_ s: String) { FileHandle.standardError.write(Data(s.utf8)) }
        func check(_ ok: Bool, _ msg: String) {
            if !ok {
                failed += 1
                say("FAIL \(msg)\n")
            }
        }
        func near(_ a: Float, _ b: Float, _ e: Float = 0.0008) -> Bool { abs(a - b) <= e }

        let edge = StickProfile.dualSenseEdge
        let generic = StickProfile.generic

        check(StickProfile.resolve(vendorName: "DualSense Edge Wireless Controller").name == "DualSense Edge", "profil Edge")
        check(StickProfile.resolve(vendorName: "Wireless Controller", productCategory: "DualSense Edge").name == "DualSense Edge", "profil Edge catégorie")
        check(StickProfile.resolve(vendorName: "DualSense Wireless Controller").name == "DualSense", "profil DualSense")
        check(StickProfile.resolve(vendorName: "Xbox Controller").name == "Manette", "profil générique")

        let inside = RadialStick(x: 0.04, y: 0.04).calibrated(edge)
        check(inside == .zero, "Edge 0,04 diagonal dans la zone morte")
        let axialMiss = RadialStick(x: 0.15, y: 0.15).calibrated(edge)
        check(axialMiss.magnitude > 0.1, "Edge 0,15 diagonal sort de la zone (l'axiale 0,2 l'aurait ignoré)")
        check(RadialStick(x: 0.10, y: 0.10).calibrated(generic) == .zero, "générique 0,10 diagonal encore mort")
        let genericDiag = RadialStick(x: 0.15, y: 0.15).calibrated(generic)
        check(genericDiag.magnitude > 0.05, "générique 0,15 diagonal vivant")

        let full = RadialStick(x: 0.97, y: 0).calibrated(edge)
        check(near(full.x, 1) && near(full.y, 0), "Edge à fond vaut 1")
        let over = RadialStick(x: 1, y: 0).calibrated(edge)
        check(near(over.x, 1) && over.y == 0, "au-delà du plafond, toujours 1")
        let left = RadialStick(x: -1, y: 0).calibrated(edge)
        check(near(left.x, -1), "gauche à fond vaut -1")
        let partial = RadialStick(x: 0.20, y: 0).calibrated(edge)
        let linear = (Float(0.20) - edge.deadzone) / (edge.outer - edge.deadzone)
        check(near(partial.x, linear), "remise à l'échelle linéaire")
        check(RadialStick(x: .nan, y: 1).calibrated(edge) == .zero, "NaN")
        check(RadialStick(x: 0.5, y: 0).calibrated(edge).x > RadialStick(x: 0.2, y: 0).calibrated(edge).x, "monotone")

        func dev(_ name: String, _ x: Float, _ y: Float, _ buttons: PadButtons = [], index: Int? = nil, slot: Int) -> PadDeviceSample {
            PadDeviceSample(vendorName: name, productCategory: "", stick: RadialStick(x: x, y: y), buttons: buttons, playerIndex: index, slotHint: slot)
        }

        let horizontal = MacPad.actions(
            devices: [dev("DualSense Edge", 1, 0.05, slot: 0)],
            twoPlayers: true, inPlay: true, shouldersTurnPages: false
        )
        check(horizontal.directions == GameKey.p1Right, "presque horizontal : pas de verticale parasite")
        check(near(horizontal.p1Calibrated.x, 1, 0.02), "calibration horizontale proche de 1")

        let diagonal = MacPad.actions(
            devices: [dev("DualSense Edge", 0.15, 0.15, slot: 0)],
            twoPlayers: false, inPlay: true, shouldersTurnPages: false
        )
        check(diagonal.directions == GameKey.p1Right | GameKey.p1Up, "diagonale légère Edge = droite+haut")

        let p1 = dev("DualSense Edge", 1, 0, slot: 0)
        let p2 = dev("DualSense Edge", -1, 0, index: 2, slot: 1)
        let both = MacPad.actions(devices: [p2, p1], twoPlayers: true, inPlay: true, shouldersTurnPages: false)
        check(both.directions == GameKey.p1Right | GameKey.p2Left, "P1 droite et P2 gauche ne s'annulent pas")
        check(both.label == "DualSense Edge · DualSense Edge", "libellé deux Edge")

        let solo = MacPad.actions(devices: [p1, p2], twoPlayers: false, inPlay: true, shouldersTurnPages: false)
        check(solo.directions == GameKey.p1Right, "1 joueur : la 2e manette ne vole pas la raquette")

        let fight = MacPad.actions(devices: [p1, p2], twoPlayers: true, inPlay: false, shouldersTurnPages: false)
        check(fight.directions == 0, "menu : sticks opposés, pas de curseur")
        let agree = MacPad.actions(
            devices: [dev("DualSense", 1, 0, slot: 0), dev("DualSense", 1, 0, slot: 1)],
            twoPlayers: true, inPlay: false, shouldersTurnPages: false
        )
        check(agree.directions == GameKey.p1Right, "menu : sticks d'accord")
        check(agree.label == "DualSense · DualSense", "libellé DualSense")

        check(MacKeyboard.fixed[49] == GameKey.ok, "hors partie, Espace valide")
        do {
            var a = dev("A", 1, 0, slot: 0)
            var b = dev("B", -1, 0, [.a], slot: 1)
            b.smash = true
            var bits = MacPad.smashBits(devices: [b, a])
            check(MacPad.smashPlayers(bits: bits, localTwo: true) == 2, "Smash de la deuxième manette : J2")
            check(MacPad.smashPlayers(bits: bits, localTwo: false) == 1, "solo et LAN : joueur local")
            let play = MacPad.actions(devices: [a, b], twoPlayers: true, inPlay: true, shouldersTurnPages: false)
            check(play.directions == GameKey.p1Right | GameKey.p2Left, "deux manettes : mouvements séparés")
            let f = MacPad.separatedFaces(devices: [a, b], localTwo: true, inPlay: true)
            check(f.p2A && (f.face & PadButtons.a.rawValue) == 0, "A de la deuxième manette séparé")
            let menu = MacPad.separatedFaces(devices: [a, b], localTwo: true, inPlay: false)
            check(!menu.p2A && (menu.face & PadButtons.a.rawValue) != 0, "A de la deuxième manette valide les menus")
            a.smash = true
            bits = MacPad.smashBits(devices: [a, b])
            check(MacPad.smashPlayers(bits: bits, localTwo: true) == 3, "Smash simultané des deux manettes")
            b.smash = false
            bits = MacPad.smashBits(devices: [a, b])
            check(MacPad.smashPlayers(bits: bits, localTwo: true) == 1, "Smash de la première manette : J1")
            let single = MacPad.smashBits(devices: [a])
            check(MacPad.smashPlayers(bits: single, localTwo: true) == 1, "une seule manette : J1")
        }

        do {
            let left = dev("A", -1, 0, slot: 0)
            let right = dev("B", 0, 1, [.b], slot: 1)
            let idle = dev("A", 0, 0, slot: 0)
            let third = dev("C", 0, 0, [.right], slot: 2)
            check(MacPad.separatesPlayers(players: 2, networked: false), "local à deux : manettes séparées")
            check(!MacPad.separatesPlayers(players: 2, networked: true), "LAN : manettes non séparées")
            check(!MacPad.separatesPlayers(players: 1, networked: false), "solo : manettes non séparées")
            let lan = MacPad.actions(devices: [idle, right], twoPlayers: MacPad.separatesPlayers(players: 2, networked: true),
                                     inPlay: true, shouldersTurnPages: false, networked: true)
            check(lan.directions == GameKey.p1Up, "LAN : la deuxième manette commande le joueur local")
            let lan3 = MacPad.actions(devices: [idle, right, third], twoPlayers: false,
                                      inPlay: true, shouldersTurnPages: false, networked: true)
            check(lan3.directions == GameKey.p1Up | GameKey.p1Right, "LAN : toutes les manettes vers le joueur local")
            let opposite = MacPad.actions(devices: [left, dev("B", 1, 0, slot: 1)], twoPlayers: false,
                                          inPlay: true, shouldersTurnPages: false, networked: true)
            check(opposite.directions == 0, "LAN : directions opposées annulées")
            let local = MacPad.actions(devices: [left, right], twoPlayers: MacPad.separatesPlayers(players: 2, networked: false),
                                       inPlay: true, shouldersTurnPages: false)
            check(local.directions == GameKey.p1Left | GameKey.p2Up, "local : mouvements toujours séparés")
            let menu = MacPad.actions(devices: [idle, right], twoPlayers: false,
                                      inPlay: false, shouldersTurnPages: false, networked: true)
            check(menu.directions == GameKey.p1Up, "LAN : navigation dans les menus")
            for button in [PadButtons.b, PadButtons.menu] {
                let pause = MacPad.separatedFaces(devices: [idle, dev("B", 0, 0, button, slot: 1)], localTwo: true, inPlay: true)
                check(pause.face == button.rawValue && !pause.p2A, "deuxième manette : pause pour les deux joueurs")
            }
        }

        do {
            let up = dev("A", 0, 1, slot: 0)
            let down = dev("B", 0, -1, slot: 1)
            let local = MacPad.actions(devices: [up, down], twoPlayers: true, inPlay: true, shouldersTurnPages: false)
            check(local.directions == GameKey.p1Up | GameKey.p2Down, "Mac : stick positif vers le haut, négatif vers le bas")
            let solo = MacPad.actions(devices: [down], twoPlayers: false, inPlay: true, shouldersTurnPages: false)
            check(solo.directions == GameKey.p1Down, "Mac solo : stick négatif vers le bas")
        }

        let onlySecond = MacPad.actions(
            devices: [dev("DualSense Edge", -1, 0, index: 2, slot: 4)],
            twoPlayers: true, inPlay: true, shouldersTurnPages: false
        )
        check(onlySecond.directions == GameKey.p1Left, "une seule manette reste P1")

        let indexed = MacPad.actions(
            devices: [
                dev("A", -1, 0, index: 2, slot: 0),
                dev("B", 1, 0, index: 1, slot: 1),
            ],
            twoPlayers: true, inPlay: true, shouldersTurnPages: false
        )
        check(indexed.directions == GameKey.p1Right | GameKey.p2Left, "playerIndex explicite, pas l'ordre USB")

        let shoulders = MacPad.actions(
            devices: [dev("DualSense Edge", 0, 0, [.shoulderR], slot: 0)],
            twoPlayers: false, inPlay: false, shouldersTurnPages: true
        )
        check(shoulders.directions == GameKey.p1Right, "R1 tourne la page")
        let noShoulder = MacPad.actions(
            devices: [dev("DualSense Edge", 0, 0, [.shoulderR], slot: 0)],
            twoPlayers: true, inPlay: true, shouldersTurnPages: false
        )
        check(noShoulder.directions == 0, "R1 ne déplace pas la raquette")

        let faces = MacPad.actions(
            devices: [dev("DualSense Edge", 0, 0, [.a], slot: 0), dev("DualSense", 0, 0, [.b], slot: 1)],
            twoPlayers: true, inPlay: true, shouldersTurnPages: false
        )
        check(faces.face == 16 | 32, "A et B des deux manettes")
        check(!faces.neutral, "bouton = pas neutre")
        check(MacPad.deviceNeutral(dev("DualSense Edge", 0.05, 0, slot: 0)), "0,05 < zone Edge")
        check(!MacPad.deviceNeutral(dev("DualSense Edge", 0.09, 0, slot: 0)), "0,09 > zone Edge")

        check(MacPad.pickStick(left: RadialStick(x: 0.2, y: 0), right: RadialStick(x: 0, y: -0.8), profile: .dualSenseEdge).y == -0.8, "stick droit plus fort")
        check(MacPad.pickStick(left: RadialStick(x: 0.4, y: 0), right: RadialStick(x: -0.4, y: 0), profile: .dualSenseEdge).x == 0.4, "égalité : stick gauche")
        check(MacPad.pickStick(left: RadialStick(x: 0.2, y: 0), right: RadialStick(x: 0.05, y: 0.04), profile: .dualSenseEdge).x == 0.2, "bruit du stick droit ignoré")

        var guard_ = NeutralGuard()
        check(!guard_.blocks(neutral: false), "garde désarmée")
        guard_.arm()
        check(guard_.blocks(neutral: false) && guard_.armed, "stick tenu : on bloque")
        check(guard_.blocks(neutral: true) && !guard_.armed, "retour au neutre avalé")
        check(!guard_.blocks(neutral: false), "ensuite la manette repasse")

        check(!CursorPolicy.capture(appActive: false, windowKey: true, playing: true, fullscreenBusy: false), "C1 Cmd-Tab")
        check(!CursorPolicy.capture(appActive: true, windowKey: false, playing: true, fullscreenBusy: false), "C1 fenêtre plus clé")
        check(!CursorPolicy.capture(appActive: true, windowKey: true, playing: true, fullscreenBusy: true), "pas de capture pendant l'animation")
        check(CursorPolicy.capture(appActive: true, windowKey: true, playing: true, fullscreenBusy: false), "capture en jeu au premier plan")
        check(!CursorPolicy.capture(appActive: true, windowKey: true, playing: false, fullscreenBusy: false), "curseur visible dans les menus")

        let stale: Set<UInt16> = [123, 13]
        check(StuckKeys.onResign().isEmpty, "C2 plus aucune touche")
        check(StuckKeys.onResume(physicalDown: [13]) == [13], "C3 seule la touche encore enfoncée")
        check(StuckKeys.onResume(physicalDown: []).isEmpty, "C3 tout relâché pendant l'absence")
        check(!StuckKeys.onResume(physicalDown: [13]).contains(123), "C3 la flèche relâchée ne reste pas")
        check(StuckKeys.onResume(physicalDown: [13, 55, 57]) == [13], "C3 Command et Verr. Maj. ne restent pas")
        _ = stale

        let exit = FullscreenExit.windowDidExitFullScreen(optionOn: true, busy: true, userExit: false)
        check(!exit.optionOn && !exit.busy && !exit.userExit && !exit.reenter, "sortie plein écran sans ré-entrée")

        // MacBook Pro 16" : 3456×2234, backingScaleFactor 2, points 1728×1117.
        let pix = RetinaPointer.drawablePixel(
            viewX: 864, viewY: 558.5,
            boundsX: 0, boundsY: 0, boundsW: 1728, boundsH: 1117,
            drawableW: 3456, drawableH: 2234,
            backingScaleFactor: 2
        )
        check(pix.x == 1728 && pix.y == 1117, "centre Retina 3456×2234")
        let origin = RetinaPointer.drawablePixel(
            viewX: 0, viewY: 0,
            boundsX: 0, boundsY: 0, boundsW: 1728, boundsH: 1117,
            drawableW: 3456, drawableH: 2234,
            backingScaleFactor: 2
        )
        check(origin.x == 0 && origin.y == 2234, "bas gauche = pixel bas")
        let far = RetinaPointer.drawablePixel(
            viewX: 1728, viewY: 1117,
            boundsX: 0, boundsY: 0, boundsW: 1728, boundsH: 1117,
            drawableW: 3456, drawableH: 2234,
            backingScaleFactor: 2
        )
        check(far.x == 3456 && far.y == 0, "haut droit")
        // Décalage d'origine que convertToBacking ajouterait (1 px, 0,5 px). On ne le reprend pas.
        let local = RetinaPointer.drawablePixel(
            viewX: 100.25, viewY: 40.5,
            boundsX: 10, boundsY: 0, boundsW: 1728, boundsH: 1117,
            drawableW: 3456, drawableH: 2234,
            backingScaleFactor: 2
        )
        check(near(local.x, 180.5, 0.02), "x local sans biais d'origine")
        let biasedX: Float = Float((100.25 - 10) * 2 + 1)
        check(local.x != biasedX, "pas le décalage backing")
        let fallback = RetinaPointer.drawablePixel(
            viewX: 10, viewY: 20,
            boundsX: 0, boundsY: 0, boundsW: 1728, boundsH: 1117,
            drawableW: 0, drawableH: 0,
            backingScaleFactor: 2
        )
        check(fallback.x == 20 && fallback.y == Float((1117 - 20) * 2), "repli backingScaleFactor")

        let row = (x: Float(1000), y: Float(400), w: Float(200), h: Float(50))
        let hit = RetinaPointer.drawablePixel(
            viewX: 1100 / 2, viewY: 1117 - (425 / 2),
            boundsX: 0, boundsY: 0, boundsW: 1728, boundsH: 1117,
            drawableW: 3456, drawableH: 2234,
            backingScaleFactor: 2
        )
        check(hit.x >= row.x && hit.x <= row.x + row.w && hit.y >= row.y && hit.y <= row.y + row.h, "clic Retina dans le bouton")
        let unscaled = SIMD2StandIn(x: Float(1100 / 2), y: Float(1117 - 425 / 2))
        check(!(unscaled.x >= row.x && unscaled.y >= row.y), "sans l'échelle le clic manque le bouton")

        if failed == 0 { say("MacInputChecks OK\n") }
        return failed
    }
}

private struct SIMD2StandIn { var x: Float; var y: Float }
