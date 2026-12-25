"""Runs field_test.c's three versions of FIELD$ and checks them.

    python run.py            build in WSL, run the cases and the random checks
    python run.py --board    the same, and run the cases on the PC3 too (COM7), to show
                             that field_now() gives what the firmware gives

The cases' table is printed in the form FIELD_Space_Delimiter_Proposal.md uses.
"""
import os, random, re, subprocess, sys

HERE = os.path.dirname(os.path.abspath(__file__))
WSL_HERE = '/mnt/' + HERE[0].lower() + HERE[2:].replace('\\', '/')
FUNCTIONS_C = os.path.join(HERE, '..', '..', 'core', 'Functions.c')
JUDGE = r'D:\Dropbox\VSCode-STM32\blog\p520-local-ai\mmbasic-ai'   # judge.py: runs a program on the PC3

# (string, field numbers, delimiters or None for the default, quotes or None)
CASES = [
    ('foo, boo, zoo, doo', [2], ',', None),                 # the manual's examples
    ("foo, 'boo, zoo', doo", [2], ',', "'"),
    ('foo,boo,zoo', [1, 3, 5], ',', None),                  # the suite's
    ('a;b,c', [2], ',;', None),
    ('a,,c', [2], ',', None),
    ('a,b', [2], None, None),
    ('a , b , c', [2], ',', None),
    ('a, ', [2], ',', None),
    ('a\tb', [2], '\t', None),
    ('a,"b,c",d', [2], ',', '"'),
    ('one two three', [1, 2, 3, 4], ' ', None),             # a space
    ('a  b c', [1, 2, 3, 4], ' ', None),
    (' a b', [1, 2, 3], ' ', None),
    ('a b ', [1, 2, 3], ' ', None),
    ('MOVE   3  4', [1, 2, 3, 4], ' ', None),
    ('   ', [1, 2], ' ', None),
    ('', [1], ' ', None),
    ("say 'hello  world' now", [1, 2, 3], ' ', "'"),
    ('a, b c', [1, 2, 3, 4], ', ', None),                    # a space and a comma
    ('a , b', [1, 2, 3], ', ', None),
    ('a,,b', [1, 2, 3], ', ', None),
    ('a ,, b', [1, 2, 3], ', ', None),
    ('a, ,b', [1, 2, 3], ', ', None),
]


def hx(s):
    return s.encode('latin-1').hex() if s else '-'


def unhx(h):
    return '' if h == '-' else bytes.fromhex(h).decode('latin-1')


def wsl(cmd, stdin='', env=''):
    r = subprocess.run(['wsl', '-e', 'sh', '-c', 'cd "%s" && %s%s' % (WSL_HERE, env, cmd)],
                       input=stdin, capture_output=True, text=True, encoding='latin-1')
    if r.returncode and 'AddressSanitizer' not in r.stderr:
        sys.exit(r.stdout + r.stderr)
    return r


def harness(rows, which='now,strict,words', binary='/tmp/field_test', env=''):
    text = ''.join('%d\t%s\t%s\t%s\n' % (n, hx(s), '-' if d is None else hx(d), '-' if q is None else hx(q))
                   for s, n, d, q in rows)
    r = wsl('%s %s' % (binary, which), text, env)
    out = [[unhx(h) for h in line.split('\t')[1:]] for line in r.stdout.splitlines()]
    return out, r.stderr


