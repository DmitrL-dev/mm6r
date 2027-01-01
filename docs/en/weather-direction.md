# Weather through the party’s eyes

**Direction plan. Contains spoilers for both investigations.** New players can start with the [guide to visits](visits.md).

### What the current code supports

Visits need modern graphics (`ModernGraphics=1`), textures, lighting and the enhanced outdoor scene. Enable `Models3D` to check hands and facial movement. Classic graphics leaves out the extra interiors and field journal. The Classic key preset is a separate choice. See the [guide to visits](visits.md) for the controls.

**From the street to the window.** [Local weather](../../src/app/local_weather.cpp) accounts for wind, precipitation, shelter and retained moisture. Eclipses change the light. Dust and fog reduce visibility. Indoors, [window glass](../../shaders/common/room_window.sh) catches a flash, rain runs down the pane and frost forms at the edges. Light and moisture keep changing during a conversation while the main simulation pauses. The glass conveys the weather outside. It does not show a live view of the street.

**Readings at the door.** Outdoors, `F3` shows or hides the live gauge. Finish any conversation or inspection and open the journal (`L`). There `F3` switches between Stories and Weather. The journal holds the [readings](../../src/app/visit_panel.cpp) from the moment you opened it, even if you switch languages (`F2`). Indoors, wind and humidity describe the air outside. Step into Meret’s wagon in the rain and check the journal straight away. Party shelter goes from 0% on the exposed step to 100% under cover. Damp clothing stays at the same reading. Close the journal to let your clothes dry. When you leave, shelter immediately returns to its outdoor value.

**A passer-by in the rain.** Watch a [resident outdoors](../../src/assets/actor_speech.cpp) walking or standing still. Cold rain lifts their shoulders. They squint and turn away from a headwind. Their eyes close briefly after a flash. These responses ease under cover. The game checks [shelter](../../src/app/local_weather.cpp) at the resident’s head. Hair and collar movement in the sketches below is still a staging idea.

**At the counter.** Bramm’s coins land one at a time and bounce to different heights on the towel. Both land with a thud when wet. Once dry, the first one rings out in silver. At Fenla’s you hear rain inside the jar, a low rumble, a breath and a click. If you let the storm out, thunder pushes the lid up from inside. The lid bounces and settles. At the click, [one drop shoots straight up](../../src/app/counter_action.h) out of the jar. At Mell’s the camera frames a honey pot and spoon. The song beyond the door and the apprentice’s voice live in the text. No animated hand picks up the coins or the spoon.

**During a storm.** The [delay before the rumble](../../src/app/storm_echo.h) starts at the flash and continues across the threshold. Each of the three thunderclaps has an outdoor recording and a muffled indoor one. [The game chooses between them](../../src/app/local_weather.cpp) when the sound reaches you. Under an awning, you hear a softer clap from the start. If the thunder begins outside, stepping indoors and back out smoothly changes the volume of the same rumble without replaying the clap.

At Rupp’s, watch the window catch the flash and the hanging spoon tremble at the thunder. Your answer can trigger the storm in Fenla’s jar even on a clear day. The next answer or `Esc` can [cut the jar sound short](../../src/app/visit_controls.cpp). Thunder outside plays on a separate channel.

Section 1 sketches a scene. Section 2 breaks down the movement. Section 3 describes the states of the models. Section 4 collects details to consider when animating individual homes.

## 1. Scene sketch at the two wagons

Let the player almost smell the rain. A wet rope and the first dark circles in the dust can do it. This table sketches a minute of play. Merging puddles on the step, the moving iron and the luminous shadow on the wall are still ideas for staging. The player can turn aside, open the journal or leave at any point.

