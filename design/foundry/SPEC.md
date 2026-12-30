# shred-meOff "Foundry" interface spec

Direction A (Foundry) with Direction C's big readouts, as agreed with Scott. Original artwork only.

**Source of truth:** `design/foundry/reference.html` (open it in a browser; the page selector at the top shows every page). When this document and the reference disagree, the reference wins; tell the design thread.
**Assets:** `Source/UI/art/*.png` + `art_manifest.json`, `Source/UI/art/icons/*.svg`, fonts in `Source/UI/fonts/`.
**Positions:** `design/foundry/layout/<page>.json`, one file per page (amp, comp, boost, drive, delay, reverb, cab, eq, tuner, metro). Every knob, button, glass window, label, tile, footswitch, LED and panel with x/y/w/h in design pixels and its param id where it has one. Use these numbers instead of re-measuring.
**Regenerate:** `python design/foundry/render_art.py` (art), `python design/foundry/dump_layout.py` (layout). Needs Edge and Pillow; the PNGs are checked in, so you only need them when the design changes.

## 1. Grid and scaling

* Design grid is **1200 x 880** design px. Lay out everything in design px and scale one factor `s = min(w/1200, h/880)` to the real window; centre any slack. Do not reflow.
* Window minimum 900 x 660, default 1200 x 880. Art is rendered at 2x (manifest `scale: 2`), so it stays crisp up to 2x the grid. Draw with `Graphics::drawImage` and `ImageCache`/`Image` kept at full size; use `Graphics::setImageResamplingQuality(highResamplingQuality)`.
* Regions (design px): top bar x30..1170 y12..72; chain strip x28 y84 w1144 h118; page region x28 y218 w1144 h588; preset bar x28 y814 h50.

## 2. Fonts

Static Archivo instances in `Source/UI/fonts` (SIL OFL, licence file included). JUCE cannot use variable axes, so add them with `juce_add_binary_data` and load with `Typeface::createSystemTypefaceFor`.

| Use | File | Size (design px) |
|---|---|---|
| labels, buttons, menu | Archivo-SemiBold | 11 to 13, letter spacing 0.06 em |
| readout values | Archivo-Bold | 15; 21 on the XL knob |
| body/secondary | Archivo-Medium | 12 |
| wordmark `shred-meOff` | ArchivoExpanded-ExtraBold | 18, spacing 0.03 em, exact case, colour `#e7e5e0` (see section 10) |
| pedal etched titles | ArchivoExpanded-ExtraBold | 13, spacing 0.3 em, colour `#b9bcc3` |
| plate tagline `shred-meOff · two channel` (amp page, bottom right) | ArchivoExpanded-ExtraBold | 11, spacing 0.14 em, `#4a4d54` |
| tuner note letter | ArchivoExpanded-ExtraBold | 190 |

## 3. Colour tokens

Surfaces are in the art, so code only needs these:

| Token | Value |
|---|---|
| ember (the one accent) | `#ff6a2b` |
| ember hot (pointer tip, peaks) | `#ffd9c4` |
| ember text | `#ffb08a` |
| label text | `#b9bcc3` at roughly 85% |
| dim text | `#6f7480` |
| readout window text | ember text |
| pedal tints | comp `#2d7aa6`, boost `#c2402a`, drive `#e08a1e`, delay `#2f8f60`, reverb `#7a58c4` (already in the pedal art; use for the LED and waveform stroke) |

Rule: ember is the only colour that means "on / active / value". Never use it for decoration.

## 4. Using the art

`art_manifest.json` per asset: `w`,`h` (design px, the PNG is 2x), `pad` (transparent margin around the object for its shadow; draw the PNG at `x-pad, y-pad`), `slice` (9-slice inset in design px, for stretchable pieces: glass, button_*, selbox, pad_*, preset_bar_bg, cab_panel).

Embed with `juce_add_binary_data(AmpSimArt SOURCES <png list> <font list>)` (e.g. in `cmake/FoundryArt.cmake`, then `target_link_libraries(AmpSim PRIVATE AmpSimArt)`), and read with `BinaryData::getNamedResource("knob_body_png", size)`. Load images once in a `Foundry` helper, not per paint.

