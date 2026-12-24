"""T_Frost.png: a tile of frost, 512 x 512, that repeats without a seam. Made by this script alone, nothing is taken from elsewhere.

    python grow_frost.py [T_Frost.png]        needs numpy, about two minutes; Blender's own Python has it: blender -b -P grow_frost.py -- T_Frost.png

R  when a point freezes, 0 first and 1 last, spread evenly: "frost 0.3" covers 30 % of a wall. Crystals grown with Kobayashi's phase field, six arms each
G  fine grain, spread evenly        B  a few points that glitter
Caps: STEPS steps and SECONDS seconds, whichever comes first."""
import struct, sys, time, zlib
import numpy as np
N, SEEDS, STEPS, SECONDS, SEED = 512, 24, 6500, 400, 7

def grow():
    rng = np.random.default_rng(SEED); f = np.float32; dx, dt, tau, eps, J, delta, K = .03, 1e-4, 3e-4, .01, 6, .04, 1.8
    yy, xx = np.mgrid[0:N, 0:N].astype(f); at, turn = rng.random((SEEDS, 2)) * N, rng.random(SEEDS) * 2 * np.pi / 6; best = np.full((N, N), 1e9, f); a0 = np.zeros((N, N), f)
    for (x, y), a in zip(at, turn): u, v = np.abs(xx - x), np.abs(yy - y); u, v = np.minimum(u, N - u), np.minimum(v, N - v); d = u * u + v * v; near = d < best; best[near] = d[near]; a0[near] = a
    p = (best < 6).astype(f); T = np.zeros((N, N), f); when = np.where(p > .5, 0, -1).astype(f); L, R, U, D = (lambda q: np.roll(q, 1, 1)), (lambda q: np.roll(q, -1, 1)), (lambda q: np.roll(q, -1, 0)), (lambda q: np.roll(q, 1, 0)); i2, i1, start = 1 / (2 * dx), 1 / dx ** 2, time.time()
    for t in range(1, STEPS + 1):
        pr, pl, pu, pd = R(p), L(p), U(p), D(p); gx, gy = (pr - pl) * i2, (pu - pd) * i2; q = J * (np.arctan2(gy, gx) - a0); e, de = eps * (1 + delta * np.cos(q)), -eps * J * delta * np.sin(q); w, e2 = e * de, e * e
        a, b = w * gx, w * gy; turnings = (U(a) - D(a)) * i2 - (R(b) - L(b)) * i2 + e2 * ((pr + pl + pu + pd - 4 * p) * i1) + (R(e2) - L(e2)) * i2 * gx + (U(e2) - D(e2)) * i2 * gy
        m = .9 / np.pi * np.arctan(10 * (1 - T)); dp = (turnings + p * (1 - p) * (p - .5 + m + .01 * (rng.random((N, N), f) - .5))) * (dt / tau); T += dt * (R(T) + L(T) + U(T) + D(T) - 4 * T) * i1 + K * dp; T *= 1 - 1.2 * dt; p += dp
        when[(p > .5) & (when < 0)] = t
        if t % 200 == 0 and (time.time() - start > SECONDS or (when >= 0).mean() > .97): break
    print(f"{t} steps, {(when >= 0).mean():.0%} frozen, {time.time() - start:.0f} s"); return when

def soft(a, s): k = np.fft.fftfreq(N); return np.fft.ifft2(np.fft.fft2(a) * np.exp(-2 * (np.pi * s) ** 2 * (k[:, None] ** 2 + k[None] ** 2))).real         # a blur that runs over the edges
def even(a): return np.argsort(np.argsort(a.ravel())).reshape(N, N) / (N * N - 1)                                                                             # every value as often as any other

def main(path):
    when = grow(); wet = when < 0; rest = soft(wet.astype(float), 6); R = even(soft(np.where(wet, when.max() * (1.02 + rest), when), .8)); rng = np.random.default_rng(3); g = lambda s: even(soft(rng.random((N, N)), s))
    G = even(.55 * g(1.1) + .45 * g(2.6)); B = soft((g(.8) > .985).astype(float), .6); B = np.clip(B / B.max() * 1.4, 0, 1); q = np.uint8(np.stack([R, G, B], -1) * 255 + .5)
    raw = b"".join(b"\0" + row.tobytes() for row in q); part = lambda kind, d: struct.pack(">I", len(d)) + kind + d + struct.pack(">I", zlib.crc32(kind + d)); open(path, "wb").write(b"\x89PNG\r\n\x1a\n" + part(b"IHDR", struct.pack(">2I5B", N, N, 8, 2, 0, 0, 0)) + part(b"IDAT", zlib.compress(raw, 9)) + part(b"IEND", b"")); print(path)

if __name__ == "__main__": a = sys.argv[sys.argv.index("--") + 1:] if "--" in sys.argv else sys.argv[1:]; main(a[0] if a else "T_Frost.png")