| Time | Player action | What comes into view |
| --- | --- | --- |
| 0–8 s | Walk downwind towards the back of the nearer wagon. | Water runs off the curve of the roof. A clothes peg on a thread comes into view around the corner. Raking light picks out a cork float on the other wagon. Both carry the same postal sign. |
| 8–15 s | Round the corner and stop close to the sheltered side. | Fresh drops stop crossing the player’s face. Water already on a portrait travels from temple to chin. Between the wagons the rain still slants. Take the other side and the whole wet step comes into view, with rain still in your face. |
| 15–23 s | Look down at the sill and enter Meret’s wagon. | Two pools join along the outer lip of the step. The light in the door narrows. The heavy, wet hem of the coat stands out first, then an old scorch on the pale sleeve. Meret has one hand on her iron. She clears the edge of the board so you can unfold the sleeve. |
| 23–35 s | Walk around the coat. Inspect the seam before talking to Meret. | A bead of wax stands out on the left shoulder in profile. From the front a row of buttonholes shows through the slit. Pull the threads and four folds draw up in sequence. One last drop falls from the cuff. The sleeve stays short after the inspection closes. |
| 35–43 s | Talk to Meret. | She slips a finger through the hole in the sleeve. The plum brings a smile. After a short pause her eyes move to the paper on the door. The change from a family memory to a debt comes across with the sound off. |
| 43–52 s | Step outside and stop between the wagons. | The wind has eased. The wet float still gleams. On the thread under the eaves the water has gathered in a single drop. A few drops fall from the roof into a puddle. Portraits return with moisture still on them. If the weather held during the visit, the rain outside continues in the same direction. |
| 52–60 s | Speak to Runa first, then try her lamp. | Runa holds out both palms. Drops fall in turn from two fingers on her left hand. Her right stays dry. In the next shot, try moving the luminous shadow of the handle across the wall just before the lamp moves. |

If the party saw the strange ice elsewhere first, Runa is already talking about the boundary. Start with the lamp in its present state and skip the opening riddle. On a clear morning the thread and the float cast different shadows. The mail coat stays wet. It arrived that way.

## 2. What drives the motion

### Approach and shelter in the proposed scene

`airflow` points where the drops travel. East is +X and north is +Y. Turning your head changes which side of a face or object you see. The wind keeps its direction in the world.

- In a headwind the first response on a portrait or a passer-by is in the lashes, then a lock of hair at the temple and a loose collar. Walking downwind, a person gathers the back of a coat. A crosswind leaves one cheek sheltered. In the lull the person picks up their work again.
- Water can pour off an awning while it is dry beneath. Use the actual `exposure` at head height. The step in front of the wagon is open to the sky. An ordinary doorway may have no overhang. Try both sides of each roof edge. Also test standing still under a roof while the wind changes direction.
- At the threshold, preserve the direction of wind and sunlight relative to the door. In the strip of window light, damp skin catches the light as a head turns. Further inside, a dark, dull patch remains. A draught lifts a light quill by the opening. The heavy book and dishes at the far end stay still.

### How a moment unfolds

Use these timings as starting points. Try them at a walk, at speed, standing still and with a line of dialogue open. Weather follows world time. A short gesture may finish while a line is displayed. Pausing the game holds the gust in place. On resuming, avoid playing back missed flashes in a burst.

| Event | First sign | Follow through |
| --- | --- | --- |
| Wind rising | Water ripples, then we catch the underside of a loose sheet of paper. | Hair and thread stir in the first fraction of a second. Half a second later the line pulls taut. The heavy float swings through the bottom of its arc last. Give it one diminishing swing in the lull. |
| Rain starting | A drop pits the dry dust. Two drops meet on skin. | Shelter governs new impacts. The old trail depends on `damp`. Wood darkens along the grain, cloth grows heavy from the hem up. Water stops dripping from a sleeve, the shoulder dries, the seam dries last. Allow for time spent indoors. |
| Cold deepening | An exhalation briefly hides the far side of a collar. A porter slips a sleeve under the load. | Use temperature, wind, humidity and dew point. Cold metal dulls first. Then grains of ice lodge in recesses. Frost survives one break in the clouds. In warmth, beads of water remain where it melted. |
| Heat and airborne dust | A distant slope fades. A trader turns a scoop edge-on to the wind. | In dust, a brief squint and closed lips. Hair sticks to a damp forehead. Behind the wall, the trader wipes away sweat. A pale rim of dust remains on dry cloth. Wet ground keeps loose dust down. |
| Lightning | A highlight hits one side of a face and the curve of a glass at the same instant. | Try a blink 0.06–0.10 s later for someone who saw it. Thunder and a rattle of dishes come later. Without a strike distance avoid implying precise ranging. Keep the camera still and the text legible. |
| Fog lifting | A nearby dark door frame emerges first. | Then a second door, finally the distant roofline. In fog, rely on a large silhouette, a tapping sound or the movement of a resident by the door. Save fine lettering for close range. |
| Sunset, cloud and dawn | A long strip of light crosses from a nail to a notch on the scope. | Cloud shadow softens the highlight. Diffuse skylight keeps relief legible. At dusk a face retains warm light on the hearth side and a cool edge by the window. At dawn the metal above the sill catches light first. |

