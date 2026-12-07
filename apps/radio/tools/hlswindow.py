"""hlswindow.py: how far back do the directory's HLS stations go?

    python hlswindow.py [COUNT]

For each of the directory's most clicked HLS stations (COUNT of them, 60 unless given) the media playlist is read
(through its master, if it has one, taking the first variant) and the length of what it lists is added up from its
#EXTINF lines: that is what radio.app can go back in (B, [ and ], , and .). A playlist with #EXT-X-ENDLIST is a
recording, not a station, and is left out. For the BBC's, whose entries name the playlist with no window
(...norewind.m3u8), the one beside it is read as radio.app reads it."""
import re, sys, urllib.parse, urllib.request
import stations

AGENT = {'User-Agent': 'radio.app/0.1'}


def get(url):
    return urllib.request.urlopen(urllib.request.Request(url, headers=AGENT), timeout=15).read().decode('utf-8', 'replace')


def window(url):
    m = re.search(r'\.isml/[^/]+\.m3u8$', url)                     # (a Unified Streaming origin: its master, as source.c)
    if m:
        url = url[:m.start()] + '.isml/.m3u8'
    text = get(url)
    for _ in range(3):
        if '#EXT-X-STREAM-INF' not in text:
            break
        lines = text.split('\n')
        nxt = next(l.strip() for i, l in enumerate(lines) if i and lines[i - 1].startswith('#EXT-X-STREAM-INF') and l.strip())
        url = urllib.parse.urljoin(url, nxt)
        text = get(url)
    if '#EXT-X-ENDLIST' in text:
        return None
    return sum(float(x) for x in re.findall(r'#EXTINF:([\d.]+)', text))


def main():
    count = int(sys.argv[1]) if len(sys.argv) > 1 else 60
    kept = []
    for url, name in stations.directory('hls', count, 0):
        try:
            s = window(url)
        except Exception as e:
            print('%-52s  (%s)' % (name[:52], str(e)[:40]))
            continue
        if s is None:
            continue
        kept.append(s)
        print('%-52s  %s' % (name[:52], '%d s' % s if s < 600 else '%.1f hours' % (s / 3600) if s >= 3600 else '%d minutes' % (s / 60)))
    kept.sort()
    n = len(kept)
    print('\n%d stations: %d keep under a minute, %d a minute to ten, %d ten minutes to an hour, %d an hour or more' % (
        n, sum(s < 60 for s in kept), sum(60 <= s < 600 for s in kept), sum(600 <= s < 3600 for s in kept), sum(s >= 3600 for s in kept)))


if __name__ == '__main__':
    sys.stdout.reconfigure(encoding='utf-8', errors='replace')
    main()
