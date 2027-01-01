// Spellz - a bucket-brigade delay under digital control: clean, wide repeats from a line whose sample rate really moves.
// The sound is made in spz_engine.h; this file is the front panel: parameters, programs, the clock and the footswitches.
//
// input -> preamp (Color) -> [bucket line L / R: limiter, anti-alias, compander, chips, reconstruction, Filter] -> Mix -> Trim
//          Time, Rate, Depth, Shape, Chaos and Arp move the bucket clock. Feedback runs round each line (Spread: ping-pong).
//
// MIT, (c) 2026 GreasyCratez.
#include "mpc_plugin.h"
#include "gc_preset_report.h"
#include "spz_engine.h"

#include <atomic>
#include <cstdio>
#include <cstring>
#include <initializer_list>
#include <memory>
#include <utility>

namespace {
// Order and ids are permanent once released.
enum P { pTrim, pFilter, pFeedback, pMix, pTime, pRate, pDepth, pColor, pTap, pEngage, pHold, pLfoSync, pTrails, pHalf,
         pShape, pChaos, pArp, pSpread, pSync, pMixMode, pSwellTime, pSwellTo, pLatch, pModFilter, pModFdbk, pModColor, pModMix,
         pSkew, pDuck, pLowCut, pAge, bSkip, bStarve, bBleed, bRust, bStuck, bFlip, bGear, bBend, pTouchX, pTouch, kCount };
enum Sync { Free, TapTempo, Clock };

constexpr float kShort = 5, kLong = 1000;                          // ms: the Time knob in Free
const float kNote[6] = {1 / 3.f, .5f, 2 / 3.f, .75f, 1, 2};         // of a quarter note, in the order printed round the Time knob
const char* const kNoteName[6] = {"1/8T", "1/8", "1/4T", "1/8.", "1/4", "1/2"};
int zone(float ms) { return std::max(0, std::min(5, int(6 * std::log(ms / kShort) / std::log(kLong / kShort)))); }
float zoneMs(int z) { return kShort * std::pow(kLong / kShort, (z + .5f) / 6); }
float swellSec(float k) { return .02f * std::pow(400.f, k * .01f); }  // 20 ms .. 8 s
float rateNorm(float hz) { return std::log(hz / .03f) / std::log(1000.f); }
}

class Spellz : public mpc::Plugin
{
    static mpc::PluginInfo infoForHost()
    {
        mpc::PluginInfo i;
        i.name = "Spellz"; i.vendor = "GreasyCratez";
        i.uniqueId = MPC_FOURCC('S', 'p', 'l', 'z');
        i.version = 1020; i.isInstrument = false;
        i.numInputs = i.numOutputs = 2; i.tailSamples = 44100 * 8;
        return i;
    }

    std::unique_ptr<spz::Engine> engine{new spz::Engine};
    float sr = 44100;
    float last[kCount]{};
    bool first = true;
    std::atomic<float> quarter{.5f};                               // seconds: what was tapped
    std::atomic<bool> tapped{false};                               // Sync is Free but a tempo was tapped in
    std::atomic<bool> clocked{false};                              // the MPC told us its tempo
    std::atomic<bool> touchWas{false};
    std::atomic<bool> tapWas{false};                               // the Tap parameter as it was last written
    std::atomic<int> presses{0};                                   // Tap went down: counted as it is written, a quick tap can be over before the next block
    bool held = false;                                             // pressed by a finger, not by a loaded project
    int64_t now = 0, tapAt = -1, downAt = 0;
    float taps[4]{};
    int numTaps = 0;

    bool noted() const { const int s = getInt(pSync); return s == TapTempo || (s == Clock && clocked.load(std::memory_order_relaxed)) || (s == Free && tapped.load(std::memory_order_relaxed)); }

