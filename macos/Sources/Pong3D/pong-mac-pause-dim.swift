// Krackhead Productions.
// L'image de jeu est assombrie en pause. Le libellé reste lisible.
// krackheadResumeHide n'est pas réécrit. Pas un drawPrimitives.
//
// Le voile couvre le jeu seul. Le libellé passe après, plein.
//
//   let veil = krackheadPauseDim(paused)

func krackheadPauseDim(_ paused: Bool) -> Float {
    paused ? 0.55 : 0
}
