"""Generate the checked-in Windows icon with only the Python standard library."""
import math
import pathlib
import struct


def color(x, y):
    # Rounded blue square and a white picture frame.
    if math.hypot(max(abs(x - 0.5) - 0.29, 0), max(abs(y - 0.5) - 0.29, 0)) > 0.18:
        return (0, 0, 0, 0)
    c = (int(79 - 28 * y), int(122 - 43 * y), int(252 - 21 * y), 255)
    if 0.215 < x < 0.785 and 0.255 < y < 0.745:
        c = (239, 245, 255, 255)
        if 0.265 < x < 0.735 and 0.305 < y < 0.695:
            c = (77, 120, 236, 255)
            if (x - 0.64) ** 2 + (y - 0.4) ** 2 < 0.052**2:
                c = (255, 211, 106, 255)
            if y > 0.69 - max(0, 0.21 - abs(x - 0.41)) * 1.28:
                c = (242, 248, 255, 255)
            if x > 0.47 and y > 0.71 - max(0, 0.18 - abs(x - 0.63)) * 1.05:
                c = (194, 218, 255, 255)
    return c


def dib(size):
    pixels = bytearray()
    samples = 4
    for y in range(size - 1, -1, -1):
        for x in range(size):
            colors = [color((x + (sx + 0.5) / samples) / size, (y + (sy + 0.5) / samples) / size)
                      for sy in range(samples) for sx in range(samples)]
            alpha = sum(c[3] for c in colors)
            rgb = [round(sum(c[i] * c[3] for c in colors) / alpha) if alpha else 0 for i in range(3)]
            pixels.extend((rgb[2], rgb[1], rgb[0], round(alpha / len(colors))))
    mask = bytearray()
    for y in range(size - 1, -1, -1):
        row = bytearray(((size + 31) // 32) * 4)
        for x in range(size):
            if color((x + 0.5) / size, (y + 0.5) / size)[3] == 0:
                row[x // 8] |= 1 << (7 - x % 8)
        mask.extend(row)
    return struct.pack('<IiiHHIIiiII', 40, size, size * 2, 1, 32, 0, len(pixels), 0, 0, 0, 0) + pixels + mask


def main():
    sizes = [16, 24, 32, 48, 64, 128, 256]
    images = [dib(n) for n in sizes]
    offset = 6 + 16 * len(sizes)
    entries = bytearray()
    for size, data in zip(sizes, images):
        entries.extend(struct.pack('<BBBBHHII', size % 256, size % 256, 0, 0, 1, 32, len(data), offset))
        offset += len(data)
    target = pathlib.Path(__file__).resolve().parents[1] / 'res' / 'app.ico'
    target.write_bytes(struct.pack('<HHH', 0, 1, len(sizes)) + entries + b''.join(images))
    print(target)


if __name__ == '__main__':
    main()
