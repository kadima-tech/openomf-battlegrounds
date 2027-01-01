"""Exercise both kicks, the airborne punch and Fire Spin in unmodified Practice data."""

import argparse
import os
from pathlib import Path
import subprocess
import tempfile


# Frame numbers here belong to the 20 ms headless player. Each data set
# has its own introduction, spawn positions and default session speed.
CASES = {
    "2.123": (1844, "up@1400-1696,right@1620-1624,"
                    "right_kick@1702-1703,left_kick@1738-1739,"
                    "up@1786-1795,right_punch@1794-1795,"
                    "up@1812-1812,up@1818-1819,left_punch@1818-1819"),
    "2.172": (1227, "up@970-1092,right_kick@1100-1101,left_kick@1132-1133,"
                    "up@1175-1184,right_punch@1183-1184,"
                    "up@1198-1198,up@1203-1204,left_punch@1203-1204"),
}
MOVES = (
    ("Ground.AttackRightKickHeavy", "StandardGetHit.StandingSlideBack"),
    ("Ground.AttackLeftKickHeavy", "StandardGetHit.FlyingPopup"),
    ("Air.AttackRightPunchLight", "StandardGetHit.FlyingJuggle"),
    ("GroundFireSpin", "StandardGetHit.FlyingJuggle"),
)


def check(lines):
    """Require damage at each move, with the airborne response on both machines."""
    step = 0
    health = 1.0
    airborne = False
    for line in lines:
        slots = line.split(" #", 1)[0].split(" | ")
        if len(slots) < 3:
            continue
        player, rival = (s.split() for s in slots[1:3])
        if len(player) < 8 or len(rival) < 8 or player[1] != "Pyros" or rival[1] != "Pyros":
            continue
        frame = int(slots[0].split()[0])
        state, reaction = player[6].split("(")[0], rival[6].split("(")[0]
        if step in (2, 3):
            if not reaction.startswith("StandardGetHit.Flying"):
                raise ValueError(f"target recovered before move {step + 1} at {frame}: {reaction}")
            if float(player[3]) > 10 and float(rival[3]) > 10:
                airborne = True
        current = float(rival[5])
        if current < health:
            print(f"{frame:4d}  {state}  {reaction}  {health:.3f} -> {current:.3f}")
            expected_move, expected_reaction = MOVES[step]
            if state != expected_move or not reaction.startswith(expected_reaction):
                raise ValueError(f"expected {expected_move} and {expected_reaction} at {frame}")
            step += 1
            if step == len(MOVES):
                if not airborne:
                    raise ValueError("no simultaneous lift after the left kick")
                return
        health = current
    raise ValueError(f"trace ended before {MOVES[step][0]} connected")


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("player", type=Path, help="path to the built openbg player")
    parser.add_argument("data", type=Path, help="installed Data folder")
    parser.add_argument("--version", choices=CASES, default="2.123")
    args = parser.parse_args()
    frames, moves = CASES[args.version]
    command = [str(args.player.resolve(strict=True)), str(args.data.resolve(strict=True)),
               "--no-mods", "--headless", str(frames),
               "--launch", "Practice", "--choose", "Milano,Pyros"]
    with tempfile.TemporaryDirectory(prefix="openbg-combo-") as work:
        env = {k: v for k, v in os.environ.items() if not k.startswith("OPENBG_")}
        env.update(OPENBG_SEED="1701", OPENBG_NET_TRACE="states.tsv", OPENBG_NO_MUSIC="1",
                   SDL_AUDIODRIVER="dummy", HOLD=moves,
                   MOUSE="key@48;key@108;key@160;key@280;key@405;key@505;key@606",
                   OPENBG_PROFILE_DIR=work, APPDATA=work, LOCALAPPDATA=work,
                   HOME=work, XDG_CONFIG_HOME=work, XDG_DATA_HOME=work)
        subprocess.run(command, cwd=work, env=env, check=True, stdout=subprocess.DEVNULL, timeout=180)
        with (Path(work) / "states.tsv").open(encoding="utf-8", errors="replace") as rows:
            check(rows)
    print(f"Practice {args.version}: four moves landed")


if __name__ == "__main__":
    try:
        main()
    except (OSError, ValueError, subprocess.SubprocessError) as exc:
        raise SystemExit(str(exc)) from exc
