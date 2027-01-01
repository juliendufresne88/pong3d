#!/bin/bash
# Test négatif : une fausse pong3d_core.dll dans le staging doit faire échouer
# package.sh, pack-windows.sh, la compilation de l'installeur et verify-setup.sh.
set -euo pipefail
cd "$(dirname "$0")/.."

STAGE_CI="windows/dist/Pong3D"
STAGE_PACK="windows/dist/Pong3D-portable"
SETUP="windows/dist/Pong3D-Nibbles3D-Setup-1.0.0.exe"

fail_unless_rejected() {
    local label="$1"
    local expect="$2"
    shift 2
    local log status
    log="$(mktemp)"
    set +e
    "$@" >"$log" 2>&1
    status=$?
    set -e
    if [ "$status" -eq 0 ]; then
        echo "test négatif : $label a réussi alors que pong3d_core.dll était dans le stage" >&2
        cat "$log" >&2
        rm -f "$log"
        exit 1
    fi
    if ! grep -F "$expect" "$log" >/dev/null; then
        echo "test négatif : $label a échoué sans le message de refus attendu : $expect" >&2
        cat "$log" >&2
        rm -f "$log"
        exit 1
    fi
    if [ "$label" = "verify-setup.sh" ] && grep -F "setup incomplet" "$log" >/dev/null; then
        echo "test négatif : verify-setup.sh a échoué pour « setup incomplet », pas pour le refus de la DLL" >&2
        cat "$log" >&2
        rm -f "$log"
        exit 1
    fi
    echo "test négatif : $label a refusé la DLL (exit $status)"
    rm -f "$log"
}

if [ ! -d "$STAGE_PACK" ] || [ ! -f "$SETUP" ]; then
    echo "test négatif : stage portable ou setup absent ; lancer le pack et verify-setup avant" >&2
    exit 1
fi

# package.sh reconstruit son stage : le crochet plante la DLL après ce staging.
fail_unless_rejected "package.sh" "REFUS pong3d_core.dll : package.sh" env PG_TEST_PLANT_SDK_DLL=1 bash windows/package.sh
rm -f "$STAGE_CI/pong3d_core.dll"

# pack-windows.sh, sans recompiler : la DLL est plantée sur le dossier final.
fail_unless_rejected "pack-windows.sh" "REFUS pong3d_core.dll : pack-windows.sh" env PG_SKIP_BUILD=1 PG_SKIP_INNO=1 PG_TEST_PLANT_SDK_DLL=1 bash windows/pack-windows.sh
rm -f "$STAGE_PACK/pong3d_core.dll"

# Exclusion de l'installeur : ISCC doit refuser un stage qui contient la DLL.
printf 'fake sdk dll\n' > "$STAGE_PACK/pong3d_core.dll"
ISCC=""
for cand in \
    "${WINEPREFIX:-$HOME/.wine}/drive_c/Program Files (x86)/Inno Setup 6/ISCC.exe" \
    "$HOME/.wine/drive_c/Program Files (x86)/Inno Setup 6/ISCC.exe"
do
    if [ -f "$cand" ]; then
        ISCC="$cand"
        break
    fi
done
if [ -z "$ISCC" ]; then
    echo "test négatif : ISCC.exe absent, exclusion de l'installeur non vérifiée" >&2
    rm -f "$STAGE_PACK/pong3d_core.dll"
    exit 1
fi
fail_unless_rejected "installeur Inno" "REFUS pong3d_core.dll : installeur" xvfb-run -a wine "$ISCC" windows/installer.iss

# verify-setup.sh doit refuser le stage contaminé, avant même de comparer l'arbre.
fail_unless_rejected "verify-setup.sh" "REFUS pong3d_core.dll : verify-setup.sh" bash windows/verify-setup.sh
rm -f "$STAGE_PACK/pong3d_core.dll"

# pack-windows.sh a reconstruit le stage pendant le test négatif.
# On refait le pack pour que le stage et le setup redeviennent identiques.
rm -f "$STAGE_PACK/pong3d_core.dll"
bash windows/refuse-sdk-dll.sh "$STAGE_PACK" "stage rétabli"
if [ -d "$STAGE_CI" ]; then
    bash windows/refuse-sdk-dll.sh "$STAGE_CI" "stage CI rétabli"
fi
PG_SKIP_BUILD=1 PG_REQUIRE_INNO=1 bash windows/pack-windows.sh
INNOEXTRACT="${INNOEXTRACT:-innoextract}" bash windows/verify-setup.sh
echo "test négatif SDK DLL : ok"
