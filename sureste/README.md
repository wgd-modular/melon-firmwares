# Sureste

Sureste gathers sounds from the global south and the east: Asia-Pacific, Africa, Iran and South America.

Sureste turns the Melon into an instrument with sounds from the Sureste bank, grouped in families. Each family covers several related instruments, and P1 moves the timbre from one end to the other. There are six families: lamellophones, gamelan, handpan, bars, box strings, and harps and zithers. Each hit plays one note, and earlier notes keep ringing while they fade. Up to four notes can sound at once.

Spanish version: [MANUAL.md](MANUAL.md).

## Controls

| Control | What it does |
|---|---|
| **IN1** | Plays a note at the position of P1. |
| **IN2** | Plays the same note at another point of the family: P1 shifted by 15 to 40 % of the travel, to either side (it bounces back at the ends and changes on every hit). Somewhat louder than IN1. |
| **P1** | Position inside the family. Each end is an instrument, and between them the timbre changes continuously (see Families). It is read at the moment of each hit. |
| **P2** | Length of the notes: very short on the left, long on the right. It also changes the notes that are already ringing. |
| **P3 + CV** | The note. The CV plays melodies (1V/oct) and P3 transposes. The notes that are ringing also follow the CV (see Glide with the CV). |
| **Button, short press** (under 2 seconds) | Next family. The change happens 300 ms after release, to leave room for a double click. |
| **Button, long press** (2 seconds or more) | Previous family. From 2 seconds on the LED turns soft white. |
| **Button held + P3** | Chooses the scale of the current family (see Scales). |
| **Double click, second press held, + P3** | Chooses the tonic for the whole module (see Scales). |
| **OUT** | Audio output. |

The note and the position of P1 are read at the moment of each hit.

## Families

| # | Family | P1, left to right | Factory scale |
|---|---|---|---|
| 1 | Lamellophones | Sanza, likembé, mbira | Equiheptatonic |
| 2 | Gamelan | Gamelan, Bali bells, singing bowls | Slendro |
| 3 | Handpan | Handpan, handpan with gu | Kurd (minor) |
| 4 | Bars | Wood bar, Oaxaca marimba, balafon, metal bar | Major pentatonic |
| 5 | Box strings | Ronroco, charango, guitarrón | Minor pentatonic |
| 6 | Harps and zithers | Kora, koto, santur | Major |

Every travel is continuous: the proportions of the overtones, the body, the brightness of the strike and the other traits of each instrument move together between one point and the next. The scale belongs to the family and does not change when P1 moves (it changes with the held button and P3). After family 6 comes 1, and before 1 comes 6.

### Lamellophones

| P1 | Sound |
|---|---|
| Left | Bamboo sanza: bamboo tines in a wooden box, muted, with the "tuc" of the finger. With IN2 the buzz of the membrane wakes up. |
| Center | Likembé: metal tines, brighter, with a machine-like buzz. |
| Right | Mbira: metal tines with saturation and the small tin rattles that sound on the strike (in two of every three notes; with IN2, always and longer). |

### Gamelan

| P1 | Sound |
|---|---|
| Left | Gamelan: a note with a twin detuned by about 4 Hz (the beating called ombak) and few overtones that die quickly. |
| Center | Bali bells: brighter, with high overtones and a 6.5 Hz beating. It is the brightest point of the travel. |
| Right | Singing bowls: each mode is a pair of nearly equal frequencies, so the note moves with a slow beating. Darker, with a longer tail on low notes. |

### Handpan

| P1 | Sound |
|---|---|
| Left | Handpan: tuned steel with its overtone and the strike of the finger. |
| Right | Handpan with gu: adds the low body of the gu (about 60 Hz), with more beating and a longer tail. |

### Bars

| P1 | Sound |
|---|---|
| Left | Wood bar: dry and short, with a mallet strike. |
| Center left | Oaxaca marimba: with a resonant box. |
| Center right | Balafon: brighter, with a long tail. |
| Right | Metal bar: long and bright. |

### Box strings

| P1 | Sound |
|---|---|
| Left | Ronroco: paired strings with an octave, lower, with a round body. |
| Center | Charango: brighter, with short tails and a present octave string. |
| Right | Guitarrón: four strings in unison, octaves and a third harmonic string; brighter, with the fundamental trimmed. |

### Harps and zithers

| P1 | Sound |
|---|---|
| Left | Kora: two strings per note, gourd body. |
| Center | Koto: more attack and brightness, shorter tails. |
| Right | Santur: four strings, very bright, with a halo of sympathetic strings. |

## IN1 and IN2 together

When IN1 and IN2 arrive together, two notes of the same pitch sound, one from each input, like a strum: the IN2 note enters 12 to 25 ms later (different on every hit) with the timbre shifted. Each note is 3 dB lower in that case, so that the sum does not saturate.

An example with a clock divider: the fast output to IN1 and the slow one to IN2. Some notes get doubled with another view of the same instrument.

## Glide with the CV

In all six families a note keeps following the CV after the hit. A slew, a glide module or an LFO on the CV bends the notes that are ringing, up to one octave above or below the pitch of the hit. The body of each instrument and the sound of the strike keep their own pitch, as in the real instrument. In the strings, a note in the lowest octave may not reach the full octave downward.

The hit snaps to the scale, as always. While the note rings, its pitch follows the CV and is pulled toward the notes of the scale: it stays almost flat near each note, moves faster between two notes and never jumps. With a free scale (Libre) the note follows the CV exactly. With any CV source, such as a sequencer, an LFO or random voltages, the result is a glide between notes of the scale without an external quantizer.

