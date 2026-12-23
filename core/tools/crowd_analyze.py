#!/usr/bin/env python3
"""Mesures objectives d'un dossier de WAV float32 produit par crowd_harness."""
import json
import sys
from pathlib import Path

import numpy as np

KNEE = 0.70
CROWD_CAP = 0.16
MASTER = 0.90


def read_wav(path: Path):
    raw = path.read_bytes()
    if raw[0:4] != b"RIFF" or raw[8:12] != b"WAVE":
        raise SystemExit(f"pas un wav: {path}")
    # fmt commence à 12, on cherche le chunk data
    off = 12
    sr = 48000
    while off + 8 <= len(raw):
        cid = raw[off : off + 4]
        size = int.from_bytes(raw[off + 4 : off + 8], "little")
        body = raw[off + 8 : off + 8 + size]
        if cid == b"fmt ":
            audio_format = int.from_bytes(body[0:2], "little")
            ch = int.from_bytes(body[2:4], "little")
            sr = int.from_bytes(body[4:8], "little")
            if audio_format != 3 or ch != 2:
                raise SystemExit(f"format inattendu {audio_format} ch={ch} dans {path}")
        elif cid == b"data":
            x = np.frombuffer(body, dtype="<f4").astype(np.float64)
            if x.size % 2:
                x = x[:-1]
            return sr, x.reshape(-1, 2)
        off += 8 + size + (size & 1)
    raise SystemExit(f"pas de data dans {path}")


def biquad_lfilter(b, a, x):
    try:
        from scipy.signal import lfilter
        return lfilter(b, a, x)
    except Exception:
        y = np.empty_like(x)
        b0, b1, b2 = [c / a[0] for c in b]
        a1, a2 = a[1] / a[0], a[2] / a[0]
        z1 = 0.0
        z2 = 0.0
        for i in range(x.shape[0]):
            xi = x[i]
            yi = b0 * xi + z1
            z1 = b1 * xi - a1 * yi + z2
            z2 = b2 * xi - a2 * yi
            y[i] = yi
        return y


def k_weight(x, sr):
    """BS.1770 pré-filtre : shelf ~4 dB vers 1,7 kHz, puis passe-haut ~38 Hz."""
    def shelf(fs):
        f0 = 1681.974450955533
        G = 3.999843853973347
        Q = 0.7071752369554196
        A = 10 ** (G / 40)
        w0 = 2 * np.pi * f0 / fs
        cw, sw = np.cos(w0), np.sin(w0)
        alpha = sw / (2 * Q)
        b = [(A + 1) + (A - 1) * cw + 2 * np.sqrt(A) * alpha,
             -2 * ((A - 1) + (A + 1) * cw),
             (A + 1) + (A - 1) * cw - 2 * np.sqrt(A) * alpha]
        a = [(A + 1) - (A - 1) * cw + 2 * np.sqrt(A) * alpha,
             2 * ((A - 1) - (A + 1) * cw),
             (A + 1) - (A - 1) * cw - 2 * np.sqrt(A) * alpha]
        return b, a

    def hipass(fs):
        f0 = 38.13547087602444
        Q = 0.5003270373238773
        w0 = 2 * np.pi * f0 / fs
        cw, sw = np.cos(w0), np.sin(w0)
        alpha = sw / (2 * Q)
        b = [(1 + cw) / 2, -(1 + cw), (1 + cw) / 2]
        a = [1 + alpha, -2 * cw, 1 - alpha]
        return b, a

    y = np.empty_like(x)
    bs, as_ = shelf(sr)
    bh, ah = hipass(sr)
    for c in range(x.shape[1]):
        z = biquad_lfilter(bs, as_, x[:, c])
        y[:, c] = biquad_lfilter(bh, ah, z)
    return y