9-slice helper: `drawNineSlice(g, img, area, slice)` splits the 2x PNG into 9 parts and draws corners unscaled, edges stretched on one axis, centre stretched on both.

| Asset | Where |
|---|---|
| `window_bg` | whole window, drawn first |
| `plate_bg` | the faceplate under amp, EQ, tuner, metronome and the cab lower half |
| `chain_bg`, `tile`, `tile_selected` | chain strip rail and tiles (98 x 92) |
| `preset_bar_bg`, `selbox`, `button_normal/on/disabled` | preset bar, selects, Save/Delete, toggle buttons, top-bar buttons |
| `glass` | every recessed display (readout windows, curve windows, tuner and metronome displays) |
| `knob_body` | every knob (256 art px = 128 design px at pad 40; scale to the knob size) |
| `pad_normal/selected` | cab IR pad slots and the on/off pads |
| `fader_thumb` | EQ fader cap |
| `pedal_*` + `footswitch` | enclosures (pad 120) for the five pedals |
| `cab_front`, `cab_panel`, `speaker` | cab page |
| `screw`, `brand_orb` | corner screws, top-bar logo |

Icons (`icons/*.svg`, white 1.6 stroke) are for the chain tiles; load with `Drawable::createFromImageData`, `replaceColour` to ember when the block is on, grey when bypassed.

## 5. Code-drawn parts (not in the art)

**Knob** (size d, centre c, value v in 0..1):
* body: `knob_body` scaled to d, shadow included by `pad`.
* arc: radius 0.46 d, stroke 0.034 d, start 135 deg to 405 deg (270 deg sweep, gap at the bottom). Track `#2a2c31`, filled part ember from the start to `135 + v*270`, plus a 4 px ember glow (draw twice, wider and 30% alpha first).
* pointer: rotation `-135 deg + v*270 deg` around the centre; 0.032 d wide, 0.32 d long, starting 0.03 d from the body edge, colour ember hot, 8 px ember glow.
* label under the knob (SemiBold 11, spacing 0.06 em, centred); value in a `glass` 9-slice window under the label (Bold 15, ember text). XL knob (amp gain, pedal main knob): value font 21.
* drag: 16 design px per unit of the old 0..10 scale (about 160 design px full range), shift for fine, double-click resets, mouse wheel steps. Value formats as in the reference `FORMAT` table (dB, ms, Hz, %, BPM).

**LED ladder** (top-bar meters): 14 segments, green to ember to red from 70% and 90%, 2 px gaps. **LED lens** on pedals: 16 px circle, bright when on, soft glow of the pedal tint.
**Chain wires**: 2 px line between tiles in `#2a2c31`; a pulse of ember (6 px glow dot) travels along every wire in 3.2 s loops, each wire delayed by `i * 0.32 s`. Pulse stops for bypassed blocks. Drive from a 30 Hz timer, repaint the strip only.
**Tile content**: icon 32 px centred at y+22, name below (SemiBold 11), small status bar at the bottom: ember dot when on.
**Waveform on pedals** and **curves** (amp tone curve, EQ, cab, reverb, delay): draw into the `glass` area with ember stroke 2 px, glow, filled area under at 12% ember. See the reference for what each shows.

## 6. Pages

Each `layout/<page>.json` is the exact placement; `reference.html#<id>` shows the intent. Summary:

* **Top bar**: brand orb + wordmark, Record, Tuner, Metronome buttons, In / Out trim knobs (44 px, no value label) with dB readout and the 14-segment ladder each.
* **Chain strip**: eight tiles (Comp, Boost, Drive, Amp, Cab, EQ, Delay, Reverb), wires between them; selected tile uses `tile_selected`.
* **Amp**: two channel groups (gain/volume x2) with an XL gain knob, tone stack (bass, mid, treble, presence) in one row, live tone curve in a glass window, brand etched on the plate.
* **Pedals** (comp, boost, drive, delay, reverb): centred 400 x 578 enclosure (delay 520), etched title at top, XL main knob, two or three small knobs, LED + footswitch at the bottom (switch toggles bypass), live waveform glass. Delay adds tempo knob, ping-pong / tempo / host toggles, Tap, division select, readout; side text columns are 330 px (285 for delay).
* **Cab**: `cab_front` with a speaker per IR slot, `cab_panel` for the IR slots (two pad slots, select boxes, Load / Built-in / Clear), seven knobs (blend, level, align, position, distance, low cut, high cut) in a glass-backed row.
* **EQ**: ten brass faders (`fader_thumb`) over the live curve, band meters, level knob, On and Reset.
* **Tuner / Metronome**: recessed displays (note 190 px; BPM and beat lamps), the metronome knobs below.
* **Preset bar**: left caption = current block name, two 280 px selects (block preset, whole rig), Save and Delete, divider, right caption "Whole rig".

## 7. Stages

1. Shared parts and the amp page: window background, scaling, fonts, `Foundry` helper (art loading, 9-slice, knob drawing), top bar, chain strip with wires, preset bar, amp page.
2. Pedals: comp, boost, drive, delay, reverb with their waveforms and footswitches.
3. Cab, EQ, tuner, metronome.

## 8. Review

When a page is built, screenshot it at 1200 x 880 and compare with `reference.html#<id>` side by side; send the list of differences (position, size, colour, glow, font) to the design thread. Aim for a pixel-level match of the layout and a visual match of the glow and gradients. Check also at 900 x 660.

## 9. Not yet verified

The art and layout are generated and were checked in the browser. The C++ recipes above have not been compiled; treat them as a recipe and tell us what does not work.

## 10. Name and icon

The app is called **shred-meOff**, always spelled exactly like that (lower case s, capital O). Never upper-case it, in the top bar, the window title, the plate tagline or the installer.
* Top-bar wordmark: `shred-meOff`, ArchivoExpanded-ExtraBold 18 px, letter spacing 0.03 em, no wrapping, 12 px gap to the Record button; the orb stays at its place. The In/Out block still fits at 1200 wide (checked in `reference.html`).
* Amp plate tagline: `shred-meOff · two channel`.
* Icon: `Source/UI/icon/shred-meoff.ico` (16, 24, 32, 48, 64, 128, 256 px, PNG-compressed) and `shred-meoff-<size>.png`, `shred-meoff-512.png`. 16 to 32 px use a simplified version (bigger knob, thicker arc) so it holds up in the taskbar.
* JUCE: set `ICON_BIG`/`ICON_SMALL` in `juce_add_gui_app` / `juce_add_plugin` to the 512 px and 32 px PNGs (JUCE builds the Windows resource), or add an `.rc` with the `.ico`.
* Other options and how to swap: `design/foundry/icons/` (`icons.html`, `render_icons.py`, then `python make_ico.py a|b|c`).

## 11. The Mix (the new look, chosen by Scott)

Scott chose "The Mix": the amp and plate pages in black tolex with brushed gold panels, the chain in a tweed and plush case, every pedal as flat enamel in its own colour, gold blackletter lettering, and a wall of fire behind the gear. The layout, controls and behaviour in sections 1 to 10 do not change. Only the look does.

**Source of truth:** `design/foundry/reference.html?theme=mix` (add `&clean` to hide the page bar), styled by `themes/mix.css`, which imports `themes/stack.css` and overrides it. Pages: amp, comp, boost, drive, delay, reverb, cab, eq, tuner, metro, **tab** (new), and two separate windows, **record** (1000 x 720) and **irlib** (the IR library, 640 x 520). Reference renders of all of them are in `design/foundry/themes/mix/*.png` (1200 x 880, windows at their own size). `render_art.py --theme=mix` writes the matching art to `Source/UI/art_mix/` with the same file names and manifest layout as `Source/UI/art/`, plus `knob_pedal`, `gold_panel`, `wordmark`, `flames` and `win_bg`. The old art is untouched, so switching is a path change plus the code-drawn parts below.

