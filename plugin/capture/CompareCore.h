#pragma once
// Compare two captures made from the same test signal: a reference (e.g. the plug-in being modelled) and a candidate.
// Works for any capture type; reports gain-envelope error overall and per test kind, plus the type-specific numbers
// (static curve, release times, harmonics, response) and null / loudness on real material.
#include "CaptureCore.h"

namespace cap
{
struct Capture
{
    File dir;
    var manifest, job;
    std::vector<var> takes, segs;   // segs: every row of segments.jsonl
    String error;

    static std::vector<var> readJsonl (const File& f)
    {
        std::vector<var> v;
        StringArray lines; lines.addLines (f.loadFileAsString());
        for (auto& l : lines) if (l.trim().isNotEmpty()) v.push_back (JSON::parse (l));
        return v;
    }
    bool load (const File& d)
    {
        dir = d;
        manifest = JSON::parse (d.getChildFile ("manifest.json"));
        job = JSON::parse (d.getChildFile ("job.json"));
        if (! manifest.isObject()) { error = "no manifest.json in " + d.getFullPathName() + " (pick the capture's own folder)"; return false; }
        takes = readJsonl (d.getChildFile ("takes.jsonl"));
        segs = readJsonl (d.getChildFile ("segments.jsonl"));
        if (takes.empty()) { error = "no takes in " + d.getFullPathName(); return false; }
        return true;
    }
    String pluginName() const { return manifest["plugin"]["name"].toString(); }
    String type() const { return manifest["capture_type"].toString(); }
    var take (const String& name) const { for (auto& t : takes) if (t["take"].toString() == name) return t; return {}; }
    std::vector<var> segsOf (const String& takeName) const { std::vector<var> v; for (auto& s : segs) if (s["take"].toString() == takeName) v.push_back (s); return v; }
    // the roles that were stepped (more than one value), in job order
    std::vector<var> steppedRoles() const
    {
        std::vector<var> v;
        if (auto* rs = job["roles"].getArray()) for (auto& r : *rs) if (r["values"].size() > 1) v.push_back (r);
        return v;
    }
};

static std::vector<float> readNpy (const File& f)
{
    MemoryBlock mb; f.loadFileAsData (mb);
    if (mb.getSize() < 12) return {};
    const auto* b = static_cast<const uint8*> (mb.getData());
    const int hl = b[8] | (b[9] << 8);
    const size_t off = 10 + (size_t) hl, n = (mb.getSize() - off) / 4;
    std::vector<float> v (n);
    std::memcpy (v.data(), b + off, n * 4);
    return v;
}

static std::vector<float> readFlacCh0 (const File& f, double gainDb = 0)
{
    AudioFormatManager afm; afm.registerBasicFormats();
    std::unique_ptr<AudioFormatReader> r (afm.createReaderFor (f));
    if (r == nullptr) return {};
    AudioBuffer<float> b (1, (int) r->lengthInSamples);
    r->read (&b, 0, (int) r->lengthInSamples, 0, true, false);
    std::vector<float> v (b.getReadPointer (0), b.getReadPointer (0) + b.getNumSamples());
    const float g = (float) std::pow (10.0, -gainDb / 20);   // undo the clip-safe FLAC scaling
    if (g != 1.0f) for (auto& x : v) x *= g;
    return v;
}

struct Pct   // running collection of absolute errors
{
    std::vector<double> v;
    void add (double x) { if (std::isfinite (x)) v.push_back (std::abs (x)); }
    double rms() const { double s = 0; for (auto x : v) s += x * x; return v.empty() ? NAN : std::sqrt (s / (double) v.size()); }
    double pct (double p) { if (v.empty()) return NAN; std::sort (v.begin(), v.end()); return v[(size_t) std::min ((double) v.size() - 1, p / 100 * (double) v.size())]; }
    double mean() const { double s = 0; for (auto x : v) s += x; return v.empty() ? NAN : s / (double) v.size(); }
    double max() const { double m = 0; for (auto x : v) m = std::max (m, x); return v.empty() ? NAN : m; }
    double over (double t) const { if (v.empty()) return NAN; size_t c = 0; for (auto x : v) if (x > t) ++c; return 100.0 * (double) c / (double) v.size(); }
    size_t n() const { return v.size(); }
};

// same test signal? (decoded samples, not file bytes)
static bool sameStimulus (const Capture& a, const Capture& b, String& why)
{
    const auto x = readFlacCh0 (a.dir.getChildFile ("input.flac")), y = readFlacCh0 (b.dir.getChildFile ("input.flac"));
    if (x.empty() || y.empty()) { why = "missing input.flac"; return false; }
    if (x.size() != y.size()) { why = "the test signals have different lengths (" + String ((int) x.size()) + " vs " + String ((int) y.size()) + " samples): capture both with the same type, sample rate and stems"; return false; }
    double d = 0; for (size_t i = 0; i < x.size(); ++i) d = std::max (d, (double) std::abs (x[i] - y[i]));
    if (d > 1e-4) { why = "the test signals differ (same length, different content): capture both with the same type and stems"; return false; }
    return true;
}

struct ComparePair { String a, b; };   // take names

// writes compare.json + compare.html into outDir; returns a short summary
static String compareCaptures (const Capture& A, const Capture& B, const std::vector<ComparePair>& pairs, const File& outDir, String& err)
{
    String why;
    if (! sameStimulus (A, B, why)) { err = why; return {}; }
    outDir.createDirectory();
    const auto ms = [] (double x) { return std::isfinite (x) ? String (x, 2) : String ("-"); };

    Pct envAll, staticErr, relErr, attErr, thdErr, h2Err, h3Err, respErr, toneErr, loudErr;
    std::map<String, Pct> envKind;
    std::vector<double> nulls;
    Array<var> perTake;
    struct Moment { double score; String a, b, kind, seg, setting; int64 frame; };
    std::vector<Moment> moments;

    for (auto& pr : pairs)
    {
        const var ta = A.take (pr.a), tb = B.take (pr.b);
        if (! ta.isObject() || ! tb.isObject()) continue;
        const auto ga = readNpy (A.dir.getChildFile (ta["gain_env"].toString())), gb = readNpy (B.dir.getChildFile (tb["gain_env"].toString()));
        const auto sa = A.segsOf (pr.a), sb = B.segsOf (pr.b);
        Pct envTake;
        for (size_t k = 0; k < sa.size() && k < sb.size(); ++k)
        {
            const auto& x = sa[k]; const auto& y = sb[k];
            const String kind = x["kind"].toString();
            if (kind == "silence" || kind == "tail") continue;
            // gain envelope over the segment (1 ms frames)
            const double fr = (double) A.manifest["host"]["sample_rate"] / 1000.0;
            const int64 a0 = (int64) ((double) (int64) x["start"] / fr), a1 = (int64) ((double) ((int64) x["start"] + (int64) x["length"]) / fr);
            for (int64 i = a0; i < a1 && i < (int64) ga.size() && i < (int64) gb.size(); ++i)
                if (std::isfinite (ga[(size_t) i]) && std::isfinite (gb[(size_t) i]))
                {
                    const double d = gb[(size_t) i] - ga[(size_t) i];
                    envAll.add (d); envKind[kind].add (d); envTake.add (d);
                }
            // worst moments: 200 ms windows, every 50 ms
            for (int64 w0 = a0; w0 + 200 <= a1 && w0 + 200 <= (int64) std::min (ga.size(), gb.size()); w0 += 50)
            {
                double e = 0; int c = 0;
                for (int64 i = w0; i < w0 + 200; ++i) if (std::isfinite (ga[(size_t) i]) && std::isfinite (gb[(size_t) i])) { const double d = gb[(size_t) i] - ga[(size_t) i]; e += d * d; ++c; }
                if (c > 100) moments.push_back ({ std::sqrt (e / c), pr.a, pr.b, kind, x["segment"].toString(), {}, w0 });
            }
            const auto& mx = x["m"]; const auto& my = y["m"];
            if (kind.startsWith ("static_step") && ! mx["out_level_db"].isVoid() && ! my["out_level_db"].isVoid()) staticErr.add ((double) my["out_level_db"] - (double) mx["out_level_db"]);
            if (kind == "step_response")
            {
                if (! mx["release_ms"].isVoid() && ! my["release_ms"].isVoid() && (double) mx["release_ms"] > 0) relErr.add (100.0 * ((double) my["release_ms"] - (double) mx["release_ms"]) / (double) mx["release_ms"]);
                if (! mx["attack_ms"].isVoid() && ! my["attack_ms"].isVoid()) attErr.add ((double) my["attack_ms"] - (double) mx["attack_ms"]);
            }
            if ((kind == "tone" || kind.startsWith ("static_step")) && ! mx["thd_pct"].isVoid() && ! my["thd_pct"].isVoid() && (double) mx["level_db"] >= -40)
            {
                // distortion in dB re the fundamental, floored at -80 dB (0.01 %) so two clean signals count as equal
                const auto dbOf = [] (double pct) { return 20 * std::log10 (std::max (0.01, pct) / 100.0); };
                thdErr.add (dbOf ((double) my["thd_pct"]) - dbOf ((double) mx["thd_pct"]));
                if (mx["h2_h10_db"].isArray() && my["h2_h10_db"].isArray())
                {
                    if (! mx["h2_h10_db"][0].isVoid() && ! my["h2_h10_db"][0].isVoid() && true) h2Err.add (std::max (-80.0, (double) my["h2_h10_db"][0]) - std::max (-80.0, (double) mx["h2_h10_db"][0]));
                    if (! mx["h2_h10_db"][1].isVoid() && ! my["h2_h10_db"][1].isVoid() && true) h3Err.add (std::max (-80.0, (double) my["h2_h10_db"][1]) - std::max (-80.0, (double) mx["h2_h10_db"][1]));
                }
            }
            for (auto key : { "response_db", "tone_db" })
                if (mx[key].isArray() && my[key].isArray())
                    for (int i = 0; i < mx[key].size() && i < my[key].size(); ++i)
                        if (! mx[key][i].isVoid() && ! my[key][i].isVoid()) (String (key) == "response_db" ? respErr : toneErr).add ((double) my[key][i] - (double) mx[key][i]);
        }
        // null + loudness on real material (stems), from the audio
        double nullDb = NAN, loudDb = NAN;
        {
            std::vector<var> stems; for (auto& s : sa) if (s["kind"].toString() == "stem") stems.push_back (s);
            if (! stems.empty())
            {
                const auto oa = readTakeOutput (A.dir, ta), ob = readTakeOutput (B.dir, tb);   // full or compact audio
                const std::vector<float> ya = oa.empty() ? std::vector<float>() : oa[0], yb = ob.empty() ? std::vector<float>() : ob[0];
                double ea = 0, eb = 0, ed = 0;
                for (auto& s : stems)
                    for (int64 i = (int64) s["start"]; i < (int64) s["start"] + (int64) s["length"] && i < (int64) std::min (ya.size(), yb.size()); ++i)
                    { const double p = ya[(size_t) i], q = yb[(size_t) i]; ea += p * p; eb += q * q; ed += (p - q) * (p - q); }
                if (ea > 0) { nullDb = 10 * std::log10 (ed / ea + 1e-30); loudDb = 10 * std::log10 (eb / ea + 1e-30); nulls.push_back (nullDb); loudErr.add (loudDb); }
            }
        }
        auto* o = new DynamicObject();
        o->setProperty ("reference", pr.a); o->setProperty ("candidate", pr.b);
        o->setProperty ("reference_params", ta["params"]); o->setProperty ("candidate_params", tb["params"]);
        o->setProperty ("gain_rms_db", num (envTake.rms(), 3)); o->setProperty ("gain_p99_db", num (envTake.pct (99), 3));
        if (std::isfinite (nullDb)) { o->setProperty ("material_null_db", num (nullDb, 2)); o->setProperty ("material_loudness_diff_db", num (loudDb, 2)); }
        perTake.add (var (o));
    }
    if (envAll.n() == 0) { err = "nothing to compare: check the take pairing"; return {}; }
    std::sort (moments.begin(), moments.end(), [] (auto& p, auto& q) { return p.score > q.score; });
    std::vector<Moment> top;
    for (auto& mo : moments)
    {
        if (top.size() >= 10) break;
        if (std::any_of (top.begin(), top.end(), [&] (auto& t) { return t.seg == mo.seg && std::abs (t.frame - mo.frame) < 1500; })) continue;   // one entry per moment (its worst setting)
        top.push_back (mo);
    }
    Array<var> worst;
    String worstSvg;
    const double frSr = (double) A.manifest["host"]["sample_rate"] / 1000.0;
    for (auto& mo : top)
    {
        const var ta = A.take (mo.a), tb = B.take (mo.b);
        const auto ga = readNpy (A.dir.getChildFile (ta["gain_env"].toString())), gb = readNpy (B.dir.getChildFile (tb["gain_env"].toString()));
        String setting; if (auto* d = ta["params"].getDynamicObject()) for (auto& kv : d->getProperties()) setting << kv.name.toString() << " " << kv.value["text"].toString() << " ";
        const int64 f0 = std::max<int64> (0, mo.frame - 400), f1 = std::min<int64> ((int64) std::min (ga.size(), gb.size()), mo.frame + 800);
        Array<var> tr, tc;
        double lo = 1e9, hi = -1e9;
        for (int64 i = f0; i < f1; i += 5)
        {
            tr.add (std::isfinite (ga[(size_t) i]) ? num (ga[(size_t) i], 2) : var()); tc.add (std::isfinite (gb[(size_t) i]) ? num (gb[(size_t) i], 2) : var());
            for (double v : { (double) ga[(size_t) i], (double) gb[(size_t) i] }) if (std::isfinite (v)) { lo = std::min (lo, v); hi = std::max (hi, v); }
        }
        auto* o = new DynamicObject();
        o->setProperty ("take", mo.a); o->setProperty ("setting", setting.trim()); o->setProperty ("test", mo.kind); o->setProperty ("segment", mo.seg);
        o->setProperty ("time_s", num ((double) mo.frame / 1000.0, 3)); o->setProperty ("rms_diff_db", num (mo.score, 2));
        o->setProperty ("trace_start_s", num ((double) f0 / 1000.0, 3)); o->setProperty ("trace_step_ms", 5);
        o->setProperty ("reference_gain_db", tr); o->setProperty ("candidate_gain_db", tc);
        worst.add (var (o));
        // small plot: reference (light) vs candidate (accent), the 200 ms window shaded
        if (hi < lo) { lo = -1; hi = 1; }
        if (hi - lo < 6) { const double c = (hi + lo) / 2; lo = c - 3; hi = c + 3; }
        const int W = 520, H = 150, n = tr.size();
        auto X = [&] (int i) { return 40 + (W - 50) * (double) i / std::max (1, n - 1); };
        auto Y = [&] (double v) { return 12 + (H - 30) * (1 - (v - lo) / (hi - lo)); };
        String svg; svg << "<svg viewBox='0 0 " << W << " " << H << "' class='plot'>";
        const double wx0 = X ((int) ((mo.frame - f0) / 5)), wx1 = X ((int) ((mo.frame + 200 - f0) / 5));
        svg << "<rect x='" << wx0 << "' y='12' width='" << (wx1 - wx0) << "' height='" << (H - 30) << "' fill='#ff4f6d22'/>";
        for (double v : { lo, (lo + hi) / 2, hi }) svg << "<text x='34' y='" << Y (v) + 4 << "' class='a' text-anchor='end'>" << String (v, 1) << "</text>";
        auto line = [&] (const Array<var>& t, const char* col)
        {
            String pts; for (int i = 0; i < n; ++i) if (! t[i].isVoid()) pts << String (X (i), 1) << "," << String (Y ((double) t[i]), 1) << " ";
            svg << "<polyline fill='none' stroke='" << col << "' stroke-width='1.6' points='" << pts << "'/>";
        };
        line (tr, "#c9cbd3"); line (tc, "#ff4f6d");
        svg << "<text x='40' y='" << H - 4 << "' class='a'>" << String ((double) f0 / 1000.0, 2) << " s</text><text x='" << W - 10 << "' y='" << H - 4 << "' class='a' text-anchor='end'>" << String ((double) f1 / 1000.0, 2) << " s</text></svg>";
        worstSvg << "<div class='wm'><div class='k'>" << mo.kind << " &middot; " << setting.trim() << " &middot; at " << String ((double) mo.frame / 1000.0, 2) << " s &middot; "
                 << String (mo.score, 2) << " dB rms</div>" << svg << "</div>";
    }
    ignoreUnused (frSr);

    // ---- summary
    auto* r = new DynamicObject();
    r->setProperty ("reference", A.dir.getFullPathName()); r->setProperty ("candidate", B.dir.getFullPathName());
    r->setProperty ("reference_plugin", A.pluginName()); r->setProperty ("candidate_plugin", B.pluginName());
    r->setProperty ("capture_type", A.type()); r->setProperty ("pairs", (int) pairs.size());
    auto stat = [&] (Pct& p, int places = 2)
    {
        auto* o = new DynamicObject();
        o->setProperty ("rms", num (p.rms(), places)); o->setProperty ("mean_abs", num (p.mean(), places));
        o->setProperty ("p95", num (p.pct (95), places)); o->setProperty ("p99", num (p.pct (99), places)); o->setProperty ("max", num (p.max(), places));
        o->setProperty ("over_1", num (p.over (1.0), 1)); o->setProperty ("n", (int) p.n());
        return var (o);
    };
    r->setProperty ("gain_db", stat (envAll));
    auto* kinds = new DynamicObject(); for (auto& [k, p] : envKind) kinds->setProperty (k, stat (p)); r->setProperty ("gain_db_by_test", var (kinds));
    if (staticErr.n()) r->setProperty ("static_curve_db", stat (staticErr));
    if (relErr.n()) r->setProperty ("release_error_pct", stat (relErr, 1));
    if (attErr.n()) r->setProperty ("attack_error_ms", stat (attErr, 1));
    if (thdErr.n()) r->setProperty ("thd_error_db", stat (thdErr));
    if (h2Err.n()) r->setProperty ("h2_error_db", stat (h2Err));
    if (h3Err.n()) r->setProperty ("h3_error_db", stat (h3Err));
    if (respErr.n()) r->setProperty ("response_error_db", stat (respErr));
    if (toneErr.n()) r->setProperty ("noise_tone_error_db", stat (toneErr));
    if (! nulls.empty())
    {
        std::sort (nulls.begin(), nulls.end());
        r->setProperty ("material_null_db", var (Array<var> { num (nulls[nulls.size() / 2], 1), num (nulls.back(), 1), num (nulls.front(), 1) }));   // median, worst, best
        r->setProperty ("material_loudness_db", stat (loudErr));
    }
    r->setProperty ("takes", perTake);
    r->setProperty ("worst_moments", worst);
    if (A.job["context"].toString().isNotEmpty()) r->setProperty ("reference_context", A.job["context"]);
    if (B.job["context"].toString().isNotEmpty()) r->setProperty ("candidate_context", B.job["context"]);
    outDir.getChildFile ("compare.json").replaceWithText (JSON::toString (var (r)));

    String s;
    s << B.pluginName() << " vs " << A.pluginName() << ", " << (int) pairs.size() << " settings\n";
    s << "Gain difference: average +/-" << ms (envAll.rms()) << " dB, 95% within +/-" << ms (envAll.pct (95)) << ", 99% within +/-" << ms (envAll.pct (99))
      << ", " << String (envAll.over (1.0), 1) << "% of the time over 1 dB\n";
    for (auto& [k, p] : envKind) s << "   " << k.paddedRight (' ', 18) << " average +/-" << ms (p.rms()) << "   99% +/-" << ms (p.pct (99)) << "   over 1 dB " << String (p.over (1.0), 1) << "%\n";
    if (staticErr.n()) s << "Static curve: mean " << ms (staticErr.mean()) << " dB, worst " << ms (staticErr.max()) << " dB\n";
    if (relErr.n()) s << "Release time: median error " << roundToInt (relErr.pct (50)) << "%, 90% within " << roundToInt (relErr.pct (90)) << "%\n";
    if (thdErr.n()) s << "Distortion (THD, dB re fundamental): median difference " << ms (thdErr.pct (50)) << " dB, worst " << ms (thdErr.max()) << " dB";
    if (h2Err.n()) s << "  | H2 " << ms (h2Err.pct (50)) << " dB";
    if (h3Err.n()) s << "  | H3 " << ms (h3Err.pct (50)) << " dB";
    if (thdErr.n()) s << "\n";
    if (respErr.n()) s << "Frequency response: average +/-" << ms (respErr.rms()) << " dB, worst " << ms (respErr.max()) << " dB\n";
    if (! nulls.empty()) s << "Real material: null median " << String (nulls[nulls.size() / 2], 1) << " dB (worst " << String (nulls.back(), 1) << "), loudness within " << ms (loudErr.max()) << " dB\n";

    // ---- report page
    String h;
    h << "<!doctype html><meta charset='utf-8'><meta name='viewport' content='width=device-width,initial-scale=1'><title>Capture comparison</title><style>"
         ":root{--bg:#16171b;--ink:#e8e8ec;--dim:#8b8d96;--edge:#2b2d34;--acc:#ff4f6d}body{background:var(--bg);color:var(--ink);font:14px system-ui;margin:24px auto;max-width:1100px;padding:0 16px}"
         "pre{background:#0e0f12;border:1px solid var(--edge);border-radius:8px;padding:14px;white-space:pre-wrap}.plot{width:100%;max-width:520px;background:#0e0f12;border:1px solid var(--edge);border-radius:8px}.plot .a{fill:var(--dim);font-size:10px}.wm{display:inline-block;margin:6px 10px 10px 0;vertical-align:top}.k{color:var(--dim);font-size:12px;margin-bottom:4px}table{border-collapse:collapse;font-size:12px}td,th{border-bottom:1px solid var(--edge);padding:4px 8px;text-align:left}th{color:var(--dim);font-weight:500}</style>";
    h << "<h1 style='font-size:20px'>" << B.pluginName() << " vs " << A.pluginName() << "</h1><pre>" << s << "</pre><h2 style='font-size:15px'>Worst moments</h2><p class='k'>The 10 stretches where the two differ most: gain over time, reference grey, candidate red, the scored 200 ms shaded.</p>" << worstSvg << "<h2 style='font-size:15px'>Per setting</h2><table><tr><th>reference</th><th>candidate</th><th>gain avg dB</th><th>gain 99% dB</th><th>null dB</th></tr>";
    for (auto& t : perTake)
    {
        auto txt = [] (const var& p) { String o; if (auto* d = p.getDynamicObject()) for (auto& kv : d->getProperties()) o << kv.name.toString() << " " << kv.value["text"].toString() << "  "; return o.trim(); };
        h << "<tr><td>" << t["reference"].toString() << " &middot; " << txt (t["reference_params"]) << "</td><td>" << t["candidate"].toString() << " &middot; " << txt (t["candidate_params"])
          << "</td><td>" << t["gain_rms_db"].toString() << "</td><td>" << t["gain_p99_db"].toString() << "</td><td>" << t["material_null_db"].toString() << "</td></tr>";
    }
    h << "</table>";
    outDir.getChildFile ("compare.html").replaceWithText (h);
    return s;
}

// ---- rendering a candidate with the reference's test signal and mapped parameters
enum class MapMode { sameValue = 0, samePosition = 1, range = 2 };
struct RoleMap { String key; int param = -1; String paramName; MapMode mode = MapMode::sameValue; bool flip = false; String from, to; };

static double firstNumber (const String& t)
{
    auto s = t.trim();
    const int i = s.indexOfAnyOf ("-+0123456789.");
    return i < 0 ? NAN : s.substring (i).getDoubleValue();
}

// candidate values for one stepped reference role, in the same order (so take k pairs with take k)
static std::vector<float> mapValues (const var& refRole, const Capture& A, const RoleMap& m, AudioProcessorParameter* p)
{
    std::vector<float> out;
    const auto* vals = refRole["values"].getArray();
    if (vals == nullptr) return out;
    const int n = vals->size();
    // display text of each reference value: from the takes that used it
    std::vector<String> refText ((size_t) n);
    for (auto& t : A.takes)
    {
        const var pv = t["params"][Identifier (refRole["role"].toString())];
        for (int i = 0; i < n; ++i) if (std::abs ((double) pv["norm"] - (double) (*vals)[i]) < 1e-5) refText[(size_t) i] = pv["text"].toString();
    }
    for (int i = 0; i < n; ++i)
    {
        float v = 0;
        if (m.mode == MapMode::samePosition) v = (float) (double) (*vals)[i];
        else if (m.mode == MapMode::range)
        {
            const float a = p->getValueForText (m.from), b = p->getValueForText (m.to);
            v = n > 1 ? a + (b - a) * (float) i / (float) (n - 1) : a;
        }
        else
        {
            double x = firstNumber (refText[(size_t) i]);
            if (! std::isfinite (x)) x = 0;
            if (m.flip) x = -x;
            v = p->getValueForText (String (x, 3));
        }
        out.push_back (jlimit (0.0f, 1.0f, v));
    }
    return out;
}

// ======================================================================= consensus target
// Several "smart" plug-ins captured with the Target type: where each one lands (its average output shape after
// settling), how strongly it imposes that shape (brown / pink / white converging), and the median across plug-ins.
struct Landing { String plugin, take, setting; std::vector<double> curve, spread; double strength = 0; };

static bool landingOf (const Capture& c, Landing& best)
{
    const auto& F = thirdOctaves();
    bool any = false;
    for (auto& t : c.takes)
    {
        const String tn = t["take"].toString();
        if (tn.startsWith ("sweep")) continue;
        std::vector<std::vector<double>> curves;   // the three colours at -18, plus any vocals
        for (auto& sg : c.segsOf (tn))
        {
            const auto kind = sg["kind"].toString(), variant = sg["variant"].toString();
            if (! ((kind == "target_noise" && (variant == "brown" || variant == "pink" || variant == "white")) || kind == "stem")) continue;
            const auto& o = sg["m"]["out_spectrum_db"];
            if (! o.isArray()) continue;
            std::vector<double> v; for (int i = 0; i < o.size(); ++i) v.push_back (o[i].isVoid() ? NAN : (double) o[i]);
            curves.push_back (v);
        }
        if (curves.size() < 2) continue;
        Landing L; L.plugin = c.pluginName(); L.take = tn;
        if (auto* d = t["params"].getDynamicObject()) for (auto& kv : d->getProperties()) L.setting << kv.name.toString() << " " << kv.value["text"].toString() << " ";
        double sp = 0; int cnt = 0;
        for (size_t b = 0; b < F.size(); ++b)
        {
            double m = 0, m2 = 0; int k = 0;
            for (auto& cv : curves) if (b < cv.size() && std::isfinite (cv[b])) { m += cv[b]; m2 += cv[b] * cv[b]; ++k; }
            m = k ? m / k : NAN;
            const double sd = k > 1 ? std::sqrt (std::max (0.0, m2 / k - m * m)) : NAN;
            L.curve.push_back (m); L.spread.push_back (sd);
            if (F[b] >= 100 && F[b] <= 10000 && std::isfinite (sd)) { sp += sd; ++cnt; }
        }
        // strength: how much closer the outputs are than the inputs were (brown vs white differ by ~ +-10 dB going in)
        L.strength = cnt ? sp / cnt : 99;
        if (! any || L.strength < best.strength) { best = L; any = true; }
    }
    return any;
}

static String consensusTarget (const std::vector<Capture>& refs, const Capture* candidate, const File& outDir, String& err)
{
    const auto& F = thirdOctaves();
    std::vector<Landing> L;
    for (auto& c : refs) { Landing l; if (landingOf (c, l)) L.push_back (l); }
    if (L.empty()) { err = "none of the captures has Target-type measurements (capture them with type Target)"; return {}; }
    Landing cand; const bool hasCand = candidate != nullptr && landingOf (*candidate, cand);
    std::vector<double> med, lo, hi;
    for (size_t b = 0; b < F.size(); ++b)
    {
        std::vector<double> v; for (auto& l : L) if (b < l.curve.size() && std::isfinite (l.curve[b])) v.push_back (l.curve[b]);
        std::sort (v.begin(), v.end());
        if (v.empty()) { med.push_back (NAN); lo.push_back (NAN); hi.push_back (NAN); continue; }
        auto q = [&] (double p) { const double x = p * (double) (v.size() - 1); const size_t i = (size_t) x; return i + 1 < v.size() ? v[i] + (v[i + 1] - v[i]) * (x - (double) i) : v.back(); };
        med.push_back (q (0.5)); lo.push_back (q (0.25)); hi.push_back (q (0.75));
    }
    outDir.createDirectory();
    auto arr = [] (const std::vector<double>& v) { Array<var> a; for (auto x : v) a.add (std::isfinite (x) ? num (x, 2) : var()); return a; };
    auto* r = new DynamicObject();
    Array<var> hz; for (auto f : F) hz.add (num (f, 1));
    r->setProperty ("third_octave_hz", hz);
    r->setProperty ("consensus_db", arr (med)); r->setProperty ("q25_db", arr (lo)); r->setProperty ("q75_db", arr (hi));
    Array<var> pl;
    for (auto& l : L)
    {
        auto* o = new DynamicObject();
        o->setProperty ("plugin", l.plugin); o->setProperty ("take", l.take); o->setProperty ("setting", l.setting.trim());
        o->setProperty ("landing_db", arr (l.curve)); o->setProperty ("colour_spread_db", num (l.strength, 2));
        pl.add (var (o));
    }
    r->setProperty ("plugins", pl);
    String s;
    s << "Consensus target from " << (int) L.size() << " plug-in(s). Spread between brown / pink / white after each plug-in (lower = imposes its target more strongly):\n";
    for (auto& l : L) s << "   " << l.plugin.paddedRight (' ', 28) << " " << String (l.strength, 2) << " dB   (" << l.setting.trim() << ")\n";
    double dev = 0, worst = 0; int nd = 0; String worstAt;
    if (hasCand)
    {
        Array<var> diff;
        for (size_t b = 0; b < F.size(); ++b)
        {
            const double d = b < cand.curve.size() ? cand.curve[b] - med[b] : NAN;
            diff.add (std::isfinite (d) ? num (d, 2) : var());
            if (std::isfinite (d) && F[b] >= 63 && F[b] <= 12500) { dev += d * d; ++nd; if (std::abs (d) > std::abs (worst)) { worst = d; worstAt = String (roundToInt (F[b])) + " Hz"; } }
        }
        r->setProperty ("candidate", cand.plugin); r->setProperty ("candidate_landing_db", arr (cand.curve)); r->setProperty ("candidate_minus_consensus_db", diff);
        s << cand.plugin << " lands within +/-" << String (std::sqrt (dev / std::max (1, nd)), 2) << " dB of the consensus (63 Hz - 12.5 kHz), furthest " << String (worst, 1) << " dB at " << worstAt << "\n";
        s << "   per band (candidate - consensus):";
        for (size_t b = 0; b < F.size(); b += 3) if (b < cand.curve.size() && std::isfinite (cand.curve[b]) && std::isfinite (med[b])) s << "  " << (F[b] >= 1000 ? String (F[b] / 1000, 1) + "k" : String (roundToInt (F[b]))) << " " << String (cand.curve[b] - med[b], 1);
        s << "\n";
    }
    outDir.getChildFile ("consensus_target.json").replaceWithText (JSON::toString (var (r)));
    // plot
    const int W = 760, H = 360, L0 = 50, R0 = 12, T0 = 16, B0 = 34;
    double y0 = -15, y1 = 10;
    auto X = [&] (double f) { return L0 + (W - L0 - R0) * std::log (f / 20.0) / std::log (1000.0); };
    auto Y = [&] (double v) { return T0 + (H - T0 - B0) * (1 - (jlimit (y0, y1, v) - y0) / (y1 - y0)); };
    String svg; svg << "<svg viewBox='0 0 " << W << " " << H << "' class='plot'>";
    for (double v = y0; v <= y1; v += 5) svg << "<line x1='" << L0 << "' x2='" << W - R0 << "' y1='" << Y (v) << "' y2='" << Y (v) << "' stroke='#2a2c33'/><text x='" << L0 - 6 << "' y='" << Y (v) + 4 << "' class='a' text-anchor='end'>" << String ((int) v) << "</text>";
    for (double f : { 50.0, 100.0, 200.0, 500.0, 1000.0, 2000.0, 5000.0, 10000.0, 20000.0 }) svg << "<text x='" << X (f) << "' y='" << H - 12 << "' class='a' text-anchor='middle'>" << (f >= 1000 ? String (f / 1000, 0) + "k" : String ((int) f)) << "</text>";
    String band;
    for (size_t b = 0; b < F.size(); ++b) if (std::isfinite (hi[b])) band << String (X (F[b]), 1) << "," << String (Y (hi[b]), 1) << " ";
    for (size_t b = F.size(); b-- > 0;) if (std::isfinite (lo[b])) band << String (X (F[b]), 1) << "," << String (Y (lo[b]), 1) << " ";
    svg << "<polygon points='" << band << "' fill='#ffffff14'/>";
    auto poly = [&] (const std::vector<double>& v, const char* col, float w)
    { String p; for (size_t b = 0; b < F.size() && b < v.size(); ++b) if (std::isfinite (v[b])) p << String (X (F[b]), 1) << "," << String (Y (v[b]), 1) << " "; svg << "<polyline fill='none' stroke='" << col << "' stroke-width='" << w << "' points='" << p << "'/>"; };
    for (auto& l : L) poly (l.curve, "#8b8d9688", 1.0f);
    poly (med, "#e8e8ec", 2.4f);
    if (hasCand) poly (cand.curve, "#ff4f6d", 2.2f);
    svg << "</svg>";
    String h;
    h << "<!doctype html><meta charset='utf-8'><meta name='viewport' content='width=device-width,initial-scale=1'><title>Consensus target</title><style>body{background:#16171b;color:#e8e8ec;font:14px system-ui;margin:24px auto;max-width:900px;padding:0 16px}"
         "pre{background:#0e0f12;border:1px solid #2b2d34;border-radius:8px;padding:14px;white-space:pre-wrap}.plot{width:100%;background:#0e0f12;border:1px solid #2b2d34;border-radius:8px}.plot .a{fill:#8b8d96;font-size:10px}.k{color:#8b8d96}</style>"
         "<h1 style='font-size:20px'>Consensus target</h1><p class='k'>Average output shape (dB, normalised to the 100 Hz - 10 kHz mean). Grey: each plug-in; white: median, shaded: middle half; red: candidate.</p>"
      << svg << "<pre>" << s << "</pre>";
    outDir.getChildFile ("consensus_target.html").replaceWithText (h);
    return s;
}
} // namespace cap
