"""fakegh.py: a test of GIT CLONE and GIT PULL with no network and no GitHub (issue #24).
    python apps/git/test/fakegh.py
makes, in apps/git/out/test:
    git.mod      gitmod.c with its four network functions replaced: GitHub's replies are read from files of the card,
                 A:/fakegh/<the last part of the URL's path>, a whole HTTP reply in each. A file cut short is a
                 connection lost at that byte
    fakegh/      the replies: a repository t/proj through four commits
Copy fakegh to the board as A:/fakegh, git.mod as A:/git/git.mod (keep the real one, and put any text in A:/git/token),
then RUN pull.bas (beside this file). MIT License, as pmimg.h. From the CMM2's apps/git/test."""
import hashlib, json, os, re, subprocess, sys

HERE = os.path.dirname(os.path.abspath(__file__))
REPO = os.path.dirname(os.path.dirname(os.path.dirname(HERE)))
OUT = os.path.join(REPO, 'apps', 'git', 'out', 'test')
O = os.path.join(OUT, 'fakegh')
os.makedirs(O, exist_ok=True)

# ---- the module ----
t = open(os.path.join(REPO, 'apps', 'git', 'gitmod.c'), encoding='utf-8', newline='').read().replace('\r\n', '\n')


def body(name, new):                              # the function called name, replaced
    global t
    m = re.search(r'^static [\w ]+\*?' + name + r'\([^)]*\) \{\n.*?^\}\n', t, re.M | re.S)
    assert m, name
    t = t[:m.start()] + new + t[m.end():]


body('net_open', 'static FILE *fk;\nstatic void net_open(void) { if (fk) { fclose(fk); fk = NULL; } rxn = rxp = 0; }\n')
body('send_all', '''static void send_all(const void *data, int n) {
    char p[300], f[340], *q; const char *d = data; int i;
    if (strncmp(d, "GET ", 4)) return;
    for (i = 0; d[4 + i] != ' ' && d[4 + i] != '?' && i < 299; i++) p[i] = d[4 + i];
    p[i] = 0;
    q = strrchr(p, '/') + 1;
    if (strlen(q) == 40) q[12] = 0;
    snprintf(f, sizeof(f), "A:/fakegh/%s", q);
    fk = fopen(f, "rb");
    if (fk == NULL) fail("fake GitHub has no %s", f);
}
''')
body('rx_byte', 'static int rx_byte(void) { return fk ? fgetc(fk) : -1; }\n')
c = os.path.join(OUT, 'gitmod.c')
open(c, 'w', encoding='utf-8', newline='\n').write(t)
subprocess.run([sys.executable, os.path.join(REPO, 'tools', 'sdk', 'build.py'), os.path.join(OUT, 'git.mod'), c, '--user',
                '--heap', str(1 << 20)], check=True)


# ---- GitHub's replies ----
def sha(kind, b):
    return hashlib.sha1(b'%s %d\0' % (kind.encode(), len(b)) + b).hexdigest()


def put(name, body, cut=None, ctype='application/json'):
    h = ('HTTP/1.1 200 OK\r\nContent-Type: %s\r\nContent-Length: %d\r\n\r\n' % (ctype, len(body))).encode()
    open(os.path.join(O, name), 'wb').write(h + (body if cut is None else body[:cut]))


RAW = 'application/vnd.github.raw+json'


def blob(text):
    b = text.encode()
    s = sha('blob', b)
    put(s[:12], b, ctype=RAW)
    return s


def commit(n, files):                             # main.<n>: the branch's reply while it is at this commit
    tree = sha('tree', json.dumps(files).encode())
    c = sha('commit', (n + tree).encode())
    put(tree[:12], json.dumps({'sha': tree, 'tree': [
        {'path': p, 'mode': '100644', 'type': 'blob', 'sha': blob(t), 'size': len(t.encode())}
        for p, t in files.items()], 'truncated': False}).encode())
    put(c[:12], json.dumps({'sha': c, 'tree': {'sha': tree}}).encode())
    put('main.' + n, json.dumps({'ref': 'refs/heads/main', 'object': {'sha': c, 'type': 'commit'}}).encode())


big = ''.join('line %d of the big file\n' % i for i in range(1, 400))
big2 = ''.join('LINE %d OF THE BIG FILE, CHANGED\n' % i for i in range(1, 400))
A = {'Readme.txt': 'the readme\n', 'keep.bas': 'Print "one"\n', 'big.txt': big, 'Docs/guide.txt': 'the guide\n'}
commit('1', A)
B = {'README.txt': A['Readme.txt'], 'keep.bas': A['keep.bas'], 'big.txt': big,
     'Docs/GUIDE.txt': 'the guide, second edition\n'}
commit('2', B)                                    # two names change only their capitals, one of them its text too
C = dict(B, **{'big.txt': big2})
commit('3', C)                                    # the big file changes
commit('4', {'readme.txt': 'the readme, changed on GitHub\n', 'big.txt': big2, 'Docs/GUIDE.txt': B['Docs/GUIDE.txt'],
             'notes.txt': "GitHub's notes\n", 'same.txt': 'the same\n'})   # names that differ in capitals from files here
b = big2.encode()
s = blob(big2)[:12]                               # pull.bas's BIG$: cut short, damaged and whole
put(s + '.whole', b, ctype=RAW)
put(s + '.bad', b.replace(b'LINE 7 ', b'LINE 8 '), ctype=RAW)
put(s + '.cut', b, cut=3000, ctype=RAW)
print('BIG$ is A:/fakegh/' + s)
