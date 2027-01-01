# Developing openomf-battlegrounds

Notes for working on the engine: the repository layout, the tools, and the test and debugging switches. Player-facing setup is in [README.md](README.md).

The port follows the final official patch, 2.123. `re/scripts/rtpatch_chain.sh` rebuilds `source/patched/v2123` (and the earlier versions) from the disc install and the official patch files ([PATCHES.md](PATCHES.md)); the build and tests use that tree when it is there, and the examples below name it. The disc's `source/extracted/App_Executables/Data` still loads. [DESIGN.md](DESIGN.md) describes the look and feel the port reproduces.

## What is in this repository

- `engine/`: the native reimplementation (C++20, CMake), described below. `engine/third_party/dmusic` is GothicKit's DirectMusic library (MIT), vendored, with its synthesizer replaced by a C port of Microsoft's DirectMusic software synthesizer sample (MIT).
- `re/FINDINGS.md`: the reverse-engineering ledger. What each part of the original engine does, with the module addresses it was read from. `re/opcodes.md` documents the script VM's bytecode.
- `re/scripts/` (Ghidra scripts: export, symbol fixes, cross-references) and `re/proto/` (the first Python prototypes of the data formats). The Ghidra scripts expect `GHIDRA_INSTALL_DIR`. They regenerate a local `re/dump/` of decompiled modules from your own copy of the game; those dumps are never committed.
- `PLACEHOLDERS.md`: every stand-in, fixed answer and missing piece.
- `tools/`: standalone modding tools. `tools/deobjects-editor` (`deobjects-edit`) unpacks a `.DEObjects` file to editable JSON and packs it back byte for byte; [docs/DEOBJECTS_FORMAT.md](docs/DEOBJECTS_FORMAT.md) documents the format.

Set `OPENBG_DEBUG_PAINT_CACHE=1` to trace whether a painted actor texture reuses prepared pixels.

Set `-DOPENBG_PLAYERS_ONLY=ON` when configuring CMake to build the players
without fetching the content editor dependencies. This also omits
`deobjects-data-tests` and the `editor-*` tests.

## The engine

- `engine/`: the native reimplementation (C++20, CMake). It currently contains:
- `src/de`: the data layer. All shipped `.DEObjects` files parse (65 files, 28,115 objects), including Behavior script source.
- `src/vm`: the script VM. It reads the compiled VMC2 bytecode (249 classes, 10,582 methods) and runs it natively; shipped fighter-stat methods execute correctly.
- `src/de/scene.cpp`: actor hierarchy, transforms and materials, with cross-file references resolved through a `World` of all files.
- `src/de/platform.cpp` and `app/gl_api.h`: the operating-system layer. Reserved, lazily committed memory for the script and object arenas (mmap or VirtualAlloc), the user's settings folder (`~/Library/Application Support/openbg`, `%APPDATA%\openbg`, or `$XDG_DATA_HOME/openbg` on Linux) and Pictures folder, and the OpenGL 4.1 entry points (from the OpenGL framework on macOS, loaded through SDL elsewhere). Everything else is portable C++20 and SDL2; the engine builds on macOS, on Windows 10/11 with MinGW-w64 ([README](README.md#building-on-windows)) and on Linux.

Set `OPENBG_PROFILE_DIR` to use a different profile directory for one process. An unset or empty value uses the normal platform directory above.

- `app/viewer.cpp` (`openbg-viewer`): native SDL2/OpenGL fighter viewer with pilot recolouring and skeletal animation:
  `engine/build/openbg-viewer --data source/patched/v2123/Data --fighter Jaguar --anim LeftMediumPunch`
  (Left/Right cycles through the fighter's moves; `--list` prints them; Space pauses.)
- `tools/pcc.cpp` (`pcc`): compiles a Class from its behaviors' sources (`vm/compiler.cpp`, for the classes the game ships without bytecode) and prints the code next to the shipped VMC2 where there is one:
  `engine/build/pcc source/patched/v2123/Data SinglePlayer PSubSession 1` (the class, intrinsic,
  final and resolvable-reference tables, replicated lists, instances and inherit fields too; the
  shipped code also after a compile error, and the errors 2.123's compiler compiled past, FINDINGS
  651); `pcc <Data> <file> --source <Behavior> [n]` prints the n-th behavior of that name's 2.123
  source. `vmc2-tests <Data> -vm` lists every method as same, frame (differs only in the frame
  size) or differs, with both frame sizes (`-vd` also prints both codes of each method that
  differs). All 255 shipped classes compile. `OPENBG_RECOMPILE=PJaguar,PKatana` (or `all`, and
  `all,-PText` leaves a class out) makes the game run those classes compiled from their sources
  instead of their VMC2, to compare runs (FINDINGS 527, 656).
- `app/arena.cpp` (`openbg-arena`): native arena fly-through:
  `engine/build/openbg-arena source/patched/v2123/Data Desert` (WASD/QE, drag to look), drawn with
  the fight's renderer (materials, the arena's lights, reflections, glow).
- `app/frontend.cpp` (`openbg`): the front end, the game's own 3D menus from OMFBGGUI with their scripts
  (buttons light up and click, the doors close and open between pages), driven by a port of the UI
  managers' page flow (`src/game/ui.cpp`; FINDINGS 125-127):
  `engine/build/openbg source/patched/v2123/Data`. The main menu, the Quit page and Single
  Player's Choose Match work, and a chosen match's session runs its Choose Pilot / Choose Creature
  screens, then its matches: a tournament plays through to its cinematic and back to the main menu
  (FINDINGS 256-261, 272-274), and the Trophy Room and Training run. Other screens say they are not ported yet.
  `--launch Training` starts a match at once (`--start-match N`: a tournament at its match N, whatever is unlocked) (`--host "Last Man Standing"` as a joinable session, whose Choose Cast lists the
  Available Arenas), `--choose Elizabeth,Jaguar` has its screens pick those, and
  `--headless N` runs without a window and lists the natives still missing. `--screenshot out.png --frames N` (`--size WxH`, default 1024x768) with
  `MOUSE="0.5,0.93@50;down@52;up@54"` (fractions of the 4:3 menu area) scripts the mouse, and `HOLD` (as in `openbg-fight`) the user's buttons.
  Screenshot and headless runs depend only on their inputs (data, `MOUSE`, `HOLD`, flags and switches):
  they pass 20 ms a frame, keep `rand()`'s start value (`OPENBG_SEED=n` picks one; normal play seeds it
  with the time, as the original does) and read `SystemTime()` as 20 ms a frame (normal play: the wall
  clock). `SHOTS` and the `OPENBG_DEBUG_*` switches change nothing (`OPENBG_RECORD_AUDIO` does: its music
  player reports segment ends to the music scripts, as a sound device does); `OPENBG_DEBUG_STATE=N` prints the
  `rand()` state, a hash of the scene and the robots' positions every N frames, to compare runs.
