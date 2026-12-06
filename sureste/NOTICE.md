# Third-party notices

The Sureste code in this folder is released under the MIT license (see `LICENSE`). It uses ideas and
code from the projects below, which keep their own copyright.

## Rings (Mutable Instruments)

The resonator bank of the bars family (`setupRings` in `sureste_engine.h`) follows the resonator of
Rings by Mutable Instruments (`rings/dsp/resonator.cc`), including its stiffness table.

    Copyright 2015 Emilie Gillet.

    Permission is hereby granted, free of charge, to any person obtaining a copy
    of this software and associated documentation files (the "Software"), to deal
    in the Software without restriction, including without limitation the rights
    to use, copy, modify, merge, publish, distribute, sublicense, and/or sell
    copies of the Software, and to permit persons to whom the Software is
    furnished to do so, subject to the following conditions:

    The above copyright notice and this permission notice shall be included in all
    copies or substantial portions of the Software.

    THE SOFTWARE IS PROVIDED "AS IS", WITHOUT WARRANTY OF ANY KIND, EXPRESS OR
    IMPLIED, INCLUDING BUT NOT LIMITED TO THE WARRANTIES OF MERCHANTABILITY,
    FITNESS FOR A PARTICULAR PURPOSE AND NONINFRINGEMENT. IN NO EVENT SHALL THE
    AUTHORS OR COPYRIGHT HOLDERS BE LIABLE FOR ANY CLAIM, DAMAGES OR OTHER
    LIABILITY, WHETHER IN AN ACTION OF CONTRACT, TORT OR OTHERWISE, ARISING FROM,
    OUT OF OR IN CONNECTION WITH THE SOFTWARE OR THE USE OR OTHER DEALINGS IN THE
    SOFTWARE.

## String Mouth (s0ca) and the HAGIWO MOD2

The audio output stage of `sureste.ino` (PWM output on the XIAO RP2350) comes from the String Mouth
firmware by s0ca, written for the MOD2 by HAGIWO. String Mouth is released under CC0 1.0 (public
domain), see `string_mouth/README.md`.

## Karplus-Strong strings

The plucked-string model follows Karplus and Strong (1983) with the fractional delay of Jaffe and
Smith (1983). These are published algorithms.
