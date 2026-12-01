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

    // Smooth: a HIGH boost rises only half as much in the sibilance region (a broad dip at kSibHz takes back half the shelf there).
    // Vintage: Smooth plus a gentle 6 dB/oct low-pass at kVintageHz.
    static constexpr double kSibHz = 6750, kSibQ = 1.2, kVintageHz = 18000;

    void prepare (double sampleRate)
    {
        sr = sampleRate; set = { 99, 99, 99, 0, 0, 0, 0 };
        aDetA = 1 - std::exp (-1.0 / (0.03 * sr)); aDetR = 1 - std::exp (-1.0 / (0.15 * sr)); airSet = -1; reset();
    }
    void reset() { for (auto& c : st) for (auto& b : c) b = {}; for (auto& c : ast) for (auto& b : c) b = {}; airMs = 0; airK = 0; airCount = 0; }

    inline void process (double* x, int numCh, float lowDb, float midDb, float highDb, float loHz, float midHz, float hiHz, int mode = 0,
                         float air = 0, int airMode = 0)
    {
        processAir (x, numCh, air, airMode);
        const std::array<float, 7> want { lowDb, midDb, highDb, loHz, midHz, hiHz, (float) mode };
        if (want != set) design (want);
        for (int b = 0; b < 5; ++b)
        {
            if (std::abs (gainDb[b]) < 0.01) continue;
            for (int c = 0; c < numCh; ++c) x[c] = run (co[b], st[c][b], x[c]);
        }
    }

    // magnitude response in dB at frequency f (for the UI)
    static double responseDb (double f, double sr, float lowDb, float midDb, float highDb, float loHz, float midHz, float hiHz, int mode = 0,
                              float air = 0, int airMode = 0)
    {
        Eq3 e; e.sr = sr; e.design ({ lowDb, midDb, highDb, loHz, midHz, hiHz, (float) mode });
        double db = 0;
        if (air > 0) { e.designAir (airMode, airAmount (airMode, air)); for (int b = 0; b < 4; ++b) db += magDb (e.aco[b], f, sr); }   // shown at quiet-input lift
        for (int b = 0; b < 5; ++b) if (std::abs (e.gainDb[b]) >= 0.01) db += magDb (e.co[b], f, sr);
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

    void design (const std::array<float, 7>& p)
    {
        set = p;
        const double pi = 3.14159265358979323846;
        auto peak = [&] (double f, double db, double q)
        {
            const double A = std::pow (10.0, db / 40), w = 2 * pi * std::min (f, sr * 0.45) / sr, c = std::cos (w), al = std::sin (w) / (2 * q);
            return norm (1 + al * A, -2 * c, 1 - al * A, 1 + al / A, -2 * c, 1 - al / A);
        };
        auto shelf = [&] (double f, double db, bool high)
        {
            const double A = std::pow (10.0, db / 40), w = 2 * pi * std::min (f, sr * 0.45) / sr, c = std::cos (w), al = std::sin (w) / 2 * std::sqrt (2.0), s = 2 * std::sqrt (A) * al;
            if (high) return norm (A * ((A + 1) + (A - 1) * c + s), -2 * A * ((A - 1) + (A + 1) * c), A * ((A + 1) + (A - 1) * c - s),
                                   (A + 1) - (A - 1) * c + s, 2 * ((A - 1) - (A + 1) * c), (A + 1) - (A - 1) * c - s);
            return norm (A * ((A + 1) - (A - 1) * c + s), 2 * A * ((A - 1) - (A + 1) * c), A * ((A + 1) - (A - 1) * c - s),
                         (A + 1) + (A - 1) * c + s, -2 * ((A - 1) + (A + 1) * c), (A + 1) + (A - 1) * c - s);
        };
        co[0] = shelf (p[3], p[0], false);
        co[1] = peak (p[4], p[1], 0.9);
        co[2] = shelf (p[5], p[2], true);
        for (int b = 0; b < 3; ++b) gainDb[b] = p[(size_t) b];
        gainDb[3] = gainDb[4] = 0;
        if (p[6] > 0.5f && p[2] > 0 && kSibHz < sr * 0.45)
        {
            gainDb[3] = -0.5 * magDb (co[2], kSibHz, sr);   // half of what the shelf adds at the sibilance centre
            co[3] = peak (kSibHz, gainDb[3], kSibQ);
        }
        if (p[6] > 1.5f && kVintageHz < sr * 0.49)
        {
            const double K = std::tan (pi * kVintageHz / sr);
            co[4] = norm (K, K, 0, K + 1, K - 1, 0);   // one-pole low-pass (bilinear)
            gainDb[4] = -3;                          // marks the band active
        }
    }

    // ---- AIR: a dynamic top-end lift fitted to three reference "air" processors (four styles).
    // Each style = low shelf + two bells + high shelf, fitted to the measured response at 100% on quiet input (-24 dBFS).
    // The knob scales every gain (dB) by its measured amount curve; louder input gets less lift (measured at -6 dBFS),
    // interpolated in dB of input level between -24 and -6 dBFS peak. Modern is scaled to about the same lift as the others.
    struct AirStyle { double p[10]; double amt[5]; double dyn[4]; };   // p: LS f,g  P1 f,g,q  P2 f,g,q  HS f,g;  amt at 0/25/50/75/100%;  loud/quiet at 25..100%
    static constexpr AirStyle kAir[4] {
        { { 500, 1.911, 1801, -3.037, 1.922, 4506, 3.887, 0.995, 6864, 11.49 }, { 0.000, 0.291, 0.593, 0.814, 1.000 }, { 0.279, 0.260, 0.279, 0.308 } },   // Air 1
        { { 500, 2.705, 1441, -5.972, 1.212, 5067, 10.29, 0.3, 1.034e+04, 10.62 }, { 0.000, 0.319, 0.539, 0.769, 1.000 }, { 0.305, 0.328, 0.349, 0.375 } },   // Air 2
        { { 350.6, 1.471, 1460, -10.38, 0.645, 2356, 11.07, 0.3, 7858, 12.73 }, { 0.000, 0.280, 0.585, 0.816, 1.000 }, { 0.951, 0.823, 0.709, 0.638 } },   // Modern
        { { 235.8, -2.277, 1830, 9.255, 0.519, 2171, -8.525, 0.3, 3209, 14.19 }, { 0.000, 0.581, 0.859, 0.959, 1.000 }, { 0.522, 0.556, 0.565, 0.545 } }   // Vintage
    };
    static double interp5 (const double* v, double a) { const double d = std::clamp (a, 0.0, 1.0) * 4; const int i = std::min (3, (int) d); return v[i] + (v[i + 1] - v[i]) * (d - i); }
    static double airAmount (int m, double a) { return interp5 (kAir[std::clamp (m, 0, 3)].amt, a); }
    static double airDyn (int m, double a)
    {
        const auto& s = kAir[std::clamp (m, 0, 3)];
        const double d = std::clamp (a, 0.25, 1.0) * 4 - 1; const int i = std::min (2, (int) d);
        return s.dyn[i] + (s.dyn[i + 1] - s.dyn[i]) * (d - i);
    }
    void designAir (int m, double k)   // k scales all gains
    {
        const auto& s = kAir[std::clamp (m, 0, 3)].p;
        const double pi = 3.14159265358979323846;
        auto peak = [&] (double f, double db, double q)
        {
            const double A = std::pow (10.0, db / 40), w = 2 * pi * std::min (f, sr * 0.45) / sr, c = std::cos (w), al = std::sin (w) / (2 * q);
            return norm (1 + al * A, -2 * c, 1 - al * A, 1 + al / A, -2 * c, 1 - al / A);
        };
        auto shelf = [&] (double f, double db, bool high)
        {
            const double A = std::pow (10.0, db / 40), w = 2 * pi * std::min (f, sr * 0.45) / sr, c = std::cos (w), al = std::sin (w) / 2 * std::sqrt (2.0), sq = 2 * std::sqrt (A) * al;
            if (high) return norm (A * ((A + 1) + (A - 1) * c + sq), -2 * A * ((A - 1) + (A + 1) * c), A * ((A + 1) + (A - 1) * c - sq),
                                   (A + 1) - (A - 1) * c + sq, 2 * ((A - 1) - (A + 1) * c), (A + 1) - (A - 1) * c - sq);
            return norm (A * ((A + 1) - (A - 1) * c + sq), 2 * A * ((A - 1) - (A + 1) * c), A * ((A + 1) - (A - 1) * c - sq),
                         (A + 1) + (A - 1) * c + sq, -2 * ((A - 1) + (A + 1) * c), (A + 1) + (A - 1) * c - sq);
        };
        aco[0] = shelf (s[0], s[1] * k, false);
        aco[1] = peak (s[2], s[3] * k, s[4]);
        aco[2] = peak (s[5], s[6] * k, s[7]);
        aco[3] = shelf (s[8], s[9] * k, true);
    }
    inline void processAir (double* x, int numCh, float air, int m)
    {
        double e = 0; for (int c = 0; c < numCh; ++c) e += x[c] * x[c];
        e /= std::max (1, numCh);
        airMs += (e - airMs) * (e > airMs ? aDetA : aDetR);
        if (air <= 0 && airK == 0) return;
        if (--airCount <= 0 || m != airMode || air != airSet)   // update the filters every 32 samples (gains glide)
        {
            airCount = 32; airMode = m; airSet = air;
            const double lvl = 10 * std::log10 (airMs + 1e-12) + 3;   // sine-peak equivalent, as the references were measured
            const double t = std::clamp ((lvl + 24) / 18, 0.0, 1.3);   // 0 at -24 dBFS, 1 at -6 dBFS
            const double dyn = 1 + (airDyn (m, air) - 1) * t;
            const double target = air > 0 ? airAmount (m, air) * std::max (0.1, dyn) : 0.0;
            airK += (target - airK) * 0.25;
            if (air <= 0 && airK < 1e-3) { airK = 0; for (auto& c : ast) for (auto& b : c) b = {}; return; }
            designAir (m, airK);
        }
        for (int b = 0; b < 4; ++b) for (int c = 0; c < numCh; ++c) x[c] = run (aco[b], ast[c][b], x[c]);
    }
    Co aco[4];
    St ast[kMaxCh][4];
    double airMs = 0, airK = 0, aDetA = 0.001, aDetR = 0.001; float airSet = -1; int airMode = 0, airCount = 0;

    double sr = 48000;
    std::array<float, 7> set { 99, 99, 99, 0, 0, 0, 0 };
    double gainDb[5] {};
    Co co[5];
    St st[kMaxCh][5];
};

