// SMPL VOX: simple 3-band EQ and the saturator. Plain C++17, no JUCE dependency.
#pragma once

#include <algorithm>
#include <array>
#include <cmath>

namespace smpl
{

// ---------------------------------------------------------------- 3-band EQ
// Low shelf / mid bell / high shelf, gains in dB (+-12). Flat bands are skipped.
class Eq3
{
public:
    static constexpr int kMaxCh = 2;

    void prepare (double sampleRate) { sr = sampleRate; set = { 99, 99, 99, 0, 0, 0 }; reset(); }
    void reset() { for (auto& c : st) for (auto& b : c) b = {}; }

    inline void process (double* x, int numCh, float lowDb, float midDb, float highDb, float loHz, float midHz, float hiHz)
    {
        const std::array<float, 6> want { lowDb, midDb, highDb, loHz, midHz, hiHz };
        if (want != set) design (want);
        for (int b = 0; b < 3; ++b)
        {
            if (std::abs (set[(size_t) b]) < 0.01f) continue;
            for (int c = 0; c < numCh; ++c) x[c] = run (co[b], st[c][b], x[c]);
        }
    }

    // magnitude response in dB at frequency f (for the UI)
    static double responseDb (double f, double sr, float lowDb, float midDb, float highDb, float loHz, float midHz, float hiHz)
    {
        Eq3 e; e.sr = sr; e.design ({ lowDb, midDb, highDb, loHz, midHz, hiHz });
        double db = 0;
        for (int b = 0; b < 3; ++b) if (std::abs (e.set[(size_t) b]) >= 0.01f) db += magDb (e.co[b], f, sr);
        return db;
    }

private:
    struct Co { double b0 = 1, b1 = 0, b2 = 0, a1 = 0, a2 = 0; };
    struct St { double z1 = 0, z2 = 0; };
    static inline double run (const Co& c, St& s, double x)
    {
        const double y = c.b0 * x + s.z1;
        s.z1 = c.b1 * x - c.a1 * y + s.z2;
        s.z2 = c.b2 * x - c.a2 * y;
        return y;
    }
    static double magDb (const Co& c, double f, double sr)
    {
        const double w = 2 * 3.14159265358979323846 * f / sr, cw = std::cos (w), c2 = std::cos (2 * w), sw = std::sin (w), s2 = std::sin (2 * w);
        const double nr = c.b0 + c.b1 * cw + c.b2 * c2, ni = -(c.b1 * sw + c.b2 * s2);
        const double dr = 1 + c.a1 * cw + c.a2 * c2, di = -(c.a1 * sw + c.a2 * s2);
        return 10 * std::log10 ((nr * nr + ni * ni) / (dr * dr + di * di) + 1e-30);
    }
    static Co norm (double b0, double b1, double b2, double a0, double a1, double a2) { return { b0 / a0, b1 / a0, b2 / a0, a1 / a0, a2 / a0 }; }

    void design (const std::array<float, 6>& p)
    {
        set = p;
        const double pi = 3.14159265358979323846;
        auto shelf = [&] (double f, double db, bool high)
        {
            const double A = std::pow (10.0, db / 40), w = 2 * pi * std::min (f, sr * 0.45) / sr, c = std::cos (w), al = std::sin (w) / 2 * std::sqrt (2.0), s = 2 * std::sqrt (A) * al;
            if (high) return norm (A * ((A + 1) + (A - 1) * c + s), -2 * A * ((A - 1) + (A + 1) * c), A * ((A + 1) + (A - 1) * c - s),
                                   (A + 1) - (A - 1) * c + s, 2 * ((A - 1) - (A + 1) * c), (A + 1) - (A - 1) * c - s);
            return norm (A * ((A + 1) - (A - 1) * c + s), 2 * A * ((A - 1) - (A + 1) * c), A * ((A + 1) - (A - 1) * c - s),
                         (A + 1) + (A - 1) * c + s, -2 * ((A - 1) + (A + 1) * c), (A + 1) + (A - 1) * c - s);
        };
        co[0] = shelf (p[3], p[0], false);
        {
            const double A = std::pow (10.0, p[1] / 40), w = 2 * pi * std::min ((double) p[4], sr * 0.45) / sr, c = std::cos (w), al = std::sin (w) / (2 * 0.9);
            co[1] = norm (1 + al * A, -2 * c, 1 - al * A, 1 + al / A, -2 * c, 1 - al / A);
        }
        co[2] = shelf (p[5], p[2], true);
    }

    double sr = 48000;
    std::array<float, 6> set { 99, 99, 99, 0, 0, 0 };
    Co co[3];
    St st[kMaxCh][3];
};

// ---------------------------------------------------------------- saturator
// EVEN (asymmetric, warm) and ODD (symmetric) apply in line with the knob as drive; CRUSH is a heavy
// fixed-drive stage blended in parallel with the knob as mix. 2x oversampled (47-tap linear-phase
// half-band, 23 samples latency), and automatically level-compensated so the knob adds character, not volume.
class Saturator
{
public:
    static constexpr int kMaxCh = 2, kTaps = 47, kLatency = (kTaps - 1) / 2;
    enum Mode { even = 0, odd = 1, crush = 2 };