    void tap()
    {
        const float gap = tapAt < 0 ? 99.f : float(now - tapAt) / sr;
        tapAt = now;
        if (gap < .12f) return;                                     // a bounce
        if (gap > 2.0f) { numTaps = 0; return; }                    // the first of a new count
        if (numTaps > 0 && std::fabs(gap - taps[(numTaps - 1) & 3]) > .3f * gap) numTaps = 0;
        taps[numTaps++ & 3] = gap;
        const int n = std::min(numTaps, 4);
        float sum = 0;
        for (int i = 0; i < n; i++) sum += taps[i];
        quarter.store(sum / n, std::memory_order_relaxed);
        if (getInt(pSync) == Free) tapped.store(true, std::memory_order_relaxed);
        if (getInt(pSync) == Clock) { set(pSync, TapTempo); notifyHostParameterChanged(pSync); }   // tapping takes over from the MPC's tempo; one report per change
    }

public:
    Spellz() : mpc::Plugin(infoForHost())
    {
        addParam(mpc::floatParam("trim", "Trim", -6, 6, 0, "", 1));                   // output level; harmless when nudged
        addParam(mpc::intParam("filter", "Filter", -100, 100, 0, ""));                 // left: low-pass, right: high-pass, per repeat
        addParam(mpc::intParam("feedback", "Feedback", 0, 100, 48, ""));               // 70..86 the edge of endless, above: runaway
        addParam(mpc::intParam("mix", "Mix", 0, 100, 52, ""));
        addParam(mpc::logParam("time", "Time", kShort, kLong, zoneMs(3), "", 0));
        addParam(mpc::logParam("rate", "Rate", .03f, 30, .55f, "", 2));
        addParam(mpc::intParam("depth", "Depth", 0, 100, 17, ""));
        addParam(mpc::intParam("color", "Color", 0, 100, 34, ""));                     // warmth, then the line overloads, then both
        addParam(mpc::boolParam("tap", "Tap", false));                                  // tap = tempo, hold = swell (the Q-Link and automation; the finger has Touch)
        addParam(mpc::boolParam("engage", "Engage", true));
        addParam(mpc::choiceParam("hold_mode", "Hold Mode", {"Swell", "Hold"}, 0));
        addParam(mpc::boolParam("lfo_sync", "LFO Sync", false));                        // Rate becomes a multiple of the delay
        addParam(mpc::boolParam("trails", "Trails", false));
        addParam(mpc::boolParam("half", "Half Clock", false));                          // the chips run at half speed: twice the time
        addParam(mpc::intParam("shape", "Shape", 0, 100, 0, ""));                       // sine - square - triangle
        addParam(mpc::intParam("chaos", "Chaos", 0, 100, 0, ""));                       // a Lorenz system takes over
        addParam(mpc::choiceParam("arp", "Arp", {"Off", "Octaves", "Oct+5ths", "5ths", "4ths", "Glitch"}, 0));
        addParam(mpc::intParam("spread", "Spread", 0, 100, 30, ""));                    // offset lines, above noon ping-pong
        addParam(mpc::choiceParam("sync", "Sync", {"Free", "Tap", "MPC"}, 2));
        addParam(mpc::choiceParam("mix_mode", "Mix Mode", {"Pan", "Norm"}, 1));
        addParam(mpc::intParam("swell_time", "Swell Time", 0, 100, 65, ""));
        addParam(mpc::intParam("swell_to", "Swell To", 0, 100, 92, ""));
        addParam(mpc::boolParam("latch", "Latch", false));                              // the held footswitch, held for you
        addParam(mpc::intParam("mod_filter", "Mod Filter", -100, 100, 0, ""));
        addParam(mpc::intParam("mod_fdbk", "Mod Fdbk", -100, 100, 0, ""));
        addParam(mpc::intParam("mod_color", "Mod Color", -100, 100, 0, ""));
        addParam(mpc::intParam("mod_mix", "Mod Mix", -100, 100, 0, ""));
        addParam(mpc::intParam("skew", "Skew", 0, 100, 50, ""));
        addParam(mpc::intParam("duck", "Duck", 0, 100, 0, ""));
        addParam(mpc::logParam("low_cut", "Low Cut", 10, 600, 10, "", 0));
        addParam(mpc::intParam("age", "Age", 0, 100, 0, ""));                            // hiss, clock leak, wow
        addParam(mpc::intParam("b_skip", "Skip", 0, 100, 0, ""));
        addParam(mpc::intParam("b_starve", "Starve", 0, 100, 0, ""));
        addParam(mpc::intParam("b_bleed", "Bleed", 0, 100, 0, ""));
        addParam(mpc::intParam("b_rust", "Rust", 0, 100, 0, ""));
        addParam(mpc::intParam("b_stuck", "Stuck", 0, 100, 0, ""));
        addParam(mpc::intParam("b_flip", "Flip", 0, 100, 0, ""));
        addParam(mpc::choiceParam("b_gear", "Gear", {"Half", "Third", "Quarter"}, 0));
        addParam(mpc::boolParam("b_bend", "Bend", false));
        addParam(mpc::floatParam("touch_x", "Touch X", 0, 1, 0, ""));                   // the TAP / HOLD key is a touch pad, and a pad has two directions; nothing reads this one
        addParam(mpc::floatParam("touch", "Touch", 0, 1, 0, ""));                       // where the finger is on the key: anything above 0 is down
        programs();
    }