- `app/fight.cpp` (`openbg-fight`): a match against a computer-controlled robot, run by the game's own
  Last Man Standing session scripts (countdown, READY/FIGHT, knockouts, rounds, winner), both robots
  driven by their own compiled script brains, in an arena:
  `engine/build/openbg-fight source/patched/v2123/Data Jaguar --opponent Katana --arena Desert`
  (`--opponent none` for solo; `--arena PracticeArena` is Training's room; `--pilot` / `--opponent-pilot` pick pilots from Pilots.DEObjects or an add-on in `OPENBG_ADDONS`,
  `--difficulty rookie|amateur|veteran|champion|world-champion|master` sets the AI difficulty (default rookie, as the registry's), `--wins 1|2|5|10|20|50`
  the score limit (default 2); `--direct` skips the session and spawns both robots straight away (in the real arena, at the session's spawn points, each with its pilot driving it as in a session; the same robot can be both fighters); `--watch` lets the computer drive your robot too, for watching AI against AI.)
  The arena's song plays and follows the fight's moods (DirectMusic segments rendered by GothicKit
  dmusic, vendored in `engine/third_party/dmusic`, MIT, through a port of Microsoft's software synthesizer).
  The game's own HUD and messages are drawn (fonts from Core.ModuleDLL) and also printed in the
  terminal, and the view is the game's fight camera (`--free-camera` for a mouse-orbit camera); `OPENBG_DEBUG_SESSION=1` lists the session's modifiers,
  `OPENBG_DEBUG_EVENTS=1` traces event handle checks. In `openbg` screenshot and headless runs, `OPENBG_AUTOPLAY=<frame>` hands the player's fighter to the AI from that frame (the scripts still see it as the user's) and `OPENBG_KO=<frame>,...` drains every computer fighter's health then, the player named as the attacker and credited as a hit would credit it (BFighter's `m_LastDamageInflictor`, FINDINGS 280: the death event names the player and the destruction-hit event reaches it; `OPENBG_DEBUG_SENDS=Dead` prints the events whose handle contains that text (several separated by `|`, as `Dead|MatchWon|ScoreChanged`), with INT3 and the first two objects); `OPENBG_KO=auto[:N]` does it N frames (default 150) after each start of the action, which plays a whole tournament (`--launch "North American Open" --choose Elizabeth,Jaguar` with `MOUSE` presses every 250 frames for the rules displays, notifications and the cinematic; the drain is no hit, so a fighter it catches in a state only a hit ends, such as an AI Pyros's duck, stays up: another N gets past it). `OPENBG_HELP_CYCLE=<frame>,<every>` shows the open description selector's entries in turn from that frame (every help page, with `SHOTS`), `OPENBG_PLACE` works in `openbg` too (Training's pads), `OPENBG_DEBUG_REGISTRY=1` prints registry values as they change (unlocks), `OPENBG_DEBUG_UI=1` the page flow (each page queued, activated and completed, rules displays, closed stacks), `OPENBG_DEBUG_TREE=<name>@<frame>` prints the scene branches under objects of that name, `OPENBG_DEBUG_MEMORY=N` the script arena's size and what the world holds (objects, brains, temporals, collision testers, affectors, tick hooks, particle instances; destroyed ones counted apart) every N frames (`openbg-fight` adds the frames' tick time, the draw time in windowed and screenshot runs, and the sound mixer's voices and speaker elements; `openbg` windowed and screenshot runs print `[perf]` lines every 5 s, each zone's ms and calls per frame with the worst frame and the frames over 20 ms, and a `[spike]` line naming the zones of any frame over 50 ms), and `OPENBG_DEBUG_VM_ERRORS=1` the instruction a script error left from; a crash prints a `[crash]` line to stderr (the exception, the module and offset; `nm -C --numeric-sort` on the executable names the function) and writes `crash-<date>-<time>.dmp` in the working directory (the launcher's game folder, next to `game.log`), `std::terminate` and `abort` print their own `[crash]` line, closing the window or choosing Quit prints an `[exit]` line, and `OPENBG_TEST_CRASH=segv|throw|abort` crashes on purpose to check it; screenshot runs end by listing the log and the natives still missing. `OPENBG_QUIT_SESSION=<frame>` leaves the session then as the in-game menu's Main Menu does (closing a recording), `OPENBG_DEBUG_REPLAY=1` traces a recording's or replay's state managers, fighter positions and creatures given their first tick by `SetTime`, and `OPENBG_DEBUG_REWIND=<frame>:<ms>` sets a replay's clock back then. Attacks land:
  hits run each robot's own damage, reaction and knockback scripts, and standing still (or walking
  back) blocks attacks from the front. `OPENBG_DEBUG_HITS=1` logs hits and knockback,
  `OPENBG_DEBUG_DANGER=1` the danger each robot perceives. Robots stand, walk and land on the arena's
  own collision surfaces (walls and slippery slopes stop them, headless runs included), and forces
  reach the arena's materials: footsteps raise dust, jump pads launch, Desert's sand mines explode
  under a robot, falling out of the arena kills, and landings and explosions shake the camera.
  Grabs and throws hold the victim on the thrower (forward + both punches close in; Jaguar's
  overhead throw is both punches in the air), robots push against each other, projectiles fly
  (Jaguar's concussion bolt: back, forward + punch; hold the punch to charge), and the arena's
  pickups spawn: duck over one to pick it up, punch with that hand to use it (the fighter-jet
  pickup calls in five jets). Computer robots follow the arena's navigation network, run when
  they want something badly, and go for pickups their pilot likes.
  (arrows = joystick: up/down walk, left/right turn; A/S = left/right punch, Z/X = left/right kick,
  Space = jump (add a direction to jump that way), Left Shift or C = duck/evade (add left/right to
  sidestep); drag to orbit). The terminal prints each state/animation change. `--headless N` runs N frames without a window and lists missing natives (a frame passes 20 ms of game time, the original's 50 frames a second, within which the fighters update every 16 ms; the window passes the real time since the last frame, at least 20 ms; `--frames` and the `@frame` options count frames too);
  `HOLD="left_punch@300-306,up@380-384"` scripts input in headless and `--screenshot` runs.
  Script debugging: `OPENBG_CALLS="Katana@400-402"` logs the methods a brain enters,
  `OPENBG_MEMBERS="Katana:216,312f"` prints brain members when they change, `OPENBG_METHODS="Katana:825"`
  names class method indices, `OPENBG_DEBUG_MOMENTUM=1` prints fighter momentum each frame, `OPENBG_DEBUG_PARTICLES=1` traces spawner requests, attack trailers and live effects, `OPENBG_DEBUG_SOUND=1` lists the sounds played (and when each script speaker's voice starts and ends, with its volume, frequency, progress and gains every 50 frames), `OPENBG_DEBUG_MUSIC=1` the music player's segments, moods and dmusic's log (`OPENBG_NO_MUSIC=1` turns music off, `OPENBG_NO_SOUND=1` sound effects, `OPENBG_RECORD_AUDIO=out.f32` writes everything heard as raw 32-bit float stereo at the device rate; in a `--headless` run it mixes offline at 44100 Hz, heard as in a window), `OPENBG_DEBUG_FORCES=1` traces forces and the materials they reach (and lists the force-receiving surfaces; `=profile` adds a height profile), `OPENBG_DEBUG_SURFACES=1` prints each fighter's surface contacts per frame (`OPENBG_DEBUG_FLOOR=1` the floor under it, its turn, the fighter's place in its frame and the momentum it carries) (`OPENBG_DEBUG_FTICK=1` says why a fighter has none), `OPENBG_PLACE="Jaguar:0,100,1035@900"` puts a fighter somewhere at a frame (a Desert jump pad here; several separated by `;`), `OPENBG_ENERGY="Force@250"` fills a fighter's energy bar at a frame (super moves: hold both punches through a special move's prelude; several separated by `;`), `OPENBG_HEALTH="Jaguar:-250@200"` adjusts a fighter's health by that amount at a frame through its stats script, with no attacker (a low-health target for finishing moves; several separated by `;`), and `OPENBG_FIND="ProjectileActor@870"` prints where every object of that name is at a frame (its Z axis, parent, active, visible, brain state).
  More tracing: `OPENBG_DEBUG_NAV=1` navigation paths (`=dump` lists the links), `OPENBG_DEBUG_MAP=x0,x1,z0,z1,step` prints a top-down map of the fighting surfaces and of the danger the AI sees, `OPENBG_DEBUG_NEEDS=1` what each pilot wants (needs, powerup likelihood, `FindPowerupToAquire`), `OPENBG_DEBUG_PUSH=1` fighter-vs-fighter pushes, `OPENBG_DEBUG_BONES=Chest,Head` (`openbg-fight`) prints the named bones' facing every frame, how far each bone's turn from its parent bone as drawn is from the animation's pose (`off:`), and at frame 300 which actor each animation channel is bound to; `OPENBG_DEBUG_FOLLOW=1` a state line per fighter every 10 frames (`OPENBG_EVERY=N` to change; `OPENBG_CHANGES=1` only on changes), `OPENBG_DEBUG_TESTER=1` collision testers and what they touched, `OPENBG_DEBUG_REFS=1` actors created from passive references, `OPENBG_DEBUG_TEMPORALS=1` what joins each temporal set (creatures, executors, testers) and at which rate, `OPENBG_DEBUG_INTERFACES=1` failed `Interface()` lookups, `OPENBG_DEBUG_SLIDE=1` `SlideTo`, `OPENBG_DEBUG_PATHS=1` the arena actors drawn live because paths or scripts move them (every 120 frames), `OPENBG_EYE=x,y,z,tx,ty,tz` in `openbg-fight` and `openbg` looks from a point at another (to watch a moving part), `OPENBG_DEBUG_AI=1` each computer fighter's command list every 30 frames, `OPENBG_IDLE_AI=<robot>` gives that fighter no pilot in `--direct` runs (a still target), `OPENBG_DEBUG_INCIDENTS=1` incident recorders, `OPENBG_DEBUG_INPUTS=1` / `OPENBG_DEBUG_CHANNELS=1` dump the move sequences and animation channels. Rendering: robots wear their pilot's paint (`ImageFilter\OMF2Fighter`), the arena's `Light` objects light vertex-lit meshes (robots, vehicles, pickups) and splash light over projector-lit ones, stages carry their per-corner colours, cube and bump reflections, animated `Image\AVI` textures play their videos (uncompressed, Cinepak, and Indeo 4/5 through our own [openindeo](https://github.com/kadima-tech/openindeo) library) as the scripts set their phase (`de-tests` decodes every one; `DE_TESTS_AVI_DUMP=<dir>` writes their first frames; `OPENBG_DEBUG_AVI=1` logs each one's decoding and, every 250 updates, the phase its scripts set and the frame shown), and glowing and specular passes go through the game's glow layer (`OPENBG_NO_GLOW=1` leaves it out, `OPENBG_GLOW_ONLY=1` shows it alone, `OPENBG_DEBUG_GLOW=1` lists its passes, F9 in the game (or `OPENBG_CAPTURE_AT=<frame>`) writes one frame's lights, particle effects and glow passes to the log with a snapshot of the screen, to catch a stray glow or effect when it shows, `OPENBG_DEBUG_LIGHTS=1` the lights every 60 frames, `OPENBG_NO_PROJECTORS=1` leaves out the light projector passes, `OPENBG_DEBUG_PROJECTORS=1` lists each pass's faces and each search for a light's touched polygons (FINDINGS 283), `OPENBG_CULL=none|flip` turns face culling off or around). Lights reach what their affector touches (each robot, the arena), cones with their own image project it (scorch decals, the current-target marker), and faces are culled as the original's `D3DCULL_CW`. Hits throw sparks and a short light flash (`OPENBG_DEBUG_PARTICLES=1` logs each burst; session mode only, as the spark template comes from the fighter's passive reference), and Gargoyle's wings are drawn and animated by their own sequence manager. `OPENBG_LIST_NATIVES=<file>` writes every registered native key. `OPENBG_DEBUG_MATERIALS=1` lists each material's passes and mesh bounds, `OPENBG_SKIP_MATERIAL=name` / `OPENBG_ONLY_MATERIAL=name` hide materials, `OPENBG_SKIP_ACTOR=name`, `OPENBG_NO_ACTORS=1` and `OPENBG_NO_PARTICLES=1` hide run-time actors and effects, `OPENBG_DEBUG_ACTOR_MESHES=1` lists the run-time actors drawn; `deobj-dump stages <Data> [file]` surveys material stage layouts (`DEOBJ_STAGES_ALL=1` lists every stage), `deobj-dump meshflags <file>` lists each mesh's lighting flags, and `deobj-dump image <Data> COREImages:LightMap out.png` exports images from the engine modules too.
- `app/net_harness.cpp` (`openbg-net`): network play, phase 1 (`docs/NETWORK_PLAN.md`). A server and a client
  World in one process, headless and in lockstep (20 ms a frame), joined by the loopback link (`src/net/link.h`:
  a reliable ordered and an unreliable channel, the interface the ENet transport will implement) with a simulated
  delay, jitter and loss. Both run the same Last Man Standing match; slot 0 is the server's, slot 1 the client's.
  States replicate as the original's do (`game/netplay.h`): clients send their own fighter, the server everything,
  receivers insert them (hit reactions in the past, re-simulating the creature), outcomes run only on the server:
  `engine/build/openbg-net source/patched/v2123/Data --ping 100 --jitter 10 --loss 0.02 --frames 4000 --client-ai`
  (`--server Katana:Elizabeth`, `--client Jaguar:Lucas`, `--arena`, `--wins`, `--difficulty`, `--budget` bytes/s,
  default the original's 16000; `--ping` is the round trip, half each way; the lockstep adds one frame, so 0 ms
  measures 20). The server's fighter is driven by its pilot's AI unless `--server-user` (then `HOLD` scripts it);
  the client's by `CLIENT_HOLD` (same syntax as `HOLD`), or its AI with `--client-ai`. Every `--every N` frames (default
  50) it prints both machines' view of each fighter (position, health, state) and the client copy's distance from
  the server's, and per machine the states received, inserted, rejected and held, corrections, rollbacks and the
  ticks they re-simulated, bytes sent, lag and ping; a summary ends the run (position error mean, median, 95th
  percentile and maximum once both copies have landed). `OPENBG_DEBUG_NET=<frame>` lists both machines' scene roots
  and state managers (server ID, replication flags, control, newest state) then; `OPENBG_DEBUG_NETSTATES=1` traces
  each received state's placement. `OPENBG_SEED` seeds both machines' `rand()`.
- Network play, phase 2 (`docs/NETWORK_PLAN.md`): `openbg --host "Last Man Standing"` serves the match (its Choose
  Cast and Choose Environment as usual) on `Network\Winsock\Listener Port` (default 2002; `--port N` overrides), and
  `openbg --join host[:port]` joins one; in the menus, Host Game does the same and Join Game is the session browser (LAN
  sessions by broadcast every 500 ms, or a typed address). The transport is ENet (`src/net/enet_link.h`, fetched pinned at
  1.3.18): a reliable ordered and an unreliable channel, the original's delay simulator (`Network\Winsock\Delay Packet
  Time` and `Delay Packet Time Added Variation`, ms, applied to sends on that machine), "interrupted" after 6 s of silence and
  dropped after `Network\Kick Time`. The handshake (`src/game/netgame.cpp`) refuses another protocol, engine version
  (`OPENBG_VERSION` in release builds, "dev" otherwise) or data hash (printed as `data xxxxxxxx` at start), and a wrong
  `Network\Server Password` (a joining client sends its own registry value with `--join`). Each machine prints its status
  changes (`net: status ...`, `net: Guest reports ...`); `OPENBG_DEBUG_NETSTATES=1` also traces ID requests and links.
  Test switches: `OPENBG_ALL_AI=1` gives every fighter, the user's too, to its pilot's AI; `OPENBG_NET_TRACE=<file>` writes
  each frame's scene time, wall clock and every slot's fighter (place, health, state, creature time); headless network runs
  are paced to the wall clock. `tools/net-lan/run.sh <Data> [--ping ms] [--frames N] [--port N] [--out dir] [--arena "The Desert"]
  [--host-fighter Elizabeth,Katana] [--client-fighter Lucas,Jaguar]` runs a host and a client as two headless processes
  with scratch HOMEs on localhost (started together; `OPENBG_JOIN_RETRY=1` makes `--join` try again until the server
  accepts it; `HOST_ENV` / `CLIENT_ENV` add settings to one side), both picking through the game's pages (the
  client's opened remotely by the host), plays Last Man Standing with the AI and prints `tools/net-lan/compare.py`'s
  position and health errors of the client's copies against the server's at the same wall-clock moment, each
  fighter's clock offset, and per object name (projectiles, pickups, hazards: the trace's " # " part lists every
  replicated creature and every projectile in the scene, linked or not) the frames each machine had one and how far
  the client's copies were from the server's. A `--join` screenshot run (`--screenshot`, `SHOTS`, `OPENBG_EYE`) keeps
  the wall clock's pace and writes the trace too. `OPENBG_CHANGE_FIGHTER=<frame>` presses the in-game menu's Change
  Fighter then. `OPENBG_NET_TEST="tab@F;vote@F:<player>:kick|stay|none;admin@F:<password>"` presses the Client Browser key,
  sets this machine's kick vote on a player and enters the Admin button's password at frame F; with `MOUSE="chart@F;..."`
  (a character key per item, `key@F` Enter) a test types a chat line ("Say to All" is T). `HOST_ENV` / `CLIENT_ENV` split
  on spaces, so values there cannot contain any. `OPENBG_DEBUG_NETSTATES=1` also prints a page's activation (0x06) on the
  server and the client browser's updates (0x08) on a client. Headless runs pace to `steady_clock`, which stops while
  the machine sleeps: a run that seems stuck for minutes may only have slept (FINDINGS 455). `OPENBG_TRACE=<text>` traces
  the VM's instructions of the methods whose signature contains the text (`1`: all). `net-tests` (ctest, no game data)
  checks the transport on localhost. `tools/net-lan/host-menu.sh <Data> [--port N] [--out dir] [--lan]` hosts through
  the real menus (a `MOUSE`-driven screenshot run: Host Game, Back out of Choose Session Master, Host Game again, Last
  Man Standing, Choose Cast, Choose Pilot, Choose Creature), starts a direct-IP guest during the host's pilot
  selection, lets the AI fight, leaves through the in-game menu's Main Menu and hosts a third time. It checks port
  release, rehosting, the guest's remote pages and that both fighters stay in the guest's match. With `--lan`, the guest
  joins the second session through Join Game's session browser (`SHOTS` / `CLIENT_SHOTS` take screenshots of either
  side). Each machine prints `net: hosting on
  port N` and `net: stopped hosting, port N released` (and `Couldn't activate listening port ... Attempting connection on
  port N` when it moves to the next port). `--guest-first` (implies `--lan`) opens the guest's Join Game before anyone
  hosts: a headless host on the port appears unprompted, the menu host's first session moves to the next port and is
  found there, the headless host is stopped and leaves the list, and the guest joins the second session. Join Game prints
  `net: LAN list: <server>@<address> ...` whenever its list changes, keeps the wall clock's pace in a screenshot run,
  and `OPENBG_LAN_JOIN="<server name>:<port>"` joins that session as soon as it is listed (testing).
- Internet play (phase 4, `docs/NETWORK_PLAN.md` 7.8-7.9): the lobby server is `server/` (Go, standard library
  only): `cd server && go test ./... && go build ./cmd/openbg-lobby`, then `./openbg-lobby -listen :27900
  -relay-ports 27901-27964` (`-h` lists the limits: `-max-hosts`, `-max-hosts-per-ip`, `-max-relays`, `-relay-rate`
  bytes/s per relay, `-host-timeout`, `-relay-idle`, `-http :8080` for `/healthz` and `/servers`; each flag also reads
  an `OPENBG_LOBBY_*` environment variable). `docker build -t openbg-lobby server/` makes a container image (a static
  binary on `scratch`); on Linux run it with `--network host` (or publish 27900 and the relay range over UDP with
  the same numbers): the lobby must see players' real addresses, which Docker Desktop's port proxy hides. Players
  need UDP 27900 and the relay range open to the lobby's machine; hosts need nothing open (the punch or the relay
  gets through), though a forwarded game port lets the direct path always work. The game finds the lobby in Options,
  Network, Lobby Server (`Network\Lobby Server`, `host[:port]`, default port 27900; none is set by default), or
  with `openbg --lobby host[:port]` for one run (which also lists a hosted session). Host Game lists its session there
  unless `Network\LAN Only` is set (`net: listed on the lobby at ... as <id> (public address ...)`), Join Game lists
  the lobby's sessions with the LAN's, and `openbg --join "lobby:<server name>" --lobby <lobby>` joins a listed one
  from the command line. Each connection is encrypted; a host prints its identity fingerprint (`net: hosting on
  port N, data ..., identity <16 hex>`, kept in `Network\Host Key`) and a client the one it connected to. Test
  switches (on either side): `OPENBG_NAT=cone` takes datagrams only from addresses the game socket sent to (a NAT's
  filtering: the punch is needed), `OPENBG_NAT=symmetric` only from the lobby and its relays (the punch fails, the
  relay is used), `OPENBG_NET_LOSS=0.02` drops that share of what arrives, `OPENBG_FORCE_RELAY=1` skips the punch,
  `OPENBG_NET_WIRE=<file>` appends every datagram the game sockets receive (4-byte length, bytes).
  `tools/net-internet/run.sh <Data> [--ping ms] [--loss f] [--nat cone|symmetric] [--relay] [--frames N] [--port N]
  [--lobby-port N] [--out dir]` builds and starts a lobby on localhost, hosts a match that lists itself, joins it
  from a second process through the lobby, and prints the lobby's log, both sides' connection lines,
  `tools/net-lan/compare.py`'s comparison and `tools/net-internet/wirescan.py`'s check that no game datagram held
  a player, robot, pilot or server name (`LOBBY=<binary>` reuses a built lobby). `net-tests` covers the handshake,
  identities, sealing, replays and tampering, and a tap between two ENet hosts that sees no plaintext. The lobby's
  CI is `.github/workflows/server.yml` (GitHub-hosted runners: gofmt, vet, `go test -race`, five platforms' binaries,
  the container image).
- `tools/deobj_dump.cpp`: the `deobj-dump` inspector (`header`, `toc[+]`, `scripts`, `disasm`, `ex`, `block`, `blocks`, `refs <Data> <file> <object>` resolved reference lists, each target with its object index, `particles <Data> [file]` a survey of every particle effect).

`openbg-unlock-all <Data> <registry.txt>` writes a registry with everything the game locks unlocked, for playtesters (`tools/unlock_all.cpp`): id 0 on each description locked by default, the 22 RECON DATA stats (ids 100-121) on each pilot, and every session master's starting matches (0x10063 + n); the host's arena toggle (0xffff) is left alone. An existing file keeps its other values. A playtester puts the result in their settings folder as `registry.txt` (see the Registry entry in PLACEHOLDERS.md for the folder); with a registry present the first-run Basic Training is skipped. Build it from the patched data (the default `OPENBG_DATA_DIR`) so 2.123's content is included; add-ons in `OPENBG_ADDONS` are unlocked too.

`deobj-dump scripts <file.DEObjects> <dir>` extracts a data file's script source (into your local copy only; it is the game's).

## The content editor

`openbg-editor` (`engine/editor`, spec in [docs/EDITOR_SPEC.md](docs/EDITOR_SPEC.md)) edits a
**project**: one add-on `.DEObjects` file that adds objects with fresh GUIDs. The base `Data`
folder is only read. It is built with the engine (`cmake --build engine/build --target openbg-editor`);
CMake fetches Dear ImGui (docking branch, pinned tag), and the fonts are built in from
`engine/third_party/fonts`.

```sh
engine/build/openbg-editor --data source/patched/v2123/Data              # browse; open or create an add-on from the UI
engine/build/openbg-editor --data source/patched/v2123/Data ~/Mods/MyMod.DEObjects   # straight into an add-on
```

Without `--data` it asks for the Data folder once (remembered). Settings, recent add-ons and the dock
layout live in `<user data>/openbg/editor` (`layout.ini`; Tools > Reset Layout restores the default).

**Step by step**
1. **Point it at the game.** Choose the 2.123 `Data` folder. Only the 65 files' headers are read at
   start (about 20 ms for the 28k objects); a file's objects are read on a background thread the
   first time something in it is shown, and kept.
2. **Browse the base game.** The main window opens straight away with **no add-on open** (nothing is
   created for you). The Content Browser's left side has the base game **By Type** (Pilots, HARs,
   Arenas, Tournaments, Images, Meshes, Sounds, Music, Scripts, Descriptions, Values, Particles,
   Materials, Animation, Scene, Other, with counts) or **By File** (every `.DEObjects`, expandable
   into its folders). The right side shows tiles (thumbnails for images, pilot photos and
   description icons, made a few per frame and cached; a class icon otherwise) or a list; the Type
   filter and the search box work across all objects. Every base tile has a **BASE** badge; add-on
   objects have **NEW**.
3. **Look at anything.** A click selects it and fills **Details**: class, GUID, file, index, flags,
   sizes, extended data, the fields the editor decodes (descriptions, pilots, images, values,
   sounds, behaviors), parent and children, **References** and **Referenced by** (clickable; the
   base game's reverse index is built on a background thread the first time it is needed), and the
   raw chunks as hex. A double-click opens a viewer tab: images (fit / 1:1, R G B A channels),
   Behavior scripts (read-only, syntax coloured), sounds (waveform, Play / Stop), HARs (the robot,
   animated, drag to turn), base pilots in the pilot editor **read-only**. Meshes and music show their
   data but no preview yet. In By File, a double-click on a folder goes into it.
4. **Open or make an add-on.** File > Open Add-on, File > Recent, or the welcome card in the viewport
   (Reopen <last>, Open, New, recent list). File > New Add-on asks where to save and writes the empty
   add-on there. File > Close Add-on returns to browsing.
5. **Make a pilot.** Base content is read-only: the original game cannot override a base object
   (FINDINGS 430-437), so you copy it. Right-click a base pilot > Copy to Add-on, the Details
   button, or the banner in the read-only pilot editor. Without an open add-on it first asks which
   one (recent add-ons, Open..., New...); nothing is written until you choose. The copy (fresh
   GUIDs, listed, unlocked, named "<Name> Copy") opens in the pilot editor. Content > New Pilot does
   the same from a pilot you pick.
6. **Edit, save, test.** Edit the pilot's tabs, Ctrl+S to save, F7 to validate, F5 to launch the
   game with the add-on (below).

- **This iteration:** the shell (menus, document tabs, toolbar, Place / Viewport / Outliner / Details,
  Content Browser, Output Log, Validation, Script Console, status bar) and the **pilot editor**:
  Content > New Pilot copies a base pilot (its description, bio and photo) with fresh GUIDs, listed and
  unlocked; the tabs edit name, sex, photo (PNG or BMP import, cropped and stored as an uncompressed
  256 x 256 `Image\Standard`; colours are weighted by alpha, so a cut-out keeps clean edges), bio, listed / locked flags, casts, the four attributes, the 31 AI
  traits and the three paint colours. The preview shows the photo, or the robot posed and painted in
  the pilot's colours (the viewer's fighter code, `app/fighter_model.*`); the photo is shown whole, as
  Choose Pilot shows it. Ctrl+S saves, Ctrl+Z undoes.
  Tournaments and HAR variants have their own editors (below); arenas and Play are the world side.
- **Validate** (F7) runs the §7 checks that apply (rules 9-10: current VMC2 and the last compile's errors, a click opens the script at the line); rules only the original 2.123 enforces are warnings.
- **Launch Game** (F5) writes the add-on to `<user data>/openbg/editor/launch/` and starts `openbg`
  (next to the editor, or `OPENBG_GAME`) with `<Data> --addon <file>`; its output goes to the Output Log.
  `openbg --addon file.DEObjects` (repeatable) and `OPENBG_ADDONS` (paths separated by `:`, `;` on
  Windows; read by every program's `de::World`) load add-on files after the `Data` files, in that order.
  In normal play `openbg` also loads the player's mod list first (`mods.txt` and the `mods` folder in
  the settings folder, which the launchers' mod screen edits; `src/de/mods.*`): an explicit add-on
  replaces a listed mod of the same file name, `--no-mods` skips the list, `--mods <file>` reads
  another one (also in screenshot and headless runs, which otherwise skip it, as they skip the
  registry). `openbg --addon-info <file>` prints what an add-on adds, a `<kind>\t<name>` line per pilot,
  robot, model, arena and tournament description (exit 1 when it is not an add-on). Format and
  precedence: [launcher/README.md](launcher/README.md#mods).
- **Scripted runs** for screenshots and checks: `--new-pilot Lucas:Jetta`, `--open-pilot Jetta`,
  `--tab 0-4`, `--preview photo|robot`, `--photo file.png`, `--pilot-set KEY=VALUE` (repeatable: every
  field of the opened pilot, `ed::set_pilot_field`: `name`, `sex`, `bio` (`\n` breaks), `listed`,
  `locked`, `visible`, `power`, `agility`, `endurance`, `focus`, `colour1-3=r,g,b`, `weight1-3`,
  `trait.<GetStat name or label>=level[,variation[,wave]]` (the level a number or its word),
  `traits-from=<base pilot>`, `cast+=` / `cast-=<cast>`; the Script Console's `set KEY=VALUE` does the
  same on the open pilot), `--content <type>`, `--base-content`,
  `--browse-file <stem>`, `--open-base Class:Name`, `--select-base Class:Name`, `--copy-base <pilot>`,
  `--select <object>`, `--level`, `--save`, `--launch-game`, and `--screenshot out.png [--frames N]
  [--size WxH] [--scale S]` (a hidden window, 1600x1000 points at 2 pixels per point by default).
- `editor-tests` (ctest `editor-pilot`) checks the base content index (object counts per type),
  reference decoding and behavior source, new pilot -> edit every field -> photo import -> save ->
  reopen (then the engine's own readers on the add-on), every `--pilot-set` key and the values it
  refuses (and the engine's reader on the result), the alpha-weighted photo resampling, and copying a
  base pilot into a chosen, existing add-on with nothing written before the add-on is chosen or saved.
- **Tournaments** (Content > New Tournament): pick a base tournament (Single Player's ten that run a
  BMaster) and a name; "Blank ladder" starts with one match instead of the base's. The copy holds the
  description, session master (and its ExcludePilots / PlayerPilots values), sub-session handler,
  both classes and behaviors and the Choose Match panel, under a folder with an `OpenBG Tournament`
  Value\String: the editor's model (JSON), so the original game ignores it. The ladder is read from
  the base scripts: the standard calls (`SubSessionActivateSlot`, `AddPilotQuote`,
  `SetIntroMatchCommentary`, `SetNextMatchName`, drop-ons, `AddUnlock`...) become form fields, the
  rest of a match goes into its user block, and the base's other methods (PlayerWon conversations...)
  are kept as they are. Every form change regenerates `BMaster` (the shipped template: the enum, the
  finals, a lose-branch line after `/*PreDestroyLastSessionInsert*/`) and `BSubSession` (FINDINGS 521);
  Compile (or Save, when a class's VMC2 is stale) builds VMC2 with `vm::compile_class` against the base
  game, read once on a background thread (`ed::ScriptCompiler`, about 700 MB). "Play from match"
  saves, compiles and runs `openbg --addon ... --launch "<name>" --start-match <n>`.
- **HAR variants** (Content > New HAR Variant): a base robot's whole fighter file (`<Robot>.DEObjects`,
  ~190 objects), its Description\Creature\Fighter and its FighterModelDescriptions are copied with
  fresh GUIDs; references of classes with no known layout go through the reference grammar
  (`ed::guess_map_reference_chunk`). New paint job copies the base model (~20 MB of meshes and
  images) so RGBMain / ReflectionMask / Bump can be replaced. Script constants rewrite the
  behavior's `final` line and Compile (or Save) rebuilds the fighter's classes (FINDINGS 527);
  `--har-constant NAME=VALUE` (repeatable) sets one in the HAR made or opened at start-up.
  `--har-script patch.bgs` (repeatable) applies a script patch to the HAR's behaviors
  (`ed::parse_script_patch`): sections as the object view writes them, `// ---- behavior <name>`
  choosing the add-on's copy of that behavior, `// ---- members` appending to its members,
  `// ---- state|method <qualified name>` replacing a method or adding it under its parent; then
  `--compile` (or Save) rebuilds the classes. A mod keeps only its own code this way, not a copy of
  the base robot's script (`mods/shadow/script/shadow.bgs`).
  `--har-help pages.txt` (repeatable) adds or updates in-game Help topics from a pages file
  (`ed::parse_help_file`, docs/EDITOR_SPEC.md §5.6: `== <path>` under a base topic such as
  `6. HAR (Robot) Reference`, then `title:`, `image: picture|base:<name>|file.png`, `page:`, the text);
  the HAR document's Help tab (`--asset-tab 7`) loads, exports and edits them (`mods/shadow/help.txt`).
- More scripted options: `--new-tournament "<Base>:<Name>"` (`blank=<Base>:<Name>` for a blank ladder),
  `--open-tournament <Name>`, `--new-har "<Robot>:<Name>"`, `--open-har <Name>`, `--asset-tab N`,
  `--asset-select N` (the tournament tree's row: a match index, -1 settings, -2 ending, -3 branches,
  -4 unlocks; the HAR's sphere), `--compile`, `--tournament-set KEY=VALUE` (repeatable, on the
  tournament made or opened: `name`, `choose-text`, `listed`, `locked`, `ai-difficulty`,
  `unlock+=<pilot, robot, arena or tournament>[:text]`, `match+=<name>`, and `match.N.name`,
  `.description`, `.intro`, `.arena`, `.ai-offset`, `.win-commentary`, `.lose-commentary`,
  `.opponents=<count>`, `.opponent.K=<pilot>[,<robot>]` (`random` or empty for a random one),
  `.pre-quote+` / `.win-quote+` / `.lose-quote+=<slot>:<text>`, `.pre-quotes=` (clears); N and K from
  1). `editor-assets-tests` (ctest `editor-tournament`,
  `editor-har`, `editor-help`: a HAR's Help topics from a pages file, checked through the Help screen's tree) copies North American Open, edits it (also through every `--tournament-set` key), regenerates (a user block survives), compiles,
  validates, saves, reopens and checks the engine's description reader and the VMC2 change
  information; and makes Jaguar Mk2, edits stats, spheres, inputs, a constant and a paint job, and
  checks `read_fighter_stats` and `fighter_models` through `OPENBG_ADDONS`. `EDITOR_ASSETS_OUT=<dir>`
  keeps the add-ons (for `openbg --addon`).
- **HAR General and Paint tabs:** General's Choose Creature section edits the title, text and picture
  Choose Creature shows (the first change copies the base's ControlCreator, title, picture and text
  into the add-on); the picture imports from a PNG or renders four poses of the selected paint job.
  Paint lists the paint jobs (the preview draws the selected one), imports or exports each image and
  makes a new one from the selected one's model, base or add-on. Scripted: `--har-paint "Job"` (a new
  paint job), `--har-paint "Job:RGBStatic=file.png"`, `--paint-job N` (the selected row),
  `--har-title`, `--har-text`, `--har-picture file.png|render` (these act on the HAR opened, made or
  imported at start-up), `--har-anim Sequence[@t]` and `--har-yaw deg` (the preview's pose, paused
  at t), `--har-pilot <name>` (the preview's and rendered picture's colours: the preview's colour
  list has the demo colours and every base pilot's). `openbg-fight --model <paint job>`
  fights with that paint job; `openbg --highlight <name>` makes the choosers highlight it first.
- Memory: files stay in memory once read; browsing every image in the game reads most of `Data`.

**Arenas and play in editor** (`editor/app/world_*.cpp`, `pie.cpp`, `editor/core/arena.*`):
- Content > Open Arena, or a double-click on an arena description or environment, opens it in the
  viewport. Only the files the arena reaches are read (`ed::arena_files`: its file and what its GUID
  pool reaches, about 16 files; `de::World`'s filter), on a thread. RMB-drag looks, with WASD / QE
  to fly (wheel: speed); MMB pans; Alt+LMB orbits; the wheel dollies; F frames the selection; W / E
  pick move / rotate. The Outliner groups the tree (Gameplay: spawn points, pickup spawners,
  hazards, surfaces, force affectors, death volumes, nav areas and their links; Environment:
  lights, cameras, all objects).
- **Variants.** Copy to Add-on (viewport, Place panel, Content menu) copies the description (with
  its icon) and the whole environment tree into the add-on with fresh GUIDs, plus the arena's
  FightingSurfaceCollision mesh (the floor is looked up by name in the arena's file); the
  description's resource points at the copy. References are remapped by class layout where the
  engine's readers fix one (`kClassLayouts`), else by the content grammar only when its parse is
  unambiguous; every chunk of every shipped arena copies (a Desert variant is about 4.8 MB, mostly
  the actors' mesh children). Editable: name, players, listed / locked (Details on the arena),
  actor positions and yaw (gizmo with 10-unit / 15-degree snapping, or Details), light colour and
  intensity, spawn points and pickup spawners added (Place: a copy where the view looks) or removed
  (Delete; the object leaves the tree, Ctrl+Z restores it). Arena checks join the Validation panel:
  spawns on a fighting surface, spawns against max players, nav net connectivity.
- **Play** (Alt+P) runs the game's Last Man Standing session in the selected viewport, the open add-on
  loaded as `--addon` would (written to `<user data>/openbg/editor/pie/`), only the files the match
  reaches unless "Load all game data" is set. Play Mode (toolbar) picks robots, pilots (add-on pilots
  too), AI or idle dummy (no session: the editor spawns both), difficulty, game type and wins. The
  keyboard reaches the game only while the viewport has focus (arrows, A/S/Z/X, Space, Shift, C); Play
  focuses it, and a hint shows when another panel takes focus.
  Pause, Step (one 20 ms frame), speed, Eject / F8 (free camera, click a fighter to inspect it),
  Esc or Stop. Debug: hit (blue) and attack (red) spheres, nav net and AI targets, full energy.
  An add-on pilot's attributes reach its running fighter at once; anything else on the next Play.
  **Simulate** is the same match with every fighter on its AI and the camera ejected.
- Scripted runs: `--arena <name|stem>`, `--variant`, `--select-node <name>`, `--move-to x,y,z`,
  `--light-colour r,g,b,intensity`, `--camera x,y,z,yaw,pitch`, `--layout 1|2|4`, `--shading 0|1|2`,
  `--play`, `--simulate`, `--play-ticks N`, `--replay` (Stop and Play again), `--eject`,
  `--inspector`, `--debug hits,nav,energy`, `--play-robot <name>`, `--play-opponent <name>`, `--play-pilot <name>`,
  `--play-opponent-pilot <name>` (base or add-on pilots).
- `editor-arena-tests` (ctest `editor-arena`): the arena list, Desert's tree (16 spawn points, nav
  links resolved, checks pass), a variant -> description, spawn moved and duplicated, light recoloured
  -> save -> reopen, and the engine reading the saved variant: same counts, and for 431 copied
  objects the engine's own readers (components, nav links, cube faces, lights, materials) reach the
  base's targets or their copies.
- Known limits: arena scripts' globals still name the base arena's objects; hazards and nav links
  cannot be placed yet (imported props can, below); a light's colour edit shows on dynamic geometry
  only (static geometry is lightmapped). The viewport and the game draw an add-on arena from the
  add-on itself, only that arena's environment branch, so one add-on can hold several arenas.

### 3D models: glTF import and export

The editor reads and writes glTF 2.0 (`.glb`, or `.gltf` with its `.bin` and images; spec
[§5.5](docs/EDITOR_SPEC.md#55-3d-model-import-and-export-gltf)). CMake fetches cgltf (v1.15, reading)
and stb_image (JPEG textures; PNG goes through the editor's own decoder); the writer is our own.
`engine/editor/core/gltf.h` is the shared reader / writer (a plain scene: nodes, meshes, materials,
decoded images, skins, animations, extras), `model_export.h` turns DE content into it and
`model_import.h` turns it into add-on objects. Scale: 10 DE units a metre (a robot is ~30 units,
3 m); an export records it in `asset.extras.de_units_per_metre`, so a re-import is exact.

- **Export:** right-click an object in the Content Browser > Export to glTF..., or File > Export
  Selected to glTF...: a `Mesh\Standard` (a primitive per material, `extras.de_stages` with every
  MultiStage stage, images as PNG), a `Mesh\LODSwitchingMesh` (LOD0.. nodes), an actor (a prop with
  its children), an arena (`Description\Environment` or its environment: the drawn meshes under
  `Visual`, and `Collision` / `Death` / `JumpPad` / `Spawn` / `Pickup` / `Navigation` collections) or a
  robot (`FighterModel`: 3 LODs skinned to the animation bank's channels, every sequence as a 1 s
  animation). Exporting then importing an unmodified mesh gives back its vertices, faces (order,
  adjacency, smoothing groups), materials, stage settings, UVs and pixels.
- **Import:** File > Import 3D Model... or drop a `.glb` / `.gltf` on the window. The Import dialog
  walks through Source (prop or arena, name, units, up axis; for arenas the template arena whose
  lights, sky, music and cameras the new one takes, and the nav net), Contents (each node and what it
  becomes: Visual, Floor / Wall / Kill collision, Death volume, Jump pad, Spawn point, Pickup
  spawner, Ignore; pickups and launch directions), Materials (stages, textures, sizes as stored) and
  Review (format checks: u16 vertex / face limits, power-of-two textures up to 1024, spawn count,
  pickup names, collision present), with a turntable preview (visual meshes textured, collision and
  gameplay tinted by role). Importers add pages through `register_import_step` (`models.h`).
  - A **prop** becomes a folder with the prefab actor, its mesh, materials and images; the Place panel
    lists it under Imported Props and places copies (sharing the mesh) where the view looks.
  - An **arena** is built from collections named `Visual`, `Collision` (by material name: `floor`,
    `wall`, `kill`), `Death`, `JumpPad` (`extras.impulse` = launch direction), `Spawn` and `Pickup`
    (`extras.pickups` = names such as `EnergyBoost`): a node under a node of that name, or with
    `extras.de_collection`. In Blender, parent objects to empties of those names, or export with
    "Full Collection Hierarchy". Floors and walls become one fighting-surface mesh affector; death
    meshes Grudge Match's death box sized to them; jump pads Desert's launcher; spawns and pickups
    Grudge Match's; a navigation net is generated over the floors (areas where a robot can walk to
    each neighbour, at most 64 areas and 256 links). The new arena opens in the viewport, plays in
    the editor and with `openbg --addon`.
  - A **robot** (a file with a skin; or Kind: Robot) becomes a new HAR variant of the chosen base
    robot with the file's model (§5.5 "Built: robots"). Source picks the base robot, "Match <base>'s
    size", facing (from the skeleton, or mirror and turn by hand), the floor and the paint (the
    model's own colours, or the pilot's by material). **Bones** maps the base skin's bones to the
    file's joints (Auto picks a preset: Mixamo, Rigify, Unreal, Biped, Generic; then the skeleton's
    shape); each row has a searchable joint list, how it was found and a confidence; a click on a
    joint in the preview gives it to the selected bone. **Animations** names file animations as
    sequences (the rest are the base's, retargeted). **Hitboxes** lists the spheres (`Sphere:<name>`
    empties in the file move them). The preview shows the new robot beside the base with both
    skeletons, in the bind pose or playing any sequence. The new HAR opens in the HAR editor (its
    preview draws the imported model) and the bone mapping is saved as
    `<add-on>.assets/models/<name>/mapping.json` for re-imports.
  - The source file is copied to `<add-on>.assets/models/<name>/` so the import can be redone.
- Scripted runs: `--import file.glb [--import-kind prop|arena|robot] [--import-name N]
  [--import-template <arena>] [--import-base <robot>] [--import-pose <sequence>] [--import-paint Name=image.png]` (straight in; `--import-dialog` / `--import-step 0-3` show the dialog
  instead), `--place-prop <name>` (with `--arena`), `--export "[file/][Class:]Name" --export-out
  out.glb`. Example: `openbg-editor --data <Data> mods/Box.DEObjects --import arena.glb --import-kind
  arena --import-name "Box Arena" --arena "Box Arena" --play`.
- `editor-gltf-tests` (ctest `editor-gltf`, no game data: reader / writer round trip of a generated
  scene; `editor-gltf-import`: a base mesh exported and imported back equal, Jaguar exported with
  skins and animations, a generated crate prop, a generated box arena imported, saved and read by
  the engine with its spawns on the floor and its nav net connected). `editor-gltf-tests --samples
  <dir>` writes the generated `prop.glb` and `arena.glb`.
- `editor-har-import-tests` (ctest `editor-har-import`): Jaguar exported and imported back onto
  Jaguar (vertices, binds, rest and poses equal), a generated humanoid with unknown joint names and
  other proportions (mapped by shape) onto Jaguar, a Mixamo-named rig onto Katana (an animation named
  by hand), each checked posed in every sequence (limbs along the base's, no stretching past the
  base's; planted feet still and on the floor, the throw grip kept), with a second paint job, new
  and left-out spheres and its Choose Creature panel, validated, saved and read by the engine; and
  Gargoyle-named box rigs with and without wing joints (the wings the file's, or Gargoyle's moved);
  and paint by material (two materials sharing one atlas, `de_paint`, metallic, an exporter's packed
  image not taken for the mask, a second paint job split the same way).
  `editor-har-import-tests <Data> --check file.glb <robot>` prints the same measures for a model of
  your own (mapping, stretch, limb directions, planted feet, throw grip).
  Paint by material: a Blender material's custom property `de_paint` (-1 its own colours, 0-2 one of
  the pilot's three) reaches the import as glTF `extras` (export with Custom Properties on), and its
  Metallic becomes the reflection; the Materials page shows and changes each material's choice.
- Mods: `mods/` holds add-ons made with the editor, each with its sources and a `build.sh` (see `mods/README.md`). `openbg-editor ... --batch [--frames N]` runs the scripted options without a window and quits, for build scripts.
  Shadow, the 2097 robot (`mods/shadow`), comes from the user's model `blender/shadow-model.fbx` (an
  untextured, unrigged AI-generated mesh): `blender -b --factory-startup --python
  mods/shadow/blender/prepare_shadow.py -- --fbx shadow-model.fbx --out shadow.glb [--blend shadow.blend]
  [--texture file.png] [--paint-out dir] [--picture choose_creature.png] [--preview prefix]` scales it
  to 3.1 m (keeping all 5,406 triangles; `--tris N` decimates), measures Mixamo joints from its surface, weights it
  (Blender's automatic weights, on a voxel remesh when they fail on the mesh itself), paints a texture
  in its UVs (or takes `--texture`), splits it into six materials with `de_paint` and metallic, and
  writes the Stealth paint job and a Choose Creature strip; `mods/shadow/build.sh [--model]` runs it
  and imports the result onto Katana (`--import shadow.glb --import-kind robot --import-base Katana
  --import-name Shadow --import-paint Stealth=ShadowDark.png --har-picture choose_creature.png`).
  Real content: `engine/tests/scripts/make_character.py` builds a textured, skinned, animated
  character in Blender (`blender -b --factory-startup --python engine/tests/scripts/make_character.py --
  --naming mixamo|rigify --textures atlas|multi --out file.glb|file.gltf`), for importing by hand. `--samples <dir>` writes the generated rigs
  (`humanoid.glb`, `mixamo.glb`); `<Data> --keep <dir>` keeps the add-ons for
  `OPENBG_ADDONS=<dir>/HarBoxBot.DEObjects openbg-fight <Data> "Box Bot"`.

