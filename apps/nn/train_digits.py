"""train_digits.py [--data DIR] [--out DIR] [--epochs N] [--text]

The weights for nn_digits.bas: a 784-64-10 network (ReLU, then softmax) trained on MNIST with numpy alone. Its inputs
are made as nn_digits.bas makes a drawing's (normalise() below, the same steps in the same order): the digit's larger
side scaled to 20 pixels and its centre of mass put at (14, 14) of 28 x 28, as MNIST's own digits are. In training
each digit is first turned, slanted, resized, moved and thickened at random, as a drawing would differ from it.

Writes to OUT (default out/):
  nn_digits.bin   the weights, little-endian doubles in BASIC's order: w1(783,63) (the input's index first), b1(63),
                  w2(63,9), b2(9): 50,890 numbers, 407,120 bytes
  nn_dtest.bin    200 of MNIST's test digits placed as someone might draw them (resized and moved): for each, the
                  28 x 28 grid as doubles, x first then y, as nn_digits.bas keeps its drawing
  nn_dtest.txt    for each of them: its label and this network's answer through normalise()
  nn_digits.txt   (--text) the weights as text, one number a line, to time INPUT # against LINPUT(

MNIST (Yann LeCun, Corinna Cortes and Christopher J.C. Burges; Creative Commons Attribution-Share Alike 3.0) is read
from DATA (default mnist/), and fetched there from Google's CVDF mirror if it is not there.
"""
import gzip, os, struct, sys, time, urllib.request
import numpy as np

MIRROR = "https://storage.googleapis.com/cvdf-datasets/mnist/"
FILES = {"train-images-idx3-ubyte.gz": "f68b3c2dcbeaaa9fbdd348bbdeb94873",
         "train-labels-idx1-ubyte.gz": "d53e105ee54ea40749a09fcbcd1e9432",
         "t10k-images-idx3-ubyte.gz": "9fb629c4189551a2d022fa330f9573f3",
         "t10k-labels-idx1-ubyte.gz": "ec29112dd5afa0611ce80d1b7f02629c"}
HIDDEN = 64
SIDE = 20.0              # MNIST's digits: the larger side of the box of pixels over 0.1 is 20
CENTRE = 14.0            # and the centre of mass is at (14, 14): 14.007, 13.996 on average over the training set
INK = 0.1                # a pixel counts for the box above this
NTEST = 200


def arg(name, default):
    return sys.argv[sys.argv.index(name) + 1] if name in sys.argv else default


def fetch(data):
    import hashlib
    os.makedirs(data, exist_ok=True)
    for f, md5 in FILES.items():
        p = os.path.join(data, f)
        if not os.path.exists(p):
            print("fetching", MIRROR + f)
            urllib.request.urlretrieve(MIRROR + f, p)
        if hashlib.md5(open(p, "rb").read()).hexdigest() != md5:
            sys.exit(p + ": not the MNIST file (its MD5 differs)")


def images(p):
    with gzip.open(p) as f:
        return np.frombuffer(f.read(), np.uint8, offset=16).reshape(-1, 28, 28).astype(np.float64) / 255


def labels(p):
    with gzip.open(p) as f:
        return np.frombuffer(f.read(), np.uint8, offset=8).astype(np.int64)


def sample(g, sx, sy):
    """g (n, 28, 28) as [y][x], read at (sx, sy) (n, 28, 28) between the pixels, 0 outside: the bilinear reading
    nn_digits.bas's Normalise does, on the grid padded with a row and column of 0 all round."""
    n = g.shape[0]
    p = np.zeros((n, 30, 30))
    p[:, 1:29, 1:29] = g
    sx = sx + 1
    sy = sy + 1
    ix = np.floor(sx)
    iy = np.floor(sy)
    fx = sx - ix
    fy = sy - iy
    ok = (ix >= 0) & (ix <= 28) & (iy >= 0) & (iy <= 28)
    ix = np.clip(ix, 0, 28).astype(np.int64)
    iy = np.clip(iy, 0, 28).astype(np.int64)
    k = np.arange(n)[:, None, None]
    v = ((1 - fx) * (1 - fy) * p[k, iy, ix] + fx * (1 - fy) * p[k, iy, ix + 1]
         + (1 - fx) * fy * p[k, iy + 1, ix] + fx * fy * p[k, iy + 1, ix + 1])
    return np.where(ok, v, 0.0)


OY, OX = np.mgrid[0:28, 0:28].astype(np.float64)


def normalise(g):
    """A drawing (n, 28, 28) as nn_digits.bas's Normalise makes it into the network's input: its larger side made
    SIDE pixels, its centre of mass put at (CENTRE, CENTRE). An empty grid stays empty."""
    ink = g > INK
    cols = ink.any(1)                       # (n, 28): the columns with ink
    rows = ink.any(2)
    empty = ~cols.any(1)
    w = 28 - cols.argmax(1) - cols[:, ::-1].argmax(1)       # last - first + 1
    h = 28 - rows.argmax(1) - rows[:, ::-1].argmax(1)
    sc = (SIDE / np.maximum(np.maximum(w, h), 1))[:, None, None]
    m = np.where(empty, 1.0, g.sum((1, 2)))
    cx = ((g * OX).sum((1, 2)) / m)[:, None, None]
    cy = ((g * OY).sum((1, 2)) / m)[:, None, None]
    out = sample(g, cx + (OX - CENTRE) / sc, cy + (OY - CENTRE) / sc)
    out[empty] = 0
    return out


