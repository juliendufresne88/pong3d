import CPong3D
import Foundation

/// Confort de jeu Mac pour Nibbles 3D : pause, relance, record local,
/// tampon de virages et fronts de manette. Aucune règle du cœur C n'est réécrite.
@MainActor
final class NibblesComfort {
    static let highScoreKey = "pong3d.nibbles.highscore"
    static let turnQueueLimit = 2

    private(set) var paused = false
    private(set) var highScore = 0
    private(set) var turnQueue: [Int32] = []
    private var padPrev: UInt32 = 0
    private var lastHeadX: Int16 = 0
    private var lastHeadY: Int16 = 0
    private var lastLen: Int = 0
    private var lastPhase: Int32 = Int32(PG_NIB_OFF.rawValue)

    init() {
        highScore = max(0, UserDefaults.standard.integer(forKey: Self.highScoreKey))
    }

    func resetRun() {
        paused = false
        turnQueue.removeAll(keepingCapacity: true)
        padPrev = 0
        lastHeadX = 0
        lastHeadY = 0
        lastLen = 0
        lastPhase = Int32(PG_NIB_OFF.rawValue)
    }

    func togglePause(phase: Int32) {
        guard phase == Int32(PG_NIB_PLAY.rawValue)
                || phase == Int32(PG_NIB_INTRO.rawValue)
                || phase == Int32(PG_NIB_LEVEL_CLEAR.rawValue)
                || phase == Int32(PG_NIB_DEAD.rawValue) else { return }
        paused.toggle()
        if paused { turnQueue.removeAll(keepingCapacity: true) }
    }

    func resume() {
        paused = false
    }

    /// Enfile un virage. Le demi-tour par rapport au dernier cap prévu est ignoré.
    func enqueueTurn(_ dir: Int32, currentDir: Int32) {
        guard dir >= 0, dir <= 3 else { return }
        let basis = turnQueue.last ?? currentDir
        if (basis + 2) % 4 == dir { return }
        if basis == dir { return }
        if turnQueue.count >= Self.turnQueueLimit {
            turnQueue[Self.turnQueueLimit - 1] = dir
            return
        }
        turnQueue.append(dir)
    }

    /// Pousse le prochain virage vers le cœur, puis le retire dès que la tête a avancé.
    func applyTurns(to state: inout PgNibbles) {
        if let next = turnQueue.first {
            pg_nibbles_set_dir(&state, next)
        }
        let hx = state.sx.0
        let hy = state.sy.0
        let stepped = state.phase == Int32(PG_NIB_PLAY.rawValue)
            && lastPhase == Int32(PG_NIB_PLAY.rawValue)
            && (hx != lastHeadX || hy != lastHeadY || Int(state.len) != lastLen)
        if stepped, !turnQueue.isEmpty {
            turnQueue.removeFirst()
        }
        lastHeadX = hx
        lastHeadY = hy
        lastLen = Int(state.len)
        lastPhase = state.phase
        if state.phase == Int32(PG_NIB_DEAD.rawValue)
            || state.phase == Int32(PG_NIB_LEVEL_CLEAR.rawValue)
            || state.phase == Int32(PG_NIB_GAME_OVER.rawValue)
            || state.phase == Int32(PG_NIB_OFF.rawValue) {
            turnQueue.removeAll(keepingCapacity: true)
        }
    }

    func noteScore(_ score: Int) {
        guard score > highScore else { return }
        highScore = score
        UserDefaults.standard.set(highScore, forKey: Self.highScoreKey)
    }

    /// Fronts DualSense / manette étendue, à partir du masque déjà lu par `pollPads()`.
    func consumePad(_ mask: UInt32, state: inout PgNibbles, onQuit: () -> Void, onRestart: () -> Void) {
        let rising = mask & ~padPrev
        padPrev = mask
        guard state.phase != Int32(PG_NIB_OFF.rawValue) else { return }

        if rising & UInt32(PG_KEY_BACK) != 0 {
            onQuit()
            return
        }
        if rising & UInt32(PG_KEY_PAUSE) != 0 {
            togglePause(phase: state.phase)
            return
        }
        if paused {
            if rising & UInt32(PG_KEY_OK) != 0 { resume() }
            return
        }
        if rising & UInt32(PG_KEY_OK) != 0 {
            if state.phase == Int32(PG_NIB_GAME_OVER.rawValue) {
                onRestart()
            } else {
                pg_nibbles_action(&state)
            }
        }
        let dir = state.dir
        if rising & (UInt32(PG_KEY_P1_UP) | UInt32(PG_KEY_P2_UP)) != 0 {
            enqueueTurn(Int32(PG_NIB_DIR_UP.rawValue), currentDir: dir)
        }
        if rising & (UInt32(PG_KEY_P1_DOWN) | UInt32(PG_KEY_P2_DOWN)) != 0 {
            enqueueTurn(Int32(PG_NIB_DIR_DOWN.rawValue), currentDir: dir)
        }
        if rising & (UInt32(PG_KEY_P1_LEFT) | UInt32(PG_KEY_P2_LEFT)) != 0 {
            enqueueTurn(Int32(PG_NIB_DIR_LEFT.rawValue), currentDir: dir)
        }
        if rising & (UInt32(PG_KEY_P1_RIGHT) | UInt32(PG_KEY_P2_RIGHT)) != 0 {
            enqueueTurn(Int32(PG_NIB_DIR_RIGHT.rawValue), currentDir: dir)
        }
    }
}