def lufs(x, sr):
    if x.shape[0] < sr // 5:
        return float("nan"), float("nan")
    y = k_weight(x, sr)
    ms = np.mean(y ** 2, axis=1)
    # blocs de 400 ms, pas de 100 ms (BS.1770)
    win = int(sr * 0.4)
    hop = int(sr * 0.1)
    if ms.shape[0] < win:
        p = np.mean(ms)
        return -0.691 + 10 * np.log10(max(p, 1e-12)), float("nan")
    blocks = []
    for i in range(0, ms.shape[0] - win + 1, hop):
        blocks.append(np.mean(ms[i : i + win]))
    b = np.array(blocks)
    # porte absolue -70 LUFS
    abs_th = 10 ** ((-70 + 0.691) / 10)
    gated = b[b >= abs_th]
    if gated.size == 0:
        return -70.0, -70.0
    rel = -0.691 + 10 * np.log10(np.mean(gated)) - 10
    rel_th = 10 ** ((rel + 0.691) / 10)
    gated2 = b[b >= rel_th]
    if gated2.size == 0:
        gated2 = gated
    integ = -0.691 + 10 * np.log10(np.mean(gated2))
    # loudness courte max (3 s) si le fichier est assez long, sinon le max des blocs
    st_win = int(sr * 3.0)
    if ms.shape[0] >= st_win:
        st = []
        hop3 = int(sr * 0.1)
        # approximation : moyenne des blocs 400 ms déjà calculés sur 3 s
        n400 = max(1, st_win // hop)
        for i in range(0, len(b) - n400 + 1):
            st.append(-0.691 + 10 * np.log10(max(np.mean(b[i : i + n400]), 1e-12)))
        short = float(np.max(st)) if st else float(integ)
    else:
        short = float(-0.691 + 10 * np.log10(max(np.max(b), 1e-12)))
    return float(integ), short


def band_db(x, sr):
    mid = x.mean(axis=1)
    n = mid.shape[0]
    w = np.hanning(n)
    spec = np.fft.rfft(mid * w)
    mag = (np.abs(spec) ** 2) / max(np.sum(w ** 2), 1e-12)
    freqs = np.fft.rfftfreq(n, 1.0 / sr)
    def grab(f0, f1):
        m = (freqs >= f0) & (freqs < f1)
        if not np.any(m):
            return -120.0
        p = np.sum(mag[m])
        return float(10 * np.log10(max(p, 1e-20)))
    total = float(10 * np.log10(max(np.sum(mag[1:]), 1e-20)))
    return {
        "total_db": total,
        "sub_150_db": grab(20, 150),
        "body_db": grab(150, 2000),
        "harsh_2_5k_db": grab(2000, 5000),
        "hiss_5k_db": grab(5000, sr / 2),
        "centroid_hz": float(np.sum(freqs * mag) / max(np.sum(mag), 1e-20)),
    }


def acf_peaks(x, sr):
    mid = x.mean(axis=1)
    mid = mid - np.mean(mid)
    n = mid.shape[0]
    if n < sr:
        return []
    # on prend 4 s au milieu pour éviter l'attaque
    take = min(n, sr * 4)
    start = max(0, (n - take) // 2)
    seg = mid[start : start + take]
    spec = np.fft.rfft(seg, n=take * 2)
    ac = np.fft.irfft(spec * np.conj(spec))[:take]
    if ac[0] <= 0:
        return []
    ac = ac / ac[0]
    lo = int(0.20 * sr)
    hi = min(int(2.0 * sr), take - 1)
    region = ac[lo:hi]
    peaks = []
    for k in range(1, region.size - 1):
        if region[k] > region[k - 1] and region[k] >= region[k + 1] and region[k] > 0.08:
            peaks.append((float(region[k]), (k + lo) / sr))
    peaks.sort(reverse=True)
    return [{"acf": round(a, 4), "lag_s": round(t, 4)} for a, t in peaks[:3]]


def intersample(x, sr):
    """Pic entre échantillons : suréchantillonnage ×4 par sinc fenêtré (16 taps)."""
    mid_max = 0.0
    # trop cher sur tout le fichier en python pur : on cherche autour des pics
    mono_abs = np.max(np.abs(x), axis=1)
    peak = float(np.max(mono_abs))
    if peak < 1e-6:
        return peak, peak
    thr = peak * 0.85
    idx = np.where(mono_abs >= thr)[0]
    if idx.size > 4000:
        idx = idx[:4000]
    taps = 16
    half = taps // 2
    phases = (0.25, 0.5, 0.75)
    isp = peak
    n = x.shape[0]
    win = np.hanning(taps)
    for i in idx:
        if i < half or i + half >= n:
            continue
        for ph in phases:
            acc = 0.0
            # on prend le canal le plus fort à cet instant
            ch = 0 if abs(x[i, 0]) >= abs(x[i, 1]) else 1
            for k in range(-half, half):
                t = ph - k
                if abs(t) < 1e-8:
                    s = 1.0
                else:
                    s = np.sin(np.pi * t) / (np.pi * t)
                s *= win[k + half]
                acc += x[i + k, ch] * s
            isp = max(isp, abs(acc))
    return peak, float(isp)


def analyze(path: Path):
    sr, x = read_wav(path)
    peak_l = float(np.max(np.abs(x[:, 0])))
    peak_r = float(np.max(np.abs(x[:, 1])))
    rms_l = float(np.sqrt(np.mean(x[:, 0] ** 2)))
    rms_r = float(np.sqrt(np.mean(x[:, 1] ** 2)))
    dc_l = float(np.mean(x[:, 0]))
    dc_r = float(np.mean(x[:, 1]))
    d = np.diff(x, axis=0)
    jump = float(np.max(np.abs(d))) if d.size else 0.0
    if np.std(x[:, 0]) > 1e-8 and np.std(x[:, 1]) > 1e-8:
        corr = float(np.corrcoef(x[:, 0], x[:, 1])[0, 1])
    else:
        corr = 1.0
    n = x.shape[0]
    above_knee = int(np.sum(np.abs(x) > KNEE))
    above_cap = int(np.sum(np.abs(x) > CROWD_CAP))
    above_master = int(np.sum(np.abs(x) > MASTER - 0.02))
    tiny = int(np.sum((np.abs(x) > 0) & (np.abs(x) < 1e-30)))
    integ, short = lufs(x, sr)
    bands = band_db(x, sr)
    peaks = acf_peaks(x, sr)
    sp, isp = intersample(x, sr)
    def db(v):
        return float(-120 if v <= 1e-12 else 20 * np.log10(v))
    return {
        "file": path.name,
        "sr": sr,
        "seconds": round(n / sr, 3),
        "peak_dbfs": round(db(max(peak_l, peak_r)), 2),
        "peak_l": round(peak_l, 5),
        "peak_r": round(peak_r, 5),
        "rms_dbfs": round(db(max(rms_l, rms_r)), 2),
        "lufs_i": None if np.isnan(integ) else round(integ, 2),
        "lufs_short_max": None if np.isnan(short) else round(short, 2),
        "dc_l": dc_l,
        "dc_r": dc_r,
        "corr": round(corr, 4),
        "max_jump": round(jump, 5),
        "samples": int(n),
        "frac_above_0.70": round(above_knee / max(n * 2, 1), 6),
        "frac_above_0.16": round(above_cap / max(n * 2, 1), 6),
        "frac_near_0.90": round(above_master / max(n * 2, 1), 6),
        "subnormals": tiny,
        "sample_peak": round(sp, 5),
        "intersample_peak": round(isp, 5),
        "intersample_dbtp": round(db(isp), 2),
        "isp_over_sample_db": round(db(isp) - db(sp), 2),
        "acf_peaks": peaks,
        **{k: round(v, 2) if isinstance(v, float) else v for k, v in bands.items()},
    }


def main():
    folder = Path(sys.argv[1])
    rows = []
    for p in sorted(folder.glob("*.wav")):
        print("analyse", p.name, flush=True)
        rows.append(analyze(p))
    out = folder / "metrics.json"
    out.write_text(json.dumps(rows, indent=2), encoding="utf-8")
    print(out)


if __name__ == "__main__":
    main()
