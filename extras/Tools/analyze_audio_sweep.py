"""Analyse the capture of the AUDIO_OUT pin of the FT81x made while the AudioSweep example plays (see run_sweep.ps1).

Usage:  python analyze_audio_sweep.py <capture directory> [more directories...] [--md output.md] [--hide-silent]

Each directory holds digital_0.bin (binary export of Logic 2: transitions of the pin) and sweep.log (log of the sketch: "T <start> <end> <section> <label>").
AUDIO_OUT is a PWM with a fixed carrier: the duty cycle of each carrier cell is the audio sample. The script rebuilds the duty series (exactly, from the
transitions), finds the sync beep to align the log with the capture, and measures every sound: dominant frequencies, AC amplitude and duration.
"""
import sys, os, re, struct, math
import numpy as np


def read_logic_binary(path):
    with open(path, 'rb') as f:
        data = f.read()
    if data[:8] != b'<SALEAE>':
        raise ValueError('not a Logic 2 binary export: ' + path)
    version, kind = struct.unpack_from('<ii', data, 8)
    if kind != 0:
        raise ValueError('not a digital export')
    initial, begin, end, count = struct.unpack_from('<IddQ', data, 16)
    times = np.frombuffer(data, dtype='<f8', count=count, offset=44)
    return initial, begin, end, times


def duty_series(initial, begin, end, times):
    """Duty cycle of every carrier cell. Returns (duty array, cell period in s, time of the first cell)"""
    state = (initial + np.arange(len(times) + 1)) & 1                       # state before each transition (the first interval is [begin, times[0]])
    t_all = np.concatenate(([begin], times, [end]))
    high = np.concatenate(([0.0], np.cumsum(state * np.diff(t_all))))       # cumulative high time at each transition
    # Rising edges: the transitions that go from low to high
    rise = times[((initial + np.arange(len(times))) & 1) == 0]
    d = np.diff(rise)
    base = np.median(d)
    good = np.abs(d - base) < 0.05 * base
    cell = float(np.mean(d[good]))                                          # carrier period (the cells with a 100 % duty have no edge and are left out)
    t0 = float(rise[0])
    n = int((end - t0) / cell)
    grid = t0 + cell * np.arange(n + 1)
    h = np.interp(grid, t_all, high)
    return np.diff(h) / cell, cell, t0


def peaks(spectrum, freqs, lo, hi, count=3):
    """Dominant frequencies (parabolic interpolation) of a magnitude spectrum: up to 'count' local maxima above 15 % of the biggest one"""
    band = (freqs >= lo) & (freqs <= hi)
    s = np.where(band, spectrum, 0.0)
    df = freqs[1] - freqs[0]
    top = s.max()
    out = []
    work = s.copy()
    for _ in range(count):
        k = int(np.argmax(work))
        if work[k] < 0.15 * top or work[k] <= 0:
            break
        if 1 <= k < len(s) - 1:
            a, b, c = np.log(s[k - 1] + 1e-12), np.log(s[k] + 1e-12), np.log(s[k + 1] + 1e-12)
            kk = k + 0.5 * (a - c) / (a - 2 * b + c) if (a - 2 * b + c) != 0 else k
        else:
            kk = k
        out.append((kk * df, float(s[k])))
        w = max(3, int(0.05 * k))
        work[max(0, k - w):k + w + 1] = 0
    return out


def measure(x, cell_rate, idle):
    xm = x - x.mean()
    win = np.hanning(len(xm))
    sp = np.abs(np.fft.rfft(xm * win)) * 2 / win.sum()
    fr = np.fft.rfftfreq(len(xm), 1 / cell_rate)
    pk = peaks(sp, fr, 15.0, 20000.0)
    return {
        'mean': float(x.mean()), 'ac_rms': float(xm.std()), 'p2p': float(np.percentile(x, 99) - np.percentile(x, 1)),
        'active': float(np.mean(np.abs(x - idle) > 0.02)), 'peaks': pk,
    }