    void prepare (double sampleRate)
    {
        sr = sampleRate;
        // half-band low-pass, cutoff at the base-rate Nyquist, Blackman window
        const int M = kTaps - 1;
        double sum = 0;
        for (int i = 0; i < kTaps; ++i)
        {
            const double n = i - M / 2.0, s = n == 0 ? 0.5 : std::sin (3.14159265358979323846 * 0.5 * n) / (3.14159265358979323846 * n);
            const double w = 0.42 - 0.5 * std::cos (2 * 3.14159265358979323846 * i / M) + 0.08 * std::cos (4 * 3.14159265358979323846 * i / M);
            h[(size_t) i] = s * w; sum += h[(size_t) i];
        }
        for (auto& v : h) v /= sum;
        aLev = 1 - std::exp (-1.0 / (0.3 * sr));
        aMix = 1 - std::exp (-1.0 / (0.003 * sr));
        reset();
    }

    void reset()
    {
        for (auto& c : xh) c.fill (0);
        for (auto& c : zh) c.fill (0);
        pin = pout = 1e-9; comp = 1; pos = 0; zpos.fill (0); active = 0;
    }

    int latency() const { return kLatency; }

    inline void process (double* x, int numCh, float amount, int mode)
    {
        const double a = std::clamp ((double) amount, 0.0, 1.0);
        double eIn = 0, eOut = 0;
        for (int c = 0; c < numCh; ++c)
        {
            auto& X = xh[(size_t) c];
            X[(size_t) pos] = x[c];
            // polyphase 2x upsampling: two oversampled values per input sample
            double up[2];
            for (int ph = 0; ph < 2; ++ph)
            {
                double acc = 0;
                for (int k = ph, j = 0; k < kTaps; k += 2, ++j) acc += h[(size_t) k] * X[(size_t) ((pos - j + kHist) % kHist)];
                up[ph] = 2 * acc;
            }
            // nonlinearity at 2x, then decimate
            auto& Z = zh[(size_t) c];
            for (int ph = 0; ph < 2; ++ph)
            {
                Z[(size_t) zpos[(size_t) c]] = shape (up[ph], a, mode);
                zpos[(size_t) c] = (zpos[(size_t) c] + 1) % kTaps;
            }
            double y = 0;
            for (int k = 0; k < kTaps; ++k) y += h[(size_t) k] * Z[(size_t) ((zpos[(size_t) c] - 2 - k + 2 * kTaps) % kTaps)];   // decimate on the phase-0 sample: whole-sample latency
            const double dry = X[(size_t) ((pos - kLatency + kHist) % kHist)];   // same latency, no filtering
            eIn += dry * dry;
            eOut += y * y;
            x[c] = y;
            dryOut[(size_t) c] = dry;
        }
        pos = (pos + 1) % kHist;

        // automatic level compensation (slow, only while there is signal)
        pin += (eIn - pin) * aLev; pout += (eOut - pout) * aLev;
        if (pin > 1e-7 && a > 0.001) comp += (std::sqrt (pin / (pout + 1e-12)) - comp) * aLev * 4;
        else comp += (1 - comp) * aLev;
        comp = std::clamp (comp, 0.25, 4.0);
        // at 0 the module is bit-transparent (plain delay); 10 ms crossfade when the knob leaves/returns to 0
        active += ((a > 0 ? 1.0 : 0.0) - active) * aMix;
        if (active < 1e-4 && a <= 0) active = 0;
        for (int c = 0; c < numCh; ++c) x[c] = active <= 0 ? dryOut[(size_t) c] : x[c] * comp * active + dryOut[(size_t) c] * (1 - active);
    }

    // static transfer curve (for the UI)
    static double curve (double u, double a, int mode) { return shape (u, a, mode); }

private:
    static inline double shape (double u, double a, int mode)
    {
        if (a <= 0) return u;
        if (mode == crush)
        {
            const double wet = std::tanh (18 * u + 0.12) - std::tanh (0.12);
            return u * (1 - a) + wet * 0.35 * a;                          // parallel blend; knob = mix
        }
        double nl;
        if (mode == even) { const double d = 1 + 4 * a, b = 0.25 * a; nl = (std::tanh (d * (u + b)) - std::tanh (d * b)) / std::tanh (d); }
        else              { const double d = 1 + 5 * a; nl = std::tanh (d * u) / std::tanh (d); }
        const double m = std::min (1.0, a * 10);                          // continuous from 0
        return u + m * (nl - u);
    }

    static constexpr int kHist = 32;
    double sr = 48000, aLev = 0.001, aMix = 0.01, pin = 1e-9, pout = 1e-9, comp = 1, active = 0;
    std::array<double, kMaxCh> dryOut {};
    std::array<double, kTaps> h {};
    std::array<std::array<double, kHist>, kMaxCh> xh {};
    std::array<std::array<double, kTaps>, kMaxCh> zh {};
    std::array<int, kMaxCh> zpos {};
    int pos = 0;
};

} // namespace smpl
