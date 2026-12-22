// Copyright (c) 2026 Miguel Rodriguez Gallego
// This code is released under the MIT License.

// Computes the normal map and the surface map of a texture from its brightness: what is dark is taken
// as deep and rough. It works for wood, stone or fabric photographed with soft light. Run it from
// the repository's root:  node tools/make_surface_maps.js Game/assets/textures/wood.png [depth]
//
// Writes wood-normal.png (relief) and wood-surface.png (red: light that reaches it, green: roughness,
// blue: metallic), both of which repeat without a seam if the texture does.

const fs   = require('fs');
const zlib = require('zlib');

/// Reads an 8-bit RGB or RGBA PNG and returns its brightness, 0 to 1.
function read_brightness (path)
{
    const file = fs.readFileSync (path);
    const data = [];
    let width, height, channels;

    for (let at = 8; at < file.length; )
    {
        const length = file.readUInt32BE (at), type = file.toString ('latin1', at + 4, at + 8), body = file.subarray (at + 8, at + 8 + length);

        if (type === 'IHDR')
        {
            [width, height] = [body.readUInt32BE (0), body.readUInt32BE (4)];
            channels = { 2: 3, 6: 4 }[body[9]];
            if (body[8] !== 8 || !channels || body[12] !== 0) throw new Error ('Only 8-bit RGB or RGBA, not interlaced');
        }

        if (type === 'IDAT') data.push (body);
        at += length + 12;
    }

    const raw = zlib.inflateSync (Buffer.concat (data)), stride = width * channels, pixels = Buffer.alloc (stride * height);

    for (let y = 0; y < height; ++y)
    {
        const filter = raw[y * (stride + 1)];

        for (let x = 0; x < stride; ++x)
        {
            const left    = x >= channels ? pixels[y * stride + x - channels] : 0;
            const up      = y > 0 ? pixels[(y - 1) * stride + x] : 0;
            const corner  = x >= channels && y > 0 ? pixels[(y - 1) * stride + x - channels] : 0;
            const guess   = left + up - corner;
            const nearest = Math.min (Math.abs (guess - left), Math.abs (guess - up), Math.abs (guess - corner));
            const paeth   = nearest === Math.abs (guess - left) ? left : nearest === Math.abs (guess - up) ? up : corner;

            pixels[y * stride + x] = raw[y * (stride + 1) + 1 + x] + [0, left, up, (left + up) >> 1, paeth][filter];
        }
    }

    const brightness = Float64Array.from ({ length: width * height }, (_, i) =>
        (pixels[i * channels] * 0.299 + pixels[i * channels + 1] * 0.587 + pixels[i * channels + 2] * 0.114) / 255);

    return { width, height, brightness };
}

function write_png (path, width, height, color_of)
{
    const raw = Buffer.alloc ((width * 3 + 1) * height);

    for (let y = 0; y < height; ++y)
    {
        for (let x = 0; x < width; ++x) color_of (x, y).forEach ((value, i) => { raw[y * (width * 3 + 1) + 1 + x * 3 + i] = Math.round (Math.min (Math.max (value, 0), 1) * 255); });
    }

    const chunk = (type, body) =>
    {
        const bytes = Buffer.alloc (body.length + 12);
        bytes.writeUInt32BE (body.length, 0);
        bytes.write (type, 4, 'latin1');
        body.copy (bytes, 8);
        bytes.writeUInt32BE (zlib.crc32 (bytes.subarray (4, 8 + body.length)), 8 + body.length);
        return bytes;
    };

    const header = Buffer.alloc (13);
    header.writeUInt32BE (width, 0);
    header.writeUInt32BE (height, 4);
    header.set ([8, 2, 0, 0, 0], 8);

    fs.writeFileSync (path, Buffer.concat ([Buffer.from ('\x89PNG\r\n\x1a\n', 'latin1'), chunk ('IHDR', header), chunk ('IDAT', zlib.deflateSync (raw, { level: 9 })), chunk ('IEND', Buffer.alloc (0))]));
}

const path  = process.argv[2];
const depth = Number (process.argv[3] ?? 6);
const { width, height, brightness } = read_brightness (path);

const at = (map, x, y) => map[((y + height) % height) * width + (x + width) % width];

/// Average of the pixels around each one, wrapping at the edges.
const blur = (map, radius) => [[1, 0], [0, 1]].reduce ((source, [dx, dy]) => source.map ((_, i) =>
{
    let sum = 0;
    for (let k = -radius; k <= radius; ++k) sum += at (source, i % width + k * dx, Math.floor (i / width) + k * dy);
    return sum / (radius * 2 + 1);
}), map);

const fine = blur (brightness, 1), wide = blur (brightness, 12);

// Only what is darker than its surroundings is a groove: a plank of dark wood is not lower than the rest.
const relief = fine.map ((value, i) => Math.min (value - wide[i], 0.06));

write_png (path.replace ('.png', '-normal.png'), width, height, (x, y) =>
{
    const nx = (at (relief, x - 1, y) - at (relief, x + 1, y)) * depth;
    const ny = (at (relief, x, y + 1) - at (relief, x, y - 1)) * depth;      // green points to the top of the image
    const length = Math.hypot (nx, ny, 1);

    return [nx / length * 0.5 + 0.5, ny / length * 0.5 + 0.5, 1 / length * 0.5 + 0.5];
});

write_png (path.replace ('.png', '-surface.png'), width, height, (x, y) =>
{
    const groove = Math.min (Math.max (-at (relief, x, y) * 5, 0), 1);

    return [1 - groove * 0.7, 0.72 + groove * 0.28 - (at (fine, x, y) - 0.5) * 0.3, 1];
});
