// Fast persistent simulator: loads datasets once, reads parameter lines on stdin, prints loss.
// Model v7: lookahead LA, fast peak hold, slow dB stage (charge tc, release ts*(D/18)^PS with gap speed-up KG*(gap/20)^EX),
// second slow-release stage T2S on the slow path, max with fast, attack TA / release smoothing t2, static curve G*a/(1+(G-1)a).
#include <cstdio>
#include <cmath>
#include <vector>
#include <string>
#include <thread>
#include <algorithm>
#include <iostream>
#include <sstream>
#include <atomic>
struct DS { std::vector<float> x, w, tp; std::vector<std::vector<float>> g; std::vector<double> D; };
static std::vector<float> rd (const std::string& f) { FILE* h = fopen (f.c_str(), "rb"); std::vector<float> v; if (!h) return v; float b[65536]; size_t r; while ((r = fread (b, 4, 65536, h)) > 0) v.insert (v.end(), b, b + r); fclose (h); return v; }
static DS load (const std::string& d)
{
    DS s; s.x = rd (d + "/input.f32"); s.w = rd (d + "/w.f32"); s.tp = rd (d + "/tp.f32");
    FILE* h = fopen ((d + "/D.txt").c_str(), "r"); double v; while (fscanf (h, "%lf", &v) == 1) s.D.push_back (v); fclose (h);
    for (size_t t = 0; t < s.D.size(); ++t) { char fn[32]; snprintf (fn, 32, "/g%02zu.f32", t + 1); s.g.push_back (rd (d + fn)); }
    return s;
}
struct P { double tc, ts, PS, t2, hold, TA, trim, KG, EX, T2S, HS; int LA; };
static inline float fastlog2 (float x) { union { float f; uint32_t i; } v { x }; float e = (float) ((int) (v.i >> 23) - 128); v.i = (v.i & 0x7FFFFF) | 0x3F800000; float m = v.f; return e + (-0.34484843f * m + 2.02466578f) * m - 0.67487759f; }
// returns weighted squared error and weight for one take
static void take (const DS& s, int t, const P& p, double& se, double& sw)
{
    const auto& x = s.x; const auto& m = s.g[(size_t) t]; const double D = s.D[(size_t) t], sr = 48000; static const bool useTP = getenv ("TP") != nullptr;
    const double G = std::pow (10.0, D / 20), trim = std::pow (10.0, p.trim / 20);
    const float kc = (float) (1 / (p.tc * sr)), ks = (float) (1 / (p.ts * std::pow (std::max (D, 1.0) / 18.0, p.PS) * sr)), k2 = (float) (1 / (p.t2 * sr)),
                k2s = (float) std::min (1.0, 1 / (p.T2S * sr)), ka = p.TA > 0 ? (float) (1 - std::exp (-1 / (p.TA * sr))) : 1.0f;
    const int H = (int) (p.hold * sr), HSs = (int) (p.HS * sr);
    float ef = 0, es = -120, es2 = -120, e2 = -120, eh = 0; int hold = 0, holdS = 0;
    const size_t n = x.size();
    double ei = 0, eo = 0; size_t frame = 0;
    std::vector<float> gl (n);
    for (size_t i = 0; i < n; ++i)
    {
        const float e = i + p.LA < n ? (useTP ? s.tp[i + p.LA] : std::abs (x[i + p.LA])) : 0.0f;
        if (e >= ef) { ef = e; hold = H; } else if (hold > 0) --hold; else ef *= 0.8f;
        if (e >= eh) { eh = e; holdS = HSs; } else if (holdS > 0) --holdS; else eh *= 0.8f;   // longer-hold peak feeding the slow stage
        const float fd = 6.0206f * fastlog2 (ef + 1e-9f), hd = 6.0206f * fastlog2 (eh + 1e-9f);
        if (hd > es) es += (hd - es) * kc;
        else { const float gap = (es - hd) * 0.05f; es += (hd - es) * ks * (1 + (float) p.KG * std::pow (gap, (float) p.EX)); }
        es2 = es > es2 ? es : es2 + (es - es2) * k2s;
        const float mm = std::max (fd, es2);
        e2 = mm > e2 ? e2 + (mm - e2) * ka : e2 + (mm - e2) * k2;
        const double a = std::exp2 (e2 * 0.16609640474f);
        gl[i] = (float) (trim * G / (1 + (G - 1) * a));
    }
    // 1 ms frames, 2 ms windows (same as the capture tool)
    for (size_t j = 0; j < m.size() && j < s.w.size(); ++j)
    {
        if (s.w[j] <= 0 || ! std::isfinite (m[j])) continue;
        ei = eo = 0;
        for (int k = 0; k < 96; ++k) { const size_t i = j * 48 + k; if (i >= n) break; const double xx = (double) x[i] * x[i]; ei += xx; eo += xx * gl[i] * gl[i]; }
        if (ei < 1e-9 * 96) continue;
        const double d = 10 * std::log10 (eo / ei) - m[j];
        se += s.w[j] * d * d; sw += s.w[j];
    }
    (void) frame;
}
int main (int argc, char** argv)
{
    std::vector<DS> sets; for (int a = 1; a < argc; ++a) sets.push_back (load (argv[a]));
    std::string line;
    while (std::getline (std::cin, line))
    {
        std::istringstream is (line); P p; int every;
        is >> p.tc >> p.ts >> p.PS >> p.t2 >> p.hold >> p.TA >> p.trim >> p.KG >> p.EX >> p.T2S >> p.HS >> p.LA >> every;
        std::vector<std::pair<int,int>> jobs; for (int s = 0; s < (int) sets.size(); ++s) for (int t = 0; t < (int) sets[(size_t) s].D.size(); t += every) jobs.push_back ({ s, t });
        std::vector<double> se (jobs.size()), sw (jobs.size());
        const unsigned nt = std::max (1u, std::thread::hardware_concurrency());
        std::vector<std::thread> th; std::atomic<size_t> next { 0 };
        for (unsigned k = 0; k < nt; ++k) th.emplace_back ([&] { size_t j; while ((j = next++) < jobs.size()) take (sets[(size_t) jobs[j].first], jobs[j].second, p, se[j], sw[j]); });
        for (auto& t : th) t.join();
        // per dataset rms
        std::vector<double> S (sets.size()), W (sets.size());
        for (size_t j = 0; j < jobs.size(); ++j) { S[(size_t) jobs[j].first] += se[j]; W[(size_t) jobs[j].first] += sw[j]; }
        double tot = 0; for (size_t s = 0; s < sets.size(); ++s) { const double r = std::sqrt (S[s] / W[s]); tot += r / sets.size(); printf ("%.5f ", r); }
        printf ("%.5f\n", tot); fflush (stdout);
    }
}
