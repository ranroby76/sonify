<!-- D:\workspace\Fanan_web_hub\src\skill_3d_controls.md -->
---
name: 3d-controls
for: plugins
title: 3D controls
description: 3D looks for knobs, buttons, toggle switches and sliders: controls built as real objects (a turned knob with its skirt, grip, cap, pointer and light ring, round or a pointer with a beak, lobed, flat-sided, with a bar across it, of glass or gel with a lamp inside; a cap on its bezel that goes down and lights; a lever on its nut; a fader on its track) in materials, rendered, lit by the panel's global light and seen by its one camera. When to choose them, the 3D Gallery, make_3d_look and every setting of every kind, with recipes. Read it whenever the user asks for 3D, realistic, hardware-like, photoreal or rendered controls, names a 3D look, or a panel already wears 3D looks; read the 3d-panel skill with it before laying out the panel.
---
# 3D controls

A 3D look is a look like the others (a control wears it by its `"style"`), but it isn't drawn in layers: it's a model, built as a real object and rendered (ray-marched, with soft shadows, reflections of a studio room, a clear coat on plastics, brushed and spun metal that keep their highlights where the light is as the knob turns). The user edits them in the Plugins Creator Studio's **3D Studio** tab (the Knob Studio's sister: the same studio on the 3D looks), with the same Gallery, Export as PNG and everything else.

## When to choose 3D
- The user asks for 3D, realistic, photoreal, rendered, hardware, "real knobs", "like the picture" (a photo of gear).
- Classic hardware characters: a groovebox with black knobs and LED rings, a console with fader caps, a vintage amp with bakelite or chrome knobs, an arcade-style drum pad, a step sequencer's lit buttons.
- Shapes that say what the gear is: a pointer knob (`"form": "Pointer"`: guitar amps, vintage EQs and selectors), a bar across the top (`"bar": true`: old consoles and compressors), lobes (`"form": "Lobed"`: pedals, test gear, anything gripped hard), flat sides (`"form": "Flat sides"`: a hexagon, an octagon, a triangle).
- Light as the eye-catcher on a dark, modern panel: a glass or gel knob with a lamp inside, a lit pointer, a lens in the cap, a glow round the knob's foot. One of these on the hero knob (or on all of one kind) is plenty.
- Not for flat, modern, minimal or cartoon panels: there layered looks (make_look, the knob gallery) fit better.
- One panel, one way: either every knob, slider and switch wears a 3D look, or none does. Never a 3D knob beside a layered knob. (Lamps, meters, labels, screens, keyboards and shapes are drawn as they always are, and they sit fine beside 3D controls: the 3d-panel skill says how to make them agree.)

## Name the real part first
Before you make or pick any control, lamp or switch, answer two questions, and build from the answers, never from "a coloured circle":
1. What is this, as a real part on real gear? Say it as you'd order it from a parts catalogue: "a black push switch in a chrome bezel with a red LED in its cap", "a faceted red jewel lamp, as on a tube amp", "a square console key whose amber cap lights", "a chrome footswitch with a green LED beside it", "a cream pointer knob on a skirt".
2. Would the user picture it from those words? "A blue dot", "a round toggle", "an LED" with nothing round it aren't parts yet: decide its lens, what holds it (a collar, a bezel, a cap), what it looks like off, and what its light does to what's round it.
Then make exactly that (the settings follow from the words), and tell the user in those same words what you built ("Bypass: black push switches with a green LED, lit while the effect is working").

What a lit part really is:
- Off, it isn't grey and it isn't its lit colour made pale: it's dark and deep in its colour, the room reflected in its lens (`lightOff` 10 to 20).
- Lit, it's hottest in its middle and falls off to its rim, and it throws a little light on what's round it (`glow` 25 to 45; more only on a hero). A flat disc of one colour is a sticker, not a lamp.
- It sits in something: an LED in a collar in a cap, a lens in a bezel. So `lens` is "Dome" or "Jewel" on any panel meant to look like hardware; "Flat" is for printed marks and flat, modern panels.
- It means something: lit says "working". A bypass parameter is on when the effect is off, so its lamp wants `"lightWhen": "It's off"`, and its caption says what the lamp means ("ON", "ACTIVE"), not "BYPASS".
- One family per panel: the same part in each section's colour, or all in one colour as real gear often has them (red, amber, green; blue and white are the modern ones).

