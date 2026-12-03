// SMPL VOX TUNE: real-time pitch correction. Plain C++17, no JUCE.
//
//   detector:  YIN on a 4x-decimated mono copy (~12 kHz), 32 ms window, hop ~5 ms; 80..1000 Hz;
//              parabolic interpolation; voiced when the YIN dip is below 0.2 and the level is above -55 dB
//   target:    nearest note of the chosen key / scale, with hysteresis so a held note doesn't flip
//   speed:     glide of the correction from ~400 ms (0) to instant (100)
//   humanize:  lets small deviations through in proportion (fully up to 20 cents, fading out by 40)
//   shifter:   TD-PSOLA. Analysis marks one period apart, snapped to waveform peaks; grains (Hann, two
//              periods long) are laid down at synthesis marks spaced period / ratio, so formants stay put.
//              Unvoiced audio (breaths, sibilants) is the untouched input, crossfaded in over 10 ms.
//   latency:   fixed: half the detector window + two of the longest periods (~42 ms at 48 kHz)
#pragma once

#include <algorithm>
#include <array>
#include <cmath>
#include <vector>

namespace smpl
{

// fixed-capacity FIFO (no allocation on the audio thread); indices are absolute, oldest entries drop when full
template <typename T, int Cap>
struct Ring
{
    std::array<T, Cap> a {};
    long long head = 0, tail = 0;
    bool empty() const { return head == tail; }
    long long size() const { return tail - head; }
    void clear() { head = tail = 0; }
    void push_back (const T& v) { if (tail - head == Cap) ++head; a[(size_t) (tail % Cap)] = v; ++tail; }
    void pop_front() { if (head < tail) ++head; }
    T& at (long long i) { return a[(size_t) (i % Cap)]; }
    const T& at (long long i) const { return a[(size_t) (i % Cap)]; }
    T& front() { return at (head); } const T& front() const { return at (head); }
    T& back() { return at (tail - 1); } const T& back() const { return at (tail - 1); }
    template <typename R, typename V> struct It
    {
        R* r; long long i;
        V& operator*() const { return r->at (i); }
        It& operator++() { ++i; return *this; }
        bool operator!= (const It& o) const { return i != o.i; }
    };
    It<Ring, T> begin() { return { this, head }; } It<Ring, T> end() { return { this, tail }; }
    It<const Ring, const T> begin() const { return { this, head }; } It<const Ring, const T> end() const { return { this, tail }; }
};

class Tuner
{
public:
    static constexpr int kMaxCh = 2;

    void prepare (double sampleRate)
    {
        sr = sampleRate;
        D = std::max (1, (int) std::lround (sr / 12000.0));
        dsr = sr / D;
        W = (int) std::lround (0.032 * dsr);                 // detector window (decimated samples)
        tauMin = (int) std::floor (dsr / kMaxHz);
        tauMax = std::min (W / 2, (int) std::ceil (dsr / kMinHz));
        hopD = std::max (1, (int) std::lround (0.005 * dsr));
        pMax = (int) std::ceil (sr / kMinHz);
        lat = W * D / 2 + 2 * pMax + 64;
        N = 1; while (N < lat * 4 + 4 * pMax) N <<= 1;
        for (auto& b : in) b.assign ((size_t) N, 0.0);
        for (auto& b : out) b.assign ((size_t) N, 0.0);
        wsum.assign ((size_t) N, 0.0);
        mono.assign ((size_t) N, 0.0);
        dec.assign ((size_t) W * 4, 0.0);
        diff.assign ((size_t) tauMax + 2, 0.0);
        // anti-alias before decimation: two 2nd-order low-passes at 0.4 of the new Nyquist
        const double fc = 0.4 * dsr / 2, w = 2 * 3.14159265358979323846 * fc / sr, c = std::cos (w), al = std::sin (w) / (2 * 0.7071);
        const double b0 = (1 - c) / 2 / (1 + al), b1 = (1 - c) / (1 + al), a1 = -2 * c / (1 + al), a2 = (1 - al) / (1 + al);
        for (auto& f : aa) { f.b0 = b0; f.b1 = b1; f.b2 = b0; f.a1 = a1; f.a2 = a2; }
        vmA = 1 - std::exp (-1.0 / (0.010 * sr));
        reset();
    }

