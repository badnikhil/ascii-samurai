# ascii-samurai

An open-world ASCII sandbox written in C. A samurai walks a living world made of text: wind, grass, rain,
water and fire are simulated on a grid and drawn as glyphs. No objectives.

## How it works

Every frame is a grid of cells (one glyph index and one colour each) computed from a simulation that lives
in SI world space (x east, y north, z up, metres, 60 Hz fixed step, seeded). Two projections draw the same
state: an oblique top-down view and a side view, switched at runtime. One OpenGL 4.3 core pass stamps the
glyphs from pre-baked 1-bit DejaVu Sans Mono Bold atlases; the CPU never writes pixels in the window path.

The simulation has one root (`src/sim.c`): it owns the state of every system (clock, terrain, wind, grass,
bodies, what is solid, stars) and steps them in one fixed order. Physics always integrates real seconds; the
calendar runs 60 times faster (one game day in 24 real minutes) from 06:00 on the summer solstice through all
four seasons. The sim knows no view, so its state hash is the same in both views and at every zoom.

## Build and run

Needs gcc, SDL2 dev (`pkg-config sdl2`), Python 3 with Pillow (bakes the atlases once), OpenGL 4.3 (3.3
works with a warning). Run everything from the repo root.

    make            # release build -> ./game (bakes assets/atlas_*.raw on first run)
    make run        # play, fullscreen 1920x1080 per settings.cfg, on the RTX 2050 (PRIME offload);
                    # if the NVIDIA context cannot be made it falls back to the Radeon with a warning
    make run-igpu   # the same on the Radeon iGPU
    ./game          # in a window it takes the NVIDIA card by itself when its driver is there;
                    # __NV_PRIME_RENDER_OFFLOAD=0 ./game asks for the integrated one
    ./game --windowed --hud full       # a window with the full debug HUD
    ./game --view side                 # start in the side view
    ./game --view world                # start in the 3D view
    ./game --scene pins --debug        # posts, a pen and a pyramid: stones that collide (keys 1 to 4)
    ./game --scene core --debug        # a named scene with the debug HUD and the debug keys on;
                                       # an unknown name prints the list of scenes

`settings.cfg` (key=value) holds the framebuffer size, cell size, cells per metre, fullscreen, the start
view, the seed, how nights look (`night=dark|readable`), the feature toggles (`combat=0`) and the key
bindings. Command-line flags override it for one run. It is your own file: git ignores it, and there is
none until you change something in the pause menu's settings (see "Settings file").

## Keys

In the two flat views movement is in world directions: W is always north. In the side view that is into the
screen, and S is towards you. In the 3D view W is away from the camera, which always looks the same way.

| Key | Gamepad | Action | `settings.cfg` name |
|---|---|---|---|
| W A S D / arrows | left stick, d-pad | walk north / west / south / east | `move_north` `move_west` `move_south` `move_east` |
| Shift | right trigger | run while held; tapped twice and held: sprint | `run` |
| Space | A | jump | `jump` |
| J | X | draw the sword and cut; again for the next cut; birds near by take off | `attack` |
| K | Y | shake the blood off the blade and put it away | `sheathe` |
| E | B | at the house of the lane: slide its door open or shut, inside kneel down by the fire; at the water: pick up a loose stone (hold and let go F: it skips); at a river after dark: set a lantern on it; at a garden pond: sharpen the sword | `interact` |
| E at the boat | B | at its side or its bow: she steps in and takes the oar. Then W rows ahead, S backs water, A and D turn, Shift rows harder; E in the shallows: she steps out, and it stays there | `interact` |
| E at the bell | B | near its rope: she goes to it and takes it; hold E: she hauls the beam back, the longer the harder; let go: it strikes, and she catches it as it swings back. A walking key lets go of the rope | `interact` |
| F | right shoulder | throw a stone the way you last walked; hold for up to a second to throw harder | `throw` |
| Y | | take the longbow off her back, or put it back; also in the saddle, but not in deep water or with the sword out | `archery` |
| F (hold) with the bow | right shoulder (hold) | an arrow out of the quiver, on the string and drawn; let go and it flies, the faster the longer it was drawn. She aims where you last walked, at a straw target or the cord of a lantern when one is there; while she draws, the walking keys turn her aim: on for farther, back for nearer, left and right | `throw` |
| E with the bow | B | beside a fire or a lit lantern: light the tip of an arrow; beside an arrow that sticks: pull it out | `interact` |
| C | left shoulder | hold it and press J: one low level cut, for grass; alone it does nothing yet | `crouch` |
| X | left stick click | at the door and the fire of the house: the same | `sit` |
| B | | bow, standing and with the sword away; people near her and the tame deer bow back | `bow` |
| G | | flash step: at once some three metres on, the way she is turned; again after 0.6 s; not in the air or in deep water | `flash` |
| O | | at the battery of five tubes on the shore of the lake, with the sword away: she lights the next shell; its form changes from one to the next (chrysanthemum, peony, willow, ring, two colours); after dark the village comes out to watch | `firework` |
| U (hold) | | no rain: she holds her sword straight up to the sky and calls it: a gust, the clouds close, a bolt comes down to her blade and it pours; it rains on for 15 s after she lowers it. Let go before the bolt and the clouds go again. It rains, hers or not: she sweeps the blade down and aside and ends it: the rain thins out, the clouds open from above her outward, sun or moon come back, thunder rolls away far off. Let go before the sweep is through and it rains on. `./game --take rainend` shows it | `call_rain` |
| I | | while rain falls, hers or natural, and her sword is drawn, she points the blade ahead and a bolt of lightning strikes the tallest thing that way within 30 m (26 degrees to each side of where she faces): a tree bursts and its crown burns until the rain puts it out, dry thatch catches at the ridge, a banner's pole splinters; with nothing standing there it hits the ground 14 m ahead, which steams and keeps a black star. Without rain, in the saddle or with the sword away it does nothing. `./play lightning` shows it, `./game --take lightning` plays it by itself | `send_bolt` |
| V | Back | switch view: top-down / side / 3D | `view` |
| Mouse wheel | | 3D view: nearer, farther; Z changes between the usual distance and a close one | |
| Z | right stick click | zoom, cycling the zoom from the settings (20 m across by default) -> twice as wide -> twice as close -> back | `zoom` |
| Q (hold) | left trigger (hold) | 3D view: the camera sinks behind her and looks up to the sky; let go and it comes back | `look_up` |
| M | | map: the whole island from above, and back; what grows where, the paths and nine numbered places, with a legend; a height line every 10 m; a red mark with a blinking frame shows where she is; always in the light of noon | `map` |
| N | | 3D view: showcase. The graphics go off, and each press brings one back with its name; after the last one all is as before. With Shift: one step back. Pictures a second stand in the corner | `showcase` |
| F1 | | debug HUD, cycles off / compact (fps + frame ms, top right) / full panel (frame, CPU, GPU, view, world, key legend) | `debug_hud` |
| F11 | | toggle fullscreen | `fullscreen` |
| Esc | Start | pause menu | `pause` |
| | | quit (no key; also in the pause menu) | `quit` |

