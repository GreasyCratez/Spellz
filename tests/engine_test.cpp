// Spellz engine tests: python tools/run_tests.py. Prints what it measures and fails on what must hold.
#include "../src/spz_engine.h"
#include <chrono>
#include <cstdio>
#include <functional>
#include <memory>
#include <vector>
using namespace spz;
using V = std::vector<float>;
static int fails = 0;
static void check(bool ok, const char* what) { std::printf("  %s  %s\n", ok ? "ok  " : "FAIL", what); if (!ok) ++fails; }
struct Out { V l, r; };
static std::unique_ptr<Engine> E{new Engine};
static const float sr = 44100;
static Out run(const Settings& s, const V& l, int block = 128, std::function<void(size_t, Settings&)> move = nullptr, bool fresh = true)
{
    if (fresh) E->prepare(sr);
    Out o; o.l.resize(l.size()); o.r.resize(l.size());
    Settings now = s;
    for (size_t at = 0; at < l.size(); at += size_t(block)) { const int n = int(std::min(l.size() - at, size_t(block))); if (move) move(at, now); E->process(now, &l[at], &l[at], &o.l[at], &o.r[at], n); }
    return o;
}
static float rms(const V& x, double a, double b) { size_t i0 = size_t(a * sr), i1 = std::min(x.size(), size_t(b * sr)); double s = 0; for (size_t i = i0; i < i1; i++) s += double(x[i]) * x[i]; return float(std::sqrt(s / double(std::max<size_t>(1, i1 - i0)))); }
static float db(float x) { return 20 * std::log10(std::max(x, 1e-12f)); }
static float amp(const V& x, double f, double a, double b) { size_t i0 = size_t(a * sr), i1 = size_t(b * sr); double c = 0, s = 0, w = 0; for (size_t i = i0; i < i1; i++) { const double p = 6.283185307179586 * f * double(i) / sr, h = .5 - .5 * std::cos(6.283185307 * double(i - i0) / double(i1 - i0)); c += x[i] * h * std::cos(p); s += x[i] * h * std::sin(p); w += h; } return float(2 * std::sqrt(c * c + s * s) / w); }
static V tone(double f, float a, double sec, double total) { V x(size_t(total * sr), 0.f); for (size_t i = 0; i < size_t(sec * sr) && i < x.size(); i++) { const double t = i / double(sr); x[i] = a * float(std::sin(6.283185307179586 * f * t) * std::min(1.0, std::min(t, sec - t) / .005)); } return x; }
static V noise(float a, double sec, double total, uint32_t seed = 3) { V x(size_t(total * sr), 0.f); Rng r; r.s = seed; for (size_t i = 0; i < size_t(sec * sr); i++) x[i] = a * r.bi(); return x; }
static V pluck(double f, double total) { V x(size_t(total * sr), 0.f); for (size_t i = 0; i < x.size(); i++) { const double t = i / double(sr); double y = 0; for (int h = 1; h < 14; h++) y += std::sin(6.283185307 * f * h * t) / h * std::exp(-t * (3 + 1.5 * h)); x[i] = float(.3 * y * std::min(1.0, t / .001)); } return x; }
// wet only, nothing moving
static Settings wetOnly() { Settings s; s.depth = 0; s.feedback = 0; s.spread = 0; s.mix = 1; s.panMix = true; s.color = .1f; return s; }