def analyse_dir(directory):
    initial, begin, end, times = read_logic_binary(os.path.join(directory, 'digital_0.bin'))
    duty, cell, t0 = duty_series(initial, begin, end, times)
    rate = 1.0 / cell
    idle = float(np.median(duty[: int(0.8 * rate)]))                        # The capture starts with silence
    # Sync beep: first moment where the smoothed duty leaves the idle value
    k = 20
    sm = np.convolve(duty, np.ones(k) / k, mode='same')
    sm[:200] = idle; sm[-200:] = idle                                       # The first and last cells of a capture are partial
    dev = np.nonzero(np.abs(sm - idle) > 0.05)[0]
    if len(dev) == 0:
        raise RuntimeError('no sync beep found in ' + directory)
    t_sync = t0 + dev[0] * cell
    # After the beep the sketch stops the synthesizer: the idle duty may be different. It is measured in the silence between the beep and the first sound
    i_idle = int((t_sync + 0.45 - t0) * rate)
    idle = float(np.median(duty[i_idle:i_idle + int(0.25 * rate)]))
    section_file = os.path.join(directory, 'section.txt')
    wanted = open(section_file).read().strip() if os.path.exists(section_file) else None
    items = []
    for line in open(os.path.join(directory, 'sweep.log'), encoding='utf-8-sig', errors='replace'):
        m = re.match(r'T (\d+) (\d+) (\w) (\S+)', line.strip())
        if m and (wanted is None or m.group(3) == wanted):
            items.append((int(m.group(1)), int(m.group(2)), m.group(3), m.group(4)))
    results = []
    blk = int(0.005 * rate)                                                 # The sound is found with the standard deviation of blocks of 5 ms
    for (a, b, section, label) in items:
        w = int(0.1 * rate)                                                 # Slow variations (the level held after a sound) are removed with a 100 ms moving average
        j0 = int((t_sync + a / 1000.0 - 0.02 - t0) * rate)
        j1 = int((t_sync + b / 1000.0 - 0.01 - t0) * rate)                  # The sketch stops the sound at b: the step that follows is not part of the sound
        if j1 + w > len(duty) or j0 - w < 0:
            results.append((section, label, a, b, None))
            continue
        ext = duty[j0 - w:j1 + w]
        cs = np.concatenate(([0.0], np.cumsum(ext)))
        ma = (cs[2 * w:] - cs[:-2 * w]) / (2 * w)                           # Centered moving average: ma[i] is the mean of ext[i : i + 2w]
        seg = duty[j0:j1] - ma[: j1 - j0]
        nb = len(seg) // blk
        stds = seg[:nb * blk].reshape(nb, blk).std(axis=1)
        act = np.nonzero(stds > 0.02)[0]
        r = {'dc_end': float(duty[j1 - int(0.05 * rate):j1].mean())}        # Level at the end: the synthesizer holds its last level when a sound ends
        if len(act) == 0:
            r['silent'] = True
        else:
            i_s, i_e = act[0] * blk, (act[-1] + 1) * blk
            region = seg[i_s:i_e]
            r['start_ms'] = (j0 + i_s) / rate * 1000.0 - (t_sync + a / 1000.0 - t0) * 1000.0
            r['sound_ms'] = (i_e - i_s) / rate * 1000.0
            if len(region) >= 256:
                r.update(measure(region, rate, 0.0))
        results.append((section, label, a, b, r))
    info = {'carrier_hz': rate, 'idle': idle, 'duration': end - begin, 't_sync': t_sync - begin}
    return info, results


def nominal_note(m):
    return 440.0 * 2 ** ((m - 69) / 12.0)


def fmt_peaks(pk):
    return ', '.join('%.1f' % f for f, _ in pk) if pk else '-'


