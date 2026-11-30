// Leveller simulator (SMPL VOX structure, fittable timing + gate), persistent, multi-threaded.
#include "/home/user/SMPL-LVL/plugin/Source/SmplLvlDSP.h"
#include <cstdio>
#include <thread>
#include <atomic>
#include <iostream>
#include <sstream>
static std::vector<float> rd (const std::string& f) { FILE* h = fopen (f.c_str(), "rb"); std::vector<float> v; if (!h) return v; float b[65536]; size_t r; while ((r = fread (b, 4, 65536, h)) > 0) v.insert (v.end(), b, b + r); fclose (h); return v; }
struct P { double cal, ta, tr, gdn, gup, slope, maxb, gT, gDepth, gHyst, gHold, gClose, gOpen, gExp, tg; };
static std::vector<float> x, w, L; static std::vector<std::vector<float>> G; static std::vector<double> A;
// K-weighted mono power (fixed), computed once; the detector smoothing is a parameter
static std::vector<float> kp;
static void take (int t, const P& p, double& se, double& sw)
{
    const double sr = 48000, amt = A[(size_t) t];
    const double aa = std::exp (-1 / (p.ta * sr)), ar = std::exp (-1 / (p.tr * sr));
    const double kd = 1 - std::exp (-1 / (p.gdn * sr));
    double st = 0, sg = 0, g = 0, gg = 0, pk = 0; static const double PO = getenv ("PO") ? atof (getenv ("PO")) : 999; const double apk = std::exp (-1 / (0.02 * sr)); const double ag = std::exp (-1 / (p.tg * sr)); bool closed = false; int hold = 0;
    const size_t n = x.size(); std::vector<float> gl (n);
    for (size_t i = 0; i < n; ++i)
    {
        const double k2 = kp[i];
        st = k2 > st ? aa * st + (1 - aa) * k2 : ar * st + (1 - ar) * k2;
        const double Ld = 10 * std::log10 (st + 1e-12) + p.cal;
        const double gt = std::min (p.maxb, p.slope * (-18.0 - Ld)) * amt;
        g = gt < g ? (getenv ("LIN") ? std::max (gt, g - p.gdn / sr) : g + (gt - g) * kd) : std::min (gt, g + p.gup / sr);
        // gate (part of the reference's leveller): own, faster detector
        sg = ag * sg + (1 - ag) * k2;
        const double Lg = 10 * std::log10 (sg + 1e-12) + p.cal;
        pk = std::max ((double) std::abs (x[i]), pk * apk);
        if (closed) { if (Lg >= p.gT || 20 * std::log10 (pk + 1e-9) >= PO) closed = false; }
        else if (Lg < p.gT - p.gHyst) { if (++hold > (int) (p.gHold * sr)) { closed = true; hold = 0; } }
        else hold = 0;
        const double tgt = closed ? p.gDepth : 0.0;
        gg = gg > tgt ? std::max (tgt, gg - p.gClose * std::pow (amt, p.gExp) / sr) : std::min (tgt, gg + p.gOpen / sr);
        gl[i] = (float) std::pow (10.0, (g + gg) / 20);
    }
    if (getenv ("DUMP") && atoi (getenv ("DUMP")) == t)
    {
        std::vector<float> env (n / 48, NAN);
        for (size_t j = 0; j + 2 < env.size(); ++j) { double ei = 0, eo = 0; for (int k = 0; k < 96; ++k) { const size_t i = j * 48 + k; const double xx = (double) x[i] * x[i]; ei += xx; eo += xx * gl[i] * gl[i]; } if (ei > 1e-9 * 96) env[j] = (float) (10 * std::log10 (eo / ei)); }
        FILE* h = fopen ("fit/simenv.f32", "wb"); fwrite (env.data(), 4, env.size(), h); fclose (h);
    }
    const auto& m = G[(size_t) t];
    for (size_t j = 0; j < m.size() && j < w.size(); ++j)
    {
        if (w[j] <= 0 || ! std::isfinite (m[j])) continue;
        double ei = 0, eo = 0;
        for (int k = 0; k < 96; ++k) { const size_t i = j * 48 + k; if (i >= n) break; const double xx = (double) x[i] * x[i]; ei += xx; eo += xx * gl[i] * gl[i]; }
        if (ei < 1e-9 * 96) continue;
        const double d = 10 * std::log10 (eo / ei) - m[j];
        se += w[j] * d * d; sw += w[j];
    }
}
int main (int argc, char** argv)
{
    const std::string d = argv[1];
    x = rd (d + "/input.f32"); w = rd (d + "/w.f32");
    { FILE* h = fopen ((d + "/D.txt").c_str(), "r"); double v; while (fscanf (h, "%lf", &v) == 1) A.push_back (v); fclose (h); }
    for (size_t t = 0; t < A.size(); ++t) { char fn[32]; snprintf (fn, 32, "/g%02zu.f32", t + 1); G.push_back (rd (d + fn)); }
    smpl::Biquad b0, b1; b0.highShelf (48000, 1500, 4, .707); b1.highPass (48000, 38, .5);
    kp.resize (x.size()); for (size_t i = 0; i < x.size(); ++i) { const double k = b1.run (b0.run (x[i])); kp[i] = (float) (k * k); }
    std::string line;
    while (std::getline (std::cin, line))
    {
        std::istringstream is (line); P p; int every;
        is >> p.cal >> p.ta >> p.tr >> p.gdn >> p.gup >> p.slope >> p.maxb >> p.gT >> p.gDepth >> p.gHyst >> p.gHold >> p.gClose >> p.gOpen >> p.gExp >> p.tg >> every;
        std::vector<int> jobs; for (int t = 0; t < (int) A.size(); t += every) jobs.push_back (t);
        std::vector<double> se (jobs.size()), sw (jobs.size()); std::atomic<size_t> nx { 0 }; std::vector<std::thread> th;
        for (unsigned k = 0; k < std::max (1u, std::thread::hardware_concurrency()); ++k) th.emplace_back ([&] { size_t j; while ((j = nx++) < jobs.size()) take (jobs[j], p, se[j], sw[j]); });
        for (auto& t : th) t.join();
        double S = 0, W = 0; for (size_t j = 0; j < jobs.size(); ++j) { S += se[j]; W += sw[j]; }
        printf ("%.5f", std::sqrt (S / W)); for (size_t j = 0; j < jobs.size(); ++j) printf (" %.3f", std::sqrt (se[j] / sw[j])); printf ("\n"); fflush (stdout);
    }
}