While a scale or a tonic is being chosen with the button held, and afterwards until P3 is back at its starting position, the note stays where P3 was when the choice began.

## Scales

Each family has its own scale, the same one its instrument uses in Sureste. Notes that arrive through the CV snap to that scale. Some scales, such as slendro, equiheptatonic and shur, have notes that do not exist on a piano.

### Choosing the scale

With the button held, turn P3: the position of the knob chooses among 11 options. Notes that sound at that moment already use the chosen option, and the LED shows the colour of the option while the button is held. The colours are shuffled so that two neighbouring options do not look alike. When you release the button the choice is saved for that family. Each family keeps its own choice.

| P3 position (left to right) | LED | Option |
|---|---|---|
| 1 | white | The family's own scale (factory) |
| 2 | red | Major |
| 3 | cyan | Natural minor |
| 4 | yellow-green | Major pentatonic |
| 5 | blue | Minor pentatonic |
| 6 | green | Hirajoshi |
| 7 | pink | Shur |
| 8 | light blue | Slendro |
| 9 | orange | Equiheptatonic |
| 10 | violet | Chromatic: notes snap to semitones (all the notes of a piano) |
| 11 | lime green | Free: notes follow the CV without snapping, with any intermediate pitch. Useful for sliding the pitch or for your own tunings |

The selection starts when P3 moves a little with the button held. A press that does not move P3 is still a family change. With a CV cable connected, its voltage adds to P3 and also moves the selection: to choose, keep the CV still or unplug it.

While you choose, the note stays where P3 was when the choice began. When you release the button the note stays there too, and P3 does not move it until you bring the knob back to that position (or cross it). From then on P3 sets the note again. This pickup avoids a jump of pitch after choosing.

### Choosing the tonic

The tonic is the starting note of the scales (C, C♯, D… up to B). It applies to the whole module. Do a double click (two presses less than 300 ms apart), keep the second one held and turn P3, which chooses among the 12 tonics. The LED shows a paler colour for each tonic, also shuffled so that neighbours do not look alike: C red, C♯ light blue, D yellow, D♯ violet, E green, F pink, F♯ cyan, G orange, G♯ blue, A lime green, A♯ magenta, B aqua green. If P3 does not move, the tonic stays as it was. It only affects the scale modes: in chromatic and free it has no effect.

## How each hit sounds

### Notes at the same time

| Situation | What happens |
|---|---|
| Up to 4 notes | Each note keeps ringing until the end of its tail. |
| A fifth note arrives | The oldest note is faded out in about 3.5 ms. |
| Very fast hits | If the module cannot prepare a note in time, that hit does not sound. With normal rhythms it almost never happens. |

### Organic variation

Every hit changes a little, so two equal hits do not sound identical. In the strings, the plucking point and the nail or fingertip vary as well.

| What varies | How much |
|---|---|
| Strike timbre | ±8 % |
| Level | 0 to −2 dB |
| Balance of overtones or partials | ±20 % |
| Entry time | 0 to 3 ms of delay |

The delay of the strum between IN1 and IN2 adds to this entry time.

## LED

For those who have the RGB LED of the Melon connected. Without it the module works the same.

| The LED shows | When |
|---|---|
| Colour of the family | Always, dim at rest: lamellophones yellow, gamelan magenta, handpan sky blue, bars brown, box strings amber, harps and zithers red. |
| Flash of the colour | On every hit. Afterwards the brightness follows the output level and fades with the tails of the notes. |
| White, 1 blink | The family changed (next or previous). |
| Soft white | Button held for 2 s or more: on release, previous family. |
| Colour of the option | Button held while P3 moves: each scale has its colour. |
| Pale colour | Double click with the second press held: each tonic has its colour. |

## Memory

The module remembers the family, the scale of each family and the tonic when it is switched off.

## Loading the firmware

1. Take the Melon out of the rack or disconnect its power. Do not connect USB and the rack at the same time.
2. Hold the **B** button of the board and connect the USB cable to the computer.
3. A new disk appears. Copy the file `sureste.uf2` onto it.
4. The board restarts by itself with the new firmware.

A printable A5 manual is in [manual-a5.en.pdf](manual-a5.en.pdf) (Spanish: [manual-a5.pdf](manual-a5.pdf)).

## Technical notes

The engines run in real time at 36,621 Hz on the second core: modal resonators, Karplus-Strong strings and a resonator bank for the bars. Four voices use between 25 % and 72 % of the audio budget, depending on the family. The sources of the sounds and their calibration tables are in `sureste_engine.h` and `sureste_gains.h`; `dev/calib.cpp` regenerates the gain table. Compile with the `rp2040:rp2040:seeed_xiao_rp2350:freq=200,opt=Optimize2` board of the Earle Philhower core. Sending `b` over the USB serial port prints the cost of each family, `B` prints it along the whole travel of P1 and `s` prints the scale option saved for each family.

## License

MIT, see [LICENSE](LICENSE). Third-party credits and licenses are in [NOTICE.md](NOTICE.md).

## Author

Sounds from the Sureste bank, by Joaquín Contreras Soto. Melon module by wgd modular, based on the MOD2 by HAGIWO. The audio output comes from the String Mouth firmware by s0ca. The resonator bank of the bars is based on Rings by Mutable Instruments (Emilie Gillet, MIT license).
