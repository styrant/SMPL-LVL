// SMPL-LVL DSP engine. Plain C++17, no JUCE dependency, so it can be tested standalone.
//
// Signal path:  in gain -> low cut (pre) -> tone shaper -> leveller -> low cut (post) -> out gain
//
// Leveller behaviour was measured from the reference plugin (see analysis/FINDINGS.md):
//   - K-weighting-style RMS detector (~50 ms), calibrated with self-fed pink noise so that
//     pink at -18 dBFS RMS reads -18 dB (with a -1.7 dB fit to the reference renders)
//   - fixed 3:1 toward the target (default -18 dB), max +14 dB boost
//   - instant attack, 4 dB/s release
//   - gate: below threshold gain = -24 + 12 * amount dB, opens instantly, closes at 30 dB/s
//   - amount scales the gain in dB; amount 0 = leveller off
#pragma once

#include <algorithm>
#include <array>
#include <atomic>
#include <cmath>
#include <cstdint>
#include <vector>

namespace smpl
{

constexpr double kPi = 3.14159265358979323846;

struct Biquad
{
    double b0 = 1, b1 = 0, b2 = 0, a1 = 0, a2 = 0;
    double z1 = 0, z2 = 0;

    void reset() { z1 = z2 = 0; }

    inline double run (double x)
    {
        const double y = b0 * x + z1;
        z1 = b1 * x - a1 * y + z2;
        z2 = b2 * x - a2 * y;
        return y;
    }

    void set (double nb0, double nb1, double nb2, double a0, double na1, double na2)
    {
        b0 = nb0 / a0; b1 = nb1 / a0; b2 = nb2 / a0; a1 = na1 / a0; a2 = na2 / a0;
    }

    void highPass (double sr, double f, double q)
    {
        const double w = 2 * kPi * f / sr, c = std::cos (w), al = std::sin (w) / (2 * q);
        set ((1 + c) / 2, -(1 + c), (1 + c) / 2, 1 + al, -2 * c, 1 - al);
    }

    void bandPass (double sr, double f, double q)
    {
        const double w = 2 * kPi * f / sr, c = std::cos (w), al = std::sin (w) / (2 * q);
        set (al, 0, -al, 1 + al, -2 * c, 1 - al);
    }

    void highShelf (double sr, double f, double db, double q)
    {
        const double A = std::pow (10.0, db / 40), w = 2 * kPi * f / sr, c = std::cos (w);
        const double al = std::sin (w) / (2 * q), s = 2 * std::sqrt (A) * al;
        set (A * ((A + 1) + (A - 1) * c + s), -2 * A * ((A - 1) + (A + 1) * c), A * ((A + 1) + (A - 1) * c - s),
             (A + 1) - (A - 1) * c + s, 2 * ((A - 1) - (A + 1) * c), (A + 1) - (A - 1) * c - s);
    }

    void peak (double sr, double f, double db, double q)
    {
        const double A = std::pow (10.0, db / 40), w = 2 * kPi * f / sr, c = std::cos (w), al = std::sin (w) / (2 * q);
        set (1 + al * A, -2 * c, 1 - al * A, 1 + al / A, -2 * c, 1 - al / A);
    }
};

// Small deterministic noise generators used for self-calibration.
struct Rng
{
    uint32_t s = 0x1234567u;
    inline double next() { s ^= s << 13; s ^= s >> 17; s ^= s << 5; return (s / 4294967295.0) * 2.0 - 1.0; }
};

struct PinkGen   // Paul Kellett's refined pink filter
{
    Rng r; double b0 = 0, b1 = 0, b2 = 0, b3 = 0, b4 = 0, b5 = 0, b6 = 0;
    inline double next()
    {
        const double w = r.next();
        b0 = .99886 * b0 + w * .0555179; b1 = .99332 * b1 + w * .0750759; b2 = .969 * b2 + w * .153852;
        b3 = .8665 * b3 + w * .3104856;  b4 = .55 * b4 + w * .5329522;    b5 = -.7616 * b5 - w * .016898;
        const double p = b0 + b1 + b2 + b3 + b4 + b5 + b6 + w * .5362; b6 = w * .115926; return p;
    }
};

struct Params
{
    float inGainDb = 0, outGainDb = 0;
    float amount = 0.5f;        // 0..1 leveller
    float gateDb = -80;         // <= -80 = off
    float lowCutHz = 0;         // 0 = off
    bool  lowCutPost = false;
    float shape = 0;            // 0..1
    int   tone = 1;             // 0 brown, 1 pink, 2 white, 3 flat
    float targetDb = -18;
    float shapeSpeedS = 0.4f;
    float shapeRangeDb = 6;
    bool  shapeDynamic = false; // false = learn the average and apply a slow, near-static EQ
    float compDb = 0;           // one-knob compressor amount (dB of drive into the curve); 0 = off
    bool  compAutoGain = true;  // remove the compressor's built-in makeup and hold the loudness steady
    bool  bypass = false;
};

class Engine
{
public:
    static constexpr int kMaxCh = 2;
    static constexpr int kMaxBands = 8;
    static constexpr double kRatioSlope = 2.0 / 3.0;  // fixed 3:1
    static constexpr double kMaxBoost = 14.0;
    static constexpr double kCalFit = -1.7;          // fitted to reference renders

