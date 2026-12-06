"""Check the SPI frames of the SpiProbe example on a capture of the bus (see run_spiprobe.ps1).

Usage:  python analyze_spi_probe.py <capture directory> [--md output.md]

The directory holds spi.log (the list of the frames sent by the sketch) and digital_1.bin (CS), digital_2.bin (SCK), digital_3.bin (MISO), digital_4.bin (MOSI),
binary exports of Logic 2. For every frame the script checks: the idle level of SCK (CPOL), the number of clock edges, the bytes read on MOSI at the sampling edge
of the mode (CPHA) with the bit order, the chip select (low for the whole frame, setup and hold times), the clock frequency, the setup and hold times of MOSI around
the sampling edge, and for the frames that read the FT81x, the bytes read on MISO.
"""
import sys, os, re, struct
import numpy as np


def read_bin(path):
    with open(path, 'rb') as f:
        data = f.read()
    assert data[:8] == b'<SALEAE>', path
    initial, begin, end, count = struct.unpack_from('<IddQ', data, 16)
    return int(initial), begin, end, np.frombuffer(data, dtype='<f8', count=count, offset=44)


class Signal:
    def __init__(self, path):
        self.initial, self.begin, self.end, self.t = read_bin(path)

    def at(self, t):
        """Level just before time t (a transition at t is not yet applied)"""
        return (self.initial + int(np.searchsorted(self.t, t, side='left'))) & 1

    def between(self, a, b):
        i, j = np.searchsorted(self.t, a, side='left'), np.searchsorted(self.t, b, side='right')
        return self.t[i:j]


def bits_to_bytes(bits, lsb):
    out = []
    for i in range(0, len(bits) - len(bits) % 8, 8):
        chunk = bits[i:i + 8]
        v = 0
        for k, b in enumerate(chunk):
            v |= b << (k if lsb else 7 - k)
        out.append(v)
    return out


def main():
    args = sys.argv[1:]
    md_path = None
    if '--md' in args:
        i = args.index('--md'); md_path = args[i + 1]; del args[i:i + 2]
    d = args[0]
    cs, sck, miso, mosi = (Signal(os.path.join(d, 'digital_%d.bin' % c)) for c in (1, 2, 3, 4))
    frames = []
    for line in open(os.path.join(d, 'spi.log'), encoding='utf-8-sig', errors='replace'):
        m = re.match(r'F (\d+) (\d) (\d) (\d+) (\w+) ([0-9A-F]+) (-?\d+) (\S+)', line.strip())
        if m:
            frames.append(dict(idx=int(m.group(1)), mode=int(m.group(2)), lsb=m.group(3) == '1', clock=int(m.group(4)), kind=m.group(5),
                               mosi=[int(m.group(6)[k:k + 2], 16) for k in range(0, len(m.group(6)), 2)], moff=int(m.group(7)),
                               miso=[int(m.group(8)[k:k + 2], 16) for k in range(0, len(m.group(8)), 2)] if m.group(8) != '-' else []))
    # Chip select frames: from a falling edge to the next rising edge
    falls = [t for k, t in enumerate(cs.t) if ((cs.initial + k) & 1) == 1]
    rises = [t for k, t in enumerate(cs.t) if ((cs.initial + k) & 1) == 0]
    lows = [(f, min([r for r in rises if r > f], default=cs.end)) for f in falls]
    print('%d frames in the list, %d chip select frames in the capture' % (len(frames), len(lows)))
    rows = []
    failures = 0
    header = '| # | mode | bits | clock set | kind | CPOL | MOSI bytes | CS frame | SCK kHz | CS setup us | CS hold us | MOSI setup ns | MOSI hold ns | MISO |'
    rows.append(header)
    rows.append('|' + '---|' * 14)
    for fr in frames:
        if fr['idx'] >= len(lows):
            rows.append('| %d | %d | %s | %d | %s | missing | | | | | | | | |' % (fr['idx'], fr['mode'], 'LSB' if fr['lsb'] else 'MSB', fr['clock'], fr['kind'])); failures += 1; continue
        t0, t1 = lows[fr['idx']]
        edges = sck.between(t0, t1)
        cpol, cpha = fr['mode'] >> 1, fr['mode'] & 1
        idle = sck.at(t0)
        ok_cpol = idle == cpol
        nbits = 8 * len(fr['mosi'])
        ok_edges = len(edges) == 2 * nbits
        info = {'sck': '', 'cs_setup': '', 'cs_hold': '', 'setup': '', 'hold': ''}
        mosi_ok = miso_ok = None
        if ok_edges:
            lead, trail = edges[0::2], edges[1::2]                      # Edges away from the idle level, and back
            samp = trail if cpha else lead
            bits = [mosi.at(t) for t in samp]
            got = bits_to_bytes(bits, fr['lsb'])
            mosi_ok = got == fr['mosi']
            per = np.diff(lead)
            per_bit = per[per < 1.5 * np.median(per)]
            info['sck'] = '%.0f' % (1.0 / np.mean(per_bit) / 1e3)
            info['cs_setup'] = '%.2f' % ((edges[0] - t0) * 1e6)
            info['cs_hold'] = '%.2f' % ((t1 - edges[-1]) * 1e6)
            tm = mosi.t
            su, ho = [], []
            for t in samp:
                k = int(np.searchsorted(tm, t, side='left'))            # tm[k-1] < t <= tm[k]
                su.append((t - tm[k - 1]) if k > 0 else 1.0)
                ho.append((tm[k] - t) if k < len(tm) else 1.0)
            info['setup'] = '%.0f' % (min(su) * 1e9)
            info['hold'] = '%.0f' % (min(ho) * 1e9)
            if fr['moff'] >= 0:
                mb = bits_to_bytes([miso.at(t) for t in samp], fr['lsb'])
                miso_ok = mb[fr['moff']:fr['moff'] + len(fr['miso'])] == fr['miso']
                miso_txt = ' '.join('%02X' % b for b in mb) + (' ok' if miso_ok else ' FAIL (expected %s at %d)' % (''.join('%02X' % b for b in fr['miso']), fr['moff']))
            else:
                miso_txt = '-'
        else:
            miso_txt = '-'
        good = ok_cpol and ok_edges and mosi_ok and (miso_ok is not False)
        if not good:
            failures += 1
        rows.append('| %d | %d | %s | %d | %s | %s | %s | %s | %s | %s | %s | %s | %s | %s |' % (
            fr['idx'], fr['mode'], 'LSB' if fr['lsb'] else 'MSB', fr['clock'], fr['kind'], 'ok' if ok_cpol else 'FAIL (idle %d, expected %d)' % (idle, cpol),
            ('ok' if mosi_ok else 'FAIL') if mosi_ok is not None else 'FAIL (%d edges, expected %d)' % (len(edges), 2 * nbits),
            'one frame, %.1f us' % ((t1 - t0) * 1e6), info['sck'], info['cs_setup'], info['cs_hold'], info['setup'], info['hold'], miso_txt))
    text = '\n'.join(rows)
    print(text)
    print('\n%d frames, %d failed' % (len(frames), failures))
    if md_path:
        with open(md_path, 'w', encoding='utf-8') as f:
            f.write(text + '\n\n%d frames, %d failed\n' % (len(frames), failures))


main()
