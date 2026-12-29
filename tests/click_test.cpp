// Every parameter, stepped through the plugin class itself while a soft 200 Hz sine plays: python tools/run_tests.py
// "lone" = a sample's second difference against the median of the 440 samples around it, counted above -64 dBFS. A clean
// change raises the neighbourhood with it; a single step does not. Limit: 6, or 1.3 x what the same settings do standing
// still (never above 16).
#include "Spellz.cpp"
#include <algorithm>
#include <cstdio>
#include <memory>
#include <vector>

using Buf = std::vector<float>;
static const int kSeg = 11000, kSteps = 16, kWarm = 66000;

struct Result { float lone = 0, d2 = 0; size_t at = 0; };

static int bendIndex(Spellz& g)
{
    for (int i = 0; i < g.numParams(); i++) if (g.param(i).id == "b_bend") return i;
    return -1;
}

// p < 0: nothing moves. value(k) = what the parameter is set to in segment k.
template <class F> static Result render(int p, F value)
{
    auto g = std::make_unique<Spellz>();
    g->prepare(44100, 512);
    if (p >= 0 && g->param(p).id.rfind("b_", 0) == 0 && p != bendIndex(*g)) g->set(bendIndex(*g), 1);
    Buf o;
    size_t t = 0;
    auto play = [&](int n) {
        for (int a = 0; a < n; a += 128)
        {
            const int m = std::min(128, n - a);
            float l[128], r[128];
            for (int i = 0; i < m; i++, t++) l[i] = r[i] = .1f * float(std::sin(6.283185307 * 200 * double(t) / 44100));
            float* io[2] = {l, r};
            mpc::ProcessContext c;
            c.inputs = io; c.outputs = io; c.numInputs = c.numOutputs = 2; c.numFrames = m; c.sampleRate = 44100;
            g->process(c);
            o.insert(o.end(), l, l + m);
        }
    };
    if (p >= 0) g->set(p, value(0));
    play(kWarm);
    const size_t start = o.size();
    for (int k = 0; k < kSteps; k++) { if (p >= 0) g->set(p, value(k)); play(kSeg); }
    Buf d(o.size(), 0), w(440);
    for (size_t i = 2; i < d.size(); i++) d[i] = std::fabs(o[i] - 2 * o[i - 1] + o[i - 2]);
    Result res;
    for (size_t i = start; i + 230 < d.size(); i++)
    {
        if (d[i] < .0006f || d[i] < d[i + 1]) continue;
        std::copy(d.begin() + long(i) - 220, d.begin() + long(i) + 220, w.begin());
        std::nth_element(w.begin(), w.begin() + 220, w.end());
        const float q = d[i] / std::max(w[220], .00003f);
        if (q > res.lone) { res.lone = q; res.d2 = d[i]; res.at = i - start; }
    }
    return res;
}

int main(int argc, char** argv)
{
    auto probe = std::make_unique<Spellz>();
    int fails = 0;
    const char* only = argc > 1 ? argv[1] : nullptr;
    std::printf("every parameter stepped end to end (bend knobs with Bend on)\n");
    for (int p = 0; p < probe->numParams(); p++)
    {
        const mpc::Param par = probe->param(p);
        if (only && par.name != only) continue;
        const bool listed = !par.choices.empty() || par.kind == mpc::Param::Kind::Bool;
        const float lo = par.min, hi = par.choices.empty() ? par.max : float(par.choices.size() - 1);
        const int count = listed ? int(hi - lo + 1.5f) : 2;
        auto value = [&](int k) { return lo + (hi - lo) * float(k % count) / float(count - 1); };
        const Result moved = render(p, value);
        float standing = 0;
        for (int v = 0; v < count; v++) { const float x = value(v); standing = std::max(standing, render(p, [&](int) { return x; }).lone); }
        const float limit = std::min(16.f, std::max(6.f, 1.3f * standing));
        const bool ok = moved.lone < limit;
        fails += !ok;
        std::printf("  %-4s %-11s lone %6.1f (d2 %.4f at +%-5d) standing %5.1f limit %4.1f\n", ok ? "ok" : "FAIL", par.name.c_str(), moved.lone, moved.d2,
                    int(moved.at % kSeg), standing, limit);
    }
    std::printf(fails ? "%d FAILED\n" : "all passed\n", fails);
    return fails ? 1 : 0;
}