    void reset()
    {
        for (auto& b : in) std::fill (b.begin(), b.end(), 0.0);
        for (auto& b : out) std::fill (b.begin(), b.end(), 0.0);
        std::fill (wsum.begin(), wsum.end(), 0.0);
        std::fill (mono.begin(), mono.end(), 0.0);
        std::fill (dec.begin(), dec.end(), 0.0);
        for (auto& f : aa) f.z1 = f.z2 = 0;
        n = 0; decPos = 0; decCount = 0; hopCount = 0; lvl = 0;
        track.clear(); vCur = 0;
        marks.clear(); nextMark = 0;
        synth = -1;
        corr = 0; noteCur = -1; voicedMix = 0;
        lastHz = 0; lastCents = 0; lastVoiced = false;
    }

    int latency() const { return lat; }

    // telemetry
    double detectedHz() const { return lastHz; }
    double correctionCents() const { return lastCents; }   // applied shift
    bool voiced() const { return lastVoiced; }

    // speed, humanize 0..1; key 0 = C; scale 0 chromatic, 1 major, 2 minor
    void setParams (double speed01, int keyIdx, int scaleIdx, double humanize01, bool bypassed = false)
    {
        bypass = bypassed;
        speed = std::clamp (speed01, 0.0, 1.0); key = ((keyIdx % 12) + 12) % 12; scale = scaleIdx; hum = std::clamp (humanize01, 0.0, 1.0);
    }

    // one sample, in place (x[c], numCh 1 or 2)
    inline void process (double* x, int numCh)
    {
        const int msk = N - 1, w = (int) (n & msk);
        double m = 0;
        for (int c = 0; c < numCh; ++c) { in[(size_t) c][(size_t) w] = x[c]; m += x[c]; }
        m /= numCh;
        mono[(size_t) w] = m;
        lvl = 0.9995 * lvl + 0.0005 * m * m;

        // decimated detector feed
        const double lp = aa[1].run (aa[0].run (m));
        if (++decCount >= D)
        {
            decCount = 0;
            dec[(size_t) decPos] = lp; decPos = (decPos + 1) % (int) dec.size();
            if (++hopCount >= hopD) { hopCount = 0; analyse(); }
        }

        // pitch marks and grains up to what the detector has covered
        placeMarks();
        placeGrains();

        // output: the input time n - lat
        const long long t = n - lat;
        const int r = (int) (t & msk);
        const double v = ! bypass && voicedAt (t) ? 1.0 : 0.0;
        voicedMix += (v - voicedMix) * vmA;
        const double ws = wsum[(size_t) r];
        for (int c = 0; c < numCh; ++c)
        {
            const double dry = in[(size_t) c][(size_t) r];
            const double wet = ws > 0.2 ? out[(size_t) c][(size_t) r] / ws : dry;
            x[c] = dry + (wet - dry) * voicedMix;
            out[(size_t) c][(size_t) r] = 0;
        }
        wsum[(size_t) r] = 0;
        ++n;
    }

private:
    static constexpr double kMinHz = 80, kMaxHz = 1000, kYinThresh = 0.2, kGateDb = -55;
    struct LP { double b0 = 1, b1 = 0, b2 = 0, a1 = 0, a2 = 0, z1 = 0, z2 = 0;
                inline double run (double x) { const double y = b0 * x + z1; z1 = b1 * x - a1 * y + z2; z2 = b2 * x - a2 * y; return y; } };
    struct Frame { long long t; double period; double ratio; bool voiced; };   // t: input time at the window centre

    double sr = 48000, dsr = 12000;
    int D = 4, W = 384, tauMin = 12, tauMax = 150, hopD = 60, pMax = 600, lat = 2000, N = 8192;
    std::array<std::vector<double>, kMaxCh> in, out;
    std::vector<double> wsum, mono, dec, diff;
    LP aa[2];
    long long n = 0;
    int decPos = 0, decCount = 0, hopCount = 0;
    double lvl = 0;
    Ring<Frame, 128> track;
    Ring<std::pair<long long, double>, 512> marks;   // analysis mark time, period there
    long long vCur = 0;   // voicedAt cursor (its time only moves forward)
    long long nextMark = 0, synth = -1; double synthF = -1;
    double corr = 0, voicedMix = 0;
    int noteCur = -1;
    double speed = 0.75, hum = 0.2; int key = 0, scale = 1;
    double lastHz = 0, lastCents = 0; bool lastVoiced = false;
    double vmA = 0.002;
    bool snapPeaks = false, bypass = false;