def verbatim_check():
    """field_now(), scan_for_delimiter() and MInStr() must be the firmware's, word for word."""
    def body(src, name, start_marker):
        i = src.index(start_marker)
        j = src.index('\n}', i)
        return src[i:j]
    norm = lambda t: ' '.join(re.sub(r'//[^\n]*', '', t).split())
    fw = open(FUNCTIONS_C, encoding='utf-8').read()
    ht = open(os.path.join(HERE, 'field_test.c'), encoding='utf-8').read()
    for start in ('static int MInStr(char *srch, char c)', 'static int scan_for_delimiter('):
        assert norm(body(fw, start, start)) == norm(body(ht, start, start)), start
    # fun_field from 'i = 1;' to its end
    a = norm(body(fw, 'fun_field', 'targ = T_STR;\n\ti = 1;'))
    b = norm(body(ht, 'field_now', '*sret = 0; // GetTempStrMemory() hands back cleared memory\n\ti = 1;'))
    assert a.replace('targ = T_STR; ', '') == b.replace('*sret = 0; ', ''), 'fun_field'
    print('field_now() is the firmware code, word for word (core/Functions.c)')

    # fix_b.patch, applied to a copy, must be field_words() and scan_fixed()
    r = subprocess.run(['wsl', '-e', 'sh', '-c', 'cd "%s/../.." && patch -s -o /tmp/Functions_fixb.c core/Functions.c '
                        'docs/field_space_test/fix_b.patch && cat /tmp/Functions_fixb.c' % WSL_HERE],
                       capture_output=True, text=True, encoding='utf-8')
    assert r.returncode == 0, r.stderr
    fb = r.stdout
    a = norm(body(fb, 'fun_field', 'targ = T_STR;\n\tlen = *p;'))
    b = norm(body(ht, 'field_words', '*sret = 0;\n\ti = 1;\n\tif (words)'))
    assert a.replace('targ = T_STR; len = *p; words = MInStr((char *)delims, \' \'); ', '') == \
        b.replace('*sret = 0; ', '').replace('scan_fixed(', 'scan_for_delimiter('), 'fix_b.patch fun_field'
    start = 'static int scan_for_delimiter('
    assert norm(body(fb, start, start)) == norm(body(fw, start, start)).replace('return i;', 'return i > *p ? *p + 1 : i;')
    print('fix_b.patch is field_words() and scan_fixed(), word for word')


def on_board(rows):
    sys.path.insert(0, JUDGE)
    from judge import Judge

    def lit(s):
        if s == '':
            return '""'
        parts, cur = [], ''
        for c in s:
            if c in '"\t':
                if cur:
                    parts.append('"' + cur + '"')
                cur = ''
                parts.append('Chr$(%d)' % ord(c))
            else:
                cur += c
        if cur:
            parts.append('"' + cur + '"')
        return ' + '.join(parts)

    lines = ['Option Explicit', 'Option Default None']
    for s, n, d, q in rows:
        args = [lit(s), str(n)] + ([lit(d)] if d is not None or q is not None else []) + ([lit(q)] if q is not None else [])
        if d is None and q is not None:
            args[2] = '","'
        lines.append('hx Field$(%s)' % ', '.join(args))
    lines += ['Sub hx r As String', ' Local Integer i', ' If Len(r) = 0 Then', '  Print "-"', ' Else',
              '  For i = 1 To Len(r)', '   Print Hex$(Asc(Mid$(r, i, 1)), 2);', '  Next i', '  Print', ' End If',
              'End Sub']
    with Judge() as j:
        r = j.run('\n'.join(lines), 30)
    if r['error']:
        sys.exit('PC3: ' + r['error'])
    return [unhx(h.strip().lower()) for h in r['output'].strip().splitlines()]


def words_model(s, d):
    """Fix B as a rule, for text with no quotes."""
    s = s.strip(' ')
    others = ''.join(c for c in d if c != ' ')
    pat = (' *[%s] *|' % re.escape(others) if others else '') + ' +'
    return re.split(pat, s) if s else ['']


def strict_model(s, d):
    """Fix A as a rule, for text with no quotes: every delimiter is one, and a space is not trimmed."""
    return re.split('[%s]' % re.escape(d), s)


def pick(parts, n):
    return parts[n - 1] if n <= len(parts) else ''


