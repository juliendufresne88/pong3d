// Krackhead Productions.
// PR 66 de juliendufresne88/pong3d, tête 19d5409. Hard as Fuck seulement.
//
// Ce que 19d5409 fait encore :
// fouleRebuildCeiling construit KrackheadCrowdCeiling.seats(), soit 12 288 places.
// Chaque place reçoit KrackheadCrowdFaces.make, et KrackheadFaceBank tient 12 288 visages.
// Renderer lie KrackheadFaceBank quand le palier est Hard as Fuck.
// Une place sur cinq porte le drapeau de sa nation (hardFlagBands).
// L'écharpe prend hardScarfColor de la nation. Les 16 codes ont chacun leur couleur.
// look.hat == 0 laisse la tête nue ; sinon emitHardNationHat dessine le chapeau du code.
//
// Où le tirage retombe :
// Les drapeaux (hampe + 3 bandes) et les chapeaux de nation ajoutent des pièces.
// Sur les salles dont l'hôte est RUS, le compte dépasse le budget 131 072 − 256.
// La boucle d'image s'arrête dès que used >= crowdCap, avant la dernière place.
// Exemple relevé : salle 2, graine 99, 134 444 pièces de foule, 11 951 places entières.
// Les 12 288 visages restent dans le tampon ; les têtes non émises ne sont pas dessinées.
//
// Coller les trois changements ci-dessous. Léger et Moyen ne passent pas ici.
// pong-mac-m5-crowd-draw.swift n'est pas réécrit.

import Foundation

enum KrackheadCrowdDrawLatest {
    static let seatCount = 12_288
    static let faceCount = 12_288
    /// Assez pour 134 444 pièces de foule, les bannières, et la réserve du jeu.
    static let instanceCap = 163_840
    static let priorityReserve = 256

    /// Budget de SectionFoule en Hard as Fuck. Remplace
    /// `KrackheadCrowdCeiling.instanceCap - InstanceBudget.priorityReserve`.
    static var crowdBudget: Int { instanceCap - priorityReserve }

    /// Vrai seulement si les 12 288 places tiennent encore dans le budget actuel.
    static func drawFallsShort(pieceCount: Int, budget: Int) -> Bool {
        pieceCount > budget
    }
}

// 1. GfxProfile.hard : instanceCap: 163_840
//    MetalRenderer prend déjà self.cap = profile.instanceCap, donc le tampon suit.
//
// 2. KrackheadCrowdCeiling.instanceCap = 163_840
//    Renderer.packInstances lit ce plafond en Hard as Fuck.
//
// 3. SectionFoule.budget, branche crowdFullDetail :
//    return min(ceiling, KrackheadCrowdDrawLatest.crowdBudget)
//    ceiling reste GfxProfile.current.instanceCap - InstanceBudget.priorityReserve.
//    La boucle `while pi < people.count` reprend alors les 12 288 places
//    de KrackheadCrowdCeiling.seats(), avec le drapeau, l'écharpe et le chapeau
//    de chaque nation, et les 12 288 visages déjà stockés.