A tap acts once and a held key does not repeat, at any display rate.

To rebind, add `key_<name>=<key>[,<key>...]` lines to `settings.cfg`, for example `key_jump=j,pad_a`.
The listed keys replace the action's keys, a key taken from another action leaves that action without
it, and `none` leaves an action without keys. A key line that cannot be read prints a warning with its
line number and that action keeps its default keys; the game still starts. Keys are named for their
place on a US keyboard: `a`..`z`, `0`..`9`, `f1`..`f12`, `space tab escape enter kp_enter backspace lshift rshift
lctrl rctrl lalt ralt up down left right comma period slash semicolon quote lbracket rbracket minus
equals backslash grave`, and on a gamepad `pad_a pad_b pad_x pad_y pad_back pad_start pad_lstick
pad_rstick pad_lshoulder pad_rshoulder pad_up pad_down pad_left pad_right pad_ltrigger pad_rtrigger`.
`pad_deadzone=0.24` is the part of the stick's travel that reads as centred (0 to 0.9).

### Debug keys

They work only when the game was started with `--debug`; otherwise they are not bound at all. The F1 panel
shows the scene, the clock, the day of the year and how high the sun and the moon stand, and lists the keys.
A game key that you bind to a debug action (`key_debug_pause=w`) does nothing in a game without `--debug`.

| Key | Action | `settings.cfg` name |
|---|---|---|
| P | pause, go on | `debug_pause` |
| . | while paused: one step (1/60 s) | `debug_step` |
| , | slow motion, a tenth of the speed, on / off | `debug_slow` |
| [ ] | an hour back / forward | `debug_hour_back` `debug_hour_forward` |
| - = | a day back / forward | `debug_day_back` `debug_day_forward` |
| T | time scale of the calendar: 60 (default) -> 600 -> 1 -> 60 | `debug_time_scale` |
| R | rain: light (1 mm an hour), steady (4), a downpour (20), none; each comes within 20 seconds, the clouds first | `debug_rain` |
| F5 to F8 | go to the scene's places, as many as it has | `debug_place_1` to `debug_place_4` |
| 1 to 4 | the scene's own keys, if it has any | `debug_scene_1` to `debug_scene_4` |

The hour, day, time scale, place and scene keys also work while paused: each press then runs one step. They
are part of a recording (`--record`), so a played run makes the same jumps, also without `--debug`. While the pause
menu is open no debug key works. A scene may begin on a day and hour of its own; `--start DAY:HOUR` wins over it.

### Adding a scene

1. `src/scene_<name>.c` defines `const SceneDef scene_<name>` (see `src/scene_core.c`; the fields are explained
   in `src/scene_list.h`).