// ---------------------------------------------------------------- saturator
// EVEN (asymmetric, warm) and ODD (symmetric) apply in line with the knob as drive; CRUSH is a heavy
// fixed-drive stage blended in parallel with the knob as mix. 2x oversampled (47-tap linear-phase
// half-band, 23 samples latency), and automatically level-compensated so the knob adds character, not volume.
class Saturator
{
public:
    static constexpr int kMaxCh = 2, kTaps = 47, kLatency = (kTaps - 1) / 2;
    enum Mode { clean = 0, even = 1, odd = 2, crush = 3, tube = 4, classA = 5, modelB = 6 };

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
        caMsA = 1 - std::exp (-1.0 / (0.02 * sr));
        moveDecay = std::exp (-1.0 / (0.25 * sr));
        aMix = 1 - std::exp (-1.0 / (0.003 * sr));
        fadeStep = 1.0 / (0.020 * sr);
        dcR = std::exp (-2 * 3.14159265358979323846 * 5.0 / sr); cleanA = tubeA = -1;
        tubeEq[0] = peak (60, 1.0, 1.1); tubeEq[1] = peak (500, 1.0, -0.6); tubeEq[2] = peak (3000, 1.0, -0.6);
        classAEq[0][0] = peak (46.5, 0.449, 3.135); classAEq[0][1] = peak (1367.6, 1.350, 0.531); classAEq[0][2] = peak (4378.5, 0.543, -3.078); classAEq[0][3] = peak (15266.3, 0.660, 8.784);   // A-Class Vocal (Mod) tone, fitted to its -24 dB sweeps
        classAEq[1][0] = peak (41.9, 1.686, 1.131); classAEq[1][1] = peak (2021.2, 0.992, -2.135); classAEq[1][2] = peak (5229.2, 0.548, -7.658); classAEq[1][3] = peak (10196.5, 0.200, 9.244);   // A-Class Vocal (Rec) tone -> MODEL B
        caAtt = 1 - std::exp (-1.0 / (0.0005 * sr)); caA = -1;
        reset();
    }

    void reset()
    {
        cv.fill (0); dcX.fill (0); dcY.fill (0); for (auto& c : teq) for (auto& z : c) z = {}; for (auto& c : caq) for (auto& z : c) z = {}; caSet = 0; caEnv.fill (0); caGain.fill (1); caGainO.fill (1); caMs.fill (0);
        for (auto& c : xh) c.fill (0);
        for (auto& c : zh) c.fill (0);
        pin = pout = 1e-9; comp = 1; pos = 0; zpos.fill (0); active = 0;
    }

    int latency() const { return kLatency; }

    // trimDb: drive into the curve only (the curve's output is scaled back, so it changes grit, not level; CLASS A / MODEL B:
    // after their level stage). mix: wet/dry blend against the latency-matched dry (no filtering on it, so no comb filtering).
    inline void process (double* x, int numCh, float amount, int mode, float trimDb = 0, float mix = 1)
    {
        const double a = std::clamp ((double) amount, 0.0, 1.0);
        const double trimT = std::pow (10.0, std::clamp ((double) trimDb, -24.0, 24.0) / 20), mixT = std::clamp ((double) mix, 0.0, 1.0);
        const bool trimMoving = std::abs (trimT - trimG) > 1e-4 * trimT;
        trimG += (trimT - trimG) * aMix; mixG += (mixT - mixG) * aMix;
        double eIn = 0, eOut = 0;
        // mode change: 10 ms crossfade from the old curve to the new one (an instant swap clicks)
        if (mode != curMode) { prevMode = curMode < 0 ? mode : curMode; curMode = mode; fade = prevMode == mode ? 1.0 : 0.0; }
        const bool fading = fade < 1.0;
        const double wNew = fading ? fade : 1.0;
        auto sh = [&] (int m, double u, int c) { return m == clean ? cleanShape (u, cv[(size_t) c]) : m == tube ? tubeShape (u) : (m == classA || m == modelB) ? classAShape (u, c, trimG) : shape (u, a, m); };
        auto shT = [&] (int m, double u, int c) { return sh (m, u * trimG, c) / trimG; };
        auto isCa = [] (int m) { return m == classA || m == modelB; };
        const bool caOn = isCa (mode) || (fading && isCa (prevMode));
        if (caOn) setClassA (a, isCa (mode) ? mode - classA : prevMode - classA);
        for (int c = 0; c < numCh; ++c)
        {
            auto& X = xh[(size_t) c];
            X[(size_t) pos] = x[c];
            if (caOn) classALevel (x[c], c);   // CLASS A level stage runs on the input before the curve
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
            if (mode == clean || (fading && prevMode == clean)) setClean (a);
            if (mode == tube || (fading && prevMode == tube)) setTube (a);
            for (int ph = 0; ph < 2; ++ph)
            {
                Z[(size_t) zpos[(size_t) c]] = fading ? shT (prevMode, up[ph], c) * (1 - wNew) + shT (mode, up[ph], c) * wNew : shT (mode, up[ph], c);
                zpos[(size_t) c] = (zpos[(size_t) c] + 1) % kTaps;
            }
            double y = 0;
            for (int k = 0; k < kTaps; ++k) y += h[(size_t) k] * Z[(size_t) ((zpos[(size_t) c] - 2 - k + 2 * kTaps) % kTaps)];   // decimate on the phase-0 sample: whole-sample latency
            { const double d = y - dcX[(size_t) c] + dcR * dcY[(size_t) c]; dcX[(size_t) c] = y; dcY[(size_t) c] = d; y = d; }   // 5 Hz DC block in every mode (asymmetric curves shift the wave's centre); always running so a mode change never starts from stale state
            {   // the Tube reference's small fixed tone: +1 dB around 60 Hz, -0.6 dB around 500 Hz and 3 kHz (always runs, weighted in/out)
                const double wt = (mode == tube ? wNew : 0.0) + (fading && prevMode == tube ? 1 - wNew : 0.0);
                double e = y; for (int b = 0; b < 3; ++b) e = tubeEq[b].run (e, teq[(size_t) c][(size_t) b]); y += wt * tWet * (e - y);
            }
            {   // CLASS A tone (low lift, 4 kHz dip, big air lift), weighted in/out like the tube tone
                const double wc = (isCa (mode) ? wNew : 0.0) + (fading && isCa (prevMode) ? 1 - wNew : 0.0);
                double e = y; for (int b = 0; b < 4; ++b) e = classAEq[(size_t) caSet][(size_t) b].run (e, caq[(size_t) c][(size_t) b]); y += wc * caWet * (e - y);
            }
            const double dry = X[(size_t) ((pos - kLatency + kHist) % kHist)];   // same latency, no filtering
            eIn += dry * dry;
            eOut += y * y;
            x[c] = y;
            dryOut[(size_t) c] = dry;
        }
        pos = (pos + 1) % kHist;
        if (fading) fade = std::min (1.0, fade + fadeStep);

        // automatic level compensation (slow, only while there is signal)
        // while the drive is moving the level match runs ~12x faster (fast drive moves otherwise jump in level for ~1 s)
        if (std::abs (a - lastA) > 1e-6 || fading || trimMoving) move = 1.0; else move *= moveDecay;
        lastA = a;
        const double rate = aLev * (1 + 11 * move);
        pin += (eIn - pin) * rate; pout += (eOut - pout) * rate;
        const bool wide = mode == clean || mode == tube || mode == classA || mode == modelB;   // CLEAN/TUBE swing more: +18 dB quiet to -18 dB loud at full drive
        const double lo = wide ? 1.0 / 16 : 0.25, hi = wide ? 16.0 : 4.0;
        if (pin > 1e-7 && a > 0.001) comp += (std::clamp (std::sqrt (pin / (pout + 1e-12)), lo, hi) - comp) * rate * 4;
        else comp += (1 - comp) * aLev;
        if (comp < lo || comp > hi) comp += (std::clamp (comp, lo, hi) - comp) * fadeStep * 2;   // a mode change glides into the new range (an instant clamp clicks)
        // at 0 the module is bit-transparent (plain delay); 10 ms crossfade when the knob leaves/returns to 0
        active += ((a > 0 ? 1.0 : 0.0) - active) * aMix;
        if (active < 1e-4 && a <= 0) active = 0;
        for (int c = 0; c < numCh; ++c)
        {
            const double d = dryOut[(size_t) c], v = d + mixG * (x[c] * comp - d);
            x[c] = active <= 0 ? d : d + active * (v - d);
        }
    }

    // static transfer curve (for the UI)
    static double curve (double u, double a, int mode) { return shape (u, a, mode); }