def warp(g, rng, turn, slant, size, move):
    """Each digit turned (radians), slanted, resized and moved at random: the inverse map from the new grid's pixel
    back to the digit's."""
    n = g.shape[0]
    a = rng.uniform(-turn, turn, n)[:, None, None]
    sh = rng.uniform(-slant, slant, n)[:, None, None]
    s = rng.uniform(size[0], size[1], n)[:, None, None]
    tx = rng.uniform(-move, move, n)[:, None, None]
    ty = rng.uniform(-move, move, n)[:, None, None]
    x = (OX - 14 - tx) / s
    y = (OY - 14 - ty) / s
    x = x - sh * y
    c, si = np.cos(a), np.sin(a)
    return sample(g, c * x - si * y + 14, si * x + c * y + 14)


def thicken(g, rng, p):
    """Some digits drawn with a wider pen: each pixel the largest of itself and its four neighbours, at 0.8."""
    pick = rng.random(g.shape[0]) < p
    d = g[pick]
    if len(d):
        nb = np.zeros_like(d)
        nb[:, 1:, :] = np.maximum(nb[:, 1:, :], d[:, :-1, :])
        nb[:, :-1, :] = np.maximum(nb[:, :-1, :], d[:, 1:, :])
        nb[:, :, 1:] = np.maximum(nb[:, :, 1:], d[:, :, :-1])
        nb[:, :, :-1] = np.maximum(nb[:, :, :-1], d[:, :, 1:])
        g = g.copy()
        g[pick] = np.maximum(d, 0.8 * nb)
    return g


def forward(x, w1, b1, w2, b2):
    h = np.maximum(x @ w1 + b1, 0)
    return h, h @ w2 + b2


def main():
    data = arg("--data", os.path.join(os.path.dirname(os.path.abspath(__file__)), "mnist"))
    out = arg("--out", os.path.join(os.path.dirname(os.path.abspath(__file__)), "out"))
    epochs = int(arg("--epochs", "15"))
    fetch(data)
    xtr = images(os.path.join(data, "train-images-idx3-ubyte.gz"))
    ytr = labels(os.path.join(data, "train-labels-idx1-ubyte.gz"))
    xte = images(os.path.join(data, "t10k-images-idx3-ubyte.gz"))
    yte = labels(os.path.join(data, "t10k-labels-idx1-ubyte.gz"))
    rng = np.random.default_rng(12)

    w1 = rng.normal(0, np.sqrt(2 / 784), (784, HIDDEN))
    b1 = np.zeros(HIDDEN)
    w2 = rng.normal(0, np.sqrt(2 / HIDDEN), (HIDDEN, 10))
    b2 = np.zeros(10)
    params = [w1, b1, w2, b2]
    m = [np.zeros_like(q) for q in params]
    v = [np.zeros_like(q) for q in params]
    step, batch = 0, 128
    t0 = time.time()
    for ep in range(epochs):
        lr = 1e-3 * (0.5 ** (ep // 5))
        order = rng.permutation(len(xtr))
        for i in range(0, len(order), batch):
            k = order[i:i + batch]
            g = warp(xtr[k], rng, 0.2, 0.25, (0.6, 1.2), 3)
            g = thicken(g, rng, 0.3)
            x = normalise(g).reshape(len(k), 784)
            h, z = forward(x, w1, b1, w2, b2)
            p = np.exp(z - z.max(1, keepdims=True))
            p /= p.sum(1, keepdims=True)
            p[np.arange(len(k)), ytr[k]] -= 1
            dz = p / len(k)
            dh = (dz @ w2.T) * (h > 0)
            grads = [x.T @ dh, dh.sum(0), h.T @ dz, dz.sum(0)]
            step += 1
            for q, gq, mq, vq in zip(params, grads, m, v):          # Adam
                mq *= 0.9
                mq += 0.1 * gq
                vq *= 0.999
                vq += 0.001 * gq * gq
                q -= lr * (mq / (1 - 0.9 ** step)) / (np.sqrt(vq / (1 - 0.999 ** step)) + 1e-8)
        _, z = forward(normalise(xte).reshape(-1, 784), w1, b1, w2, b2)
        print("epoch %2d: %.2f%% of MNIST's 10,000 test digits right (%.0f s)"
              % (ep + 1, 100 * (z.argmax(1) == yte).mean(), time.time() - t0), flush=True)

    os.makedirs(out, exist_ok=True)
    flat = np.concatenate([w1.flatten(order="F"), b1, w2.flatten(order="F"), b2])
    open(os.path.join(out, "nn_digits.bin"), "wb").write(flat.astype("<f8").tobytes())
    if "--text" in sys.argv:
        open(os.path.join(out, "nn_digits.txt"), "w").write("".join("%.17g\n" % f for f in flat))

    # The test for nn_digits.bas: digits as someone might draw them on its grid, and this network's answers
    trng = np.random.default_rng(7)
    g = warp(xte[:NTEST], trng, 0.0, 0.0, (0.7, 1.25), 4)
    _, z = forward(normalise(g).reshape(-1, 784), w1, b1, w2, b2)
    pred = z.argmax(1)
    # g[k][y][x] in numpy's order has x changing fastest, as BASIC's t(x, y) has it in memory: written as it is
    open(os.path.join(out, "nn_dtest.bin"), "wb").write(g.astype("<f8").tobytes())
    open(os.path.join(out, "nn_dtest.txt"), "w").write("".join("%d,%d\n" % (a, b) for a, b in zip(yte[:NTEST], pred)))
    print("wrote %s: %d numbers; the %d test drawings: %d right" % (out, len(flat), NTEST, (pred == yte[:NTEST]).sum()))


if __name__ == "__main__":
    main()