The lit parts, and where each belongs (buttons; in the 3D Gallery, kind `switch`):
- A push switch with an LED in its cap (rack gear, a pedal's mini switch): "Push switch red LED" (green, amber, blue); preset "Push switch with an LED". For a bypass: "Bypass switch green LED".
- A lit key, its whole cap a lens (consoles, drum machines, channel strips): "Lit key amber" (red, white); preset "Lit key".
- A jewel pilot lamp (tube amps, vintage power lamps): "Jewel lamp red" (amber, green); preset "Jewel lamp". `travel` 0: it's a lamp, though it may be clicked.
- A key with a small LED at its top (a synth's or a groovebox's function keys): "Key with a green LED".
- A footswitch (pedals): "Footswitch", its state shown by a jewel lamp or an LED beside it.

## The workflow
A gallery model or a ready-made preset is where a look starts, never where it ends: every plugin gets 3D looks of its own, designed for what it is. Two plugins shouldn't wear the same knob.
1. Decide the look from the plugin: what gear it is (its era, how it's held and turned), the panel's material and palette, which control is the hero. Then choose what each kind of control is: its form, proportions, material, pointer and light ("What to vary", below).
2. Find the nearest start: `find_gallery_looks` with `"3d": true`, the kind (`knob`, `slider`, `switch`: buttons and toggle switches) and a few words for the plugin's character, then `use_gallery_look` with `"3d": true` and the id (every model is allowed in any plugin, sold ones too). Nothing near: `make_3d_look` with a `"kind"` (`knob`, `button`, `toggle`, `slider`, `hslider` for a slider across) and a ready-made `"preset"`.
3. Make it this plugin's: `make_3d_look` with `"from"` its name, a `"name"` of the plugin's own ("Tape Echo knob") and the `"settings"` that change. Always: its colours from the panel's palette (body, skirt, cap, pointer, light), the panel's `tilt` and `perspective`, and at least two of the shape choices below. Only a model the user asked for by name stays as it came.
4. Put the looks on the controls with their `"style"` (`edit_layout`): one 3D look per kind of control, worn by all of them; the hero knob wears one of its own from the same family (bigger, a richer material, or a light the others don't have). A panel with groups may give a second group its own (a row of small trims beside the big knobs).

### What to vary (knobs; buttons, sliders and switches the same way with their own settings)
- Form: Round, Pointer, Lobed, Flat sides; a bar across the top.
- Proportions: `diameter`, `height` (a flat disc to a tall cylinder), `taper`, `edge`, the `top` (Flat, Dome, Dish) and its depth.
- Skirt: none, narrow or wide, low or tall, its bevel, a second material or colour, a line on it.
- Grip: Smooth, Flutes, Knurled, Ribs; few and deep, or many and fine.
- Cap insert: none, or a disc of another material (metal on plastic, plastic on metal, a lens), its size, its groove.
- Pointer: Line, Dot, Groove, Ridge; long or short, thin or bold, nearer the rim, down the side, lit.
- Material: the body's, and how it pairs with the skirt and the cap (matte black with chrome, bakelite with brass, gel on brushed aluminium).
- Light: an LED ring (a band or LEDs, its colour), a lamp inside, a lit pointer, a glow round its foot.
Choose from what the plugin is, not at random: a tube preamp and a granular synth shouldn't end with the same knob in another colour. Keep it something a factory could have turned or moulded, and tell the user in a few words what you made ("Knobs: low cream bakelite with a bar, brass caps").

The 3D Gallery's models: knobs (Aluminium bar, Amber gel, Amber lens on steel, Black bar, Black pointer, Black skirted, Black with orange LEDs, Blue anodized fluted, Blue light ring, Brass dome, Chrome bullet, Chrome cap on black, Clear glass, Clover cream, Copper fluted, Cream bar, Cream fluted, Cream pointer, Cyan pan ring, Eight-lobe gold, Emerald gel lamp, Five-lobe black, Flat brushed aluminium, Frosted lamp, Frosted rising lamp, Gold cap on black, Gold fluted, Green LED ring, Hex steel, Knurled steel, Lit pointer ice, Lit pointer orange, Mini steel trim, Octagon blue, Orange cap on black, Oxblood pointer, Purple gloss dome, Red anodized, Red bar on black, Red halo pointer, Ruby gel lamp, Sapphire gel lamp, Silver skirt black, Smoked glass, Soft rubber, Soft white, Spun aluminium, Steel dish, Steel pointer, Studio grey, Tall ribbed black, Teal lens, Three-lobe rubber, Triangle red, Vintage bakelite, Violet gel pointer, Violet halo, Walnut bakelite); buttons (Arcade (lit cap), Arcade blue, Arcade red, Black cap with a light, Black square tactile, Blue light pill, Brass push, Bypass switch green LED, Chrome dome, Copper cap, Footswitch, Gold bezel black, Green rubber pad, Grey membrane, Jewel lamp amber, Jewel lamp green, Jewel lamp red, Key with a green LED, Keycap with a label, Lit key amber, Lit key red, Lit key white, Mute key, On rocker, Orange step, Pill with a light bar, Play, Push switch amber LED, Push switch blue LED, Push switch green LED, Push switch red LED, Record, Red step, Round chrome, Rubber pad, Solo key, Stop, White glow ring, White keycap); toggle switches (Black ball lever, Chrome lever, Paddle on a plate); sliders (Black block, Blue cap, Brushed block, Chrome block, Console fader, Dense scale, Gold round, Grey console, Long-throw thin, Mini fader, No-scale black, Orange cap, Red line fader, Round cap, Rubber block, White cap fader, Wide track steel); sliders across (Black block across, Black crossfader across, Brass across, Chrome round across, Console fader across, Mini across, Red cap across, Round cap across, White block across). The user may add more: always look with `find_gallery_looks`.

Ready-made presets for `make_3d_look` (`"preset"`): knobs Black skirted, Spun aluminium, Chrome cap on black, Soft rubber, Vintage bakelite, Gold fluted, Knurled steel, Blue light ring, Cream pointer, Black bar, Five lobes, Clear glass, Amber gel with a lamp, Lit pointer; buttons Black cap with a light, Keycap with a label, Round chrome, Rubber pad, Arcade (lit cap), Pill with a light bar, Push switch with an LED, Lit key, Jewel lamp; toggles Chrome lever, Black ball lever, Paddle on a plate; sliders Console fader, Black block, Round cap.

## How each kind moves
- A knob turns through its frames (65) from `turnFrom` to `turnTo` (degrees from 12 o'clock: -150 to 150 is the classic 300-degree turn; -135 to 135 for a pan with `ringFrom` "The middle"). Its light ring is on the panel round it and lights up to its value. A lamp inside it (`lamp`) is always as bright, or with `"lampWith": "As it's turned up"` nearly off at its first frame and full at its last: the knob itself shows its value.
- A button has two frames: off (up, its light at `lightOff`) and on (down by `travel`, its light lit). It's worn by switches (`toggle` elements).
- A toggle switch has two frames: the lever up and down. Also worn by switches.
- A slider's cap travels its track through its frames; an upright slider wears an upright look, a slider across (`"orientation": "horizontal"`) a look made with `hslider`.

## Settings (make_3d_look's "settings", by key)
Choices by their names, flags true or false, colours "#AARRGGBB", numbers kept in their range. Only the settings given change. "only when" means the setting applies only while that's so: a choice there is by its number, 0 its first ("only when pointer!=0": with any pointer but None; "only when top!=0": a dome or a dish), a flag by its key ("only when ring": with the light ring on).

### Knob
Shape:
- form (Form): one of Round, Pointer, Lobed, Flat sides; default Round. Round; a pointer (a beak pointing at its value); lobed (a star or a clover to grip); or with flat sides (a hexagon, a triangle...)
- beakLength (Beak length): 20 to 300 %; default 130; only when form=1. How far its tip reaches from the middle, of the knob's radius
- beakWidth (Beak tip width): 4 to 60 %; default 20; only when form=1. Of the knob's radius
- beakDrop (Beak slope): 0 to 90 %; default 35; only when form=1. How much lower its tip is than its top
- lobes (Lobes): 3 to 8; default 5; only when form=2
- lobeDepth (Lobe depth): 4 to 40 %; default 18; only when form=2. How deep the dips between them are, of its radius
- sides (Sides): 3 to 12; default 6; only when form=3
- cornerRound (Corners rounded): 0 to 100 %; default 25; only when form=3
- diameter (Diameter): 20 to 96 %; default 66. Of the canvas (the skirt goes past it)
- height (Height): 5 to 200 %; default 30. Of its diameter: a flat disc to a tall cylinder (100: as tall as it's wide; up to 200). With Taper, a tall cone
- taper (Taper): -30 to 90 %; default 6. Its top narrower than its foot (minus: wider): 0 a cylinder, 40 a cone with a broad top, 90 a cone almost to a point
- edge (Edge rounding): 0 to 45 %; default 14. Its top edge rounded, as a share of its height
- top (Top): one of Flat, Dome, Dish; default Flat. A flat top, a dome or a dish
- topDepth (Dome or dish depth): 0 to 40 %; default 8; only when top!=0
Skirt:
- skirt (Skirt): true or false; default true. A wider foot round its base
- skirtDiameter (Skirt diameter): 100 to 150 %; default 122; only when skirt. Of the knob's
- skirtHeight (Skirt height): 5 to 70 %; default 24; only when skirt. Of the knob's height
- skirtBevel (Skirt bevel): 0 to 100 %; default 55; only when skirt. How far its top slopes down to its rim
- skirtMaterial (Skirt material): one of Gloss plastic, Satin plastic, Matte plastic, Rubber, Bakelite, Brushed aluminium, Spun aluminium, Chrome, Steel, Gold, Brass, Copper, Anodized, Painted metal; default Gloss plastic; only when skirt
- skirtColour (Skirt colour): a colour; default #FF1A1A1D; only when skirt
- skirtLine (Line on the skirt): true or false; default false; only when skirt. The pointer goes on over the skirt too
Grip:
- grip (Grip): one of Smooth, Flutes, Knurled, Ribs; default Smooth. Its side: smooth, fluted, knurled or ribbed (a round knob's: the other forms are smooth)
- gripCount (How many): 6 to 120; default 28; only when grip!=0
- gripDepth (Depth): 0.0 to 12.0 %; default 3.0; only when grip!=0. Of its radius
Bar:
- bar (Bar across its top): true or false; default false. A raised bar to turn it by, along its pointer
- barWidth (Bar width): 10 to 70 %; default 30; only when bar. Of the top's diameter
- barLength (Bar length): 40 to 130 %; default 100; only when bar. Of the top's diameter (past 100: over its edge)
- barHeight (Bar height): 5 to 150 %; default 40; only when bar. Of the knob's radius
- barTaper (Bar taper): 0 to 80 %; default 30; only when bar. Its top narrower than its foot
Top cap:
- cap (Cap insert): true or false; default false. A disc of another material set into its top
- capDiameter (Cap diameter): 20 to 95 %; default 72; only when cap. Of the top
- capMaterial (Cap material): one of Gloss plastic, Satin plastic, Matte plastic, Rubber, Bakelite, Brushed aluminium, Spun aluminium, Chrome, Steel, Gold, Brass, Copper, Anodized, Painted metal, Glass, Gel, Frosted glass; default Spun aluminium; only when cap. Glass, Gel or Frosted glass: a lens, lit by the lamp inside when there's one
- capColour (Cap colour): a colour; default #FFC9CCD2; only when cap
- capGroove (Groove round it): true or false; default true; only when cap
Pointer:
- pointer (Pointer): one of None, Line, Dot, Groove, Ridge; default Line. Painted (a line, a dot), cut in (a groove) or standing up (a ridge)
- pointerColour (Pointer colour): a colour; default #FFF4F1EA; only when pointer!=0
- pointerLength (Length): 10 to 100 %; default 62; only when pointer!=0. Of the top's radius
- pointerWidth (Width): 2.0 to 30.0 %; default 8.0; only when pointer!=0. Of the top's radius
- pointerSide (Down its side too): true or false; default false; only when pointer!=0. The line (or groove) runs on down its side as well: for tall cylinders and cones, whose side shows more than their top
- pointerY (Y position): -50 to 50 %; default 0; only when pointer!=0. Moves the pointer nearer the knob's edge (up to +50) or its centre (down to -50), in % of the top's radius
- pointerGlow (Lit): 0 to 100 %; default 0; only when pointer!=0. The pointer is a light, in its colour: how bright (0: painted, not lit)
Body:
- material (Material): one of Gloss plastic, Satin plastic, Matte plastic, Rubber, Bakelite, Brushed aluminium, Spun aluminium, Chrome, Steel, Gold, Brass, Copper, Anodized, Painted metal, Glass, Gel, Frosted glass; default Gloss plastic. Glass (clear, its colour a faint tint), Gel (see-through, deep in its colour) and Frosted glass (milky) are seen through: the panel under them, the hub inside, the lamp's light
- colour (Colour): a colour; default #FF202024
- hub (Hub inside): true or false; default true. A metal hub seen inside a glass, gel or frosted body
Light ring:
- ring (Light ring): true or false; default false. LEDs round it on the panel, lit up to its value
- ringColour (Light colour): a colour; default #FF2F8CFF; only when ring
- ringSegments (LEDs (0 a solid band)): 0 to 41; default 0; only when ring
- ringWidth (Ring width): 2.0 to 25.0 %; default 7.0; only when ring. Of the knob's radius
- ringGap (Gap): 0.0 to 30.0 %; default 5.0; only when ring. Between it and the knob
- ringFrom (Lights from): one of Its start, The middle; default Its start; only when ring. From the start of its turn, or both ways from the middle (pan, balance)
Inner light:
- lamp (Lamp inside): true or false; default false. A lamp in it: it glows through glass, gel, frosted glass and a glass cap, and spills on the panel round its foot
- lampColour (Lamp colour): a colour; default #FFFFB347; only when lamp
- lampPower (Brightness): 5 to 100 %; default 60; only when lamp
- lampWith (Lit): one of Always, As it's turned up; default Always; only when lamp. Always as bright, or brighter the further it's turned
- lampSpill (Spill on the panel): 0 to 100 %; default 50; only when lamp. The glow round its foot
Movement:
- turnFrom (Turns from): -180 to 0 deg; default -150. Its first frame, from 12 o'clock
- turnTo (Turns to): 0 to 180 deg; default 150. Its last frame
View:
- tilt (Seen from (0 straight above)): 0 to 60 deg; default 0. Where the camera is: 0 straight above (as a plugin's controls are seen), up to 60 from in front, the sides of the control showing
- perspective (Perspective): 0 to 100 %; default 30. How much nearer parts look bigger: 0 none, 100 close up
- shadow (Shadow): 0 to 100 %; default 50. How dark the shadow it casts on the panel is (lit by the panel's global light)
- softness (Shadow softness): 0 to 100 %; default 55
- exposure (Exposure): -100 to 100 %; default 0. Brighter or darker overall

### Button
Shape:
- shape (Shape): one of Round, Rounded square, Square, Pill, Rounded rectangle; default Rounded square
- width (Width): 20 to 96 %; default 66. Of the canvas's width
- depth (Depth (top to bottom)): 20 to 96 %; default 66. Of the canvas's height (round and square: as wide)
- corner (Corner rounding): 0 to 100 %; default 30; only when shape=4
- height (Height): 3 to 50 %; default 20. Of its width
- edge (Edge rounding): 0 to 60 %; default 30. Of its height
- top (Top): one of Flat, Convex, Concave; default Flat
- topDepth (Bulge or dip): 0 to 30 %; default 6; only when top!=0
- material (Material): one of Gloss plastic, Satin plastic, Matte plastic, Rubber, Bakelite, Brushed aluminium, Spun aluminium, Chrome, Steel, Gold, Brass, Copper, Anodized, Painted metal; default Gloss plastic
- colour (Colour): a colour; default #FF26262A
- travel (Goes down by): 0 to 70 %; default 35. Pressed (its second frame): of its height
Bezel:
- bezel (Bezel): true or false; default true. A frame round it
- bezelWidth (Bezel width): 2.0 to 30.0 %; default 8.0; only when bezel. Of its width
- bezelHeight (Bezel height): 2 to 60 %; default 40; only when bezel. Of its height
- bezelMaterial (Bezel material): one of Gloss plastic, Satin plastic, Matte plastic, Rubber, Bakelite, Brushed aluminium, Spun aluminium, Chrome, Steel, Gold, Brass, Copper, Anodized, Painted metal; default Steel; only when bezel
- bezelColour (Bezel colour): a colour; default #FF9EA2A8; only when bezel
Light:
- light (Light): one of None, Dot, Bar, Ring round it, The whole cap; default Dot. What lights up when it's on (its second frame)
- lightPlace (Where): one of Top, Middle, Left; default Top; only when light=1
- lightColour (Light colour): a colour; default #FFFFC21A; only when light!=0
- lightOff (Off, it shows): 0 to 60 %; default 18; only when light!=0. How much of its colour shows while it's off
- lens (Lens): one of Flat, Dome, Jewel; default Flat; only when light!=0. What the lit part is made as (a Dot, or The whole cap): flat (printed on it, flush); a domed lens (a Dot: an LED standing out of the cap in its collar; The whole cap: the cap itself a lit lens, hot in its middle, dark at its rim); or a faceted jewel (an amp's pilot lamp)
- lensSize (Dot size): 6 to 45 %; default 13; only when light=1. The dot's (an LED's) radius, of the cap's
- glow (Glow round it): 0 to 100 %; default 0; only when light!=0. Lit, its light on the cap and on the panel round it (0: none)
- lightWhen (Lit while): one of It's on, It's off; default It's on; only when light!=0. It's off: for a bypass switch, whose lamp shows the effect is working
Label:
- label (Label): words; default "". Words printed on its top
- labelColour (Label colour): a colour; default #FFEAE6DC
- labelSize (Label size): 10 to 90 %; default 36. Of its depth
View:
- tilt (Seen from (0 straight above)): 0 to 60 deg; default 0. Where the camera is: 0 straight above (as a plugin's controls are seen), up to 60 from in front, the sides of the control showing
- perspective (Perspective): 0 to 100 %; default 30. How much nearer parts look bigger: 0 none, 100 close up
- shadow (Shadow): 0 to 100 %; default 50. How dark the shadow it casts on the panel is (lit by the panel's global light)
- softness (Shadow softness): 0 to 100 %; default 55
- exposure (Exposure): -100 to 100 %; default 0. Brighter or darker overall

### Toggle switch
Base:
- base (Nut): one of Hex nut, Round nut, Plate; default Hex nut
- baseDiameter (Nut size): 20 to 90 %; default 52. Of the canvas's width
- baseMaterial (Nut material): one of Gloss plastic, Satin plastic, Matte plastic, Rubber, Bakelite, Brushed aluminium, Spun aluminium, Chrome, Steel, Gold, Brass, Copper, Anodized, Painted metal; default Chrome
- baseColour (Nut colour): a colour; default #FFD8DBE0
Lever:
- leverLength (Lever length): 15 to 60 %; default 38. Of the canvas's height
- leverWidth (Lever thickness): 3.0 to 25.0 %; default 11.0. Of the canvas's width
- tip (Tip): one of Plain, Ball, Paddle; default Plain
- angle (Tilt): 10 to 50 deg; default 30. How far it leans up or down
- leverMaterial (Lever material): one of Gloss plastic, Satin plastic, Matte plastic, Rubber, Bakelite, Brushed aluminium, Spun aluminium, Chrome, Steel, Gold, Brass, Copper, Anodized, Painted metal; default Chrome
- leverColour (Lever colour): a colour; default #FFE2E5EA
View:
- tilt (Seen from (0 straight above)): 0 to 60 deg; default 0. Where the camera is: 0 straight above (as a plugin's controls are seen), up to 60 from in front, the sides of the control showing
- perspective (Perspective): 0 to 100 %; default 30. How much nearer parts look bigger: 0 none, 100 close up
- shadow (Shadow): 0 to 100 %; default 50. How dark the shadow it casts on the panel is (lit by the panel's global light)
- softness (Shadow softness): 0 to 100 %; default 55
- exposure (Exposure): -100 to 100 %; default 0. Brighter or darker overall

### Slider
Track:
- trackLength (Track length): 40 to 98 %; default 84. Of the canvas's length
- trackWidth (Track width): 2.0 to 40.0 %; default 9.0. Of the canvas's width
- trackColour (Track colour): a colour; default #FF08080A
- ticks (Scale marks (0 none)): 0 to 31; default 11
- tickLength (Mark length): 4.0 to 45.0 %; default 16.0; only when ticks!=0. Of the canvas's width
- tickColour (Mark colour): a colour; default #FFBDBDC2; only when ticks!=0
Cap:
- cap (Cap): one of Classic fader, Block, Round; default Classic fader
- capWidth (Cap width): 20 to 100 %; default 74. Of the canvas's width
- capLength (Cap length): 4.0 to 50.0 %; default 14.0; only when cap!=2. Of the canvas's length
- capHeight (Cap height): 3 to 60 %; default 26. Of the canvas's width
- grooves (Grooves): 0 to 12; default 4; only when cap=0
- material (Cap material): one of Gloss plastic, Satin plastic, Matte plastic, Rubber, Bakelite, Brushed aluminium, Spun aluminium, Chrome, Steel, Gold, Brass, Copper, Anodized, Painted metal; default Gloss plastic
- colour (Cap colour): a colour; default #FF2A2A2E
- lineColour (Line across it): a colour; default #FFF4F1EA. Its centre line (see-through: none)
View:
- tilt (Seen from (0 straight above)): 0 to 60 deg; default 0. Where the camera is: 0 straight above (as a plugin's controls are seen), up to 60 from in front, the sides of the control showing
- perspective (Perspective): 0 to 100 %; default 30. How much nearer parts look bigger: 0 none, 100 close up
- shadow (Shadow): 0 to 100 %; default 50. How dark the shadow it casts on the panel is (lit by the panel's global light)
- softness (Shadow softness): 0 to 100 %; default 55
- exposure (Exposure): -100 to 100 %; default 0. Brighter or darker overall

## Materials
Gloss plastic (a clear coat over its colour: the classic synth knob), Satin plastic (softer sheen), Matte plastic, Rubber (soft, no shine: drum pads, soft-touch knobs), Bakelite (deep glossy brown-black or cream, vintage), Brushed aluminium (straight brush lines), Spun aluminium (circular brush rays round the middle: the classic silver knob top), Chrome (a mirror), Steel, Gold, Brass, Copper, Anodized (coloured metal with a fine sheen: red, blue, black, purple), Painted metal. The colour tints every material (a gold colour on Brass is warm brass; a blue colour on Anodized is blue aluminium); chrome and steel want light greys.

A knob's body (`material`) and its cap insert (`capMaterial`) can also be seen through: Glass (clear: its colour is a faint tint, so give it a light one; a dark colour makes smoked glass), Gel (see-through and deep in its colour: amber, ruby, emerald, sapphire) and Frosted glass (milky: it hides what's under it and glows evenly). A see-through body shows the panel under it, the metal hub inside it (`hub`) and the lamp's light (`lamp`), casts a lighter shadow, faintly in its colour; it's rendered a little slower. A lamp inside shows as a glowing core, and its spill lies evenly round the knob's foot: keep `lampSpill` low (10 to 30) on a busy panel. A see-through cap on a body that isn't is a lens: dark until the lamp inside lights it. The skirt, and every other kind of control, is made of the first fourteen only.

## Recipes
- Groovebox black with LED rings (the classic acid box): knob `"skirt": false, "material": "Matte plastic", "colour": "#FF141416", "grip": "Ribs", "gripCount": 44, "gripDepth": 1.5, "ring": true, "ringColour": "#FFFF8A1A", "ringSegments": 21`; step buttons `"shape": "Rounded square", "light": "The whole cap", "lightColour": "#FFFF8A1A", "lightOff": 5, "bezel": true, "bezelMaterial": "Matte plastic", "bezelColour": "#FF111113"` (dark when off, glowing when on).
- Vintage British console: knob `"material": "Bakelite", "colour": "#FF2B1A12", "grip": "Flutes", "gripCount": 18, "gripDepth": 5, "taper": 14, "skirtLine": true, "pointerColour": "#FFE8DCC0"`; cream panels want `"Cream fluted"` from the gallery.
- Silver mastering: knob `"material": "Spun aluminium", "colour": "#FFC8CBD0", "skirt": false, "pointer": "Groove", "pointerColour": "#FF202024"`; faders `"cap": "Block", "material": "Brushed aluminium"`.
- Luxury gold: `"Gold cap on black"` or `"material": "Gold", "colour": "#FFE0B860", "grip": "Flutes", "gripCount": 30` with a black body.
- Mixer channel: sliders `"Grey console"` or `"Red line fader"`; mute and solo keys `"Mute key"`, `"Solo key"`; a pan knob `"Cyan pan ring"`.
- Pointer nearer the rim (a big-faced knob): `"pointerLength": 40, "pointerY": 25`.
- Tall knobs (seen from an angle: `tilt` 20 and up, or the panel camera): a tall cylinder `"height": 120, "taper": 0`, a tall cone `"height": 150, "taper": 75`, a cone to a point `"height": 180, "taper": 90, "top": "Dome"`; give them `"pointerSide": true` so their line runs down the side too. Straight from above (`tilt` 0) a tall knob looks like any other: its height shows only at an angle. A tall one is fitted into its box as a whole, so it looks smaller: give it a bigger box.

- Guitar amp, vintage EQ: `"Cream pointer"` or `"Black pointer"` from the gallery, or `"form": "Pointer", "diameter": 40, "height": 62, "beakLength": 180, "beakWidth": 22, "skirtDiameter": 150, "material": "Bakelite"` with the body's colour on the skirt; `"pointerLength": 90` runs the line out along the beak. A selector with a few positions wants one too.
- Old console, tube compressor: `"Black bar"`, `"Cream bar"`, or `"bar": true, "barWidth": 30, "barHeight": 45, "height": 22, "material": "Bakelite"`: a low body, the bar doing the work, the line along the bar (`"skirtLine": true` carries it over the skirt).
- Pedal, test gear: `"form": "Lobed", "lobes": 5, "lobeDepth": 18, "edge": 30` (3 or 4 lobes, deeper: a clover, a cross; 8 shallow ones: a scalloped cap); or `"form": "Flat sides", "sides": 6` in Steel.
- Glass on a dark panel: `"Clear glass"`, `"Smoked glass"`; candy colours: `"Amber gel"`, `"Ruby gel lamp"`, `"Emerald gel lamp"`, `"Sapphire gel lamp"`, or `"material": "Gel", "colour": the panel's accent, "skirt": false, "height": 40, "edge": 30, "top": "Dome", "lamp": true, "lampColour": a lighter shade of it`. See-through knobs want a dome, a rounded edge and no grip.
- The knob that shows its value by glowing: `"Frosted rising lamp"`, or any lamp with `"lampWith": "As it's turned up"` (a drive, a mix, a master volume).
- Modern dark, lit: `"Lit pointer orange"`, `"Lit pointer ice"`, or `"pointerGlow": 80` with the accent as `pointerColour` on a matte black body; `"Violet halo"` or `"lamp": true, "lampSpill": 80` for a glow round its foot; `"Teal lens"` or `"cap": true, "capMaterial": "Gel", "lamp": true` for a lit lens in the cap.

## Sizes and cost
- 3D looks are rendered, not drawn: every frame is a picture made once and kept. A panel renders each 3D look at each size and place it's shown at, so keep to a few looks (one per kind of control, a hero's own at most) and sensible sizes: knobs 40 to 110 px, a hero up to 160; buttons 28 to 64; sliders 30 to 60 wide.
- Their shadows fall on the panel past their box (the looks list says how far): leave that room (the 3d-panel skill). A pointer's beak, a bar longer than the top and a lamp's glow reach past the knob too: when they wouldn't fit its canvas the knob is drawn smaller to fit, so give `diameter` 40 to 50 with a long beak or a wide glow.