On a clear night the moon supplies a directional glint. At new moon, a silhouette against the sky can be enough. Aurora colours the upward rim of a helm. A rainbow needs the right light, droplets and viewing direction. During a solar eclipse direct light falls first, revealing the lamp’s own flame at the window. During a lunar eclipse the moonlit side changes. Local fire and the state of the clue persist.

### Weather on HUD portraits

With modern graphics, the [party and hireling portraits](../../src/ui/painter.cpp) share the outdoor sky. The [portrait shader](../../shaders/portrait/fs_portrait.sc) picks out warm tones on the cheeks below the eyes. Cold and heat bring different colours to them. Heat can also give the brow a sheen.

Turn across the wind in rain. The downwind side of the picture catches less fresh rain. Under full cover, fresh drops stop. Water can still run down the sides of a wet face while it [dries](../../src/assets/atmosphere.cpp). This part of the effect fades as `damp` falls from 0.85 to 0.45. Frost weakens it. The shader uses the stronger of fresh rain and runoff for each moving glint. It draws a pattern for each seat without tracking individual drops.

### Faces, text and silence

With modern graphics, watch the four hero portraits on the outdoor HUD when lightning flashes brightly ahead. In a natural pause between expressions, a hero with a neutral face may [blink once](../../src/app/local_weather.cpp). The eyes close 60–100 ms after peak brightness. The delay varies by face and party slot. The HUD shows the hero’s original closed-eye picture (expression 13) for 125 ms. Sleep, death and other conditions keep their own portraits. A grimace of pain or any other expression interrupts the blink immediately. Pausing cannot repeat the response. Entering a house or switching to Classic graphics cancels it.

The portraits respond even with `Models3D` off. A [passer-by’s eyelids](../../src/assets/actor_speech.cpp) move on the 3D model itself. During a visit the outdoor interface gives way to the speaker in the room. Eik turns an ear towards a noise. Rupp looks for the speaker’s lips.

With `Models3D` on, visit the same speaker by day and at night in a room where you can see a side window from the counter. Watch the cheek nearest the window when lightning strikes. As the speaker turns, follow the glint of the window in the eyes.

The 11 residents with clues have **86 weather lines in 44 greetings**. All 34 greetings after an investigation ends distinguish rain from thunder. Speak to Fenla again in the snow, or to Bramm and Mell in the rain. Each has two lines that depend on your earlier choice. Including general observations, the three collections have 258 bilingual weather lines. Flags select the greeting first. The [visit controls](../../src/app/visit_controls.cpp) then check conditions in priority order. For each condition the greeting’s line takes precedence over the resident’s general one. When rain and thunder coincide, `thunder` comes before `rain`.

Save outside before meeting Tann or inspecting any clues. Use that save to compare all three answers in rain without thunder. Split the feather (`2`) and Runa offers to split the roof (`halves`). Leave Tann the luck (`3`) and Runa wonders where to dry her trousers (`pockets`). Her gesture stays the same. If you take the noisy luck (`1`), visit Meret. In `buckle` she wonders how to cover her entire rain-slick yard with a sheet.

In the rain Meret recalls a key on a shelf, a letter by a sleeve or ink on a rota. In a storm the same outcomes bring back her old shutters, a worry about the letter or the day everyone picked her to carry the mail. Watch where she looks in conversation and inspect the objects afterwards. She describes reaching for the shutters in words. At Nel’s, once both banks are safe, the broken handle is visible. Nel tells you about reaching for it in fog and catching thin air.

