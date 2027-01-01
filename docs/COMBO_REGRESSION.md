# Local fighter input and airborne guidance

The reproduction script requires Python 3.9 or later.

In solo Turbo Practice choose Milano and Pyros. Close the distance. Release forward, then press right kick and left kick. The target should leave the floor and the attacker should follow it. Step forward into a light right punch. Release, tap forward, release and press forward with left punch for the left Fire Spin. The approach and the punch side matter. A neutral heavy right punch uses a different recovery window.

A 2.172 retail trace placed the early left kick 36 device polls after the right kick. With input ages advancing on faster fighter updates, the port expired that edge before the fighter accepted it. Retaining the edge alone left a low hop because the victim's attack value had lost its owner. The original get-hit script uses that owner to guide the striker. The restored guide handles momentum and temporary gravity recovery when following an airborne fighter.

The popup predicate reads transferred vertical momentum above 0.01 or reaction 100/101. The guide is based on the 2.172 OMF routine at RVA 0x29a60. Its airborne branch also occurs in the 2.090 and 2.151 modules examined. This is a cross-version reference. The 2.123 installation remains the default.

Run game-world-tests for the threshold, copied-owner lifetime, airborne guidance, rapid input edges, pause, owner replacement and the inclusive 15-poll boundary. The queue contains observations the front end actually makes. A press and release entirely between observations cannot be recovered. Network, replay and unbuffered input retain their current history path.

## Reproduce the full chain

From the repository root, pass a built openbg executable and the matching stock Data folder.

~~~sh
python re/scripts/check_pyros_combo.py build/openbg "$DATA" --version 2.123
~~~

For a 2.172 installation use `--version 2.172`. The two introductions, starting positions and approach timings differ. The script uses a temporary profile, no mods and the headless player's existing input switches. It follows the reactions in the session trace, checks that both machines rise together and requires damage from each move. Fire Spin can make several contacts. The first one completes the test.

These switches exercise the move sequence after input sampling. The world tests cover sample timing and owner changes separately.
