"""getclips.py: records the benchmark's test clips, 30 s each from four stations that are on the air now, into
apps/codecbench/clips (git ignores it; the clips are the stations' broadcasts, for timing here and not for passing on):

    mp3.mp3     MPEG-1 layer 3, 44.1 kHz stereo, 128 kbit/s: four stations in five
    lc.aac      AAC-LC in ADTS, 44.1 or 48 kHz stereo, the highest bit rate found (the costly case)
    he.aac      HE-AAC (AAC-LC at 22.05 or 24 kHz stereo with SBR), 48 to 64 kbit/s
    hev2.aac    HE-AAC v2 (a mono core with SBR and parametric stereo), 32 kbit/s or less

    python apps/codecbench/getclips.py [name[:skip] ...]

(name:2 passes over the first two stations that would have done, for another choice.)

The stations come from the radio-browser directory (most clicked first), and the first of each kind whose stream
really is that kind is kept: the ADTS or MPEG header says, except that parametric stereo shows only when decoded
(codecbench names it), so hev2 is "a mono core at half rate from a station listed as AAC+" until then. Each clip
starts and ends on a frame, and clips.txt notes where each came from."""
import json, os, sys, time, urllib.parse, urllib.request

HERE = os.path.dirname(os.path.abspath(__file__))
OUT = os.path.join(HERE, 'clips')
UA = 'codecbench/1.0'
SECONDS = 30
SERVERS = ('de1', 'de2', 'fi1', 'nl1', 'at1')
AAC_RATES = (96000, 88200, 64000, 48000, 44100, 32000, 24000, 22050, 16000, 12000, 11025, 8000, 7350)
MP3_KBPS = (0, 32, 40, 48, 56, 64, 80, 96, 112, 128, 160, 192, 224, 256, 320)      # MPEG-1 layer 3
MP3_RATES = (44100, 48000, 32000)

KINDS = {       # name: (the directory's search, the test of a frame's header, the file's extension)
    'mp3':  ({'codec': 'MP3', 'bitrateMin': 128, 'bitrateMax': 128}, lambda h: h == ('mp3', 44100, 2, 128), '.mp3'),
    'lc':   ({'codec': 'AAC', 'bitrateMin': 128, 'limit': 100}, lambda h: h[0] == 'aac' and h[1] >= 44100 and h[2] == 2, '.aac'),
    'he':   ({'codec': 'AAC+', 'bitrateMin': 48, 'bitrateMax': 64}, lambda h: h[0] == 'aac' and h[1] <= 24000 and h[2] == 2, '.aac'),
    'hev2': ({'codec': 'AAC+', 'bitrateMin': 16, 'bitrateMax': 32}, lambda h: h[0] == 'aac' and h[1] <= 24000 and h[2] == 1, '.aac'),
}


def get(url, timeout=20):
    return urllib.request.urlopen(urllib.request.Request(url, headers={'User-Agent': UA}), timeout=timeout)


def stations(query):
    q = dict(hidebroken='true', order='clickcount', reverse='true', limit='40')
    q.update({k: str(v) for k, v in query.items()})
    for s in SERVERS:
        try:
            return json.load(get('https://%s.api.radio-browser.info/json/stations/search?%s' % (s, urllib.parse.urlencode(q))))
        except Exception as e:
            print('  (%s: %s)' % (s, e))
    sys.exit('no radio-browser server answered')


def frame(d, i):
    """(kind, rate, channels, kbit/s or 0), the frame's length and its samples, for a header at d[i], or None"""
    if i + 7 > len(d) or d[i] != 0xFF:
        return None
    if d[i + 1] & 0xF6 == 0xF0:                                    # ADTS: layer 0
        sf, ch = (d[i + 2] >> 2) & 15, ((d[i + 2] & 1) << 2) | (d[i + 3] >> 6)
        n = ((d[i + 3] & 3) << 11) | (d[i + 4] << 3) | (d[i + 5] >> 5)
        if sf > 12 or n < 7 or (d[i + 2] >> 6) != 1:              # (AAC-LC's profile only)
            return None
        return ('aac', AAC_RATES[sf], ch, 0), n, 1024 * ((d[i + 6] & 3) + 1)
    if d[i + 1] & 0xFE == 0xFA:                                    # MPEG-1 layer 3
        br, sf, pad = d[i + 2] >> 4, (d[i + 2] >> 2) & 3, (d[i + 2] >> 1) & 1
        if br in (0, 15) or sf == 3:
            return None
        return ('mp3', MP3_RATES[sf], 1 if d[i + 3] >> 6 == 3 else 2, MP3_KBPS[br]), 144000 * MP3_KBPS[br] // MP3_RATES[sf] + pad, 1152
    return None