A single line stays above the greeting until the next answer. Switching languages changes only the translation. Weather leaves the choices and their numbers alone. There is no aside during an inspection or a continuation through `next`. See the [JSON example and weather priority](visits.md#how-the-weather-brings-back-a-choice) to add an observation.

For example, in [Through the Wall](../../ui/stories/neighbours.json), Old Wirt knows his pine by its sound in fog. Roan sends pupils home in pairs. Fenla keeps a whole lane in a jar. Luff hears a strike before he brings his hammer down. One such detail is enough for a shot.

### Where the host directs their attention

Across the two investigations, 87 lines of dialogue and 14 inspection lines use `look`. The host turns to the party (`player`), an object (`clue`) or aside (`away`). The host may be out of frame during inspection. Eight more nodes in the neighbourhood stories use `counter` to frame the work surface. The next reply can bring the speaker back into view.

In `pilot.cold`, `pilot.halves` and `pilot.pockets`, `wet_left` places two drops on Runa’s left hand, one by her middle finger and one by her little finger. They fall at different intervals and keep falling straight down once they leave her hand. Perrin recalls losing his drumsticks (`drum.loud`), Nelda asks how to price missing cloth (`moth.copy`) and Orma recalls a request for half a loaf with crust all round (`oven.shares`). All three show their empty hands with `palms`, without drops. The table below gives the reason for each glance. Some of the work described in dialogue remains in the text.

| Host | First occasion | What the decision changes |
| --- | --- | --- |
| Meret | In `wet` she asks you to mind the board. In `buckle` she tells you to cover the buckle. In `hint` she looks towards the coat. | In `filed` she watches the salvaged sleeve. In `paid` she looks aside as she slips off the little key. In `signed` she seeks a witness’s eye. |
| Rupp | His head stays down in `spoon`. Only in `stamp` does he feel the footfall and turn to the speaker’s lips. | In `tug` he checks the tension in the cord. In `two` he turns aside as he gives his daughter the dawn watch. With `attention` set to `lips`, aim below the eyes only when attending to the player. |
| Tessa | Her glance in `office` gives away the blotting paper. | In `found` she avoids your gaze when she admits silencing the apprentice. In `answer` she looks straight at you and takes on the accounts herself. |
| Lynne | In `work` she shows where to knock. | In `caught` she watches your reaction to the bill. She turns aside at the memory of the fire in `why` and finds a place for her signature in `baker`. |
| Tiva | In `sight` she checks that the visitor has both eyes open. | In `send` she looks to the scope. In `wait` she looks away, leaving the pass unanswered. |
| Runa | In `cold` she waits for you to choose a hand. In `palm` she catches your reaction to the melting flame. | In `north` she waits for shadows by the wall. In `south` she looks at the lamp and recalls the notches on her boat’s rail. In `cross` she shares a joke with the rescuers. |
| Ors | In `key` his look asks for quiet. In `notch` he notices a foreign mark. | In `give` he turns aside at the mention of his son. In `lost` he seeks someone to take his key. Only in `hand` can he let himself look away. |
| Ivna | In `entry` she indicates the twin lights. In `split` she waits for you to steady the handle. | In `lost` she looks at the broken socket. In `cross` a blow of the axe draws her attention away. |
| Eik | In `entry` he hears footsteps. In `heard` he leans towards the cup of ice. With `attention` set to `sound`, turn his ear to the source. | In `south` he listens to the chain at the lock. In `both` he hears whispering under the stove. His eyes should never track a hidden object. |
| Grai | In `tool` he looks away from the key. In `secret` he meets the player’s eye. | In `out` he lowers his eyes as others disclose his name. In `own` he promises to speak for himself and holds your gaze. |
| Nel | In `strangers` she watches the locked lever. In `joined` she waits for the party to decide. | In `save_n` she checks the stop. In `save_s` she turns from the darkened north. In `save_b` she notices your tiring hands and helps hold the lever. |

## 3. Eleven objects that carry a memory

The 11 clues in [The Last Post](../../ui/stories/last_post.json) and [The Thawing Shadow](../../ui/stories/thaw.json) have 31 phases selected by saved flags. The tables list them in the order checked in `clue.appearance`. The first match takes precedence over any temporary `pose` during inspection. With neither, the object keeps its original appearance. `specimen` combines the story and resident IDs. `prop` supplies the type. Weather can affect an exposed surface in any phase.

The choice sets flags immediately. The [object model](../../src/assets/furnishing_clues.inc) shows the saved result on the next visit. For example, when Ors hands over his key, the cup of ice stays at the inspection point. Check that the imprint is visible in low light and that the player can examine the cup again from the same side.

### The post

| Object | Where to look | Visible changes, highest priority first |
| --- | --- | --- |
| `last_post.washer` · `coat` | The cuffs and the shelf below the hanger. | `end_open` a dark scorch ring and a letter. `end_quiet` a key on the damp shelf. `end_bond` a folded sleeve and a sheet peeking out of the mailbag. `coat` one sleeve is gathered into folds. |
| `last_post.bell` · `bell` | A brass spoon hangs above the water. | `daughter` two pairs of boots by the bowl. `board` a cord runs down to the floor. `knock` a peg and socket with three notches. Ripples spread across the water when the state changes. |
| `last_post.ledger` · `ledger` | The raised edge of the blotter. | `ink` the opposite edge is up now, revealing a blot and a forked pen stroke. Tessa supplies the date. |
| `last_post.barrel` · `barrel` | The brace at the false bottom. | `tapped` the brace tilts and a bill with lines of writing shows beneath the false bottom. The conversation gives both amounts. |
| `last_post.glass` · `scope` | The marks on the two rings. | `reserve` a cap covers the scope. `signal` a glint pulses. `focused` the marks line up. The dialogue describes a sled and a crossed-out sack. |

### The crossing

Ors, Eik and Nel have the northern rooms. Runa, Ivna and Grai have the southern rooms. The first matching `effects` row sets the state of each bank. In `warm` the usual lighting remains. In `dark` a side light goes out. In `frost` and `lost` the glass frosts over even in warm weather. In `safe` the frost recedes. The player can see how the crossing went before speaking to anyone.

| Object | Where to look | Visible changes, highest priority first |
| --- | --- | --- |
| `thaw.pilot` · `lantern` | The brass ring and the side pane. | `forger` a dark panel with a mark on the brass. `border` ice and drops on the ring. In `safe` finger streaks show on the thawed glass. In `lost` it freezes over. |
| `thaw.lock` · `ice` | The key frozen in a cup. | `end_south` a deep, dark keyhole. `lock` the missing key has left a green imprint in the ice. `notch` the key sits near the surface with a mark on its bow. |
| `thaw.kiln` · `lantern` | Two lenses in brass rings. | `end_north` cloth frozen beside the empty ring. `kiln` one lens is gone, the other still in place. `splice` a green wedge under the southern lens. |
| `thaw.echo` · `lantern` | The tongue at the rim of the lantern. | `echo` a hood covers the wick. `beat` three notches on the rim and a moving brass tongue. In `safe` the hood is off and the tongue moves again. In `lost` it is covered in frost. The text gives the rhythm. |
| `thaw.forger` · `ice` | A six-spoked wheel. | `end_cross` six green strokes below the wheel. `end_north` six frosted loops. `end_south` a faded tag. `catch` a brass loop by the rim. The text describes the initials and the six beds. |
| `thaw.switch` · `lantern` | The beacon handle and shutters. | `end_cross` a broken handle and two dark streaks on the glass. `end_north` northern stop and six red dots. `end_south` southern stop and sooty cloth. `split` both shutters open. `joined` one shutter open. |

For Runa and Eik the final room state takes precedence over an extinguished side light. At the beacon `split` requires `joined`, `echo` and `forger`. With both shutters open the choice still lies ahead. A line of dialogue describes a missed beat. The handle stays in place and the player can try again.

## 4. Fifteen places, forty-three residents

The addresses and door tokens here come from the game. Movements and details of daily life are ideas for staging. For example, you can see a spoon beside Mell’s honey. A bee landing on it would be a new animation. Map names omit `.odm`. Check the [local weather](../../src/rules/weather.cpp) where the player stands. A wall can shield a face from rain while the wind blows straight off the marsh around the corner.

Beside each name are the resident ID and a personal token on the right doorpost as seen from the street. The token stays put through every decision. From a distance look for its shape. Moving along the wall reveals the material. The sign helps locate the house. Examine the actual clue inside.

### oute3 · Two wagons and a wager on luck

- **Meret Wick** (`washer` · clothes peg and thread) shakes water off her bad hand with a flick of the elbow. In dry weather we see how carefully she presses the scorched cuff. After the agreement several lengths of lining hang above the board for the first time.
- **Runa** (`pilot` · float on a line) pauses while a drop runs uphill on her chart. When both camps make it out, the wheel of her boat remains in the wagon. If only the north escapes, two chairs stand by the wall to wait for the shadows.
- **Tann Goosefoot** (`luck` · goose foot) holds out two fists. Choose the noisy one (`1`). A tuft of white down appears on Tann’s left palm, on your right. It [lifts off](../../src/assets/actor_speech.cpp) with a honk 0.48 seconds into the line. The cross-draught at the window at that instant sets its sideways drift. Later gusts and language changes leave the flight unchanged. On your return, the text describes a goose in a red ribbon, every other egg or a wooden horse with a chewed ear.

### oute2 · The counting house

- **Tessa Ink** (`ledger` · split pen and inkwell) blows on the paper to dry it, then realises her breath is putting moisture back on the cold page. Anyone who has seen the impression will notice how her palm covers the split pen.

### oute1 · A table by the window

- **Vey Ash** (`runner` · sealed envelope) pins a flying sheet with her pen. Against the light we see three attempts at another person’s name. After confessing she pronounces her own name. If the secret is kept she counts the laundry. After the joint pledge she mends a torn corner of her appointment letter.

### outd3 · A damp workshop and a mirror

- **Hella Baste** (`stitch` · curved needle with a red loop) slips a measuring loop round a wet sleeve, leaving room for shrinkage. Return to see patterns for school bags, curtains for a wagon or the runners’ measurements laid out in daylight.
- **Inna Two-Pins** (`mirror` · shard of mirror and two pins) wipes the mist from a mirror. Her reflection is still sewing. A note of thanks under a cloth, a late smile in the glass or two buttons on the cuff recall the choice.

### outd2 · A working morning

- **Enko Lead** (`crew` · worn child’s shoe) tips out one child’s shoe. Sand falls on his palm. A request for a common kitchen leaves a steaming pot at the dock. A decision to divide the money leaves separate shares in linen.
- **Grai** (`forger` · open tongs) holds the key towards the forge and snatches it back when his mother’s face appears in the metal. If everyone survived, a chain on his ankle or a newly set nose recalls who gave his name.
- **Mell** (`swarm` · woven beehive) waits for the rain to settle the swarm on the felt. On a return visit a bee comes back for a drop of honey or crawls along the rows of names on a guest list.
- **Ansel** (`hour` · cog with one clock hand) shuts out a gust and listens for the extra tick. Later his wife reaches for his hand in the silence or the clock calls everyone to lunch twice.
- **Siela** (`stone` · pebble in white wool) traces the edge of a wet stone in the dust. Later white pebbles surround the outline, the stone wears a cap of moss or a child’s pocket sags under its weight.
- **Perrin Vale** (`drum` · crossed drumsticks) catches his heel in his hand after thunder rolls. On the next visit there are buckets left over from a false alarm or a wooden spoon hanging in place of the drum.

### outd1 · Along the shore

- **Tiva Lens** (`glass` · scope with two rings) keeps her other eye open to hold the horizon in fog. On returning she is watching the pass or guarding the last of the light.
- **Eik** (`echo` · brass tongue on a plate) rests his fingers on the table to tell a shutter tapping from ice breaking. After the crossing he recognises the squeak of a shoe, listens to a loose chain or smiles at two children bargaining beneath the stove.
- **Ketto** (`lasso` · double knot) tests a wet knot with his teeth. After the proposal one hand releases the loose end or a loop lies around a second pillow.
- **Issa** (`paint` · oval paint palette) shades her canvas from low sun to show the gap in a grin or the turn of a head the widow recognised at once.
- **Dove** (`spice` · a pepper pod and three peppercorns) puts a lid on a jar as dust blows into the shop. Later a peppercorn rolls off a dish after a sneeze or we hear coins knocking together in a boot heel.
- **Hask** (`chart` · fish spine and tail) holds down the corners of his map with fish bones. In the grandson’s revision we see a safe passage or a family of monsters with room for the little one.

### outc3 · Water in the house and on the marsh

- **Rupp Nett** (`bell` · hanging spoon) sees the flash. The thunder passes him by until the floor moves. Recall the earlier conversation by whether he sleeps with both boots off or keeps a heel by the taut cord.
- **Ivna** (`kiln` · two green lenses) turns the scorched edge of the dark cloth outwards. If both banks made it, she comes to the door each time Ors misses a log with the axe.
- **Stenn the Reed** (`reed` · three reeds) hears his nickname from the fog over the reeds. Answer and it comes back in his own voice. Otherwise five wet finger marks appear outside the window.
- **Aunt Pella** (`stair` · child’s bare footprint) goes over a child’s muddy footprint on the table with charcoal. In the morning a reed sticks out from under the pillow or planks in the yard show how an old dog crossed the ditch.
- **Ulla Three-Pots** (`supper` · pot on a handle) lifts a lid, briefly revealing a guest in profile through the steam. On returning we find a clean bowl or a green coin underneath it.

### outc2 · A yard beyond a brick wall

- **Lynne Stave** (`barrel` · two staves under an iron strap) feels the hollow stave through her knuckles. After speaking up she scratches her name beneath another signature and leaves her hammer across the open seam.
- **Nel** (`switch` · shutter with a lever) cups a hand under the lever. If the player misses the beat, she catches the handle before it hits metal. After the decision, look for paper full on both sides, a little shoe or the marks of two hands on a broken shutter.
- **Molla** (`cradle` · pinned swaddling cloth) tries out a name at the door in time with the rain. On the next visit keep the view at the threshold. From inside the mother answers to “Fenn” or two heads turn at “Molla”.
- **Neri** (`rent` · paintbrush in a pot) hauls in a pot of paint on a wet rope. A portrait of the landlord, a ship or a field of stars appears on the brick wall. In the version with the ship, a white cloth hangs inside the window in reply.
- **Bramm** (`counterfeit` · balance with one coin) covers the coin with his hand until the thunder passes. In the quiet that follows, the apprentice tests a coin at supper or tries out little scales bought with his first wages.
- **Velvet Nelda** (`moth` · moth on a scrap of cloth) holds a sleeve against the window and the hole becomes a moon. On the next visit a silver patch returns the light or a chain shows through a whole constellation of holes.

### outc1 · The Snow Bell

- **Burl Sprig** (`sled` · curved runner) strips frost from the reins. The change in the post shows up on the harness and sleigh. Look for an extra bench for passengers, a bell returned to its owner or a broom for steering.
- **Ors** (`lock` · chipped cup) tries to chip the ice quietly. Two small hands behind his back draw attention to a sleeping child. When both banks are saved, an uneven glass made by his son casts a river of light across the wall.
- **Old Wirt** (`pine` · carved pine offcut) listens to a pine plank frozen on one side. A customer wears down his heels or gets a raised coffin lid. After the crossing, find six spoon dents in the wood, a lid for a missing man or a saw mark on the plank spared for the village.
- **Fenla** (`storm` · sealed jar) asks what to wrap thunder in. Choose `3 → 3 → 2` to hear rain, thunder and a breath, then watch a drop shoot up from under the lid. The text describes the hands taking turns on the lid, a cap on the jar and a scorched stocking. Her account of the crossing comes through a seventh jar, a cough in a bottle or the breathing of two camps under one roof.
- **Roan** (`chalk` · slate and chalk) shields a slate or an owl sign from wet snow. Behind him the back of the plank bears the names of travellers, Lenn’s signature or a list of households with a separate line for the mule.
- **Luff** (`bellows` · forged ring and filings) blows air through a notch in a breastplate with his bellows. The apprentice imitates the whistle on a reed or the smith scrapes out the wax to give the metal its voice back. This personal reply leads into the post and the crossing.

### outb3 · Hot sand

- **Sola Dune** (`sand` · cast of a boot sole) shields a plaster cast with her hand. Windblown sand fills a horseshoe mark on one heel. Bring the casts together to see its twin. After the pledge two apprentices’ pairs of boots stand by the door.

### outb2 · The bakery

- **Orma Crust** (`oven` · scored round loaf) turns the kneading board away from a hot draught. The next batch carries news baked into bread, a loaf set aside with an old address or little boats carved in the crust with a sail of cheese.

### outb1 · Orchard by a snowy road

- **Enda Switch** (`orchard` · tin cup on a branch) frees a tin cup from a ring of ice. After the decision, look for letters stained by apples, a low cup bearing Meret’s name or a child’s map on the lid of a cider barrel.

### outa3 · The last light

- **Dagg Squall** (`watch` · wick in a lantern ring) turns a bottle to the wind. A child’s question can be read at the very wick. Return to find a bottled invitation to dinner, a note about the number of steps or a winter’s supply of wicks.

### outa2 · The grain shop

- **Vesh Copper** (`grain` · scoop with a brass patch) runs a finger over a dusty brass patch. Tilting the measure shows how much grain the dent withheld. After the joint pledge a brass mouse weighing a scoop of grain sits on the counter.

### outa1 · A yard after the fire

- **Laska Kiln** (`burnt` · tile bearing a fingerprint) shields the sharp lip of a mug with her palm. An impression in soft clay survives firing. On a return visit, look for a white YES on the roof, a second bed by the wall or a stack of tiles with children’s handprints at the door.
- **Bess of the Crust** (`crumb` · bread crust and two crumbs) tests the draught by watching crumbs at a crack. After her move a trail leads under the door and the draught dies, or two crumbs sit one on the other like change from a house spirit.

## 5. Where two investigations meet at the forge

Luff remembers the advice about the breastplate. Once the fate of the post is known, a new question opens on the next visit. After both investigations the player can follow up. All nine combinations work in clear weather. This table recounts Luff’s dialogue scenes. The forge does not contain a separate model for each parcel, sled and passenger.

| The post | North rescued | South rescued | Both banks crossed |
| --- | --- | --- | --- |
| Closed, a hollow mallet | Children feed a woman the music of a silver spoon. It needs salt. | A woman hides an unaddressed envelope in the crack where the sound comes out. | Half a bench went for firewood. On the other half two men share a coat with their guest. |
| Secret kept, a sleigh bell | The boy with a jar rejects the seventh note. Wrong side of the river. | A familiar cough comes from beneath a tuft of wool in the bell. | A request to muffle the bell. Under a blanket at the school door the children are already waiting for the post. |
| Joint pledge, an iron-bound broom | A woman from the hospital cart sets the stroke and takes the helm. | Parcel fifteen contains no glass. It has two doors drawn on it. | One strike. A second, then a third. All along the pass the boatmen have given oars to use as sounding boards. |

## 6. Checks before release

### A test walk through the two wagons

Start a fresh game in `oute3.odm`. Approach the door and press `Space`, then point at the person or object and press `Space` again. The table gives the visible answer numbers. Press `Enter` after a line with no answers. Once the conversation has closed, use `Esc` to return to the street.

| Target | Numbers | Result |
| --- | --- | --- |
| Meret | `1` | `wet` → `hint`. The party has met her and has yet to examine the coat. |
| Coat | `2 1 1` | `damp` → `short` → `wax` → `fit`. In `short` and `wax` the coat takes the temporary pose `turned_cuffs`. In `fit` the phase changes to `coat`. |
| Meret again | `1 1 1` | `seen` → `cuffs` → `debt` → `roads`. Hella, Tessa and Vey appear in the journal. |
| Runa | `1` | `cold` → `wet`. So far, only the meeting is recorded. |
| Lamp | `2 1` | `lamp` → `move` → `palm`. Phase `border`, state `frost` on both sides. |
| Runa again | `1 1` | `light` → `isles` → `course`. The party knows where to find Ors and Ivna. |

Repeat from a fresh start. Before talking to the owners, inspect the coat through `fit` and the lamp through `palm`. Meret should open with `seen` and Runa with `light`. A change in weather may change a resident’s observation. Answer order and availability stay the same.

### Variations to check

**Two shots of the coat.** Capture `damp`, press `2` and capture `short` from the same angle. Both cuffs reveal a second row of buttonholes. A red thread runs from one cuff to the shoulder. Press `Esc` and inspect the coat again. This time choose `1` to reach `wax` with the cuffs still down. The text describes feeling the wax bead through the cloth.

1. Approach both wagons upwind and downwind. Turn in place. The direction of rain relative to the wagon should stay the same. Portraits should dry gradually under cover. Look away from the roof while remaining under it and check that shelter still holds.
2. Examine each clue before and after speaking to its owner, by day, at night and in bad weather. Check that a hint is visible from the accessible side and that the action works even in `dark` and `lost`. Leave during a gesture. Load a save made after inspecting the barrel and check that the bill is still visible.
3. Compare Eik and Rupp in similar storms. The tongue over the ice and the ripples on the water should be easy to distinguish without sound. Outdoors, compare a passer-by’s squint in a headwind and under cover. Test at a low frame rate and during a quick turn. Opening the journal should not repeat a bolt.
4. Step out after the weather has changed. Check that new moisture leaves the result of an inspection intact and that the frost of The Thawing Shadow leaves the next street in its own season. Repeat after saving and loading.
5. Play the two investigations in both orders. In each of the four Highlands homes, look for the personal response first. Check all nine combinations with Luff. Leave room for every answer number and line of text on a small screen in both languages.

The [story checker](../../scripts/check_stories.py) covers conditions, dialogue, gestures and clue phases. Check readability, framing and the timing of sound against movement in the game. Use the object states in section 3 as a reference. The minute by the wagons and the scenes at individual homes are sketches for future staging.