    // Telemetry for the UI (written on the audio thread, read on the message thread).
    struct Telemetry
    {
        std::atomic<float> inDb { -120 }, outDb { -120 }, detDb { -120 }, gainDb { 0 }, compGr { 0 }, compGain { 0 };
        std::atomic<bool>  gated { false }, shaperOn { false };
        std::atomic<int>   numBands { 0 };
        std::array<std::atomic<float>, kMaxBands> band {};
        std::array<float, kMaxBands> bandHz {};
    } tele;

    void prepare (double sampleRate)
    {
        sr = sampleRate;
        det[0].highShelf (sr, 1500, 4, .707);
        det[1].highPass (sr, 38, .5);
        detAlpha = std::exp (-1.0 / (0.05 * sr));
        cal = 0;
        cal = -18.0 - measurePink() + kCalFit;
        initShaper();
        lcCur = kLcIdle; lcSet = -1; lcActive = false;
        reset();
    }

    void reset()
    {
        for (auto& b : det) b.reset();
        ms = 0; g = 0; lastL = -120; cEf = cEs = 0; cGr = 0; cNet = 0; gated = true; opening = false; holdLeft = 0; learnT = 0;
        for (auto& c : lc) for (auto& b : c) b.reset();
        for (auto& b : ana) for (auto& f : b) f.reset();
        for (auto& c : eq) for (auto& b : c) b.reset();
        std::fill (std::begin (E), std::end (E), 1e-9);
        std::fill (std::begin (gs), std::end (gs), 0.0);
        std::fill (std::begin (gApplied), std::end (gApplied), 99.0);
        haveLong = false;
        inMs = outMs = 0;
    }

