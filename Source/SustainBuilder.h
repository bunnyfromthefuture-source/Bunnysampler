#pragma once
// Rebuilds the sustain part of a short, looped sample so that holding a note
// sounds smooth instead of buzzing.
//
// Why: the stored loops are often only 5-50 ms long. Repeating a slice that short
// is heard as a buzz at 20-200 Hz, and the loops sit right at the end of the file
// where the level is still drifting.
//
// What this does (following the manual: loop points belong in the steady-state
// part of a sound, and longer material gives a smoother result):
//   1. picks the steady region of the note,
//   2. cuts overlapping grains out of it at random places, each aligned by
//      cross-correlation so the waveform is phase-continuous with its neighbour,
//   3. overlap-adds them into a circular buffer (~1.2 s) so the seam is inaudible,
//   4. flattens the level, and
//   5. crossfades from the original attack into that buffer.
// Pure C++ (no JUCE) so it can be tested on its own.

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <random>
#include <vector>

namespace sustain
{
using Channels = std::vector<std::vector<float>>;

struct Result
{
    bool ok = false;
    Channels audio;          // attack + blend + circular loop
    int loopStart = 0;
    int loopEnd = 0;
    float decayDbPerSec = 0.f;
};

inline float rmsOf (const float* d, int n)
{
    double a = 0.0;
    for (int i = 0; i < n; ++i) a += (double) d[i] * d[i];
    return (float) std::sqrt (a / (double) std::max (1, n) + 1.0e-20);
}

// slope of the level (dB per second) over the region; positive result = decaying
inline float measureDecay (const std::vector<float>& mono, int sA, int sB, double sr)
{
    const int w = std::max(1, (int) (0.02 * sr));
    double sn = 0, st = 0, sy = 0, stt = 0, sty = 0;
    for (int i = sA; i + w <= sB; i += w)
    {
        const float r = rmsOf (mono.data() + i, w);
        if (r < 1.0e-4f) continue;
        const double t = (double) (i - sA) / sr, y = 20.0 * std::log10 ((double) r);
        sn += 1; st += t; sy += y; stt += t * t; sty += t * y;
    }
    if (sn < 4) return 0.f;
    const double den = sn * stt - st * st;
    if (std::abs (den) < 1.0e-12) return 0.f;
    const double slope = (sn * sty - st * sy) / den;
    return slope < 0.0 ? (float) std::min (60.0, -slope) : 0.f;
}

// x: channels (1 or 2) of equal length. rootHz <= 0 means "unpitched".
inline Result build (const Channels& x, double sr, int loopStart, int loopEnd,
                     double rootHz, bool decays, uint32_t seed)
{
    Result res;
    const int ch = (int) x.size();
    if (ch < 1) return res;
    const int L = (int) x[0].size();
    if (loopStart < 0 || loopEnd > L || loopEnd <= loopStart) return res;

    std::vector<float> mono ((size_t) L, 0.f);
    for (int c = 0; c < ch; ++c)
        for (int i = 0; i < L; ++i) mono[(size_t) i] += x[(size_t) c][(size_t) i] / (float) ch;

    const int sB0 = std::min (L, loopEnd);
    const int sA = std::min (loopStart, (int) (0.35 * sB0));
    if (sB0 - sA < 64) return res;

    // natural decay of the instrument (only meaningful for plucked / struck sounds)
    res.decayDbPerSec = decays ? measureDecay (mono, sA, sB0, sr) : 0.f;

    // already a long loop -> leave it alone
    if ((loopEnd - loopStart) >= (int) (0.6 * sr)) return res;

    int sB = sB0;
    if (res.decayDbPerSec > 0.5f) sB = std::min (sB, sA + (int) (sr * 6.0 / res.decayDbPerSec));
    sB = std::max (sB, std::min (loopEnd, sA + (int) (0.25 * sr)));
    const int region = sB - sA;

    const double T0 = rootHz > 0.0 ? sr / rootHz : 0.005 * sr;      // expected period in samples
    int hop = (int) std::min (0.10 * sr, region / 5.0);
    const double minHop = std::max (1.5 * T0, 0.008 * sr);
    if (hop < std::max (2.2 * T0, 0.012 * sr))
        hop = (region / 5.0 >= minHop) ? (int) minHop : 0;
    if (hop <= 0) return res;

    const int G = 2 * hop;
    int R = (int) std::ceil (0.6 * T0) + 4;
    R = std::min (R, hop / 2);
    if (region < G + 2 * R + 8) return res;

    const int K = std::max (10, (int) std::ceil (1.2 * sr / hop));
    const int D = 2;                                  // decimation used when matching
    const float tgt = rmsOf (mono.data() + sA, G);    // junction level
    if (tgt < 1.0e-6f) return res;

    const int lo = sA, hi = sB - G;
    std::mt19937 rng (seed);
    auto randIn = [&] (int a, int b) { return a + (int) (rng() % (uint32_t) (b - a + 1)); };

    auto ncc = [&] (const float* a, const float* b, int n)
    {
        double ab = 0, aa = 0, bb = 0;
        for (int i = 0; i < n; i += D) { ab += (double) a[i] * b[i]; aa += (double) a[i] * a[i]; bb += (double) b[i] * b[i]; }
        return (float) (ab / (std::sqrt (aa * bb) + 1.0e-12));
    };

    std::vector<int> pos;
    pos.push_back (sA);
    for (int k = 1; k < K; ++k)
    {
        const float* tmpl = mono.data() + pos.back() + hop;
        float best = -9.f; int bp = lo;
        for (int attempt = 0; attempt < 6; ++attempt)
        {
            const int nom = randIn (lo, hi);
            const int c0 = std::max (lo, nom - R), c1 = std::min (hi, nom + R);
            for (int c = c0; c <= c1; ++c)
            {
                float sc = ncc (tmpl, mono.data() + c, hop);
                if (k == K - 1) sc += ncc (mono.data() + c + hop, mono.data() + pos[0], hop);   // must also join the first grain
                if (sc > best) { best = sc; bp = c; }
            }
            if (best >= (k == K - 1 ? 1.85f : 0.93f)) break;
        }
        pos.push_back (bp);
    }

    // circular overlap-add
    const int Ll = K * hop;
    Channels out ((size_t) ch, std::vector<float> ((size_t) Ll, 0.f));
    std::vector<float> win ((size_t) G);
    for (int n = 0; n < G; ++n) win[(size_t) n] = 0.5f * (1.f - std::cos (6.2831853f * (float) n / (float) G));

    for (int k = 0; k < K; ++k)
    {
        const int p = pos[(size_t) k];
        const float g = std::min (4.f, std::max (0.25f, tgt / (rmsOf (mono.data() + p, G) + 1.0e-9f)));
        for (int n = 0; n < G; ++n)
        {
            const size_t idx = (size_t) ((k * hop + n) % Ll);
            for (int c = 0; c < ch; ++c) out[(size_t) c][idx] += win[(size_t) n] * g * x[(size_t) c][(size_t) (p + n)];
        }
    }

    // flatten the level (circularly) to the junction level
    {
        int wl = (int) std::max (0.02 * sr, 3.0 * T0);
        int nW = std::max (3, Ll / wl);
        wl = Ll / nW;
        std::vector<float> mo ((size_t) Ll, 0.f);
        for (int c = 0; c < ch; ++c)
            for (int i = 0; i < Ll; ++i) mo[(size_t) i] += out[(size_t) c][(size_t) i] / (float) ch;

        std::vector<float> g0 ((size_t) nW), g1 ((size_t) nW);
        for (int i = 0; i < nW; ++i)
            g0[(size_t) i] = std::min (1.7f, std::max (0.6f, tgt / (rmsOf (mo.data() + i * wl, wl) + 1.0e-9f)));
        for (int i = 0; i < nW; ++i)
            g1[(size_t) i] = 0.25f * g0[(size_t) ((i + nW - 1) % nW)] + 0.5f * g0[(size_t) i] + 0.25f * g0[(size_t) ((i + 1) % nW)];

        for (int j = 0; j < Ll; ++j)
        {
            const float u = ((float) j + 0.5f) / (float) wl - 0.5f;
            const int i0 = (int) std::floor (u);
            const float fr = u - (float) i0;
            const float ga = g1[(size_t) (((i0 % nW) + nW) % nW)], gb = g1[(size_t) ((((i0 + 1) % nW) + nW) % nW)];
            const float gain = ga + (gb - ga) * fr;
            for (int c = 0; c < ch; ++c) out[(size_t) c][(size_t) j] *= gain;
        }
    }

    // attack + crossfade into the loop buffer + circular loop
    const int a = sA, X = hop;
    res.audio.assign ((size_t) ch, std::vector<float> ((size_t) (a + X + Ll), 0.f));
    for (int c = 0; c < ch; ++c)
    {
        auto& y = res.audio[(size_t) c];
        for (int i = 0; i < a; ++i) y[(size_t) i] = x[(size_t) c][(size_t) i];
        for (int n = 0; n < X; ++n)
        {
            const float ph = 1.5707963f * (float) n / (float) X;
            y[(size_t) (a + n)] = x[(size_t) c][(size_t) (a + n)] * std::cos (ph) + out[(size_t) c][(size_t) n] * std::sin (ph);
        }
        for (int m = 0; m < Ll; ++m) y[(size_t) (a + X + m)] = out[(size_t) c][(size_t) ((X + m) % Ll)];
    }
    res.loopStart = a + X;
    res.loopEnd = a + X + Ll;
    res.ok = true;
    return res;
}
} // namespace sustain