    // --- detector (YIN, cumulative mean normalised difference)
    void analyse()
    {
        const int L = (int) dec.size();
        auto at = [&] (int k) { return dec[(size_t) ((decPos - W + k + 2 * L) % L)]; };
        const int len = W - tauMax;
        diff[0] = 1;
        double run = 0; int best = -1;
        for (int tau = 1; tau <= tauMax; ++tau)
        {
            double d = 0;
            for (int j = 0; j < len; ++j) { const double e = at (j) - at (j + tau); d += e * e; }
            run += d;
            diff[(size_t) tau] = run > 0 ? d * tau / run : 1;
        }
        for (int tau = tauMin; tau < tauMax; ++tau)
            if (diff[(size_t) tau] < kYinThresh)
            {
                while (tau + 1 < tauMax && diff[(size_t) tau + 1] < diff[(size_t) tau]) ++tau;
                best = tau; break;
            }
        const double db = 10 * std::log10 (lvl + 1e-20);
        Frame f { n - (long long) W * D / 2, 0, 1.0, false };
        if (best > 0 && db > kGateDb)
        {
            const double a = diff[(size_t) best - 1], b = diff[(size_t) best], c = diff[(size_t) best + 1];
            const double den = a - 2 * b + c, off = std::abs (den) > 1e-12 ? 0.5 * (a - c) / den : 0.0;
            const double tauF = best + std::clamp (off, -1.0, 1.0);
            const double hz = sr / refine (tauF * D);
            f.voiced = true;
            f.period = sr / hz;
            f.ratio = std::pow (2.0, correct (hz) / 1200.0);
            lastHz = hz;
        }
        else { noteCur = -1; corr += (0 - corr) * 0.3; f.period = 0.005 * sr; lastHz = 0; }
        lastVoiced = f.voiced; lastCents = f.voiced ? 1200 * std::log2 (f.ratio) : 0;
        track.push_back (f);
        while (track.size() > 2 && track.front().t < n - 2 * (long long) lat - (long long) W * D) track.pop_front();
    }

    // full-rate refinement of the period around the decimated estimate (plain difference + parabola)
    double refine (double tau0)
    {
        const int msk = N - 1, len = std::min ((int) (W * D) - (int) tau0 - D - 2, 2 * (int) tau0 + 64);
        if (len < 64) return tau0;
        const long long st = n - len - (long long) tau0 - D - 2;
        auto d = [&] (int tau) { double e = 0; for (int j = 0; j < len; ++j) { const double v = mono[(size_t) ((st + j) & msk)] - mono[(size_t) ((st + j + tau) & msk)]; e += v * v; } return e; };
        int bt = (int) std::lround (tau0); double bd = d (bt);
        for (int t = (int) tau0 - D; t <= (int) tau0 + D; ++t) { const double v = d (t); if (v < bd) { bd = v; bt = t; } }
        const double a = d (bt - 1), c = d (bt + 1), den = a - 2 * bd + c;
        return bt + (den > 1e-20 ? std::clamp (0.5 * (a - c) / den, -1.0, 1.0) : 0.0);
    }

    // cents to move this pitch
    double correct (double hz)
    {
        static constexpr int majorS[] = { 0, 2, 4, 5, 7, 9, 11 }, minorS[] = { 0, 2, 3, 5, 7, 8, 10 };
        const double midi = 69 + 12 * std::log2 (hz / 440.0);
        auto allowed = [&] (int note)
        {
            if (scale == 0) return true;
            const int pc = ((note - key) % 12 + 12) % 12;
            for (int s : (scale == 1 ? majorS : minorS)) if (s == pc) return true;
            return false;
        };
        auto nearest = [&]
        {
            int bestN = (int) std::lround (midi); double bd = 1e9;
            for (int k = (int) std::floor (midi) - 2; k <= (int) std::ceil (midi) + 2; ++k)
                if (allowed (k) && std::abs (k - midi) < bd) { bd = std::abs (k - midi); bestN = k; }
            return bestN;
        };
        // hysteresis: stay on the current note until the pitch is clearly closer to another one
        const int cand = nearest();
        if (noteCur < 0 || (cand != noteCur && std::abs (midi - noteCur) > std::abs (midi - cand) + 0.15)) noteCur = cand;
        double dev = (noteCur - midi) * 100;   // cents
        dev *= 1 - hum * std::clamp ((40 - std::abs (dev)) / 20, 0.0, 1.0);   // humanize fades out between 20 and 40 cents
        // speed: 100 = instant, 0 = ~400 ms glide (per detector hop)
        const double tc = 0.4 * (1 - speed) * (1 - speed);
        const double hopS = (double) hopD / dsr;
        const double a = tc < 1e-4 ? 1.0 : 1 - std::exp (-hopS / tc);
        corr += (dev - corr) * a;
        return corr;
    }