    void prepare(double rate, int) override
    {
        sr = float(rate > 0 ? rate : 44100);
        engine->prepare(sr);
        first = true; now = 0; tapAt = -1; held = false; numTaps = 0;
    }
    void reset() override { engine->reset(); first = true; held = false; tapAt = -1; numTaps = 0; }

    void parameterChanged(int i, float v) override
    {
        if (i == pTap && !tapWas.exchange(v > .5f, std::memory_order_relaxed) && v > .5f) presses.fetch_add(1, std::memory_order_relaxed);
        if (i == pTouch && !touchWas.exchange(v > 0, std::memory_order_relaxed) && v > 0) presses.fetch_add(1, std::memory_order_relaxed);
    }

    // A tapped tempo is saved with the project.
    void saveExtraState(std::vector<uint8_t>& out) override
    {
        const float q = quarter.load();
        out.assign(6, 0); out[0] = 1; out[1] = tapped.load() ? 1 : 0;
        std::memcpy(out.data() + 2, &q, 4);
    }
    void loadExtraState(const uint8_t* d, size_t n) override
    {
        if (n < 6 || d[0] != 1) return;
        float q; std::memcpy(&q, d + 2, 4);
        if (q >= .1f && q <= 2.5f) { quarter.store(q); tapped.store(d[1] != 0); first = true; }
    }

    bool formatValue(int i, float v, std::string& out) override
    {
        char s[32];
        const int iv = int(std::lround(v));
        switch (i)
        {
        case pTrim: std::snprintf(s, sizeof s, v > .04f ? "+%.1f dB" : v < -.04f ? "%.1f dB" : "0.0 dB", double(v)); break;
        case pFilter: if (std::abs(iv) <= 2) std::snprintf(s, sizeof s, "Open"); else std::snprintf(s, sizeof s, iv < 0 ? "LP %d" : "HP %d", std::abs(iv)); break;
        case pFeedback: case pSwellTo: std::snprintf(s, sizeof s, iv >= 87 ? "Runaway %d" : iv >= 74 ? "Endless %d" : "%d %%", iv); break;
        case pTime:
            if (noted()) { out = kNoteName[zone(v)]; return true; }
            std::snprintf(s, sizeof s, v * (getInt(pHalf) ? 2 : 1) < 100 ? "%.1f ms" : "%.0f ms", double(v) * (getInt(pHalf) ? 2 : 1)); break;
        case pRate:
            if (getInt(pLfoSync)) { static const char* m[8] = {"x1/8", "x1/4", "x1/2", "x1", "x2", "x4", "x8", "x16"}; out = m[std::min(7, int(spz::clampf(rateNorm(v), 0, 1) * 8))]; return true; }
            std::snprintf(s, sizeof s, v < 10 ? "%.2f Hz" : "%.1f Hz", double(v)); break;
        case pShape:
            if (iv <= 2) std::snprintf(s, sizeof s, "Sine"); else if (iv >= 48 && iv <= 52) std::snprintf(s, sizeof s, "Square"); else if (iv >= 98) std::snprintf(s, sizeof s, "Triangle");
            else std::snprintf(s, sizeof s, iv < 50 ? "Sin/Sqr %d" : "Sqr/Tri %d", iv < 50 ? iv * 2 : (iv - 50) * 2); break;
        case pSpread: if (iv <= 50) std::snprintf(s, sizeof s, "Wide %d", iv * 2); else std::snprintf(s, sizeof s, "Ping %d", (iv - 50) * 2); break;
        case pSwellTime: { const float t = swellSec(v); if (t < 1) std::snprintf(s, sizeof s, "%.0f ms", double(t) * 1000); else std::snprintf(s, sizeof s, "%.1f s", double(t)); } break;
        case pModFilter: case pModFdbk: case pModColor: case pModMix: std::snprintf(s, sizeof s, iv > 0 ? "+%d %%" : "%d %%", iv); break;
        case pLowCut: if (v < 11) std::snprintf(s, sizeof s, "Off"); else std::snprintf(s, sizeof s, "%.0f Hz", double(v)); break;
        case pTouchX: case pTouch: std::snprintf(s, sizeof s, "%.2f", double(v)); break;      // a number: two words would make it a two-step switch
        case pTap: case pEngage: case pHold: case pLfoSync: case pTrails: case pHalf: case pArp: case pSync: case pMixMode: case pLatch: case bGear: case bBend: return false;
        default: std::snprintf(s, sizeof s, "%d %%", iv);
        }
        out = s; return true;
    }