2. One row, `SCENE(<name>) \`, in `src/scene_list.c`, directly under the slot of the system it shows.

The Makefile finds the file and stops if a scene has no row; `make test` runs every scene in the list.

## Camera

The camera goes with her: while she runs she stands a little back from the middle, so more of what lies
ahead shows, and when she stops she eases back to it. `look_ahead=10` is how far, in % of the screen (0 to
20; 0 keeps her in the middle); the settings screen has it too. A jump does not move the picture (closer than
about 44 cells per metre it does: there she would leave the screen), and in the side view the horizon passes
over bumps instead of following them. Z glides to the next zoom. V leaves her feet where they are on the
screen while she is on the ground; then the picture slides until she is at her place in the new view.

She is drawn on a grid of her own that moves with her (`ViewOut.hero`), so neither she nor the ground shakes
on the screen at any display rate. The camera is no part of the simulation.

## The 3D view

The third view (V, or `--view world`) looks down on the same world from high above, always the same way, and glides
after her; W is up on the screen. The camera comes nearer while her sword is out or once she has stood for four
seconds, goes back while she runs, and gives a little at a hard blow (`camera_near`, `camera_far` and `blow_kick`, also in
the settings screen; 0 switches each off). It never turns. After a turn of the mouse wheel it stays where you put it,
until Z brings it back to the usual distance. Everything in it is made of characters on black: those of the ground stand in level
rows, those of her clothes lie on the cloth and move with it, and the light picks each of them. `--scene lane` is a
corner of a village by night, made for this view.

Koi swim in the pond of the lane: they come to her when she stands at the edge and flee when she runs or a stone falls.
On still, mild June evenings fireflies come out over the grass, most of them near water and trees.

    ./game --scene lane --view world --start 172:10.5       # koi by day
    ./game --scene fireflies --view world                   # a meadow on a June evening
    ./game --scene fire --view world                        # a campfire and torches at night
    ./play bow                                              # straw targets behind the village, for her longbow
    ./play folk-alive                                       # six villagers on the street: B bows, 1 lights a fire
    ./game --take folk-alive --view world                   # the same morning as a short film
    ./play logs                                             # cedars on a river bank, to be cut into logs
    ./play rooffire                                         # a lantern, a street and a thatched house to shoot at
    ./play village-fire                                     # a windy dusk: fire crosses the street and the village fights it
    ./play evening                                          # the village at dusk: jars, a trunk for the horse, a lantern, a pine
    ./play shatter                                          # clay jars by the village well, a stone lantern under a leaning pine
    ./play snow-world                                       # the village snowed in: cut the pine, mind the roof
    ./play bell                                             # the temple bell in the snow: haul the beam back and let go

    ./play paper                                            # a lit house: J slits its paper doors and the light falls out
    ./play fog                                              # mist over the river at sunrise

| Option | Meaning |
|---|---|
| `--detail auto\|full\|light` | work for the graphics card; `auto` picks `light` on graphics built into a processor. Also `detail=` in `settings.cfg` |
| `--place NAME[:EAST:NORTH]` | on the island: she starts at the village, pond, ford, beach, bamboo, shrine hill, forest, pass or north shore, so many metres from its middle, or on the shore of the waterfall (`waterfall`; a few seeds have none). `./play beach 17 rain` does this in plain words |
| `--wind EAST:NORTH` | hold the wind at so many metres a second, where it blows to |
| `--orbit YAW:PITCH:DISTANCE` | hold the camera there: degrees and metres |
| `--turn DEGREES` | with `--orbit`: go round her, degrees a second |
| `--showcase N` | begin at step N of the showcase (key N): 1 is the plain picture; its name stays, for stills |
| `--look-off NAME[,NAME...]` | leave out parts of the picture, to see what each does; a wrong name lists them |
| `--film FILE` | with `--headless`: write every frame to FILE as PPM pictures, for example a pipe to ffmpeg; slow time after a hard blow is in it |
| `--depth_of_field 0` | everything in the 3D view is sharp; else what is much nearer or farther than she is goes out of focus, as through a lens at f/1.4; also in the settings screen |
| `--motion_blur 0` | nothing fast draws a streak in the 3D view; also in the settings screen |
| `--hat 0` | she goes without her straw hat in the 3D view; also in the settings screen |
| `--blow_dim 0`, `--blow_slow 0` | a hard blow does not darken the world, does not slow time; also in the settings screen |
| `--camera_near N`, `--camera_far N`, `--blow_kick 0` | how much nearer and farther the camera goes by itself, in %; no push at a hard blow |

The shaders are in `assets/look/` and are read when the game starts.

### Logs, splashes and burning trees

J fells a young tree. With the sword out, turn to the trunk that lies there and press J again: she stoops and the
blade parts it where it passed, by the same energy rule as a standing tree. A blow that is too weak leaves a cut that
the next one goes on with. What is cut off has no boughs: it rolls down a slope, floats with nine tenths of it under
water and drifts with the current. A crooked log comes to rest on its bend. Whatever falls into a river or a puddle
splashes by its weight and speed: an arrow, a log, a trunk that comes down across a puddle. A burning lantern goes
out in water with steam. Trees burn: a green one is hard to light, and a crown that lies on the ground catches within
two seconds, also from a burning arrow shot through it. The leaves burn away and the trunk stays, black.

    ./play logs
    ./game --take logs

### The boat

A flat-bottomed river boat of cedar, 4.3 m long and 170 kg, lies at the shore of the lake on the side of the village;
`./play boat` stands her beside it, and `./game --take boat` shows it by itself. Real buoyancy worked out at 60 places
of its bottom carries it: empty it draws 6.7 cm, with her in it 7.9 cm; it tilts and rocks as she steps in, leans with
every stroke, drifts with the wind and lies on the ground where it is too shallow.

The one long oar over the stern is a foil that she swings to and fro: what the water does to its blade drives the boat,
about 1 m/s, 1.4 m/s with Shift; let go and it glides until the drag of the water has stopped it. Its bow and the blade
make waves in the same field of waves as her legs do, drops fall from the lifted blade, and boat and woman are mirrored
by rays followed through the finished picture. The bow and the sword stay put away in the boat, and rain that falls
into it is only seen.

    ./play boat
    ./game --take boat

### Clay and stone

`./play shatter` stands her at dusk before three clay jars full of water. J draws the sword; C held + J is a low level
stroke that goes through all three. A jar cracks in spokes and rings round the place of the blow, a harder blow leaves
more and smaller shards, and she kicks through them. 78 litres run out of each, downhill over the ground, fill the
hollows, mirror what stands there and put out fire on the ground. Jars by the houses hold water, rice (it falls into a
heap that feet flatten) or nothing (it rings), and by the storehouses sake jars stand one on three. With the bow (Y,
hold F, let go) she aims by herself at a jar that holds something, and out of the hole runs a jet as fast as Torricelli
says, slower as the level falls; a second arrow goes in lower. No blade cuts the stone lanterns by the paths, but a run
into one, a horse or a felled tree brings one down in its four parts, and the cap may crack in two.

    ./game --take shatter

### The rope bridge

The rope bridge hangs over the gorge below the waterfall, 21.5 m from post to post and 6 m over the water. Two foot
ropes carry 59 cedar planks, with two hand ropes above them and 58 ties between the hand ropes and the foot ropes.
It has 244 points of mass and 357 links, worked through with 24 short steps in each step of the simulation. It sags
where she stands, and every footfall presses on it. A run makes it buck, wind sways it, and planks tilt under a foot
beside the middle. When it swings hard she lays her left hand on the rope. On planks wet with rain she goes slower.
A horse stops before it with its head up.

To try it, walk to the middle of the bridge and then run (Shift). From the bank, turn to a rope and press J:
the hand rope parts first and the bridge twists. Press J again and she stoops and cuts the foot rope below it,
and the planks spill to that side. Do the same at the other post and the bridge swings down across the gorge:
planks break off, splash and float away. An arrow (Y, then hold F) that hits a rope parts it, and a burning
one chars it so that it parts some seconds later. If she is on it when it goes, she falls into a pool
under it and swims; nothing hurts her.

    ./play rope-bridge
    ./game --take rope-bridge

### The longbow

`./play bow` stands her thirty metres before three straw targets. An arrow weighs 28 g and leaves the full draw at 55 m/s;
gravity, the drag of the air and the wind do the rest, so it falls 1.5 m on thirty metres. Wood holds it, stone throws it off,
paper lets it through, a cord is cut, water swallows it. One that burns lights dry grass, wood and banners, but not in the
rain. It hits nobody. She draws it the long way of kyudo: both hands up over her brow, then down and apart until the string
is behind her ear. Four short films of it play by themselves:

    ./game --take bow-hands
    ./game --take bow-target
    ./game --take bow-lantern
    ./game --take bow-fire

### From the saddle

H whistles for her horse, E mounts it and gets down, the walking keys steer, Shift is one pace faster, back is slower.
At a canter or gallop it leaps by itself over what lies low, up to 1.3 m: a trunk, fence, bucket, or narrow stream.
Too high or too slow, it slides to a stop before it. Hooves throw up water in puddles and shallows; in deeper water it
walks. Y takes the bow in the saddle too; hold F and it keeps its line while the keys move the aim. The arrow flies
with the horse's speed added. E lights it by a flame, no faster than a walk. `./play horse3` has all of it in one lane:

    ./game --take horsejump

### Houses burn

With a burning tip she aims by herself at the nearest thatched roof. In `./play rooffire`: Y takes the bow, E at the
lantern beside her lights the arrow, hold F two seconds and let go. Hold U for rain, which puts it out, and
wet thatch hardly catches. Fire under the eaves (burning grass, fence or banner) lights a roof too.

The straw burns through in about 22 seconds a place. The rafters come to light, break and fall in with sparks, then
paper and board walls burn from the top down, while posts and plaster stay as a black frame. Whoever is inside runs
out. Tiled storehouses do not burn. Burning goes some forty times faster than in truth. As a film:

    ./game --take rooffire

Fire goes on to other houses. The hot air over a burning roof lifts burning straw, the wind carries it off, and where
it lies on dry thatch for some three seconds that catches; wet thatch does not. The heat of the flames alone lights a
roof within some seven metres. So the wind says where it goes, and in a calm it mostly stays with one house.

A burnt house is a ruin: rain falls in, one can walk in through burnt walls, the black posts stay solid. Women and
strong men of the village run to the well, fill a pail and throw it on the edge of the fire that they can reach, or
on the next roof before it catches; a pail wets some three square metres of straw. They do not go near flames and
give a roof up when most of it burns. A burning rafter that falls into a puddle hisses and goes out.
In `./play village-fire` the wind blows along the street: Y takes the bow, E at the lantern beside her lights the
arrow, hold F two seconds and let go; hold U for rain. As a film:

    ./game --take village-fire

### Snow that lies on things

Snow lies on pine boughs, roofs, rails, her hat and shoulders, and the horse's back. Boughs hang lower under it; a
cut or an arrow in the trunk, or a gust of more than some 6 m/s, makes them throw it off and spring up. A felled tree
throws the rest up as its crown lands.

The snow of a roof slope slides when its weight pulls harder than it holds, about 104 N/m2 for a night's snow of
15 mm of water on 45 degrees, and a tree that crashes down near by shakes it loose. It comes down in lumps and leaves
a heap under the eaves that slows her. Hearths melt a patch on the roof and open fires a ring on the ground. When she
has stood for two seconds she shakes herself as she sets out. What a bough and a roof hold are estimates. No new key:
J cuts, Y and F shoot.

    ./play snow-world
    ./game --take snow-world

### Birds

A flock of 22 sparrows feeds where the village street is bare, two pairs of crows sit on ridges, lantern posts and pines, and
a heron fishes in the shallows of the lake. Somebody who walks up puts them up: sparrows within some 3.5 m, crows 5 m, the
heron 12 m. A drawn sword counts three times as far. So do a horse, a tree that comes down, thunder, the bang of a shell, the bell close by, and fire: crows
circle over a burning house. They see where an arrow goes before it flies, and nothing ever hits one. In heavy rain sparrows sit
under the eaves and crows in the pines; at night all of them roost and the heron stands still.

A bird flies by the power of its wings, its weight and the drag of the air: it beats its wings to climb, glides down, leans into
a turn and flares to land. A flock keeps apart, goes the same way and stays together.

    ./play birds                               # they feed before her: walk up to them, or J
    ./play birds --place pond:26:1 --orbit 165:9:12     # the heron: walk up, and it goes off over the water
    ./game --take birds                        # she walks through the flock, and it settles on a ridge beside her

### Paper doors that are cut

The lit windows and doors of the village are paper on a lattice of thin bars, two leaves to a bay.
Her blade (J) slits the paper along the line in which its way crosses the door, and cuts the bars
and the frame on the way for the energy that their wood costs. Between two bars the slit opens
like a lens and its edges curl out and stir in the wind. The lamp in the room shines out through
every slit on her and on the street, and in mist one sees the beam in the air.

A corner that is held by neither groove any more, as between two cuts that cross, drops out. An
arrow leaves a small hole and sticks in the wall behind, a stone a ragged one. A burning arrow sets
the paper on fire, and the fire is up the door within some seconds. Rain soaks the paper, it goes
dark and the slits gape. The door of boards can be cut too, and what still hangs in its grooves
slides on when somebody opens it.

    ./play paper          # before a lit paper door at night: walk up to it, J, and J again
    ./game --take paper

### Fireworks

A shell flies by its weight and the air and bursts where it stops rising. Every star, trail and puff of smoke is a
character. The colours are those of the salts: strontium red, barium green, copper blue, sodium yellow, charcoal gold.
Each burst lights the village, the grass and the people in its colour, with shadows; the lake shows it. The bang
comes a second later for every 343 metres. On the evening of day 365 the village is out from 21:00, and from 23:00 to
midnight (a minute of play) a show runs by itself that ends with five shells.

    ./play fireworks
    ./game --take fireworks

### The temple bell

At the edge of the village a bronze bell hangs in an open tower, 1.15 m across and 2.6 tonnes by its own form. It has
no clapper: a pine beam of 60 kg hangs beside it on two ropes of 2 m, a pendulum of 2.8 seconds. She hauls it back by
up to 73 cm, as far as 260 N of pull hold it, and lets go: it comes with 1.5 m/s and strikes with 72 J. The bell rocks
by less than a degree. Its deepest tone, 120 Hz, is that of a bronze ring as thick and as wide as its lip; two of
them, 0.45 Hz apart, beat, and it rings for some 45 seconds.

A ring goes out from the blow and is seen where snow, rain or mist is in the air; it runs at 24 m/s, slower than
sound, so that one can see it arrive, and moves more than true air would. Snow slides off the roof of the tower and
falls from the boughs, lanterns and cloth swing, puddles tremble, deer look up, and the people of the village stop,
turn to the bell, and in the evening some bow. On the last night of the year one of them strikes it, 108 times at the
most, until dawn.

    ./play bell
    ./game --take bell

## The samurai

She is 1.65 m tall with the proportions of a grown woman, and walks and runs by the mechanics of real legs: steps
as long and as quick as her speed asks for, hips that vault over the standing leg when she walks and bounce on it
when she runs, feet that stay where they are put down until they leave the ground, and a lean into every start,
stop and turn.

Her ponytail and its ribbon, the hanging sleeves, the ends of her sash and her pleated hakama are cloth and hair with
weight: they swing on when she stops, stream and flutter in the wind, billow when she comes down from a jump and stay
outside her body. In the two flat views the drawing of her is a simple one; in the 3D view she has a face,
black hair tied high and a red cloth scarf over her nose, its two ends loose in the wind, and her clothes are made of
small signs.

J draws her katana and cuts with it in one motion, level from her left to her right. The blade stays out, and each
further press gives the next cut: down across the body with half a step forward, then up again. While she runs J is
a rising cut that does not slow her. K flicks the blood off the blade and slides it slowly back into the sheath. The
hips turn first, then the shoulders, the arms and the blade; the tip reaches some 23 m/s against her body and leaves an arc
of light. The full panel (F1) shows the fastest the tip was in the last cut.

The blade meets solid things. A cut into a thick post goes in as deep as its energy pays for and sticks there; she
pulls it free after 0.4 s, or at once when she walks away. Stone throws the blade back into her arms, and a loose stone
flies off with what the blade loses. Too close to what she cuts at she steps back for the cut, and she holds the point
over what stands before her. Cut things do not fall yet, and grass is not cut yet.

    ./game --scene slash --debug              # F5 to F8: a post, a rock, stones on a wall, grass; key 1 tosses a stone
                                              # (J right after it), 2 throws one at her, 3 lays the row again

With `--debug` every scene shows for half a second where the blade cut, each step in another colour than the one before,
and a red cross where it struck something.

`src/hero_sword_moves.c` is the table of the moves, `src/hero_sword.c` plays it, `src/hero_sword_hold.c` puts the
sword in the world and her hands on it, and `src/hero_sword_draw.c` draws the sword and the arc. `src/blade_strike.c`
is the blow against solid things, and `src/cut.h` what the blade swept over in a step, for whatever is cut by it.

`./game --scene hero` is level ground at noon in a wind to watch her on (with `--debug`, keys 1 to 4 change the wind),
`./game --scene bones` the same with her skeleton instead of her body, the left arm and leg in red. Z twice shows her
close.

On the island an old man with a stick, a woman with a basket and a farmer with a carrying pole live on the paths round
the village (`src/villagers.h`). They walk as she does on bodies of their own, stand, work a little, make room, look at
her, bow back (B) and step away from the drawn sword; run into one and he stumbles, but nobody can be hurt.
`./game --scene villagers --debug --view world` puts the three beside her: keys 1 to 4 let them walk, stand, work, and
change day and night.

## How she moves

She has the weight of a grown woman, 55 kg, and only what her feet can push against the ground moves her. She answers
a key in the same step of the simulation (1/60 s), walks after half a second and runs after a second and a half. Let
go, she stops from a walk in 0.4 s and from a run in 0.9 s. A key that is only tapped is one short step of 25 cm; tapped
towards what is behind her it turns her on the spot. Shift held is a steady run, tapped twice and held a sprint. The
opposite key first slows a run on its line; held, it takes her round in a bow 1.4 m wide, and at a walk she turns where
she is. Uphill she gets slower (half her speed at 10 degrees, a quarter at 20), a slight slope down is the fastest, and
steep ones she takes with care. Where the ground is steeper than grass holds (33 degrees) she slides. Rock like that is
a wall to her: she stops before it and leans in, or goes along it when the key points a little to one side; at a run
she gets up as far as her speed carries her and slips back. In the air nothing pushes her. Stones that hit her push
her a little, and what she runs into feels her weight and she feels its.

`walk_speed=1.35`, `run_speed=4.5` and `sprint_speed=6.5` are her speeds in m/s; the settings screen has them too, and a
sprint no faster than the run turns it off. `turn_time=0.55` is how many seconds she takes to turn about; 0 is the
quickest. The full panel (F1) shows how fast she goes. `./game --scene slope --debug`
has ramps of 10, 20, 30 and 40 degrees (F5 to F8), and key 1 throws a stone at her.

## The island

The game starts in the scene `island`: one main island about 1 km across, with a few islets she cannot reach, made
from the seed at the start in about a second, grass included. The same seed gives the same island to the last bit; `--seed N`
or `seed=N` in `settings.cfg` gives another one. A ridge about 50 m high (38 to 58 m, depending on the seed) runs from
west to east, rivers have cut valleys down to the sea on both sides, and in the south a plain opens on a bay: she
starts there. She wades into the sea up to her chest and slides along deeper water. In the side view the water is in
front of her: its surface runs across her, and what is below it takes on the colour of the water, more with every metre
of depth (`src/water_draw.c`). The map (M) draws the larger streams in light blue. `--scene flat` and `--scene core`
are small level grounds for tests.

`src/terrain_island.c` lays out the coast and the ridge, `src/terrain_erosion.c` cuts the valleys, fills the pits
and limits the slopes, and `src/terrain.h` answers height, slope, normal and how much land drains through a point.

### The map of the island

`src/biomes.h` says for every square metre what it is: meadow, forest, bamboo grove, wetland, beach, rock, river bed,
pond bed, brook, path or village ground. It is worked out at the start from the land and the seed and never changes.
Nine places are found on the land as it is (`src/biome_places.h`): the village ground just north of the start, a pond,
a ford, a beach, a bamboo grove, a hill for a shrine, a wood, a pass over the ridge and the shore north of it. Paths
of trodden earth lead to all of them (`src/footways.h`): across rivers and not along them, and gently, on the default
island nowhere steeper than 20 degrees from one point to the next (on 40 of 305 islands a piece is steeper, 26 degrees
at worst); `Biomes` keeps their lines. Where home lies in a river bed she starts at the first dry point of the path.
The map (M) shows all this with a legend.
For the pond and the rivers `src/water_beds.c` presses beds into the land of `terrain_generate`, once, at the start: deep
enough that their water will stay between the banks. Where the rivers end the sea comes in.
Trees, bamboo and fresh water are still to come: until then a wood is a floor of leaves, a grove one of pale
sheaths, and the pond and the rivers are dry beds; `biomes_water_level_m` says how high their water will stand. How
dense each kind will be stands in `src/biome_density.c`.

### The village

`src/village.c` lays out a fishing and farming village on the village ground of the map, along its paths and from the
seed: eight to twelve houses with thatched roofs, two of them large, storehouses, a well, vegetable plots with fences,
racks for fish and a torii on the way to the shrine. `src/village_ground.c` makes all of it solid and says what stands
round a house, `src/village_look.c`, `village_house.c` and `village_yard.c` build it out of flat faces for the 3D view,
and `assets/look/village.glsl` writes the letters on them. The flat views show it as plain posts.

A small still thing (the bench, the cart, a bucket) is one row of the table in `src/village_props.c` and one function for
its shape beside it. From the row it is placed, drawn, solid and kept free of trees; nothing else has to be edited.
With `wood` in its row her blade cuts it (`src/wood.h`): the signboard beside the torii and the bench. `src/wood_split.c`
parts its boards and beams by the plane the edge went through, `src/wood_fall.c` lets the pieces fall, tumble and lie.
To see it: `./play village`, walk up to the signboard with W, J; or `./game --take signboard`.

### What the ground looks like

`src/ground_material.h` holds the one rule for what lies where: earth, sand below 1.2 m, wet sand at the water, rock
on steep slopes, pebbles in stream beds, and where the shape of the land does not say, what the map of the island has
there. What the ground is made of goes by the slope over one metre round a place, so rock has frayed borders and not
straight ones. `src/ground_palette.c` has the colours and the glyphs of each, `src/ground_look.c` the patterns
(crumbs, ripples, cracks, height lines, waves, and the soil in the cut of the side view), and
`src/terrain_draw_topdown.c` and `src/terrain_draw_side.c` put them on the picture. Away from the map, earth shows
height lines only where it rises by more than 12 cm a metre. A pattern belongs to a place in the world, so
`src/ground_sheet.c` keeps it from frame to frame and only works out what comes into sight.

## Grass, wind and solid things

Grass grows on plains and gentle slopes, not on beaches or rock (`src/grass.h`); a field of gusts drifts over the land
(`src/wind.h`). Posts, walls and rocks are colliders (`src/colliders.h`): she walks around them, and stones bounce off
them, off her and off each other, and pile up (`src/bodies.h`). Stones are drawn as round grey balls lit from above,
the south and the west; the map shows none. Grass bends out of the way of her legs and of stones; what treads on it
lays it flat for some hours, and a line walked again and again wears down to a path (`src/grass_bodies.h`). A stone at
rest in the grass costs hardly any drawing time. `--scene meadow`, `--scene windtunnel` and `--scene pins` show one
each; with `--debug` their keys 1 to 4 do something, and F1 hides the panel.

## Sound

You hear the wind at her ears, the grass that moves around her, each of her steps, her sword, the stones she throws,
and the island: sea, rivers, rain, insects and birds. All of it is worked out from what the simulation does at that
moment; there are no recordings.

- **Wind**: louder and higher the harder it blows past her head, also when she runs through calm air. Left and right
  are those of the screen.
- **Grass**: as loud as its tips are fast, from gusts and from her own legs. Long grass sounds lower, dry winter
  grass louder, wet grass quieter.
- **Steps**: every foot that lands, as hard as she comes down on it, on soil, grass, sand, wet sand, stone, pebbles,
  wood or water. Walking it is a heel and then a ball, running mostly the whole sole at once. Where a slope is too
  steep to hold her, her feet scrape.
- **Sword**: it slides out of the scabbard and back, and the guard clicks as it is home. The air whistles past the
  blade, higher and louder the faster its tip is; a slow move is silent. On stone the blade rings, wood knocks and
  creaks as she pulls it out.
- **Stones**: each bounce, as hard as the blow and by what they hit, another stone too; they rumble as they roll.
- **Sea**: from far a low murmur, near the shore single waves that break and hiss back, each at its own time and place.
  Wind makes them higher.
- **Rain**: a crackle of drops when it is light, a hiss in a downpour, and different on grass, soil, stone, a roof or
  a pond, whichever is near her. After it roofs and trees drip.
- **Rivers**: a rush with bubbles in it, from where the water runs. She splashes when she wades.
- **Pond**: silent, but for a rare plop; wind makes it lap.
- **Crickets** in the grass on warm nights from May to November, faster the warmer it is, silent in rain and where she runs;
  **cicadas** on hot summer days.
- **Birds** now and then, each in its season and at its hour: most at dawn, an owl or a nightjar at night, none in a
  storm. They are only heard.

`sound=0` in `settings.cfg` or the settings screen switches it off, `volume=0` to `100` sets how loud (70). It fades
out in the pause and while another window has the keyboard. Without a sound card the game says so once and goes on.

    ./game --headless --frames 1500 --wav build/x.wav    # all that is heard, as a file; nothing is played

## Pause menu

Esc stops the world where it is and opens Resume / Settings / Quit. Up / Down or W / S moves, Enter or Space
selects, Esc goes back one level (from the menu itself: resume).

Settings lists the options with their values; Left / Right or A / D changes one. Zoom, fullscreen, view, nights,
rain, what a hard blow does in the 3D view, sound and volume change at once, a new world seed "needs restart". Leaving the screen writes the values changed
there into `settings.cfg` as it is at that moment. All other lines stay as they are, also ones you edited while the
game was running, and `--windowed`, `--view`, `--night` and `--seed` stay one-run flags. If the file cannot be written, the
menu says "Not saved".

## Test, bench, stills

    make test       # every test under the sanitizer build, then the release build; then the runner's
                    # own check, the headless link check, a sanitized headless run, a run that is
                    # recorded and played back to the same grid hash, and the window loop for two
                    # seconds on an offscreen driver (nothing appears on screen); ends "test ok"
    make test ONLY=world.jump   # only the tests whose "module.test_name" contains the text
    make debug-test             # the sanitizer suite alone (release-test: the -O2 suite alone)
    make soak       # the long random play: all of it under the sanitizers, 20 times as much at -O2
    make golden     # re-record the golden hashes after an intended change of output
    make bench      # ms per system (mean, worst, budget) and the frame total against 4 ms, on the
                    # RTX 2050; the header names the renderer
    make bench-igpu # the same on the Radeon iGPU
    make stills     # headless stills at step 300: both views, and the HUD compact / full
                    # (build/still-topdown.ppm, still-side.ppm, still-hud-compact.ppm, still-hud-full.ppm)
    ./game --headless --frames 600 --view side --dump 300:build/x.ppm   # any still from the scripted run
    ./game --headless --frames 600     # ends with the sim line: seed, step, calendar, sim hash
                                       # (identical with --view topdown and --view side)
    ./game --record build/run.script              # play; every step's input is saved on exit
    ./game --headless --frames 600 --play build/run.script   # the same run again, step for step
    ./game --headless --frames 31 --menu settings --dump 30:build/menu.ppm   # the menu (or: --menu main)

Headless simulation needs no display; the GL picture tests, the GL bench lines and the stills open a
hidden window and are skipped (and say so) without one.

An input script is a text file with one line per 60 Hz step: the move and aim vectors, the throw charge,
then the actions by name (`run` = held, `+jump` = pressed this step, `-throw` = released this step). The
same seed, scene, settings and script give the same run: `--play` under `--headless` prints the same grid hash
and sim hash as a headless recording made with the same settings, view and `--frames`. In the 3D view only the
sim hash tells two runs apart: there is no grid. Recording holds half an hour
of play; past the end of a script the played input is neutral.

### Adding tests and bench lines

One new file per module, found by its name; there is no list to edit, and a name that matches no pattern
stops the build.

- `tests/test_<module>.c`: tests. The guide with an example is at the top of `tests/check.h`.
- `tests/gl_<module>.c`: tests that need SDL or the hidden GL window.
- `tests/bench_<module>.c`: bench lines. The guide is at the top of `tests/bench.h`.
- `tests/golden/<test file>.txt`: recorded hashes. When the output is meant to change, run `make golden`, look
  at `git diff tests/golden`, and say why in the commit message.

## Sun and moon

`src/sun.c` gives the sun's direction, altitude, sunrise, sunset and day length for a day of the year (1 to
365), a time of day and a latitude. `src/moon.c` gives the moon's direction, phase, lit part, light on the
ground in lux, and its next rise, highest point and set. The moon is placed from the sun's position, so the
two agree. `src/celestial.h` holds the sky geometry they share. The site is 35.0 N (Kyoto), the clock is
local solar time (the sun is due south at 12:00:00), and the moon is new at 00:00 on day 172 of year 1.

    ./game --almanac 172   # prints that day's sun and moon and exits. 21 June, new moon: sunrise 04:44:38,
                           # sun 78.4 deg up at noon, a 2 m post casts 0.41 m, day length 14:30:43
    ./game --almanac 186   # full moon: it rises at 19:15 as the sun sets at 19:12
    ./game --almanac 355   # 21 December: sun 31.6 deg up at noon, shadow 3.26 m, day length 09:47:54

## Daylight, twilight and moonlight

`src/sky_light.c` turns the places of the sun and the moon into light on the ground, in lux and with its
colour; under a clear sky 121 000 lux at noon in June, 400 at sunset, 3.4 half an hour later, up to 0.2 under
a full moon and 0.001 without one. `src/eye.c` turns that into what a person would see, and the renderer
lights every drawn cell with it. What stands in the way of the sun or the moon is the next section.

- `night=dark` (the default): nights are as dark as they are. Eyes get used to the dark in about 20 seconds
  and to the light in about one. Colours fade in moonlight; red goes first.
- `night=readable`: never darker than a bright dusk, and no waiting. The simulation is the same.

On the island it may be cloudy at any of these hours; the scene `meadow` is always clear:

    ./game --scene meadow --start 172:18.5    # day 172 at 18:30; sunset follows in three quarters of a real minute
    ./game --scene meadow --start 187:0       # full moon, midnight
    ./game --scene waterfall --view world --start 186:15.3    # a river falls over basalt columns; a rainbow in the spray
    ./game --scene deer --view world           # a herd at dawn: stand still, B, and one bows back; run, and they flee
    ./game --scene waterfall --view world --start 320:15.2    # the same in low sun
    ./game --scene meadow --start 172:0       # no moon
    ./game --scene meadow --start 172:0 --night readable

The full F1 panel shows the clock, the day, and the lux from sun, sky and moon on level ground.

## Weather

`src/atmosphere.c` holds the slow state of the air over the whole island: temperature, dew point, cloud cover, rain
rate, how far one sees, and the mean wind. Every hour of the calendar has one of seven regimes, from clear to storm.
The seed fixes them all, so the same hour has the same weather whether you played up to it or set the clock to it. The
odds in `src/climate.c` are fitted to the normals of Kyoto (Japan Meteorological Agency, 1991 to 2020): 1523 mm of
rain a year on 105 days, 4.8 C in January and 28.5 C in August. Rain falls softer than there and storms come more
often, so that half of all new games in summer meet a storm within five hours of play. A new game always opens on a
fair morning: its first twelve hours are never worse than fair. An hour before it rains out of an open sky the clouds
close and the wind rises and turns to the south-east. Below 2 C the rain counts as sleet, below 0.5 C as snow. Many
clear nights, most of them in October and November, end calm and at the dew point, where fog will lie. Clouds take the
sun and the shadows first, then make the day grey, and hide the stars at night. Clouds have no
shapes yet.

`src/rain.c` lets the drops fall in a box of 20 by 20 by 9 metres that goes with her. The rain rate gives their sizes
(Marshall and Palmer 1948), the size the speed (Atlas 1973: 2 mm fall at 6.5 m/s), the wind at their height the slant
(by eye it levels off, so that rain never lies flat), and drifting curtains make it thicker here and thinner there. One drop is there for 520 real ones. Roofs and crowns
keep them off what is below (`rain_add_cover`; so far the house and the pine of the lane, on the island only solid
things), and the eaves drip. Drops over a millimetre burst where they land. `rain_rate_at` says how hard it rains on a
spot, `landings` which drops came down last. The 3D view shows a sample of its own (`assets/look/rain.glsl`): far more
and finer drops, made on the graphics card from the rate, the slant and the map of what they fall on. In frost (below
0.5 C) no drops fall, not even with `--rain` or the key R: it snows.

`src/snow.c` says how deep the snow lies at any place of the island: the same fall everywhere, thawed by the warmth of
the air and by the sun, first on slopes that face south and last in the shade of a house; roofs keep it off what is
below, wind piles it into drifts. A clock that leaps gets the snow of the weeks before it. Her feet leave prints, which
fill as it goes on snowing, and creak in the cold. The 3D view alone shows it (`assets/look/snow.glsl`).

`src/puddles.c` keeps the water on the ground, one number for each cell of 25 cm. Rain wets the ground, what is more
runs to where the ground is lower and stands there, soaks in by the kind of soil (sand takes all of it, trodden earth
little) and dries by air and sun over hours of the calendar; far from her a place is caught up when she comes back.
`puddles_wetness_at` and `puddles_depth_mm` answer for a spot. So far only the 3D view shows it: wet earth and stone
are darker and shine towards a lamp, puddles mirror the house, the lamps and the sky, take rings, and splash under her
feet; grass hides the water below it. A hollow of a yard or a path holds some centimetres, up to its
brim; the rest runs away. After the rain puddles shrink over minutes of play. `./game --take puddles` shows them by night.

    ./game --scene lane --view world --start 200:19.2 --rain 4     # steady rain at dusk; 1 is light, 20 a downpour
    ./game --view world --place village:9.5:22.5 --start 25:17.2 --snow 2   # the village in snow at dusk (./play snow)
    ./game --scene meadow --view world --debug                     # R: more rain, and none after the hardest
    ./game --scene bamboo --view world --debug                     # the grove; F5 to F8: places, keys 1 to 4: the wind

    ./game --scene weather --debug                # the figures at the top; keys 1 to 4: worse weather, better,
    ./game --scene weather --debug --view side    # just before a rain, let it change by itself

`rain=100` in `settings.cfg` (also in the settings screen) is how often it clouds over and rains, in percent of Kyoto:
0 never, 200 at most. Only the island has weather from the start; the other scenes begin on a clear day with a wind of
3.9 m/s.

## Shadows

Whatever stands in the way of the sun casts a shadow, and at night of the moon, when it is the stronger light:
the land, everything solid, thrown stones, and she herself, limb by limb, with her hair, her clothes and her
sword. A shadow takes away the direct light only. The light of the sky stays, so by day a shadow is bluish and
never black, and under a full moon it is faint. It is as long as the light is low (a post of 2 m throws 3.46 m
at 30 degrees), sharp at the foot, and softer by 9 mm for every metre from what casts it, because the sun is a
disc and not a point. In the evening the shadow of a hill fills the valley.

    ./game --scene shadows --debug                # posts, stones, a wall, a hill; keys 1 to 4: sunrise, noon,
    ./game --scene shadows --debug --view side    # sunset, full moon; F5 to F8: start, grass, under the hill, hill top

In the side view the ground is cut open, so a shadow lies on the line she walks on and sinks a hand's breadth into the
earth under it. Grass takes shadows but casts none yet.

The graphics card works them out, for every cell of the figure grid, in a small pass before the picture
(`src/glr_shadow.c`). What casts a shadow is collected each frame in `src/view_shadows.c`; a new thing adds its form with
`shadow_add_rod` (`src/shadow.h`), and what is a collider needs nothing.

## Stars

The side view looks north, so at night the whole sky turns against the clock around a point 35 degrees up,
where the pole star would be: stars rise on the right and set on the left, a full turn in 23 h 56 min of game
time. `src/stars.c` invents the sky from the world seed with the counts, colours and crowding of the real one:
8768 stars to magnitude 6.5, and a dust of specks for the Milky Way. They come out one by one at dusk, brightest
first; a full moon leaves about 80. They twinkle, more so near the horizon, and about every three minutes a
meteor falls. Stars are drawn into a grid of their own that does not scroll, placed to the pixel
(`src/sky_view.h`), and hidden by everything that stands in front. The top-down view shows no sky.

    ./game --scene sky --view side            # dusk without a moon: the first star within ten seconds
    ./game --scene sky --view side --debug    # keys 1 to 4: dusk, midnight, full moon, winter; T turns the sky faster

## The sky

The side view shows the sky of the hour: deep blue above and pale at the horizon by day, warm round a low sun,
and after sunset the shadow of the earth climbing opposite, with a rosy belt over it. The sun has its glow, the
moon its phase, lit on the side of the sun, its dark plains, and the light of the earth on the dark part while it
is thin. Both are drawn about ten times their real size, or no phase could be read. The rest of the
island stands on the horizon as a dim outline, seen from her eyes (`src/far_land.c`), with the sea beyond it.

The view looks north, but the sun and the moon stand in the south at their highest. The southern half of the sky
is therefore folded over onto the northern one: they rise on the right, climb as high as they do in the world and
set on the left, high in June and low in December. `src/sky_dome.c` holds the colours, `src/sky_draw.c` the sun
and the moon, `src/sky_air.h` what the renderer gets.

    ./game --scene meadow --view side --start 172:4.5     # the glow before sunrise
    ./game --scene meadow --view side --start 175:18.5    # sunset with a thin moon, then stars
    ./game --scene meadow --view side --start 187:20      # the full moon comes up

## Settings file

`settings.cfg` is read at start-up, and the game starts whatever it holds. A line it cannot use prints one
warning with the file and the line, and that key takes its default:

    settings.cfg:5: cells_per_metre: "nan" is not a number from 1 to 64; using the default 16
    settings.cfg:9: unknown key "fulscreen"; line ignored

On/off keys take `1`/`0`, `true`/`false`, `yes`/`no` or `on`/`off`. Out-of-range numbers are rejected, not
clamped. A key set twice takes its last line (with a warning). A missing key, or no file at all, means the
defaults.

The first change in the pause menu's settings writes the file, with every key, what it allows and its default
in a comment above it. To start one by hand, write only the lines you want to change, for example
`cells_per_metre=12`.

`make atlas` bakes glyphs for 6x12 and 12x24 cells; any other cell size starts the game at 6x12.