    // --- interpolated track at input time t
    bool voicedAt (long long t)
    {
        if (track.empty()) return false;
        long long i = std::min (std::max (vCur, track.head), track.tail - 1);
        while (i > track.head && track.at (i).t > t) --i;
        while (i + 1 < track.tail && track.at (i + 1).t <= t) ++i;
        vCur = i;
        return track.at (i).voiced;
    }
    void frameAt (long long t, double& period, double& ratio, bool& vo) const
    {
        if (track.empty()) { period = 0.005 * sr; ratio = 1; vo = false; return; }
        const Frame* a = &track.front(); const Frame* b = a;
        for (auto& f : track) { b = &f; if (f.t > t) break; a = &f; }
        vo = a->voiced && b->voiced;
        if (! vo) { const Frame& v = a->voiced ? *a : *b; period = v.voiced ? v.period : 0.005 * sr; ratio = v.voiced ? v.ratio : 1; vo = v.voiced; return; }
        const double k = b->t > a->t ? std::clamp ((double) (t - a->t) / (double) (b->t - a->t), 0.0, 1.0) : 0.0;
        period = a->period + (b->period - a->period) * k;
        ratio = a->ratio + (b->ratio - a->ratio) * k;
    }

    // analysis marks: one period apart, snapped to the largest peak near the expected place
    void placeMarks()
    {
        const long long known = track.empty() ? -1 : track.back().t;   // the detector has covered input up to here
        const int msk = N - 1;
        if (nextMark < n - (long long) N / 2) nextMark = n - lat;     // start / after a gap
        while (nextMark + pMax / 2 < known)
        {
            double P, r; bool vo;
            frameAt (nextMark, P, r, vo);
            long long mk = nextMark;
            if (vo && snapPeaks)
            {
                const int s = (int) (P / 3); double bv = -1;
                for (long long k = nextMark - s; k <= nextMark + s; ++k)
                {
                    const double v = std::abs (mono[(size_t) (k & msk)]);
                    if (v > bv) { bv = v; mk = k; }
                }
                if (! marks.empty() && mk <= marks.back().first + (long long) (P / 2)) mk = marks.back().first + (long long) P;
            }
            marks.push_back ({ mk, P });
            nextMark = mk + (long long) std::lround (P);
        }
        while (marks.size() > 2 && marks.front().first < n - lat - 3 * (long long) pMax) marks.pop_front();
    }

    // synthesis marks period / ratio apart; each takes the grain of the nearest analysis mark
    void placeGrains()
    {
        if (marks.size() < 2) return;
        const int msk = N - 1;
        if (synth < n - lat)   // start, or after a gap: continue from the first mark not yet played
        {
            synth = marks.back().first;
            for (auto& mk : marks) if (mk.first >= n - lat) { synth = mk.first; break; }
            synthF = (double) synth;
        }
        while (synth < marks.back().first && synth < n - lat + 2 * (long long) pMax)
        {
            double P, r; bool vo;
            frameAt (synth, P, r, vo);
            // nearest analysis mark
            const std::pair<long long, double>* a = &marks.front();
            for (auto& mk : marks) if (std::llabs (mk.first - synth) < std::llabs (a->first - synth)) a = &mk;
            const int h = std::max (8, (int) std::lround (a->second));
            for (int j = -h; j <= h; ++j)
            {
                const double win = 0.5 + 0.5 * std::cos (3.14159265358979323846 * j / h);
                const int src = (int) ((a->first + j) & msk), dst = (int) ((synth + j) & msk);
                for (int c = 0; c < kMaxCh; ++c) out[(size_t) c][(size_t) dst] += in[(size_t) c][(size_t) src] * win;
                wsum[(size_t) dst] += win;
            }
            synthF += std::max (8.0, P / (vo ? r : 1.0));
            synth = std::llround (synthF);
        }
    }
};

} // namespace smpl