def frames(d):
    """the first run of whole frames: where it starts, where SECONDS of it end, its first header, its seconds"""
    for i in range(min(len(d), 65536)):
        j, k = i, 0
        while k < 4:                                               # four in a row: a sync, not a chance
            f = frame(d, j)
            if not f or (k and f[0][:3] != first[:3]):
                break
            if not k:
                first = f[0]
            j += f[1]
            k += 1
        if k < 4:
            continue
        j, t = i, 0.0
        while t < SECONDS:
            f = frame(d, j)
            if not f or f[0][:3] != first[:3] or j + f[1] > len(d):
                break
            j += f[1]
            t += f[2] / first[1]
        return i, j, first, t
    return None


def record(url, want_bytes):
    """the stream's first bytes: no Icy-MetaData asked for, so they are the audio alone"""
    r = get(url)
    ctype = r.headers.get('Content-Type', '')
    if 'mpegurl' in ctype or 'html' in ctype or 'video' in ctype:
        raise IOError('not a plain stream: ' + ctype)
    d, t0 = b'', time.time()
    while len(d) < want_bytes and time.time() - t0 < SECONDS + 25:
        b = r.read(8192)
        if not b:
            break
        d += b
    r.close()
    return d


def main():
    os.makedirs(OUT, exist_ok=True)
    notes = []
    for name in (sys.argv[1:] or list(KINDS)):
        name, skip = (name.split(':') + ['0'])[:2]
        skip = int(skip)
        query, ok, ext = KINDS[name]
        print(name + ':')
        found = stations(query)
        if name == 'lc':                                           # the highest bit rates first
            found.sort(key=lambda st: -int(st.get('bitrate') or 0))
        for st in found:
            url, kbps = st.get('url_resolved') or st['url'], int(st.get('bitrate') or 0) or 128
            if '.m3u8' in url or 'hls' in (st.get('hls') and 'hls' or ''):
                continue
            try:
                head = record(url, 24000)                          # a look at its header first
                f = frames(head)
                if not f or not ok(f[2]):
                    print('  no: %s (%s)' % (st['name'].strip()[:40], f[2] if f else 'no frames'))
                    continue
                d = record(url, max(kbps, f[2][3], 24) * 125 * (SECONDS + 4) + 65536)
                f = frames(d)
                if not f or not ok(f[2]) or f[3] < SECONDS:
                    print('  short: %s (%.1f s)' % (st['name'].strip()[:40], f[3] if f else 0))
                    continue
            except Exception as e:
                print('  failed: %s (%s)' % (st['name'].strip()[:40], e))
                continue
            if skip:
                skip -= 1
                print('  passed over: %s' % st['name'].strip()[:40])
                continue
            clip = d[f[0]:f[1]]
            open(os.path.join(OUT, name + ext), 'wb').write(clip)
            note = '%s%s: %d bytes, %.1f s, %s %d Hz %d ch, %d kbit/s; %s; %s' % (
                name, ext, len(clip), f[3], f[2][0], f[2][1], f[2][2], round(len(clip) * 8 / f[3] / 1000),
                st['name'].strip(), url)
            print('  ' + note)
            notes.append(note)
            break
        else:
            print('  none found')
    if notes:
        old = []
        p = os.path.join(OUT, 'clips.txt')
        if os.path.exists(p):
            done = tuple(n.split(':')[0] for n in notes)
            old = [l for l in open(p, encoding='utf-8').read().splitlines() if l and not l.startswith(done)]
        open(p, 'w', encoding='utf-8').write('\n'.join(old + notes) + '\n')


if __name__ == '__main__':
    main()
