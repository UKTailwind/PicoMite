"""session.py: drives radio.app's menus on a board from a script, and prints what the console showed.

    python session.py cmm2|pico TIMEOUT STEP [STEP ...]

Each STEP is "wait for this text=>then type this" (the text typed is followed by Enter unless it ends with a
backslash, when it is sent as keys with no Enter). A step with no "=>" only waits. An empty wait text sends at once.
"~N" as the text to type waits N seconds and types nothing. The first step's typing is usually the RUN command:

    python session.py cmm2 60 "=>RUN \"A:/radio/radio.app\"" "to end: =>S radio 4" "go back: =>1" "kbit/s=>~10" "=>q\\"
"""
import os, re, sys, time

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, os.path.join(HERE, '..', '..', 'codecbench', 'tools'))
sys.stdout.reconfigure(encoding='utf-8', errors='replace')
ANSI = re.compile(r'\x1b\[[0-9;?]*[A-Za-z]|\x1b[=>]|\r')


def main():
    board, timeout = sys.argv[1], float(sys.argv[2])
    if board == 'cmm2':
        import cm
        con = cm.CM()
    else:
        import pm
        con = pm.PM()
    con.attention()
    s = con.s
    seen = ''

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

    for step in sys.argv[3:]:
        wait, _, typed = step.partition('=>')
        mark, t0 = len(seen), time.time()
        while wait and wait not in seen[mark:]:
            if time.time() - t0 > timeout:
                print('\n[session: no "%s" in %d s]' % (wait, timeout))
                s.write(b'\x03')
                pump(2)
                sys.exit(1)
            pump(0.2)
        pump(0.3)
        if typed.startswith('~'):
            pump(float(typed[1:]))
        elif typed.endswith('\\'):                                  # keys: \x1b[A an arrow up, \t Tab, \r Enter, \x10 Ctrl-P
            s.write(typed[:-1].encode('latin-1').decode('unicode_escape').encode('latin-1'))
        elif typed or '=>' in step:
            for ch in typed + '\r':
                s.write(ch.encode('latin-1'))
                time.sleep(0.003)
    pump(3)
    print()


if __name__ == '__main__':
    main()