int main()
{
    std::printf("bypass and dry\n");
    { const V x = pluck(220, 1); Settings s; s.engage = false; Out o = run(s, x); float m = 0; for (size_t i = 0; i < x.size(); i++) m = std::max({m, std::fabs(o.l[i] - x[i]), std::fabs(o.r[i] - x[i])}); check(m == 0, "Engage off, Trails off: the input, bit for bit");
      s = Settings(); E->prepare(sr); o = run(s, x, 128, [](size_t at, Settings& z) { z.engage = at < 20000; }, false); float d = 0; for (size_t i = 24000; i < x.size(); i++) d = std::max(d, std::fabs(o.l[i] - x[i])); check(d == 0, "switching off ends bit-exact"); }

    std::printf("time accuracy (ms asked -> measured: cross-correlation of steady noise with its echo)\n");
    for (float t : {.005f, .02f, .1f, .25f, .5f, 1.f})
    { const V x = noise(.1f, 3, 3); Settings s = wetOnly(); s.time = t; Out o = run(s, x); auto corr = [&](int lag) { double c = 0; for (size_t i = size_t(1.5 * sr); i < size_t(2.4 * sr); i++) c += double(o.l[i]) * x[i - size_t(lag)]; return c; };
      const int want = int(t * sr); int best = std::max(1, want - 200); double bc = -1e30; for (int k = std::max(1, want - 200); k < want + 200; k++) { const double c = corr(k); if (c > bc) { bc = c; best = k; } }
      const double a = corr(best - 1), c = corr(best + 1), frac = .5 * (a - c) / (a - 2 * bc + c), got = (best + frac) / sr * 1000; std::printf("  %7.1f -> %8.2f ms\n", t * 1000, got); check(std::fabs(got - t * 1000) < std::max(.5, t * 1.0), "within 0.1 % (or 0.5 ms)"); }

    std::printf("bandwidth of the first repeat (dB re 500 Hz) and noise in silence, by time\n");
    for (float t : {.05f, .25f, .5f, 1.f, 2.f})
    { double ref = 0; std::printf("  %4.0f ms:", t * 1000); float f3 = 0;
      for (double f : {500.0, 1000.0, 1500.0, 2000.0, 3000.0, 4000.0, 6000.0, 8000.0, 10000.0, 12000.0, 14000.0, 16000.0})
      { Settings s = wetOnly(); s.time = t > 1 ? 1.f : t; s.half = t > 1; const V x = tone(f, .1f, 3.5, 3.6); Out o = run(s, x); const double a = db(amp(o.l, f, t + .3, t + 1.2)); if (f == 500) ref = a; if (a - ref > -3) f3 = float(f); std::printf(" %.0f:%+.0f", f / 1000.0, a - ref); }
      Settings s = wetOnly(); s.time = t > 1 ? 1.f : t; s.half = t > 1; V z(size_t(sr * 1.5), 0.f); Out o = run(s, z); std::printf("  | -3 dB above %.0f Hz, noise %.0f dB\n", f3, db(rms(o.l, .5, 1.4))); }

    std::printf("compander: repeat level against input level, 440 Hz\n");
    { float lo = 1e9f, hi = -1e9f; for (float a : {.3f, .1f, .03f, .01f, .003f}) { Settings s = wetOnly(); s.time = .2f; const V x = tone(440, a, 2, 2); Out o = run(s, x); const float g = db(amp(o.l, 440, .8, 1.8) / a); std::printf("  in %5.0f dB: gain %+.2f dB\n", db(a), g); lo = std::min(lo, g); hi = std::max(hi, g); } check(hi - lo < 1.f, "tracks within 1 dB over 40 dB"); }

    std::printf("repeat spectrum over 8 repeats: level of repeats 1,2,4,8 in dB (200 Hz / 1 k / 4 k bursts)\n");
    for (float filt : {-.5f, 0.f, .5f})
    { std::printf("  filter %+.1f:", filt); for (double f : {200.0, 1000.0, 4000.0}) { Settings s = wetOnly(); s.time = .25f; s.filter = filt; s.feedback = .72f; const V x = tone(f, .15f, .12, 2.6); Out o = run(s, x); std::printf("  [%4.0f", f); for (int k : {1, 2, 4, 8}) std::printf(" %5.1f", db(rms(o.l, k * .25, k * .25 + .12))); std::printf("]"); } std::printf("\n"); }

    std::printf("level and THD by Color (dry and wet apart, 220 Hz at -14 dB)\n");
    { float lo[2] = {1e9f, 1e9f}, hi[2] = {-1e9f, -1e9f};
      for (float c : {0.f, .2f, .34f, .5f, .65f, .8f, .9f, 1.f}) { std::printf("  Color %3.0f:", c * 100);
        for (int w = 0; w < 2; w++) { Settings s = wetOnly(); s.time = .2f; s.color = c; if (!w) { s.panMix = false; s.mix = 0; } const V x = tone(220, .2f, 2, 2); Out o = run(s, x); const float h1 = amp(o.l, 220, .8, 1.8); float th = 0; for (int h = 2; h < 9; h++) th += std::pow(amp(o.l, 220.0 * h, .8, 1.8), 2); const float lv = db(rms(o.l, .8, 1.8) / rms(x, .8, 1.8)); lo[w] = std::min(lo[w], lv); hi[w] = std::max(hi[w], lv); std::printf("  %s level %+.2f dB THD %5.2f %%", w ? "wet" : "dry", lv, 100 * std::sqrt(th) / h1); } std::printf("\n"); }
      check(hi[0] - lo[0] < 1.5f && hi[1] - lo[1] < 1.5f, "level constant within 1.5 dB over Color"); }

    std::printf("feedback zone over 60 s after a 1 s chord (dB rms at 5, 20, 40, 60 s)\n");
    for (float k : {.6f, .74f, .78f, .82f, .86f, 1.f})
    { V x = pluck(147, 61); for (size_t i = size_t(sr); i < x.size(); i++) x[i] = 0; Settings s = wetOnly(); s.time = .3f; s.feedback = k; Out o = run(s, x); float a = db(rms(o.l, 5, 7)), b = db(rms(o.l, 20, 22)), c = db(rms(o.l, 40, 42)), d = db(rms(o.l, 58.9, 60.9)); float pk = 0; for (float v : o.l) pk = std::max(pk, std::fabs(v));
      std::printf("  Feedback %3.0f: %6.1f %6.1f %6.1f %6.1f   peak %.2f\n", k * 100, a, b, c, d, pk); check(pk < .99f, "bounded"); if (k == .82f) check(std::fabs(d - b) < 3, "the edge holds within 3 dB from 20 s to 60 s"); }

    std::printf("arp: pitch of a held 440 Hz while the clock steps (cents from the nearest interval of the set)\n");
    for (int a : {ArpOct, ArpOct5, Arp5, Arp4})
    { Settings s = wetOnly(); s.time = .2f; s.arp = a; s.depth = .5f; s.rate = .5f; s.shape = .5f; const V x = tone(440, .2f, 8, 8); Out o = run(s, x); float worst = 0; int seen = 0;
      for (double t = 1; t < 7.5; t += .05) { double last = -1, first = -1; int k = 0; float prev = 0; for (size_t i = size_t(t * sr); i < size_t((t + .05) * sr); i++) { if (prev < 0 && o.l[i] >= 0) { const double z = double(i) - double(o.l[i]) / (o.l[i] - prev); if (first < 0) first = z; else k++; last = z; } prev = o.l[i]; } if (k < 8) continue; const double f = k * sr / (last - first), st = 12 * std::log2(f / 440), r = std::fabs(st - std::round(st)); if (r < .1) { seen++; worst = std::max(worst, float(r * 100)); } }
      std::printf("  set %d: %d steady windows, worst %.2f cents\n", a, seen, worst); check(seen > 20 && worst < 10, "steady steps sit on semitones"); }

    std::printf("chaos (Lorenz): 10 minutes at the slowest and fastest rate\n");
    for (float rate : {.03f, 30.f})
    { Settings s; s.chaos = 1; s.rate = rate; V z(1024, 0.f), a(1024), b(1024); E->prepare(sr); float lo = 9, hi = -9, prev = 0; int flat = 0, worstFlat = 0; for (int k = 0; k < int(600 * sr / 1024); k++) { E->process(s, z.data(), z.data(), a.data(), b.data(), 1024); const float v = E->lfoValue(); lo = std::min(lo, v); hi = std::max(hi, v); flat = std::fabs(v - prev) < 1e-6f ? flat + 1 : 0; worstFlat = std::max(worstFlat, flat); prev = v; if (!std::isfinite(v)) lo = -100; } std::printf("  rate %.2f: range %.2f .. %.2f, longest standstill %.1f s\n", rate, lo, hi, worstFlat * 1024 / sr); check(lo >= -1 && hi <= 1 && lo < -.5f && hi > .5f && worstFlat * 1024 / sr < 5, "finite, both wings, never stuck"); }

    std::printf("swell: seconds until a held footswitch is half way up (Swell Time)\n");
    for (float t : {.02f, 1.f, 8.f})
    { Settings s = wetOnly(); s.time = .1f; s.feedback = .3f; s.swellTo = .84f; s.swellTime = t; V x = tone(330, .1f, 20, 20); E->prepare(sr); Settings n = s; Out o = run(n, x, 128, [&](size_t at, Settings& z) { z.holding = at > size_t(2 * sr); }, false); const float a = rms(o.l, 1.5, 2), end = rms(o.l, 18, 19); double when = 0; for (double q = 2; q < 18; q += .05) if (rms(o.l, q, q + .05) > a + (end - a) * .5f) { when = q - 2; break; } std::printf("  set %.2f s: half way after %.2f s (%.1f -> %.1f dB)\n", t, when, db(a), db(end)); check(end > a, "it swells"); }

    std::printf("hold: the loop keeps itself\n");
    { V x = pluck(196, 31); for (size_t i = size_t(sr); i < x.size(); i++) x[i] = 0; Settings s = wetOnly(); s.time = .4f; s.holdMode = Hold; Out o = run(s, x, 128, [](size_t at, Settings& z) { z.holding = at > size_t(.9f * sr); }); const float a = db(rms(o.l, 4, 8)), b = db(rms(o.l, 26, 30)); std::printf("  %.2f dB at 4-8 s, %.2f dB at 26-30 s\n", a, b); check(a > -40 && std::fabs(a - b) < .5f, "no fade, no growth"); }

    std::printf("clicks, soft 200 Hz sine: largest second difference against standing still (x), and against its own surroundings (lone)\n");
    { const V x = tone(200, .2f, 4, 4);
      // "lone": every sample that sticks out, against the median of the 440 samples around it. A clean change raises the
      // neighbourhood with it; a single step does not.
      auto rough = [&](std::function<void(size_t, Settings&)> mv, float* lone) { Settings s; s.depth = .1f; s.feedback = .5f; Out o = run(s, x, 128, mv);
          V d(x.size(), 0.f); float m = 0; for (size_t i = 2; i < x.size(); i++) d[i] = std::fabs(o.l[i] - 2 * o.l[i - 1] + o.l[i - 2]);
          for (size_t i = size_t(sr); i < size_t(3.8f * sr); i++) m = std::max(m, d[i]);
          *lone = 0; V w(440); for (size_t i = size_t(sr); i < size_t(3.8f * sr); i++) { if (d[i] < 6e-4f /* under -64 dBFS: the noise floor */) continue; std::copy(d.begin() + i - 220, d.begin() + i + 220, w.begin()); std::nth_element(w.begin(), w.begin() + 220, w.end()); *lone = std::max(*lone, d[i] / std::max(w[220], 2e-5f)); }
          return m; };
      float still = 0; const float base = rough(nullptr, &still); std::printf("  standing still: lone x%.1f\n", still);
      // a setting that is itself sharp (full COLOR clips the peaks) is allowed what it does when it just stands there
      auto step = [&](const char* n, std::function<void(Settings&, int)> f) { float lone = 0, own = 0; const float m = rough([&](size_t at, Settings& s) { f(s, int(at / 11000)); }, &lone);
          for (int k = 0; k < 3; k++) { float q = 0; rough([&](size_t, Settings& s) { f(s, k); }, &q); own = std::max(own, q); }
          const float lim = std::min(16.f, std::max(6.f, 1.3f * own)); std::printf("  %-9s x%.1f  lone x%.1f (standing %.1f, limit %.1f)\n", n, m / base, lone, own, lim); check(m < 12 * base && lone < lim, n); };
      step("tap time", [](Settings& s, int k) { s.time = k & 1 ? .3f : .45f; }); step("division", [](Settings& s, int k) { s.time = k & 1 ? .25f : .375f; }); step("engage", [](Settings& s, int k) { s.engage = k & 1; }); step("trails", [](Settings& s, int k) { s.engage = k & 1; s.trails = true; });
      step("hold", [](Settings& s, int k) { s.holdMode = Hold; s.holding = k & 1; }); step("swell", [](Settings& s, int k) { s.holding = k & 1; }); step("half", [](Settings& s, int k) { s.half = k & 1; }); step("filter", [](Settings& s, int k) { s.filter = (k % 3) - 1; }); step("filt 0>1", [](Settings& s, int k) { s.filter = k & 1; }); step("filt 0>-1", [](Settings& s, int k) { s.filter = -(k & 1); }); step("color", [](Settings& s, int k) { s.color = (k % 3) * .5f; }); step("mix mode", [](Settings& s, int k) { s.panMix = k & 1; }); step("spread", [](Settings& s, int k) { s.spread = (k % 3) * .5f; }); }

    std::printf("tempo lock: a 1/8. at 93.7 BPM, how far each repeat sits from the grid (energy centre)\n");
    { const float t = .75f * 60 / 93.7f; V x(size_t(12 * sr), 0.f); for (int i = 0; i < 2200; i++) { const float w = float(std::sin(3.14159 * i / 2200)); x[1000 + i] = .2f * w * w * float(std::sin(6.2831853 * 700 * i / sr)); } Settings s = wetOnly(); s.time = t; s.feedback = .82f; Out o = run(s, x);
      auto centre = [&](const V& y, size_t a, size_t b) { double e = 0, c = 0; for (size_t i = a; i < b; i++) { const double q = double(y[i]) * y[i]; e += q; c += q * double(i); } return c / e; };
      const double c0 = centre(x, 1000, 3200); double off16 = 0; for (int k : {1, 4, 8, 16}) { const size_t at = size_t(1000 + k * t * sr); const double off = (centre(o.l, at - 2500, at + 5000) - c0 - double(k) * t * sr) / sr * 1000; std::printf("  repeat %2d: %+.2f ms\n", k, off); off16 = off; } check(std::fabs(off16) < 12, "the 16th repeat is within 12 ms of the grid"); }

    std::printf("ping-pong and mono: Spread 100, when the echoes come and on which side\n");
    { V x(size_t(2 * sr), 0.f); for (int i = 0; i < 220; i++) x[100 + i] = .25f * float(std::sin(3.14159 * i / 220)); Settings s = wetOnly(); s.time = .25f; s.feedback = .7f; s.spread = 1; Out o = run(s, x); std::printf(" "); bool ok = true; for (int k = 1; k <= 4; k++) { const float l = rms(o.l, k * .25 - .01, k * .25 + .04), r = rms(o.r, k * .25 - .01, k * .25 + .04); std::printf(" %d:%s", k, l > 3 * r ? "L" : r > 3 * l ? "R" : "C"); ok = ok && ((k & 1) ? l > 3 * r : r > 3 * l); } std::printf("\n"); check(ok, "L R L R"); }

    std::printf("blocks\n");
    { V x = pluck(147, 3); Settings s; s.feedback = .6f; s.depth = .6f; s.chaos = .5f; Out a = run(s, x, 512), b = run(s, x, 37); float m = 0; for (size_t i = 0; i < x.size(); i++) m = std::max(m, std::fabs(a.l[i] - b.l[i])); check(m < 1e-5f, "block size does not change the sound"); }

    std::printf("anything at all, at four sample rates\n");
    { Rng q; q.s = 7; bool fine = true; float worst = 0;
      for (float rate : {22050.f, 44100.f, 48000.f, 96000.f}) { E->prepare(rate); Settings s; V l(256), r(256), a(256), b(256);
        for (int k = 0; k < 1500; k++) { if (k % 7 == 0) { auto u = [&] { return q.uni(); }; s = Settings(); s.filter = q.bi(); s.feedback = u(); s.mix = u(); s.time = u() < .3f ? .004f + u() * .03f : u(); s.rate = .03f + u() * 30; s.rateNorm = u(); s.depth = u(); s.color = u(); s.shape = u(); s.chaos = u(); s.skew = u(); s.spread = u(); s.arp = int(u() * 6); s.holdMode = int(u() * 2); s.holding = u() > .7f; s.engage = u() > .15f; s.lfoSync = u() > .7f; s.trails = u() > .5f; s.half = u() > .7f; s.panMix = u() > .5f; s.modFilter = q.bi(); s.modFeedback = q.bi(); s.modColor = q.bi(); s.modMix = q.bi(); s.duck = u(); s.lowCut = 10 + u() * 590; s.age = u(); s.skip = u(); s.starve = u(); s.bleed = u(); s.rust = u(); s.stuck = u(); s.flip = u(); s.gear = int(u() * 3); s.trim = .5f + u() * 1.5f; }
          for (int i = 0; i < 256; i++) { l[i] = q.bi() * (k % 50 == 0 ? 8.f : .7f); r[i] = k % 91 == 0 && i == 3 ? NAN : l[i] * .5f; }
          E->process(s, l.data(), r.data(), a.data(), b.data(), 256); const bool live = s.engage || s.trails; for (int i = 0; i < 256; i++) if (live) { fine = fine && std::isfinite(a[i]) && std::isfinite(b[i]); if (std::isfinite(a[i]) && k % 50 > 6) worst = std::max(worst, std::fabs(a[i])); } } }
      std::printf("  loudest %.2f\n", worst); check(fine && worst <= 1.f, "finite and under full scale (away from the +18 dB spikes)"); }

    std::printf("speed (this computer, one core)\n");
    { V x = pluck(147, 20); for (int k = 0; k < 2; k++) { Settings s; if (k) { s.time = .005f; s.feedback = 1; s.depth = 1; s.chaos = 1; s.arp = ArpGlitch; s.spread = 1; s.age = 1; s.stuck = s.rust = s.bleed = s.flip = s.skip = .5f; } E->prepare(sr); const auto t = std::chrono::steady_clock::now(); run(s, x); const double d = std::chrono::duration<double>(std::chrono::steady_clock::now() - t).count(); std::printf("  %s: %.2f %%\n", k ? "worst (5 ms, everything on)" : "defaults", d / 20 * 100); check(d / 20 < .04, "under 4 %"); } }
    std::printf(fails ? "%d FAILED\n" : "all passed\n", fails);
    return fails != 0;
}