private:
    // CLEAN: fitted to a soft-knee tube-style saturator measured at five drive settings (SMPL Capture, Saturation type).
    // u = G*x + B + v; s(u) = u / (1 + |u|^p)^(1/p). v is grid-blocking bias: it charges when u passes c and leaks back with tau,
    // so loud passages push the stage asymmetric for a few ms (2nd harmonic) and quiet ones run cleaner.
    struct CleanRow { double gDb, c, kc, tauMs, p, kDb, b; };
    static constexpr CleanRow kClean[5] {
        { 0.0000, 0.0195, 0.00064, 0.4467, 2.6680, 3.6140, -0.1350 },   // 20 %: refit for vocal levels (-24..-6 dB), was too odd-heavy at -18..-12
        { 14.7267, 2.4287, 0.04319, 1.5720, 2.9435, -6.8918, -0.0900 },
        { 23.3912, 3.0000, 0.03123, 3.0798, 2.9520, -11.6406, -0.0440 },
        { 31.2406, 1.9270, 0.01874, 3.2534, 5.7935, -16.0270, -0.1440 },
        { 38.3393, 2.2792, 0.00645, 8.7471, 5.0806, -20.0284, -0.0580 }
    };
    void setClean (double a)
    {
        if (a == cleanA) return;
        cleanA = a;
        const double d = std::clamp (a, 0.2, 1.0) * 5 - 1, f = d - std::floor (d);   // 0..4 between the measured steps
        const int i = std::min (3, (int) std::floor (d));
        const auto& L = kClean[i]; const auto& R = kClean[i + 1];
        const double t = i == 3 && d >= 4 ? 1.0 : f;
        auto lin = [t] (double l, double r) { return l + (r - l) * t; };
        auto lg = [t] (double l, double r) { return std::exp (std::log (l) + (std::log (r) - std::log (l)) * t); };
        const double osr = 2 * sr;
        cG = std::pow (10.0, lin (L.gDb, R.gDb) / 20); cC = lin (L.c, R.c); cP = lin (L.p, R.p); cB = lin (L.b, R.b);
        cK = std::pow (10.0, lin (L.kDb, R.kDb) / 20);
        cKc = 1 - std::sqrt (1 - lg (L.kc, R.kc));                 // fitted per 48 kHz sample; the shaper runs at 2x
        cKr = 1 - std::exp (-1 / (lg (L.tauMs, R.tauMs) * 1e-3 * osr));
        cWet = std::min (1.0, a / 0.2);                              // below the first measured step, blend in from dry
    }
    inline double cleanShape (double x, double& v) const
    {
        const double u = cG * x + cB + v;
        const double s = u / std::pow (1 + std::pow (std::abs (u), cP), 1 / cP);
        if (u > cC) v -= (u - cC) * cKc;
        v -= v * cKr;
        return x + cWet * (cK * s - x);
    }
    double cleanA = -1, cG = 1, cC = 1, cP = 3, cB = 0, cK = 1, cKc = 0, cKr = 0, cWet = 0, dcR = 0.9993;
    std::array<double, kMaxCh> cv {}, dcX {}, dcY {};

    // TUBE: fitted to a clean tube saturator measured at six drive settings (0..100%). Symmetric (odd harmonics only),
    // memoryless: y = K * s(G*x), s(u) = u / (1 + |u|^p)^(1/p); parameters interpolated between the measured steps.
    struct TubeRow { double gDb, kDb, p; };
    static constexpr TubeRow kTube[6] {
        { -1.6950, 2.6762, 2.1079 },
        { 1.9854, -1.0433, 2.2009 },
        { 8.6124, -7.6257, 2.4237 },
        { 14.8163, -13.3024, 2.4045 },
        { 21.0447, -16.7992, 2.5675 },
        { 27.2488, -17.0314, 2.8808 }
    };
    void setTube (double a)
    {
        if (a == tubeA) return;
        tubeA = a;
        const double d = std::clamp (a, 0.0, 1.0) * 5; const int i = std::min (4, (int) d); const double t = d - i;
        const auto& L = kTube[i]; const auto& R = kTube[i + 1];
        tG = std::pow (10.0, (L.gDb + (R.gDb - L.gDb) * t) / 20); tK = std::pow (10.0, (L.kDb + (R.kDb - L.kDb) * t) / 20); tP = L.p + (R.p - L.p) * t;
        tWet = std::min (1.0, a / 0.2);   // the reference already colours at 0%, so fade it in over the first 20% of the knob
    }
    inline double tubeShape (double x) const { const double u = tG * x; return x + tWet * (tK * u / std::pow (1 + std::pow (std::abs (u), tP), 1 / tP) - x); }
    // CLASS A: fitted to a reference class-A vocal strip ("Mod" mode) at six drive settings (v2: pre/post level stage, see kCaT..kCaC2;
    // ~30 ms attack / 115-175 ms release as measured) feeds a biased soft clip y = K*(s(G*x + b) - s(b)), which gives the
    // steady 2nd harmonic, then the unit's fixed tone. Parameters interpolated between the measured drive steps.
    struct ClassARow { double gDb, b, kDb; };
    // [0] CLASS A = A-Class Vocal "Mod", [1] MODEL B = A-Class Vocal "Rec"; same structure, separately fitted
    static constexpr ClassARow kClassA[2][6] {
      { { 11.2524, 0.10138, 3.0351 },         { 14.1608, 0.13923, -1.0774 },         { 17.8786, 0.14358, -6.4446 },         { 18.1582, 0.12318, -2.8596 },         { 19.8551, 0.10549, -5.4595 },         { 21.9364, 0.09071, -5.4879 } },
      {
        { 2.5716, 0.02068, 9.4040 },
        { 3.0063, 0.02450, 9.2822 },
        { 3.0865, 0.02204, 9.9773 },
        { 4.3575, 0.01609, 9.1615 },
        { 9.5198, 0.01859, 5.1109 },
        { 13.8919, 0.02101, 1.8190 }
      } };
    // level stage: PRE part (how hard the curve is hit), POST part (output level only; CLASS A v2 fit), plus an envelope-normalised
    // 2nd-harmonic term (CLASS A keeps its 2nd harmonic at quiet levels). MODEL B uses the single pre stage.
    static constexpr double kCaT[2] = { -34.831790, -28.880454 }, kCaR[2] = { 2.7349, 5.7526 }, kCaP[2] = { 2.4169, 1.6171 };
    static constexpr double kCaTo[2] = { -6.4936, 0.0 }, kCaRo[2] = { 4.2124, 1.0 }, kCaC2[2] = { 0.15609, 0.0 };
    void setClassA (double a, int set)
    {
        if (a == caA && set == caSet) return;
        caA = a; caSet = set;
        const double d = std::clamp (a, 0.0, 1.0) * 5; const int i = std::min (4, (int) d); const double t = d - i;
        const auto& L = kClassA[set][i]; const auto& R = kClassA[set][i + 1];
        caG = std::pow (10.0, (L.gDb + (R.gDb - L.gDb) * t) / 20); caB = L.b + (R.b - L.b) * t; caK = std::pow (10.0, (L.kDb + (R.kDb - L.kDb) * t) / 20);
        const double kFit = caK;
        caS0 = sClip (caB);
        // unity small-signal gain at every drive: the fitted make-up (kDb) swings ~4-8 dB with drive, which the slow level match
        // only removes after ~1 s, so a fast drive move came out loud and crispy. Level match normalises anyway, so the settled sound is the same.
        caK = 2e-4 / (caG * (sClip (caB + 1e-4) - sClip (caB - 1e-4)));
        caC2 = kCaC2[set] * caK / kFit;   // keep the 2nd-harmonic term's fitted ratio to the curve after the normalisation
        caWet = std::min (1.0, a / 0.2);   // the reference already colours at 0%: fade in over the first 20%
        const double ac = std::clamp (a, 0.0, 1.0);   // measured timing: Mod ~30 ms attack, 115-175 ms release; Rec 26 -> 1 ms attack, 48 -> 147 ms release
        const double relS = set == 0 ? 0.115 + 0.06 * ac : 0.048 + 0.10 * ac, atkS = set == 0 ? 0.030 : std::max (0.001, 0.026 - 0.037 * ac);
        caAtk = 1 - std::exp (-1.0 / (atkS / 2.2 * sr)); caRel = 1 - std::exp (-1.0 / (relS / 2.2 * sr));
    }
    inline double sClip (double u) const { const double p = kCaP[caSet]; return u / std::pow (1 + std::pow (std::abs (u), p), 1 / p); }
    inline void classALevel (double x, int c)   // peak detector -> static gain -> attack/release smoothing
    {
        auto& e = caEnv[(size_t) c]; const double r = std::abs (x);
        e += (r > e ? caAtt : caRel) * (r - e);
        const double T = std::pow (10.0, kCaT[caSet] / 20), want = e > T ? std::pow (T / e, 1 - 1 / kCaR[caSet]) : 1.0;
        auto& g = caGain[(size_t) c]; g += (want < g ? caAtk : caRel) * (want - g);
        const double To = std::pow (10.0, kCaTo[caSet] / 20), eo = e * want, wantO = eo > To ? std::pow (To / eo, 1 - 1 / kCaRo[caSet]) : 1.0;
        auto& go = caGainO[(size_t) c]; go += (wantO < go ? caAtk : caRel) * (wantO - go);
        caMs[(size_t) c] += (x * x - caMs[(size_t) c]) * caMsA;   // mean square: removes the 2nd-harmonic term's DC/envelope part
    }
    // x arrives multiplied by the SAT trim (tr); the 2nd-harmonic term is scaled to match
    inline double classAShape (double x, int c, double tr) const
    {
        const size_t k = (size_t) c;
        const double h2 = caC2 > 0 ? caC2 * caGain[k] * (x * x - caMs[k] * tr * tr) / std::max (caEnv[k] * tr, 1e-6) : 0.0;
        return x + caWet * (caGainO[k] * (caK * (sClip (caG * caGain[k] * x + caB) - caS0) + h2) - x);
    }
    std::array<double, kMaxCh> caEnv {}, caGain {}, caGainO {}, caMs {};
    double caC2 = 0, caMsA = 0.001;
    double caA = -1, caG = 1, caB = 0, caK = 1, caS0 = 0, caWet = 0, caAtt = 0.04, caAtk = 0.002, caRel = 0.0002; int caSet = 0;

    struct Peak
    {
        double b0 = 1, b1 = 0, b2 = 0, a1 = 0, a2 = 0;
        inline double run (double x, std::array<double, 2>& z) const { const double y = b0 * x + z[0]; z[0] = b1 * x - a1 * y + z[1]; z[1] = b2 * x - a2 * y; return y; }
    };
    Peak peak (double f, double q, double db) const
    {
        const double A = std::pow (10.0, db / 40), w = 2 * 3.14159265358979323846 * f / sr, al = std::sin (w) / (2 * q), a0 = 1 + al / A;
        Peak p; p.b0 = (1 + al * A) / a0; p.b1 = -2 * std::cos (w) / a0; p.b2 = (1 - al * A) / a0; p.a1 = p.b1; p.a2 = (1 - al / A) / a0; return p;
    }
    double tubeA = -1, tG = 1, tK = 1, tP = 2, tWet = 0;
    std::array<Peak, 3> tubeEq {};
    std::array<std::array<Peak, 4>, 2> classAEq {};
    std::array<std::array<std::array<double, 2>, 4>, kMaxCh> caq {};
    std::array<std::array<std::array<double, 2>, 3>, kMaxCh> teq {};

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
    double sr = 48000, aLev = 0.001, aMix = 0.01, pin = 1e-9, pout = 1e-9, comp = 1, active = 0, lastA = 0, move = 0, moveDecay = 0.9999, trimG = 1, mixG = 1;
    std::array<double, kMaxCh> dryOut {};
    std::array<double, kTaps> h {};
    std::array<std::array<double, kHist>, kMaxCh> xh {};
    std::array<std::array<double, kTaps>, kMaxCh> zh {};
    std::array<int, kMaxCh> zpos {};
    int pos = 0;
    int curMode = -1, prevMode = 0; double fade = 1.0, fadeStep = 1.0 / 480;
};

} // namespace smpl
