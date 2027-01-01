#!/bin/bash
set -euo pipefail
ROOT="$(cd "$(dirname "$0")/.." && pwd)"
cd "$ROOT"
python3 tests-assets/test_integrite.py
cc -std=c11 -Wall -Wextra -Werror -O1 -Icore/include -Ishared/audio \
    -o /tmp/pong3d-test-limiter \
    tests-assets/test_limiter.c shared/audio/pg_limiter.c shared/audio/pg_sfx.c shared/audio/pg_clip.c shared/audio/pg_audio_fs.c core/src/audio.c \
    core/src/game.c core/src/scene.c core/src/paddles.c core/src/ball.c core/src/intro.c \
    core/src/physics.c core/src/ai.c core/src/menu.c core/src/font.c core/src/math3d.c \
    core/src/mesh.c core/src/settings.c core/src/world.c core/src/pad.c core/src/characters.c \
    core/src/net.c core/src/ranking.c core/src/arenas.c core/src/briefing.c core/src/crowd.c \
    core/src/glass.c core/src/replay.c core/src/tournament.c core/src/noc.c core/src/stands.c \
    core/src/drinks.c core/src/faces.c core/src/board.c core/src/nibbles.c \
    core/src/nibbles_textes.c core/src/commentateur.c core/src/succes.c core/src/joual.c \
    core/src/nibbles_guides.c core/src/player_rig.c -lm -pthread
/tmp/pong3d-test-limiter
cc -std=c11 -Wall -Wextra -Werror -O1 -Icore/include -Ishared/audio \
    -o /tmp/pong3d-test-wav-pcm \
    tests-assets/test_wav_pcm.c shared/audio/pg_sfx.c shared/audio/pg_clip.c shared/audio/pg_audio_fs.c core/src/audio.c \
    core/src/game.c core/src/scene.c core/src/paddles.c core/src/ball.c core/src/intro.c \
    core/src/physics.c core/src/ai.c core/src/menu.c core/src/font.c core/src/math3d.c \
    core/src/mesh.c core/src/settings.c core/src/world.c core/src/pad.c core/src/characters.c \
    core/src/net.c core/src/ranking.c core/src/arenas.c core/src/briefing.c core/src/crowd.c \
    core/src/glass.c core/src/replay.c core/src/tournament.c core/src/noc.c core/src/stands.c \
    core/src/drinks.c core/src/faces.c core/src/board.c core/src/nibbles.c \
    core/src/nibbles_textes.c core/src/commentateur.c core/src/succes.c core/src/joual.c \
    core/src/nibbles_guides.c core/src/player_rig.c -lm -pthread
/tmp/pong3d-test-wav-pcm
gcc -std=c11 -Wall -Wextra -Werror -O1 -fsanitize=address,undefined -Icore/include -Ishared/audio \
    -o /tmp/pong3d-test-wav-malformed \
    tests-assets/test_wav_malformed.c shared/audio/pg_sfx.c shared/audio/pg_clip.c shared/audio/pg_audio_fs.c core/src/audio.c \
    core/src/game.c core/src/scene.c core/src/paddles.c core/src/ball.c core/src/intro.c \
    core/src/physics.c core/src/ai.c core/src/menu.c core/src/font.c core/src/math3d.c \
    core/src/mesh.c core/src/settings.c core/src/world.c core/src/pad.c core/src/characters.c \
    core/src/net.c core/src/ranking.c core/src/arenas.c core/src/briefing.c core/src/crowd.c \
    core/src/glass.c core/src/replay.c core/src/tournament.c core/src/noc.c core/src/stands.c \
    core/src/drinks.c core/src/faces.c core/src/board.c core/src/nibbles.c \
    core/src/nibbles_textes.c core/src/commentateur.c core/src/succes.c core/src/joual.c \
    core/src/nibbles_guides.c core/src/player_rig.c -lm -pthread
/tmp/pong3d-test-wav-malformed
cc -std=c11 -Wall -Wextra -Werror -O1 -Icore/include -Ishared/audio \
    -o /tmp/pong3d-test-intro-rewind \
    tests-assets/test_intro_rewind.c shared/audio/pg_sfx.c shared/audio/pg_clip.c shared/audio/pg_audio_fs.c core/src/audio.c \
    core/src/game.c core/src/scene.c core/src/paddles.c core/src/ball.c core/src/intro.c \
    core/src/physics.c core/src/ai.c core/src/menu.c core/src/font.c core/src/math3d.c \
    core/src/mesh.c core/src/settings.c core/src/world.c core/src/pad.c core/src/characters.c \
    core/src/net.c core/src/ranking.c core/src/arenas.c core/src/briefing.c core/src/crowd.c \
    core/src/glass.c core/src/replay.c core/src/tournament.c core/src/noc.c core/src/stands.c \
    core/src/drinks.c core/src/faces.c core/src/board.c core/src/nibbles.c \
    core/src/nibbles_textes.c core/src/commentateur.c core/src/succes.c core/src/joual.c \
    core/src/nibbles_guides.c core/src/player_rig.c -lm -pthread
/tmp/pong3d-test-intro-rewind
if printf 'int main(void){return 0;}\n' | gcc -std=c11 -fsanitize=thread -x c - -o /tmp/pong3d-tsan-probe -pthread; then
    gcc -std=c11 -Wall -Wextra -O1 -fsanitize=thread -Icore/include -Ishared/audio \
        -o /tmp/pong3d-test-sfx-stress \
        tests-assets/test_sfx_stress.c shared/audio/pg_sfx.c shared/audio/pg_clip.c shared/audio/pg_audio_fs.c core/src/audio.c \
        core/src/game.c core/src/scene.c core/src/paddles.c core/src/ball.c core/src/intro.c \
        core/src/physics.c core/src/ai.c core/src/menu.c core/src/font.c core/src/math3d.c \
        core/src/mesh.c core/src/settings.c core/src/world.c core/src/pad.c core/src/characters.c \
        core/src/net.c core/src/ranking.c core/src/arenas.c core/src/briefing.c core/src/crowd.c \
        core/src/glass.c core/src/replay.c core/src/tournament.c core/src/noc.c core/src/stands.c \
        core/src/drinks.c core/src/faces.c core/src/board.c core/src/nibbles.c \
        core/src/nibbles_textes.c core/src/commentateur.c core/src/succes.c core/src/joual.c \
        core/src/nibbles_guides.c core/src/player_rig.c -lm -pthread
    /tmp/pong3d-test-sfx-stress
else
    echo "sfx stress : ThreadSanitizer indisponible"
fi