    void process(mpc::ProcessContext& ctx) override
    {
        const int n = ctx.numFrames;
        if (n <= 0 || ctx.numOutputs < 1 || !ctx.outputs) return;
        // ---- the Tap switch: down-strokes make the tempo, a long press swells or holds ----
        const bool down = getBool(pTap) || get(pTouch) > 0;
        const bool long_ = held && float(now - downAt) > .35f * sr;
        if (presses.exchange(0, std::memory_order_relaxed) > 0 && !first) { downAt = now; held = true; tap(); }
        const bool pressing = held && float(now - downAt) > .35f * sr && down;
        if (!down) { if (long_) { tapAt = -1; numTaps = 0; } held = false; }      // a long press is not part of a tempo

        float t[kCount];
        for (int i = 0; i < kCount; i++) t[i] = get(i);
        const bool holding = t[pLatch] > .5f || pressing;

        int moved = 0;
        if (!first)
        {
            for (int i = 0; i < kCount; i++) moved += i != pTap && i != pTouchX && i != pTouch && t[i] != last[i];
            if (tapped.load(std::memory_order_relaxed) && (t[pSync] != last[pSync] || (moved < 4 && t[pTime] != last[pTime]))) tapped.store(false, std::memory_order_relaxed);
            if (moved >= 4) engine->snap();                          // a program, not a hand: no glide
        }
        std::copy(t, t + kCount, last);

        const bool tempo = ctx.transport.valid && ctx.transport.tempoValid && ctx.transport.bpm >= 20 && ctx.transport.bpm <= 400;
        clocked.store(tempo, std::memory_order_relaxed);

        spz::Settings s;
        s.trim = std::pow(10.f, t[pTrim] * .05f);
        s.filter = t[pFilter] * .01f; s.feedback = t[pFeedback] * .01f; s.mix = t[pMix] * .01f;
        s.rate = t[pRate]; s.rateNorm = rateNorm(t[pRate]); s.depth = t[pDepth] * .01f; s.color = t[pColor] * .01f;
        s.shape = t[pShape] * .01f; s.chaos = t[pChaos] * .01f; s.skew = t[pSkew] * .01f; s.spread = t[pSpread] * .01f;
        s.arp = int(t[pArp] + .5f); s.holdMode = int(t[pHold] + .5f); s.holding = holding;
        s.engage = t[pEngage] > .5f; s.lfoSync = t[pLfoSync] > .5f; s.trails = t[pTrails] > .5f; s.half = t[pHalf] > .5f;
        s.panMix = t[pMixMode] < .5f;
        s.swellTime = swellSec(t[pSwellTime]); s.swellTo = t[pSwellTo] * .01f;
        s.modFilter = t[pModFilter] * .01f; s.modFeedback = t[pModFdbk] * .01f; s.modColor = t[pModColor] * .01f; s.modMix = t[pModMix] * .01f;
        s.duck = t[pDuck] * .01f; s.lowCut = t[pLowCut]; s.age = t[pAge] * .01f;
        const float q = int(t[pSync] + .5f) == Clock && tempo ? float(60 / ctx.transport.bpm) : quarter.load(std::memory_order_relaxed);
        s.time = noted() ? q * kNote[zone(t[pTime])] : t[pTime] * .001f;
        while (s.time > 1.25f) s.time *= .5f;                         // too long for the chips: half of it still fits the beat
        if (t[bBend] > .5f)
        {
            s.skip = t[bSkip] * .01f; s.starve = t[bStarve] * .01f; s.bleed = t[bBleed] * .01f; s.rust = t[bRust] * .01f;
            s.stuck = t[bStuck] * .01f; s.flip = t[bFlip] * .01f; s.gear = int(t[bGear] + .5f);
        }

        // In-place buffers are fine: every frame is read before it is written. Missing channels get a scratch block.
        const float* in[2] = {nullptr, nullptr};
        for (int c = 0; c < 2; c++) if (ctx.inputs && ctx.numInputs > 0) in[c] = ctx.inputs[std::min(c, ctx.numInputs - 1)];
        float zero[64], spare[64];
        for (int at = 0; at < n;)
        {
            const int m = std::min(n - at, 64);
            if (!in[0] || !in[1]) std::fill(zero, zero + m, 0.f);
            engine->process(s, in[0] ? in[0] + at : zero, in[1] ? in[1] + at : zero, ctx.outputs[0] + at,
                            ctx.numOutputs > 1 && ctx.outputs[1] ? ctx.outputs[1] + at : spare, m);
            at += m;
        }
        now += n;
        first = false;
    }

private:
    using Set = std::initializer_list<std::pair<int, float>>;
    void prog(const char* name, Set set)
    {
        std::vector<float> v = {0, 0, 48, 52, zoneMs(3), .55f, 17, 34, 0, 1, 0, 0, 0, 0, 0, 0, 0, 30, Clock, 1, 65, 92, 0, 0, 0, 0, 0, 50, 0, 10, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0};
        for (auto& p : set) v[(size_t)p.first] = p.second;
        addProgram(name, v);
    }
    void programs()
    {
        using namespace spz;
        const float t8 = zoneMs(0), e8 = zoneMs(1), t4 = zoneMs(2), d8 = zoneMs(3), q4 = zoneMs(4), h2 = zoneMs(5);
        const float F = Free;
        prog("Init", {});
        // clear repeats
        prog("Heron Post", {{pTime, q4}, {pFeedback, 46}, {pMix, 46}, {pDepth, 10}, {pRate, .4f}, {pColor, 22}, {pSpread, 36}});
        prog("First Class", {{pTime, e8}, {pFeedback, 40}, {pMix, 48}, {pColor, 30}, {pFilter, 18}, {pSpread, 68}});
        prog("Airmail Ping", {{pTime, d8}, {pFeedback, 58}, {pMix, 52}, {pSpread, 100}, {pColor, 26}, {pDuck, 40}});
        prog("Dub Courier", {{pTime, d8}, {pFeedback, 72}, {pFilter, -46}, {pColor, 58}, {pMix, 46}, {pDepth, 14}, {pSpread, 72}});
        prog("Bright Dub", {{pTime, q4}, {pFeedback, 70}, {pFilter, 34}, {pColor, 44}, {pMix, 46}, {pSpread, 80}});
        prog("Boom Bap Note", {{pTime, t8}, {pFeedback, 30}, {pColor, 66}, {pFilter, -22}, {pMix, 40}, {pLowCut, 140}});
        prog("Triplet Run", {{pTime, t4}, {pFeedback, 56}, {pMix, 46}, {pColor, 34}, {pSpread, 90}, {pLowCut, 110}});
        prog("Stamp Slap", {{pSync, F}, {pTime, 112}, {pFeedback, 16}, {pMix, 55}, {pColor, 50}, {pDepth, 8}, {pSpread, 44}});
        // modulation
        prog("Slow Letter", {{pTime, q4}, {pFeedback, 56}, {pDepth, 38}, {pRate, .32f}, {pColor, 30}, {pMix, 54}, {pSpread, 48}, {pFilter, -18}});
        prog("Wet Paper", {{pSync, F}, {pTime, 24}, {pFeedback, 22}, {pMix, 100}, {pMixMode, 0}, {pDepth, 34}, {pRate, 4.2f}, {pSpread, 0}, {pColor, 20}});
        prog("Chorus Ink", {{pSync, F}, {pTime, 17}, {pFeedback, 24}, {pMix, 62}, {pDepth, 36}, {pRate, .9f}, {pShape, 100}, {pSpread, 48}, {pColor, 16}});
        prog("Flutter Quill", {{pSync, F}, {pTime, 7.5f}, {pFeedback, 60}, {pMix, 52}, {pDepth, 45}, {pRate, .18f}, {pColor, 24}, {pSpread, 20}});
        prog("Lorenz Weather", {{pTime, d8}, {pFeedback, 58}, {pDepth, 34}, {pRate, .9f}, {pChaos, 100}, {pSpread, 44}, {pColor, 32}});
        prog("Drunk Postman", {{pTime, e8}, {pFeedback, 52}, {pDepth, 52}, {pRate, 2.2f}, {pChaos, 62}, {pShape, 50}, {pColor, 48}, {pMix, 48}});
        prog("Morse Bird", {{pTime, d8}, {pFeedback, 56}, {pDepth, 48}, {pRate, 3.f}, {pShape, 50}, {pLfoSync, 1}, {pSpread, 66}});
        // arp
        prog("Octave Ladder", {{pTime, e8}, {pFeedback, 66}, {pArp, ArpOct}, {pDepth, 50}, {pRate, .55f}, {pShape, 100}, {pLfoSync, 1}, {pMix, 50}, {pSpread, 58}});
        prog("Fifth Envelope", {{pTime, d8}, {pFeedback, 68}, {pArp, ArpOct5}, {pDepth, 50}, {pRate, 1.6f}, {pShape, 100}, {pMix, 50}, {pSpread, 76}, {pFilter, -14}});
        prog("Fourth Floor", {{pTime, q4}, {pFeedback, 64}, {pArp, Arp4}, {pDepth, 50}, {pRate, 2.1f}, {pChaos, 40}, {pSpread, 88}});
        prog("Lost In Transit", {{pTime, e8}, {pFeedback, 62}, {pArp, ArpGlitch}, {pDepth, 50}, {pRate, 3.4f}, {pChaos, 50}, {pColor, 46}, {pSpread, 70}});
        // long, lo-fi, big
        prog("Long Distance", {{pTime, h2}, {pFeedback, 66}, {pMix, 50}, {pDepth, 20}, {pRate, .25f}, {pFilter, -12}, {pSpread, 94}, {pColor, 28}});
        prog("Half Clock Haze", {{pTime, q4}, {pHalf, 1}, {pFeedback, 68}, {pColor, 60}, {pFilter, -26}, {pDepth, 24}, {pRate, .3f}, {pMix, 56}, {pSpread, 62}});
        prog("Crushed Letter", {{pSync, F}, {pTime, 920}, {pHalf, 1}, {pFeedback, 54}, {pColor, 80}, {pMix, 52}, {pDepth, 10}});
        prog("Night Flight", {{pTime, q4}, {pFeedback, 80}, {pMix, 56}, {pMixMode, 1}, {pFilter, 16}, {pDepth, 30}, {pRate, .16f}, {pChaos, 45}, {pSpread, 70}, {pDuck, 55}});
        prog("Red Thread Swell", {{pTime, d8}, {pFeedback, 40}, {pSwellTo, 80}, {pSwellTime, 72}, {pLatch, 1}, {pColor, 40}, {pSpread, 64}, {pDuck, 60}});
        prog("Hold The Line", {{pTime, q4}, {pHold, Hold}, {pFeedback, 46}, {pMix, 52}, {pDepth, 16}, {pRate, .5f}, {pSpread, 60}});
        prog("Preamp Only Heat", {{pTime, e8}, {pColor, 92}, {pFeedback, 24}, {pMix, 26}, {pLowCut, 90}, {pTrim, -1.2f}});
        prog("Seal And Wax", {{pTime, d8}, {pFeedback, 54}, {pColor, 70}, {pFilter, -58}, {pAge, 45}, {pDepth, 26}, {pRate, .6f}, {pMix, 52}});
        prog("Moving Filter", {{pTime, d8}, {pFeedback, 66}, {pModFilter, 70}, {pRate, .12f}, {pDepth, 8}, {pMix, 50}, {pSpread, 68}});
        prog("Breathing Room", {{pTime, q4}, {pFeedback, 62}, {pModFdbk, 45}, {pModMix, 30}, {pRate, .14f}, {pShape, 100}, {pSpread, 82}, {pFilter, -20}});
        // bent
        prog("Bent: Wrong Address", {{bBend, 1}, {bSkip, 66}, {bGear, Half}, {pFeedback, 60}, {pTime, e8}, {pDepth, 14}});
        prog("Bent: Low Battery", {{bBend, 1}, {bStarve, 85}, {bBleed, 36}, {pFeedback, 62}, {pColor, 56}, {pTime, d8}});
        prog("Bent: Stamp Jam", {{bBend, 1}, {bStuck, 70}, {bRust, 22}, {pFeedback, 46}, {pTime, t4}, {pSpread, 62}});
        prog("Bent: Return Sender", {{bBend, 1}, {bFlip, 90}, {bSkip, 30}, {bGear, Third}, {pFeedback, 68}, {pTime, q4}, {pSpread, 78}, {pDepth, 22}});
    }
};
GC_PLUGIN_ENTRY(Spellz)