    // ch: array of channel pointers (1 or 2), processed in place.
    void process (float* const* ch, int numCh, int n, const Params& p)
    {
        numCh = std::min (numCh, kMaxCh);
        if (numCh <= 0 || n <= 0) return;

        const double inG = std::pow (10.0, p.inGainDb / 20), outG = std::pow (10.0, p.outGainDb / 20);
        const double meterA = std::exp (-1.0 / (0.3 * sr));

        if (p.bypass)
        {
            for (int s = 0; s < n; ++s)
            {
                double m = 0;
                for (int c = 0; c < numCh; ++c) { const double v = ch[c][s] * inG; m += v * v; ch[c][s] = (float) (v * outG); }
                m /= numCh;
                inMs = meterA * inMs + (1 - meterA) * m;
                outMs = meterA * outMs + (1 - meterA) * m * outG * outG;
            }
            publish (-120, 0, false, false);
            return;
        }

        const double A = p.amount;
        const bool shOn = p.shape > 0;
        const bool compOn = p.compDb > 0.05f;
        if (! compOn) { cEf = cEs = 0; cGr = 0; cNet = 0; }
        const bool post = p.lowCutPost;
        const double rel = 4.0 / sr, gcl = 30.0 / sr, gop = kGateOpenDbPerSec / sr;
        const int holdN = (int) (kGateHoldS * sr);
        const double ea = std::exp (-1.0 / (std::max (0.02f, p.shapeSpeedS) * sr));
        const bool gateOn = p.gateDb > -80;
        double L = -120;

        int done = 0;
        while (done < n)
        {
            const int len = std::min (kSub, n - done);
            updateLowCut (p.lowCutHz, len);
            for (int s = done; s < done + len; ++s)
            {
                double x[kMaxCh];
                double mIn = 0;
                for (int c = 0; c < numCh; ++c)
                {
                    double v = ch[c][s] * inG;
                    mIn += v * v;
                    if (! post) v = lowCut (c, v);
                    x[c] = v;
                }
                inMs = meterA * inMs + (1 - meterA) * (mIn / numCh);

                if (shOn)
                {
                    double a = 0;
                    for (int c = 0; c < numCh; ++c) a += x[c];
                    a /= numCh;
                    if (shapeListening())   // only learn from real signal: never from silence or the noise floor
                        for (int b = 0; b < nb; ++b)
                        {
                            double y = a;
                            for (auto& f : ana[b]) y = f.run (y);
                            E[b] = ea * E[b] + (1 - ea) * y * y;
                        }
                    for (int c = 0; c < numCh; ++c)
                    {
                        double y = x[c];
                        for (int b = 0; b < nb; ++b) y = eq[c][b].run (y);
                        x[c] = y;
                    }
                }

                double m = 0;
                for (int c = 0; c < numCh; ++c) m += x[c];
                m /= numCh;
                double k = m;
                for (auto& f : det) k = f.run (k);
                ms = detAlpha * ms + (1 - detAlpha) * k * k;
                L = 10 * std::log10 (ms + 1e-12) + cal;
                lastL = L;

                // gate with 3 dB hysteresis and a short hold, so it doesn't chatter around the threshold
                if (! gateOn) { if (gated) opening = true; gated = false; holdLeft = 0; }
                else if (gated)
                {
                    if (L >= p.gateDb) { gated = false; opening = true; }
                }
                else if (L < p.gateDb - kGateHystDb) { if (++holdLeft > holdN) { gated = true; holdLeft = 0; } }
                else holdLeft = 0;

                // gate gain works on its own too: with LEVEL at 0 the gated gain is -24 dB
                const double gt = gated ? -24 + 12 * A
                                        : std::min (kMaxBoost, kRatioSlope * (p.targetDb - L)) * A;
                if (gated)            g = g > gt ? std::max (gt, g - gcl) : std::min (gt, g + gop);   // close at 30 dB/s
                else if (opening)     { g = std::min (gt, g + gop); if (g >= gt) opening = false; }  // open in ~10 ms, no click
                else if (gt < g)      g = gt;                                                         // attack instant
                else                  g = std::min (gt, g + rel);                                     // release 4 dB/s

                const double lin = std::pow (10.0, g / 20);
                double y[kMaxCh];
                for (int c = 0; c < numCh; ++c) y[c] = x[c] * lin;
                const double cg = compOn ? compressor (y, numCh, p) : 1.0;

                double mOut = 0;
                for (int c = 0; c < numCh; ++c)
                {
                    double v = y[c] * cg;
                    if (post) v = lowCut (c, v);
                    v *= outG;
                    mOut += v * v;
                    ch[c][s] = (float) v;
                }
                outMs = meterA * outMs + (1 - meterA) * (mOut / numCh);
            }

            if (shOn) updateShaper (p, len);
            else std::fill (std::begin (gs), std::begin (gs) + nb, 0.0);
            done += len;
        }

        publish (L, g, gated, shOn);
    }

    double calibration() const { return cal; }

private:
    static constexpr int kSub = 32;
    static constexpr double kLcIdle = 10.0;          // low cut glides to/from 10 Hz when switched off/on
    static constexpr double kGateHystDb = 3.0, kGateHoldS = 0.05, kGateOpenDbPerSec = 2500.0;

    double sr = 48000;
    Biquad det[2];
    double detAlpha = 0, cal = 0, ms = 0, g = 0;
    bool gated = true, opening = false;
    int holdLeft = 0;
    double inMs = 0, outMs = 0;

    // low cut: 24 dB/oct (two 2nd-order sections) per channel
    Biquad lc[kMaxCh][2];
    double lcCur = kLcIdle, lcSet = -1;   // smoothed cutoff (Hz) and the value the coefficients were last set for
    bool lcActive = false;

    // tone shaper
    int nb = 0;
    double fb[kMaxBands] {};
    Biquad ana[kMaxBands][2];
    Biquad eq[kMaxCh][kMaxBands];
    double E[kMaxBands] {}, EL[kMaxBands] {}, gs[kMaxBands] {}, gApplied[kMaxBands] {};
    bool haveLong = false;
    double learnT = 0;
    double lastL = -120;
    static constexpr double kShapeFloorDb = -55.0;   // shaper ignores signal below this detector level
    bool shapeListening() const { return ! gated && lastL > kShapeFloorDb; }   // seconds of (ungated) signal learned in static shape mode
    double ref[3][kMaxBands] {};

