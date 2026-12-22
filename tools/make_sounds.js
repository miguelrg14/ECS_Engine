// Copyright (c) 2026 Miguel Rodriguez Gallego
// This code is released under the MIT License.

// Generates every sound of the demo, so none of them needs a license. Run it from the
// repository's root:  node tools/make_sounds.js

const fs = require('fs');

const rate   = 22050;
const folder = 'Game/assets/sounds/';

let seed = 1;
const noise = () => { seed = (seed * 16807) % 2147483647; return seed / 1073741823.5 - 1; };

/// Writes mono 16-bit WAV; `sample` gets the time in seconds.
function save (name, seconds, sample)
{
    const count  = Math.round (seconds * rate);
    const values = Float64Array.from ({ length: count }, (_, i) => sample (i / rate, i));
    const peak   = values.reduce ((max, value) => Math.max (max, Math.abs (value)), 1e-9);
    const file   = Buffer.alloc (44 + count * 2);

    file.write ('RIFF', 0);  file.writeUInt32LE (36 + count * 2, 4);  file.write ('WAVEfmt ', 8);
    file.writeUInt32LE (16, 16);  file.writeUInt16LE (1, 20);  file.writeUInt16LE (1, 22);
    file.writeUInt32LE (rate, 24);  file.writeUInt32LE (rate * 2, 28);  file.writeUInt16LE (2, 32);  file.writeUInt16LE (16, 34);
    file.write ('data', 36);  file.writeUInt32LE (count * 2, 40);

    values.forEach ((value, i) => file.writeInt16LE (Math.round (value / peak * 0.9 * 32767), 44 + i * 2));

    fs.writeFileSync (folder + name + '.wav', file);
}

const tau  = Math.PI * 2;
const sine = (frequency, t) => Math.sin (tau * frequency * t);
const note = semitones => 440 * 2 ** (semitones / 12);         // 0 is A4

/// Notes one after another, each with a soft bell.
const melody = (notes, step, decay) => t => notes.reduce ((sum, semitones, i) =>
{
    const local = t - i * step;
    return local < 0 ? sum : sum + (sine (note (semitones), local) + 0.3 * sine (note (semitones) * 2, local)) * Math.exp (-local * decay) * Math.min (local * 200, 1);
}, 0);

fs.mkdirSync (folder, { recursive: true });

save ('jump',   0.22, t => Math.sin (tau * (260 * t + 900 * t * t)) * Math.exp (-t * 9) * Math.min (t * 300, 1));
save ('orb',    0.60, melody ([7, 14], 0.07, 8));
save ('win',    1.60, melody ([3, 7, 10, 15], 0.14, 3.5));
save ('lose',   1.40, melody ([3, -1, -6], 0.22, 3.5));
save ('caught', 0.45, t => (sine (180 - 160 * t, t) + 0.6 * Math.sign (sine (90 - 70 * t, t)) + 0.3 * noise ()) * Math.exp (-t * 7));

{
    let low = 0;
    save ('land',  0.18, t => { low += (noise () - low) * 0.12; return (low * 2 + sine (75 - 120 * t, t)) * Math.exp (-t * 26); });
}

{
    let low = 0;
    save ('knock', 0.16, t => { low += (noise () - low) * 0.35; return (low * 0.7 + sine (210, t) + 0.6 * sine (347, t) + 0.3 * sine (615, t)) * Math.exp (-t * 38); });
}

// Loops: only frequencies that complete whole cycles, so the end meets the beginning.

save ('drone', 1.0, t => (sine (92, t) + 0.6 * sine (184, t) + 0.35 * sine (277, t) + 0.2 * sine (461, t)) * (1 + 0.25 * sine (23, t)));

{
    const seconds = 16;
    const whole   = frequency => Math.round (frequency * seconds) / seconds;
    const chords  = [[-21, -9, -5, -2], [-24, -12, -9, -5], [-26, -14, -10, -7], [-19, -7, -4, 0]];

    save ('music', seconds, t =>
    {
        let sum = 0;

        chords.forEach ((chord, i) =>
        {
            // Each chord fades in and out around its four seconds, also across the end of the loop.
            const center = i * 4 + 2;
            const away   = Math.min (Math.abs (t - center), seconds - Math.abs (t - center));
            const level  = Math.max (0, 1 - away / 3.2);

            chord.forEach ((semitones, k) => { sum += level * level * (sine (whole (note (semitones)), t) + 0.25 * sine (whole (note (semitones) * 2.003), t)) / (k + 1.5); });

            // And a slow arpeggio over it.
            const beat  = Math.floor (t * 2), local = t - beat / 2;
            if (Math.floor (beat / 8) === i) sum += 0.35 * sine (note (chord[1 + beat % 3] + 12), local) * Math.exp (-local * 5) * Math.min (local * 80, 1);
        });

        return sum;
    });
}