def main():
    verbatim_check()
    wsl('gcc -O1 -g -Wall -o /tmp/field_test field_test.c && '
        'gcc -O1 -g -fsanitize=address,undefined -fsanitize-recover=address -o /tmp/field_asan field_test.c')
    rows = [(s, n, d, q) for s, ns, d, q in CASES for n in ns]
    got, _ = harness(rows)

    if '--board' in sys.argv:
        board = on_board(rows)
        bad = [(r, b, g[0]) for r, b, g in zip(rows, board, got) if b != g[0]]
        print('PC3 against field_now(): %d cases, %d different' % (len(rows), len(bad)))
        for r, b, g in bad:
            print('   ', r, 'PC3', repr(b), 'field_now', repr(g))
        if bad or len(board) != len(rows):
            sys.exit(1)
        # an opening quote as the last character: the field takes the byte after the string
        sys.path.insert(0, JUDGE)
        from judge import Judge
        with Judge() as j:
            r = j.run('Option Explicit\nOption Default None\nDim String s = "a,\'xyz"\ns = "a,\'"\n'
                      'Print Str$(Len(Field$(s, 2, ",", "\'"))) + " [" + Field$(s, 2, ",", "\'") + "]"', 10)
        print('PC3, s = "a,\'" after s = "a,\'xyz", Field$(s, 2, ",", "\'"): length and text', r['output'].strip(),
              r['error'] or '')

    print('\n| String | Delimiters | Field | Today | Fix A | Fix B |\n|---|---|---|---|---|---|')
    show = lambda t: '`"%s"`' % t.replace('\t', '<tab>').replace('|', '\\|')
    for (s, n, d, q), (now, a, b) in zip(rows, got):
        dq = show(',' if d is None else d) + ('' if q is None else ', quotes ' + show(q)) + (' (default)' if d is None else '')
        mark = lambda x: show(x) if x == now else '**%s**' % show(x)
        print('| %s | %s | %d | %s | %s | %s |' % (show(s), dq, n, show(now), mark(a), mark(b)))

    # random cases
    rnd = random.Random(20261220)
    delimsets = [',', ';', ',;', ' ', ', ', ' ;', ',; ']
    rows = []
    for _ in range(20000):
        s = ''.join(rnd.choice('ab  ,;\'') for _ in range(rnd.randint(0, 14)))
        rows.append((s, rnd.randint(1, 7), rnd.choice(delimsets), rnd.choice([None, "'"])))
    got, _ = harness(rows)
    same = changed = model_ok = model_n = strict_ok = quotefix = 0
    for (s, n, d, q), (now, a, b) in zip(rows, got):
        if ' ' not in d:
            if a == now and b == now:
                same += 1
            else:   # only the quote fix may change these: today's answer has the byte after the string on it
                assert q and s.endswith(q) and a == b and now[:-1] == a, ('a change', s, n, d, q, now, a, b)
                quotefix += 1
        else:
            changed += b != now
            if q is None or "'" not in s:
                model_n += 1
                model_ok += b == pick(words_model(s, d), n)
                strict_ok += a == pick(strict_model(s, d), n)
    print('\nRandom cases with no space among the delimiters: all three agree on %d; on the other %d, an opening'
          ' quote at the end, today\'s answer has an extra byte and both fixes drop it.' % (same, quotefix))
    print('With a space among them, quote-free: fix B follows its rule in %d of %d, fix A in %d of %d.'
          % (model_ok, model_n, strict_ok, model_n))
    assert model_ok == model_n and strict_ok == model_n

    # reads past the end of the string
    allrows = [(s, n, d, q) for s, ns, d, q in CASES for n in ns] + rows
    for which in ('now', 'strict,words'):
        _, err = harness(allrows, which, '/tmp/field_asan', 'ASAN_OPTIONS=halt_on_error=0:detect_leaks=0 ')
        where = sorted(set(re.findall(r'#0 .*?field_test\.c:(\d+)', err)), key=int)
        print('AddressSanitizer, %-13s %d cases, reads past the end of a string at %s'
              % (which + ':', len(allrows), ', '.join('field_test.c:' + w for w in where) or 'none'))


if __name__ == '__main__':
    sys.stdout.reconfigure(encoding='utf-8')
    main()
