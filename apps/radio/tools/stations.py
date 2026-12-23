"""stations.py: plays a list of stations on a board, each for a while, and prints what happened to each: the test of
radio.app against the directory's stations (docs/Internet_Radio_Study.md, steps 2 and 3).

    python stations.py cmm2|pico|host SECONDS hls|plain|all COUNT [OFFSET]     stations from the radio-browser directory
    python stations.py cmm2|pico|host SECONDS URL [URL ...]

host runs the PC build (apps/radio/out/host/radio, under Linux or WSL) with no sound, taking each stream at the rate
sound would.

The directory's most clicked working stations are taken (hls: those it marks as HLS; plain: the rest), or with
RB_ORDER=random in the environment a random sample of its working stations. The board is
driven through apps/codecbench/tools/cm.py or pm.py; the app is A:/radio/radio.app (CMM2) or B:/radio/radio.app."""
import json, os, re, sys, urllib.parse, urllib.request

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, os.path.join(HERE, '..', '..', 'codecbench', 'tools'))


sys.stdout.reconfigure(encoding='utf-8', errors='replace')


def directory(kind, count, offset):
    order = os.environ.get('RB_ORDER', 'clickcount')               # (RB_ORDER=random: a sample of the whole directory)
    q = dict(hidebroken='true', order=order, reverse='false' if order == 'random' else 'true',
             limit=str(count * (40 if kind == 'hls' else 2)), offset=str(offset))
    for s in ('de1', 'de2', 'fi1', 'nl1', 'at1'):
        try:
            r = urllib.request.Request('https://%s.api.radio-browser.info/json/stations/search?%s' % (s, urllib.parse.urlencode(q)),
                                       headers={'User-Agent': 'codecbench/1.0'})
            found = json.load(urllib.request.urlopen(r, timeout=30))
            break
        except Exception as e:
            print('(%s: %s)' % (s, e))
    else:
        sys.exit('no radio-browser server answered')
    out = []
    for st in found:
        if kind == 'all' or (kind == 'hls') == bool(st.get('hls')):
            out.append((st.get('url_resolved') or st['url'], '%s [%s %s]' % (st['name'].strip()[:36], st.get('codec'), st.get('bitrate'))))
    return out[:count]


def main():
    board, seconds = sys.argv[1], int(sys.argv[2])
    if sys.argv[3] in ('hls', 'plain', 'all'):
        todo = directory(sys.argv[3], int(sys.argv[4]), int(sys.argv[5]) if len(sys.argv) > 5 else 0)
    else:
        todo = [(u, '') for u in sys.argv[3:]]
    con = None
    if board == 'cmm2':
        import cm
        con, app, quote = cm.CM(), 'A:/radio/radio.app', False
    elif board == 'pico':
        import pm
        con, app, quote = pm.PM(), 'B:/radio/radio.app', True
    if con:
        con.attention()
    good = 0
    for url, name in todo:
        args = '%s -t %d' % (url, seconds)
        try:
            if con:
                out = con.cmd('RUN "%s", %s' % (app, '"%s"' % args if quote else args), seconds + 60)
            else:
                import subprocess
                out = subprocess.run([os.path.join(HERE, '..', 'out', 'host', 'radio'), url, '-n', '-t', str(seconds)],
                                     capture_output=True, timeout=seconds + 60).stdout.decode('utf-8', 'replace')
        except Exception as e:
            print('HUNG  %s %s\n      %s' % (name, url, str(e)[-300:].replace('\n', ' | ')))
            if con:
                con.attention()
            continue
        fmt = re.search(r'^(MP3|AAC|HE-AAC[^,]*), .*$', out, re.M)
        tot = re.search(r'Totals: .*\((\d+)\.\d s of sound\)', out)
        err = re.search(r'decoder errors (\d+), bytes passed over (\d+), underruns (\d+), fill calls \d+, connections (\d+), drops (\d+)', out)
        cannot = re.search(r'Cannot play it: (.*)', out)
        sound = int(tot.group(1)) if tot else 0
        ok = sound >= seconds * 0.6 and not cannot
        good += ok
        print('%s %s %s' % ('ok   ' if ok else 'FAIL ', name, url[:90]))
        print('      %s; %d s of sound in %d s%s%s' % (fmt.group(0).strip() if fmt else 'no format', sound, seconds,
              '; errors %s, passed over %s, underruns %s, connections %s, drops %s' % err.groups() if err else '',
              '; ' + cannot.group(0).strip() if cannot else ''), flush=True)
    print('%d of %d played' % (good, len(todo)))


if __name__ == '__main__':
    main()