def report(directory, md):
    info, results = analyse_dir(directory)
    out = []
    out.append('## %s' % os.path.basename(os.path.abspath(directory)))
    out.append('')
    out.append('Carrier %.2f kHz, idle duty %.3f, capture %.1f s, sync beep at %.3f s.' % (info['carrier_hz'] / 1e3, info['idle'], info['duration'], info['t_sync']))
    out.append('')
    sec = results[0][0] if results else '?'
    if sec in ('W', 'X', 'Y', 'Z'):                                         # Effect codes: the value is the number after the label
        results = [(s_, 'CODE_0x%02X' % (int(l_.split('_')[1]) if '_' in l_ else 0), a_, b_, r_) for (s_, l_, a_, b_, r_) in results]
    if sec in ('P', 'Q'):
        out.append('| MIDI note | nominal Hz | measured Hz | ratio | AC rms | p2p |')
        out.append('|---|---|---|---|---|---|')
        ratios = []
        for (s, label, a, b, r) in results:
            m = int(label.split('_')[1])
            if r is None or 'peaks' not in r or not r['peaks']:
                out.append('| %d | %.2f | - | - | - | - |' % (m, nominal_note(m)))
                continue
            f = r['peaks'][0][0]
            ratios.append(f / nominal_note(m))
            out.append('| %d | %.2f | %.2f | %.4f | %.3f | %.3f |' % (m, nominal_note(m), f, f / nominal_note(m), r['ac_rms'], r['p2p']))
        if ratios:
            out.append('')
            out.append('Ratio measured/nominal: median %.4f, min %.4f, max %.4f.' % (np.median(ratios), min(ratios), max(ratios)))
    elif sec == 'V':
        out.append('| label | volume | AC rms | p2p | duty at the end | peak Hz |')
        out.append('|---|---|---|---|---|---|')
        for (s, label, a, b, r) in results:
            name, _, vol = label.rpartition('_')
            if not vol.isdigit():                                           # volume 0 is not written in the label
                name, vol = label, '0'
            if r is None or 'peaks' not in r:
                out.append('| %s | %s | - | - | - | - |' % (name, vol)); continue
            out.append('| %s | %s | %.4f | %.3f | %.3f | %s |' % (name, vol, r['ac_rms'], r['p2p'], r['dc_end'], fmt_peaks(r['peaks'][:1])))
    else:
        out.append('| label | logged ms | sound starts (ms) | sound lasts (ms) | peaks Hz (strongest first) | AC rms | p2p | DC level at the end |')
        out.append('|---|---|---|---|---|---|---|---|')
        silent_codes = []
        for (s, label, a, b, r) in results:
            if r is None:
                out.append('| %s | %d | - | - | - | - | - | - |' % (label, b - a)); continue
            if r.get('silent') and HIDE_SILENT:
                silent_codes.append(label); continue
            if r.get('silent') or 'peaks' not in r:
                out.append('| %s | %d | - | %s | - | - | - | %.3f |' % (label, b - a, 'silent' if r.get('silent') else '%.0f' % r.get('sound_ms', 0), r['dc_end'])); continue
            out.append('| %s | %d | %.0f | %.0f | %s | %.4f | %.3f | %.3f |' % (label, b - a, r['start_ms'], r['sound_ms'], fmt_peaks(r['peaks']), r['ac_rms'], r['p2p'], r['dc_end']))
    if sec in ('W', 'X', 'Y', 'Z') and HIDE_SILENT:
        out.append('')
        if len(silent_codes) == len(results):
            out.append('All %d codes of this block are silent.' % len(results))
        else:
            out.append('Silent: %d of the %d codes of this block (all the others are in the table).' % (len(silent_codes), len(results)))
    text = '\n'.join(out)
    print(text)
    md.append(text)


HIDE_SILENT = False

if __name__ == '__main__':
    args = sys.argv[1:]
    if '--hide-silent' in args:
        args.remove('--hide-silent'); HIDE_SILENT = True
    md_path = None
    if '--md' in args:
        i = args.index('--md'); md_path = args[i + 1]; del args[i:i + 2]
    md = []
    for d in args:
        report(d, md); print()
    if md_path:
        with open(md_path, 'w', encoding='utf-8') as f:
            f.write('\n\n'.join(md) + '\n')