**New fonts** (OFL, already in `design/foundry/themes/fonts/`, copy into `Source/UI/fonts/`): UnifrakturCook Bold (wordmark, pedal titles, tuner note), Grenze Gotisch (group headings and tile names, weight 700). Archivo stays for everything else. Yellowtail is not used.

**Colour tokens** (replace the ember set): gold `#d6b25e`, gold hi `#f1dc9c`, gold lo `#6b4e14`, panel ink (text on gold) `#17100a`, cream text `#f4ecd4`, cream dim `#a8986f`, lit lamp / needle / record `#ff4a2a`, pedal LED `#3ee6ea`, enamel yellow `#ffdf00`, enamel red `#b5121b`. Pedal enamel colours: comp `#2d7aa6`, boost `#c2402a`, **drive `#ffdf00`** (was orange), delay `#2f8f60`, reverb `#7a58c4`, gate `#4b6a73`, tremolo `#a84a6a` (`pedal_trem.png` is the comp pedal's art with the hue turned, drawn at the same 400 x 578 as the others), modulation `#33a7a0` (`pedal_mod.png`, the same art with the hue turned to teal).

**Code-drawn parts that change colour** (the art has none of these):
- Knob value arc: dark `#17100a` on gold panels; cream `#f6ecd0` on black (top bar, EQ level); white on coloured pedals; `#b5121b` on the yellow Drive pedal. Track is the same colour at about 22 per cent.
- Knob pointer: on amp and plate knobs a cream `#f6ecd0` line, 3.4 px, from just outside the rim into the gold-ringed cap (`knob_body`). On pedals a 6 px white dot near the rim (`#b5121b` is not used, the dot stays white) on `knob_pedal`.
- Value windows (`.kv`) are black with gold digits `#f1dc9c` on the amp; on pedals black with yellow `#ffe84a`, with a 2 px white rim (red rim on Drive).
- Labels: on gold panels 12.5 px Archivo ExtraBold, upper case, 0.1 em, `#17100a`. On pedals the same in white (red on Drive).
- Group headings on gold: Grenze Gotisch 700, 25 px, `#17100a`; side headings on the dark stage: same font, `#f6dc8d`, 23 px.
- Pedal title: UnifrakturCook 32 px in a 3 px rounded outline box, white (red on Drive), centred 20 px from the top of the pedal. The pedal art has no title.
- Tuner note: UnifrakturCook 190 px, vertical gold gradient `#fff0b8` to `#8a5f17`. Needle `#ff4a2a`.
- Chain tiles: name Grenze Gotisch 17 px `#f4ecd4`; lamp `#ff4a2a` when on.
- Ladders: lit `#f1dc9c`, hot `#e8321c`.

**Where the gold panels go:** every knob group that has a heading (`.gh`) sits on a `gold_panel` that extends 20 px left and right and 10 to 12 px above and below the group (see `themes/mix.css`, rule `.plate div:has(> .gh)::before`). The EQ faders and the metronome knob grid sit on a 90 per cent black glass panel with a 1 px gold edge instead, so text never lies on the flames. Cab: the lower "Mix and voicing" group is a gold panel; the IR rows sit on the gold `cab_panel`.

**Tab page** (new): video glass (540 x 350) top left; on the right three gold groups (Play, Fix a note, Please check); full-width tab glass at the bottom (148 high) with six string lines, fret numbers in small dark chips, uncertain notes dashed orange with a small `?`, and a `#ff4a2a` playhead. Top bar gains a **Tab** button after Metronome; the In and Out controls move 14 px closer together to make room (see `foundry.css`, `.top` and `.io`).

**Windows:** the Record window is two tolex plates side by side (controls left, camera right). The IR library is one plate with a glass list. Window background is `win_bg`. Only the client area is drawn; the title bar stays the system's.

**Not verified:** the C++ for any of this. Looks were checked in Edge renders only.
