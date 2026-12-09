"""taps.py: works radio.app on a board from a script, by the touches it takes from the serial console (ui.c: a
terminal's mouse report, ESC [ < 0 ; x ; y M a finger down and ... m a finger lifted), and prints what the console
showed. For a screen 320 x 240. The board's console is codecbench's pm.py (PM_PORT, default COM59).

    python taps.py STEP [STEP ...]

    run:COMMAND           the command typed at the prompt, e.g. run:RUN "B:/radio/radio.app", "-v"
    wait:TEXT             until the console has shown TEXT (40 s at most)
    sleep:SECONDS
    view:NAME             the list on the screen, for the buttons' places: favs found subs pfound eps
    btn:CAPTION           a button touched: Play, Search, Stop, Vol +...
    hold:CAPTION,SECONDS  a button held down
    tab:Stations | tab:Podcasts
    line:N                the list's line N touched (1 is the top one on the screen)
    drag:N,M              a finger put on line N and drawn to line M
    type:TEXT             TEXT typed on the keyboard, a key at a time (it finds the page each character is on)
    key:NAME              Ent, Bsp, Clr, Cancel, Sh, Sym, or a character
    tap:X,Y               a touch at X, Y
    vol:PERCENT           the volume's bar touched there
    keys:TEXT             TEXT sent as a keyboard's keys (\\r, \\x1b...), not touches
    shot                  the screen saved in the program's folder (shot01.bmp, shot02.bmp...)
"""
import os, re, sys, time

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, os.path.join(HERE, '..', '..', 'codecbench', 'tools'))
sys.stdout.reconfigure(encoding='utf-8', errors='replace')
ANSI = re.compile(r'\x1b\[[0-9;?]*[A-Za-z]|\x1b[=>]|\r')

W, H = 320, 240                                 # ui.c's layout()
TAB_H, ROW_H, PANEL_H, NOTE_H, BTN_H, KEYS_H = 18, 16, 51, 13, 21, 89
Y_BTN = H - 2 * BTN_H - 1
Y_NOTE = Y_BTN - NOTE_H
Y_OSK = H - KEYS_H
ROWS = {'favs': ['Play', 'Search', 'Address', 'Keep', 'Drop', 'Up', 'Down'],
        'found': ['Play', 'Keep', 'Search', 'Close', 'Up', 'Down'],
        'subs': ['Open', 'Search', 'Drop', 'Up', 'Down'],
        'pfound': ['Open', 'Follow', 'Search', 'Close', 'Up', 'Down'],
        'eps': ['Play', 'Pause', '-30 s', '+30 s', 'Close', 'Up', 'Down']}
ALL = ['Stop', 'Vol -', 'Vol +', 'Mute', 'Rewind', 'Live', 'Quit']
PAGES = [['qwertyuiop"', "asdfghjkl;'", 'zxcvbnm,./'], ['QWERTYUIOP"', "ASDFGHJKL:'", 'ZXCVBNM<>?'],
         ['1234567890-', '`=[]\\"\',./+', '!@#$%^&*()'], ['!@#$%^&*()_', '~+{}|:"<>?=', '!@#$%^&*()']]


def cell(row, col, span=1):                     # the middle of a key (osk.c's line_x and line_y)
    x0, x1 = col * (W - 1) // 12, (col + span) * (W - 1) // 12
    y0, y1 = Y_OSK + row * (KEYS_H - 1) // 4, Y_OSK + (row + 1) * (KEYS_H - 1) // 4
    return (x0 + x1) // 2, (y0 + y1) // 2