    // ---------------- one-knob compressor ----------------
    // Fitted to reference renders (analysis/fit_comp*.py): drive D into a very wide soft knee that ends in
    // near-limiting just under 0 dBFS; linked sample-peak detector with instant attack and a two-stage,
    // program-dependent release (fast stage + a slow stage that builds up while compressing).
    // Built-in makeup = +D. Auto gain removes the boost a typical (levelled) vocal would get at this setting.
    static constexpr double kCompT = -1.62, kCompR = 35.5, kCompW = 40.85;
    static constexpr double kCompFastRel = 0.0115, kCompSlowCharge = 0.55, kCompSlowRel = 0.235;
    // Auto gain reference: net gain at this detector level is removed (loudness-matched on a levelled vocal).
    static constexpr double kAutoRefPeakDb = -12.0;   // calibrated so a levelled vocal keeps its loudness
    static double autoMakeup (double D) { return D - compCurve (kAutoRefPeakDb + D); }
    double cEf = 0, cEs = 0, cGr = 0, cNet = 0;

    static double compCurve (double P)
    {
        const double o = P - kCompT;
        if (2 * o < -kCompW) return 0;
        if (2 * o > kCompW) return o * (1 - 1 / kCompR);
        return (1 - 1 / kCompR) * (o + kCompW / 2) * (o + kCompW / 2) / (2 * kCompW);
    }

    inline double compressor (const double* y, int numCh, const Params& p)
    {
        const double D = p.compDb;
        double pk = 0;
        for (int c = 0; c < numCh; ++c) pk = std::max (pk, std::abs (y[c]));   // linked: louder channel wins
        const double e = pk * std::pow (10.0, D / 20);
        cEf = e > cEf ? e : cEf * std::exp (-1.0 / (kCompFastRel * sr));
        cEs = cEf > cEs ? cEs + (cEf - cEs) * (1 - std::exp (-1.0 / (kCompSlowCharge * sr)))
                        : cEs * std::exp (-1.0 / (kCompSlowRel * sr));
        cGr = compCurve (20 * std::log10 (std::max (cEf, cEs) + 1e-12));
        double net = D - cGr;
        if (p.compAutoGain) net -= autoMakeup (D);   // fixed compensation: no tracking, so no pumping
        cNet = net;
        return std::pow (10.0, net / 20);
    }

    void publish (double L, double gain, bool gt, bool shOn)
    {
        tele.compGr = (float) cGr;
        tele.compGain = (float) cNet;
        tele.inDb = (float) (10 * std::log10 (inMs + 1e-12));
        tele.outDb = (float) (10 * std::log10 (outMs + 1e-12));
        tele.detDb = (float) L;
        tele.gainDb = (float) gain;
        tele.gated = gt;
        tele.shaperOn = shOn;
        for (int b = 0; b < nb; ++b) tele.band[(size_t) b] = (float) gs[b];
    }

    // Smooth the cutoff (~30 ms, in log frequency) and update coefficients without resetting filter state,
    // so turning the knob doesn't click or zipper.
    void updateLowCut (float hz, int n)
    {
        const double target = hz > 0 ? (double) hz : kLcIdle;
        if (! lcActive && hz > 0) { for (auto& c : lc) for (auto& b : c) b.reset(); lcCur = kLcIdle; }
        const double k = 1 - std::exp (-n / (0.03 * sr));
        lcCur = std::exp (std::log (lcCur) + (std::log (target) - std::log (lcCur)) * k);
        lcActive = hz > 0 || lcCur > kLcIdle * 1.05;
        if (lcActive && std::abs (lcCur - lcSet) > lcCur * 0.002)
        {
            lcSet = lcCur;
            Biquad h; h.highPass (sr, lcCur, .707);
            for (auto& c : lc) for (auto& b : c) { b.b0 = h.b0; b.b1 = h.b1; b.b2 = h.b2; b.a1 = h.a1; b.a2 = h.a2; }
        }
    }

    inline double lowCut (int c, double x)
    {
        if (! lcActive) return x;
        return lc[c][1].run (lc[c][0].run (x));
    }

    double measurePink()
    {
        Biquad f[2] = { det[0], det[1] };
        f[0].reset(); f[1].reset();
        PinkGen pg;
        double si = 0, so = 0;
        const int N = (int) (sr * 4);
        for (int i = 0; i < N; ++i)
        {
            const double p = pg.next();
            const double k = f[1].run (f[0].run (p));
            if (i > sr) { si += p * p; so += k * k; }
        }
        return 10 * std::log10 (so / si) - 18;
    }

    static void shares (const double* e, int n, double* out)
    {
        double t = 1e-20;
        for (int b = 0; b < n; ++b) t += e[b];
        for (int b = 0; b < n; ++b) out[b] = 10 * std::log10 (e[b] / t + 1e-20);
    }

    void initShaper()
    {
        static constexpr double kBands[] = { 125, 250, 500, 1000, 2000, 4000, 8000, 12000 };
        nb = 0;
        for (double f : kBands) if (f < sr * .42) fb[nb++] = f;
        tele.numBands = nb;
        for (int b = 0; b < nb; ++b)
        {
            tele.bandHz[(size_t) b] = (float) fb[b];
            ana[b][0].bandPass (sr, fb[b], 1.41);
            ana[b][1].bandPass (sr, fb[b], 1.41);
        }

        // self-fed reference noises measured through the same band filters
        for (int t = 0; t < 3; ++t)
        {
            Biquad bank[kMaxBands][2];
            for (int b = 0; b < nb; ++b) { bank[b][0] = ana[b][0]; bank[b][1] = ana[b][1]; bank[b][0].reset(); bank[b][1].reset(); }
            double e[kMaxBands] {};
            Rng r; PinkGen pg; double br = 0;
            const int N = (int) (sr * 2), skip = (int) (sr * .3);
            for (int i = 0; i < N; ++i)
            {
                double x;
                if (t == 0) { br = .998 * br + r.next() * .05; x = br; }   // brown
                else if (t == 1) x = pg.next();                               // pink
                else x = r.next();                                            // white
                for (int b = 0; b < nb; ++b)
                {
                    const double y = bank[b][1].run (bank[b][0].run (x));
                    if (i > skip) e[b] += y * y;
                }
            }
            shares (e, nb, ref[t]);
        }
    }

    void updateShaper (const Params& p, int n)
    {
        const double sh = p.shape, R = p.shapeRangeDb;
        if (! shapeListening())
            return;   // hold the current EQ while there's nothing to measure (silence, noise floor, gate closed)

        {
            // long-term (~8 s) average spectrum; learns quickly at first, then settles
            learnT += n / sr;
            const double a = std::exp (-n / (std::clamp (learnT, 0.5, 8.0) * sr));
            if (! haveLong) { std::copy (E, E + nb, EL); haveLong = true; }
            else for (int b = 0; b < nb; ++b) EL[b] = a * EL[b] + (1 - a) * E[b];
        }

        // static mode corrects the learned average; dynamic mode follows the current spectrum
        double cur[kMaxBands];
        shares (p.shapeDynamic || ! haveLong ? E : EL, nb, cur);

        double refFlat[kMaxBands];
        const double* rf;
        if (p.tone == 3) { if (haveLong) shares (EL, nb, refFlat); else std::copy (cur, cur + nb, refFlat); rf = refFlat; }
        else rf = ref[std::clamp (p.tone, 0, 2)];

        double tg[kMaxBands];
        for (int b = 0; b < nb; ++b)
        {
            const double lim = (b == 0 || fb[b] >= 6000) ? R / 2 : R;   // gentler on lowest band and sibilance range
            tg[b] = std::clamp ((rf[b] - cur[b]) * sh, -R, lim);
        }
        // keep overall loudness unchanged (leveller handles level)
        double t = 0;
        for (int b = 0; b < nb; ++b) t += std::pow (10.0, cur[b] / 10) * std::pow (10.0, tg[b] / 10);
        const double off = std::clamp (-10 * std::log10 (t), -R, R);

        const double k = 1 - std::exp (-n / ((p.shapeDynamic ? 0.05 : 1.0) * sr));
        for (int b = 0; b < nb; ++b)
        {
            gs[b] += (tg[b] + off - gs[b]) * k;
            if (std::abs (gs[b] - gApplied[b]) > .02)
            {
                gApplied[b] = gs[b];
                for (auto& c : eq) c[b].peak (sr, fb[b], gs[b], 1.0);
            }
        }
    }
};

} // namespace smpl