def button(view, cap):
    row = 1 if cap in ALL else 0
    caps = ALL if row else ROWS[view]
    i, n = caps.index(cap), len(caps)
    return (i * (W - 1) // n + (i + 1) * (W - 1) // n) // 2, Y_BTN + row * BTN_H + BTN_H // 2


def main():
    import pm
    con = pm.PM()
    con.attention()
    s = con.s
    seen, mark, view, sym, shift, armed = '', 0, 'favs', 0, 0, False

    def pump(seconds):
        nonlocal seen
        end = time.time() + seconds
        while time.time() < end:
            d = s.read(4096)
            if d:
                t = ANSI.sub('', d.decode('utf-8', 'replace'))
                seen += t
                sys.stdout.write(t)
                sys.stdout.flush()

    def wait(text, limit=40):                   # (from where the last wait's text was: it may be here already)
        nonlocal mark
        t0 = time.time()
        while text not in seen[mark:]:
            if time.time() - t0 > limit:
                print('\n[taps: no "%s" in %d s]' % (text, limit))
                s.write(b'\x03')
                pump(2)
                sys.exit(1)
            pump(0.2)
        mark = seen.index(text, mark) + len(text)

    def down(x, y, moved=False):
        s.write(b'\x1b[<%d;%d;%dM' % (32 if moved else 0, x, y))

    def up(x, y):
        s.write(b'\x1b[<0;%d;%dm' % (x, y))

    def tap(x, y, held=0.08):
        nonlocal armed
        if not armed:                           # (the first touch from the console only lays the screen out for a finger)
            up(0, 0)
            pump(0.5)
            armed = True
        down(x, y)
        pump(held)
        up(x, y)
        pump(0.15)

    def key(name):
        nonlocal sym, shift
        if name == 'Ent': tap(*cell(1, 11))
        elif name == 'Bsp': tap(*cell(0, 11))
        elif name == 'Clr': tap(*cell(2, 11))
        elif name == 'Sh': tap(*cell(2, 0)); shift ^= 1
        elif name == 'Sym': tap(*cell(3, 0, 2)); sym ^= 1; shift = 0
        elif name == 'Cancel': tap(*cell(3, 2, 2))
        elif name == ' ': tap(*cell(3, 4, 5))
        elif name in ':-.' and not any(name in r for r in PAGES[sym * 2 + shift]): tap(*cell(3, 9 + ':-.'.index(name)))
        else:
            for p in (sym * 2 + shift, sym * 2 + (shift ^ 1), (sym ^ 1) * 2, (sym ^ 1) * 2 + 1):
                if any(name in r for r in PAGES[p]):
                    if p // 2 != sym: key('Sym')
                    if p % 2 != shift: key('Sh')
                    row = [i for i, r in enumerate(PAGES[p]) if name in r][0]
                    tap(*cell(row, PAGES[p][row].index(name) + (1 if row == 2 else 0)))
                    if shift: shift = 0         # (a latch for one character)
                    return
            sys.exit('no key for %r' % name)

    for step in sys.argv[1:]:
        what, _, arg = step.partition(':')
        if what == 'run':
            for ch in arg + '\r':
                s.write(ch.encode('latin-1'))
                time.sleep(0.003)
        elif what == 'wait': wait(arg)
        elif what == 'sleep': pump(float(arg))
        elif what == 'view': view = arg
        elif what == 'btn':
            tap(*button(view, arg))
            if arg in ('Search', 'Address', 'Rewind'): sym, shift = int(arg == 'Rewind'), 0     # (the keyboard opens: on its figures for a time)
        elif what == 'hold':
            cap, secs = arg.rsplit(',', 1)
            tap(*button(view, cap), held=float(secs))
        elif what == 'tab': tap(33 if arg == 'Stations' else 99, TAB_H // 2)
        elif what == 'line': tap(100, TAB_H + (int(arg) - 1) * ROW_H + ROW_H // 2)
        elif what == 'drag':
            a, b = (TAB_H + (int(n) - 1) * ROW_H + ROW_H // 2 for n in arg.split(','))
            down(100, a)
            pump(0.1)
            for i in range(1, 9):
                down(100, a + (b - a) * i // 8, True)
                pump(0.05)
            up(100, b)
            pump(0.15)
        elif what == 'type':
            for ch in arg: key(ch)
        elif what == 'key': key(arg)
        elif what == 'tap': tap(*(int(n) for n in arg.split(',')))
        elif what == 'vol':
            tw = W - 8
            bw = (tw - 14 * 6) // 2
            tap(4 + 9 * 6 + bw + bw * int(arg) // 100, Y_NOTE - 7)
        elif what == 'keys': s.write(arg.encode('latin-1').decode('unicode_escape').encode('latin-1'))
        elif what == 'shot':
            s.write(b'\x10')
            wait('The screen is in')
        else: sys.exit(__doc__)
        pump(0.2)
    pump(2)
    print()


if __name__ == '__main__':
    main()
