// spz_engine.h - Spellz: an analog bucket-brigade delay under digital control. No host code, so the tests run it alone.
//
// Signal flow, per channel (L and R are two complete lines):
//   in -> preamp (2x oversampled, COLOR drive) -> makeup (level held) ----------------------------> dry (mixer)
//                                                  |
//                                                  v
//   + feedback -> soft limiter -> anti-alias (4th order) -> compressor 2:1 -> bucket chips (a REAL varying sample
//     rate: 8192 samples in T seconds) -> reconstruction (6th order) -> expander 1:2 -> LPF <- FILTER -> HPF -> low cut
//                                                  |                                                            |
//                                                  +------------------------ feedback <------------------------+--> wet
//
//   Time, the LFO, Arp, tap and divisions all move the bucket clock, so what is already inside bends with it.
//   Hold: the buckets feed themselves directly (no filters), so the loop neither fades nor grows.
//
// Every number here is our own choice. The bucket line is our own (after Relapse / Mementoz, MIT).
//
// MIT, (c) 2026 GreasyCratez.
#pragma once
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstring>

namespace spz {

constexpr float kPi = 3.14159265358979f;
constexpr int kBuckets = 8192;                 // samples held in one line
constexpr int kChunk = 16;                     // control rate

inline float clampf(float x, float lo, float hi) { return x < hi ? (x > lo ? x : lo) : hi; }     // a NaN becomes hi
inline float lerp(float a, float b, float k) { return a + (b - a) * k; }
inline float soft(float x) { return x / std::sqrt(1.f + x * x); }
// straight up to `knee`, then bends towards knee + room
inline float ceiling(float x, float knee, float room)
{
    const float a = std::fabs(x);
    return a < knee ? x : std::copysign(knee + room * soft((a - knee) / room), x);
}
// feedback knob 0..1 -> loop gain: a wide, useful zone right at the edge of endless (0.7..0.86), runaway above
inline float fbGain(float k)
{
    k = clampf(k, 0, 1);
    if (k < .7f) return .90f * std::pow(k / .7f, 1.2f);
    if (k < .86f) return lerp(.90f, 1.03f, (k - .7f) / .16f);
    return lerp(1.03f, 1.35f, (k - .86f) / .14f);
}
inline float colorPre(float c) { return c < .4f ? lerp(.45f, .95f, c / .4f) : c < .7f ? lerp(.95f, 1.35f, (c - .4f) / .3f) : lerp(1.35f, 9.f, ((c - .7f) / .3f) * ((c - .7f) / .3f)); }
inline float colorLine(float c) { return c < .4f ? lerp(1.f, 1.25f, c / .4f) : c < .7f ? lerp(1.25f, 5.f, (c - .4f) / .3f) : lerp(5.f, 7.5f, (c - .7f) / .3f); }

enum Arp { ArpOff, ArpOct, ArpOct5, Arp5, Arp4, ArpGlitch };
enum HoldMode { Swell, Hold };
enum Gear { Half, Third, Quarter };

struct Settings
{
    float trim = 1;                                    // linear
    float filter = 0;                                  // -1 (low-pass) .. +1 (high-pass)
    float feedback = .45f, mix = .5f, time = .375f;    // knob 0..1, 0..1, seconds (before Half Clock)
    float rate = .5f, rateNorm = .4f, depth = .2f, color = .35f;
    float shape = 0, chaos = 0, skew = .5f, spread = .2f;
    int arp = ArpOff, holdMode = Swell;
    bool holding = false, engage = true, lfoSync = false, trails = false, half = false, panMix = false;
    float swellTime = 1.5f, swellTo = 1.f;
    float modFilter = 0, modFeedback = 0, modColor = 0, modMix = 0;     // -1..1
    float duck = 0, lowCut = 12, age = 0;
    // bends 0..1
    float skip = 0, starve = 0, bleed = 0, rust = 0, stuck = 0, flip = 0;
    int gear = Half;
};

struct Rng
{
    uint32_t s = 0x2545F491u;
    float uni() { s ^= s << 13; s ^= s >> 17; s ^= s << 5; return float(s >> 8) * (1.f / 16777216.f); }
    float bi() { return uni() * 2 - 1; }
};

// 2-pole state-variable filter (TPT). lp/hp from the same states.
struct Svf
{
    float k = 1.414f, a1 = 1, a2 = 0, a3 = 0, s1 = 0, s2 = 0;
    void set(float g, float q) { k = 1.f / q; a1 = 1.f / (1.f + g * (g + k)); a2 = g * a1; a3 = g * a2; }
    float lp(float x) { const float v3 = x - s2, v1 = a1 * s1 + a2 * v3, v2 = s2 + a2 * s1 + a3 * v3; s1 = 2 * v1 - s1; s2 = 2 * v2 - s2; return v2; }
    float hp(float x) { const float v3 = x - s2, v1 = a1 * s1 + a2 * v3, v2 = s2 + a2 * s1 + a3 * v3; s1 = 2 * v1 - s1; s2 = 2 * v2 - s2; return x - k * v1 - v2; }
    void clear() { s1 = s2 = 0; }
};

// 2x up and down: a half-band made of two chains of all-passes (polyphase IIR)
struct Half2
{
    struct Ap { float x1 = 0, y1 = 0; float run(float x, float a) { const float y = x1 + a * (x - y1); x1 = x; y1 = y; return y; } };
    Ap u[4], d[4];
    float dz = 0;
    void up(float x, float& a, float& b) { a = u[1].run(u[0].run(x, .0798664f), .5453237f); b = u[3].run(u[2].run(x, .2838293f), .8344119f); }
    float down(float a, float b) { const float p = d[1].run(d[0].run(b, .0798664f), .5453237f), q = d[3].run(d[2].run(a, .2838293f), .8344119f); return .5f * (p + q); }
    void clear() { for (int i = 0; i < 4; i++) { u[i] = Ap(); d[i] = Ap(); } }
};

struct Line
{
    float buf[kBuckets];
    int w = 0;
    float phase = 0, hold = 0, last = 0, raw = 0, prevIn = 0;
    Svf aa1, aa2, rc1, rc2, rc3, lpf, hpf;
    Half2 os;
    float envC = 0, envE = 0, lcut = 0, fb = 0, dc = 0, lpOn = 0, hpOn = 0;

    void clear()
    {
        std::memset(buf, 0, sizeof buf);
        w = 0; phase = hold = last = raw = prevIn = 0;
        aa1.clear(); aa2.clear(); rc1.clear(); rc2.clear(); rc3.clear(); lpf.clear(); hpf.clear(); os.clear();
        envC = envE = lcut = fb = dc = lpOn = hpOn = 0;
    }
    // one host sample through the chips. ratio = bucket clock / host rate. keep = 1: the chips feed themselves.
    float chips(float x, float ratio, float keep, float noise)
    {
        // With the clock between half and all of the host rate, the images of a plain staircase fold back into the audio
        // band. There the output runs straight from one bucket to the next (one tick late, taken off in control()).
        const float line = clampf((ratio - .5f) * 4, 0, 1);
        float acc = 0, left = 1;
        for (int guard = 0; guard < 70; ++guard)
        {
            const float toTick = (1 - phase) / ratio;
            if (toTick >= left) { acc += (hold - (hold - last) * line * (1 - phase - .5f * ratio * left)) * left; phase += ratio * left; break; }
            acc += (hold - (hold - last) * line * .5f * (1 - phase)) * toTick;
            left -= toTick;
            phase = 0;
            const float in = lerp(prevIn, x, 1 - left) + noise;
            const float out = buf[w];                             // the oldest bucket: exactly kBuckets ticks old
            buf[w] = in + (out - in) * keep;
            w = (w + 1) & (kBuckets - 1);
            last = hold;
            // a little lift at the top of the clock's band, so the straight line does not take the air off the repeats
            hold = out + (2 * out - raw - buf[w]) * (line / 20);
            raw = out;
        }
        if (!(phase < 1)) phase = 0;
        prevIn = x;
        return acc;
    }
};

class Engine
{
public:
    void prepare(float rate)
    {
        sr = clampf(rate, 8000, 384000);
        aAtt = 1 - std::exp(-1.f / (.0015f * sr));
        aRel = 1 - std::exp(-1.f / (.011f * sr));
        aGovUp = 1 - std::exp(-1.f / (.06f * sr));
        aGovDn = 1 - std::exp(-1.f / (.6f * sr));
        for (int i = 0; i <= 64; i++)
        {
            const float c = i / 64.f;
            preMake[i] = makeup(colorPre(c), kBias);
            lineMake[i] = makeupLine(colorLine(c));
        }
        reset();
    }
    void reset()
    {
        line[0].clear(); line[1].clear();
        lfoPh = 0; lx = .9f; ly = 1.2f; lz = 21; lfo = 0; duckEnv = 0; swell = 0; keep = 0; inGate = 1;
        inPow = wetPow = 0; gov = 1; howl = false; silentFor = 0; skipLeft = stuckLeft = dropLeft = 0; crackle = 0;
        rng = Rng(); snapped = false; tick = 0; wow = 0; sArp = 0; keepTo = 0; cleared = false;
        for (float& g : glitch) g = 0;
        for (int k = 0; k < 2; k++) stickZ[k] = dropZ[k] = crackZ[k] = 0;
        for (float& a : aNow) a = 0;
        sweep = 0; crackle = 0;
    }
    void snap() { snapped = false; }                    // a program change: jump to the new values
    float lfoValue() const { return lfo; }
    float delayTime() const { return sT; }             // seconds, what the chips are doing now

    void process(const Settings& s, const float* inL, const float* inR, float* outL, float* outR, int n)
    {
        for (int at = 0; at < n;)
        {
            const int m = std::min(n - at, kChunk - tick);
            if (tick == 0) control(s);
            run(s, inL + at, inR + at, outL + at, outR + at, m);
            tick = (tick + m) % kChunk;
            at += m;
        }
    }

private:
    static constexpr float kBias = .16f;

    static float shape(float x, float bias) { return soft(x + bias) - soft(bias); }
    float makeup(float g, float bias) const
    {
        double in = 0, out = 0, mean = 0; float y[128];
        const float slope = std::pow(1 + bias * bias, -1.5f);
        for (int i = 0; i < 128; i++) { const float x = .2f * std::sin(2 * kPi * i / 128.f); y[i] = shape(g * x, bias) / (g * slope); mean += y[i]; in += double(x) * x; }
        mean /= 128;
        for (float v : y) out += (v - mean) * (v - mean);
        return float(std::sqrt(in / out));
    }
    float makeupLine(float g) const
    {
        double in = 0, out = 0;
        for (int i = 0; i < 128; i++) { const float x = .2f * std::sin(2 * kPi * i / 128.f), y = ceiling(g * x, kKnee, kRoom) / g; in += double(x) * x; out += double(y) * y; }
        return float(std::sqrt(in / out));
    }
    static float tab(const float* t, float c) { const float p = clampf(c, 0, 1) * 64; const int i = std::min(int(p), 63); return lerp(t[i], t[i + 1], p - i); }
    float warp(float hz) const { return std::tan(kPi * clampf(hz, 8, .45f * sr) / sr); }

    void lorenz(float speed)
    {
        float h = speed;
        const int steps = 1 + int(h / .006f);
        h /= float(steps);
        for (int i = 0; i < steps && i < 64; i++)
        {
            const float dx = 10 * (ly - lx), dy = lx * (28 - lz) - ly, dz = lx * ly - 2.6666667f * lz;
            lx += h * dx; ly += h * dy; lz += h * dz;
        }
        if (!(std::fabs(lx) < 100 && std::fabs(ly) < 100 && std::fabs(lz) < 200)) { lx = .9f; ly = 1.2f; lz = 21; }
    }

    void control(const Settings& s)
    {
        const float dt = kChunk / sr;
        const bool first = !snapped;
        snapped = true;
        auto sm = [&](float& v, float to, float tau) { v = first ? to : v + (to - v) * (1 - std::exp(-dt / tau)); };

        // ---- the delay time: the clock glides like a real one ----
        const float want = clampf(s.time, .004f, 2.5f) * (s.half ? 2.f : 1.f);
        const float wasT = logT;
        logT = first ? std::log(want) : logT + (std::log(want) - logT) * (1 - std::exp(-dt / .07f));
        sweep = first ? 0.f : std::max(0.f, (wasT - logT) / dt - 10.f);      // only faster than a division change or Half Clock
        sT = std::exp(logT);

        // ---- LFO, chaos, arp ----
        float hz = s.rate;
        if (s.lfoSync)
        {
            static const float mult[8] = {8, 4, 2, 1, .5f, .25f, .125f, .0625f};
            hz = clampf(1.f / (sT * mult[std::min(7, int(clampf(s.rateNorm, 0, 1) * 8))]), .01f, 60);
        }
        lfoPh += hz * dt;
        const bool wrapped = lfoPh >= 1;
        lfoPh -= std::floor(lfoPh);
        const float sk = clampf(.5f + (s.skew - .5f) * .9f, .05f, .95f);
        const float p = lfoPh < sk ? .5f * lfoPh / sk : .5f + .5f * (lfoPh - sk) / (1 - sk);
        const float sine = std::sin(2 * kPi * p);
        const float sq = clampf(sine * 12, -1, 1);
        const float q = p + .25f - std::floor(p + .25f);
        const float tri = 1 - 4 * std::fabs(q - .5f);
        float per = s.shape < .5f ? lerp(sine, sq, s.shape * 2) : lerp(sq, tri, s.shape * 2 - 1);
        lorenz(clampf(hz, .02f, 40) * .75f * dt);
        const float chaos = clampf(lx / 17.f, -1, 1);
        lfo = lerp(per, chaos, s.chaos);
        float octaves;
        if (s.arp == ArpOff) octaves = lfo * std::pow(s.depth, 2.2f) * 1.1f;
        else
        {
            static const float oct[3] = {-12, 0, 12}, o5[5] = {-12, -5, 0, 7, 12}, fifths[5] = {-14, -7, 0, 7, 14}, fourths[5] = {-10, -5, 0, 5, 10};
            const float v = clampf(lfo * std::min(1.f, s.depth * 2), -1, 1);
            float st;
            if (s.arp == ArpGlitch)
            {
                if (wrapped || first) for (float& g : glitch) { static const float pool[10] = {-12, -7, -5, -2, 0, 3, 5, 7, 12, 19}; g = pool[int(rng.uni() * 9.999f)]; }
                st = s.depth > .001f ? glitch[std::min(15, int((v + 1) * 8))] : 0;
            }
            else
            {
                const float* t = s.arp == ArpOct ? oct : s.arp == ArpOct5 ? o5 : s.arp == Arp5 ? fifths : fourths;
                const int count = s.arp == ArpOct ? 3 : 5;
                st = t[std::max(0, std::min(count - 1, int(std::floor((v + 1) * .5f * (count - 1) + .5f))))];
            }
            octaves = st / 12.f;
        }
        sm(sArp, octaves, s.arp == ArpOff ? .001f : .0025f);
        const float modOct = s.arp == ArpOff ? octaves : sArp;

        // ---- wow and bends on the clock ----
        wow += dt * .9f; wow -= std::floor(wow);
        float bendOct = sAge * .006f * std::sin(2 * kPi * wow);
        if (skipLeft > 0) skipLeft -= kChunk;
        else if (s.skip > 0 && rng.uni() < s.skip * s.skip * dt * 9) skipLeft = int(sr * (.04f + .25f * rng.uni()));
        if (skipLeft > 0 && s.skip > 0) bendOct -= s.gear == Half ? 1.f : s.gear == Third ? 1.585f : 2.f;
        bendOct -= sStarve * clampf(duckEnv * 4, 0, 1) * .5f;
        if (stuckLeft > 0) stuckLeft -= kChunk;
        else if (s.stuck > 0 && rng.uni() < s.stuck * dt * 4) stuckLeft = int(sr * (.08f + .5f * s.stuck * rng.uni()));
        if (dropLeft > 0) dropLeft -= kChunk;
        else if (s.rust > 0 && rng.uni() < s.rust * dt * 7) dropLeft = int(sr * (.004f + .05f * rng.uni()));
        const float total = modOct + bendOct;

        // ---- spread ----
        const float pp = clampf((s.spread - .5f) * 2, 0, 1);
        sm(sPing, pp, .03f);
        sm(sOff, .031f * clampf(s.spread * 2, 0, 1) * (1 - pp), .2f);

        // ---- mod matrix ----
        sm(sFilt, clampf(s.filter + s.modFilter * lfo, -1, 1), .045f);
        const float filt = sFilt;
        const float color = clampf(s.color + s.modColor * lfo * .5f, 0, 1);
        const float mix = clampf(s.mix + s.modMix * lfo * .5f, 0, 1);

        // ---- swell and hold ----
        const bool swelling = s.holding && s.holdMode == Swell;
        swell = swelling ? std::min(1.f, first ? 1.f : swell + dt / std::max(.008f, s.swellTime)) : std::max(0.f, swell - dt / .03f);
        const float kn = clampf(s.feedback + s.modFeedback * lfo * .4f, 0, 1);
        const float g = lerp(fbGain(kn), fbGain(s.swellTo), swell * swell * (3 - 2 * swell));
        const float wasFb = sFb, wasOn = sOn, wasDry = sDry, wasWet = sWet, wasTrim = sTrim, wasTrails = sTrails, wasPreIn = preIn, wasPreOut = preOut, wasLine = sLineG, wasMake = sLineM, wasLp = sLp, wasHp = sHp;
        const float lpAmt = clampf((-filt - .02f) / .98f, 0, 1), hpAmt = clampf((filt - .02f) / .98f, 0, 1);
        sLp = clampf(lpAmt * 8, 0, 1); sHp = clampf(hpAmt * 8, 0, 1);
        sm(sFb, g, .015f);
        const bool held = s.holding && s.holdMode == Hold;
        keepTo = held ? 1.f : 0.f;

        // ---- levels ----
        sm(sColor, color, .02f);
        sPreG = colorPre(sColor); sPreM = tab(preMake, sColor);
        sLineG = colorLine(sColor); sLineM = tab(lineMake, sColor);
        const float slope = std::pow(1 + kBias * kBias, -1.5f);
        preIn = sPreG; preOut = sPreM / (sPreG * slope);
        // Norm: the dry stays put and the echoes come up under it; past noon both give way so the pair never gets louder than
        // what went in (the house rule). Pan: an equal-power crossfade.
        const float wn = std::pow(mix, 1.35f), trimBoth = 1.f / std::sqrt(1.f + wn * wn);
        const float dryG = s.panMix ? std::cos(mix * kPi * .5f) : trimBoth;
        const float wetG = s.panMix ? std::sin(mix * kPi * .5f) : wn * trimBoth;
        howl = sFb >= .925f || s.holding;                                 // endless, runaway and held loops are left alone
        sm(sDry, dryG, .025f); sm(sWet, wetG, .025f); sm(sTrim, s.trim, .015f);
        sm(sOn, s.engage ? 1.f : 0.f, .008f);
        if (!s.engage && sOn < 1e-4f) sOn = 0;
        if (s.engage && sOn > .9999f) sOn = 1;
        sm(sTrails, s.trails ? 1.f : 0.f, .01f);
        // every gain runs to its new value sample by sample (no steps at the control rate)
        sm(sDuck, clampf(s.duck, 0, 1), .008f); sm(sStarve, clampf(s.starve, 0, 1), .008f); sm(sBleed, clampf(s.bleed, 0, 1), .008f);
        sm(sRust, clampf(s.rust, 0, 1), .008f); sm(sFlip, clampf(s.flip, 0, 1), .008f); sm(sAge, clampf(s.age, 0, 1), .008f);
        sm(sLowLog, std::log(clampf(s.lowCut, 8, 1000)), .012f);
        const float wasDuck = aNow[0], wasStarve = aNow[1], wasBleed = aNow[2], wasRust = aNow[3], wasFlip = aNow[4], wasAge = aNow[5], wasLow = aNow[6];
        const float lowA = 1 - std::exp(-2 * kPi * std::exp(sLowLog) / sr);
        aNow[0] = sDuck; aNow[1] = sStarve; aNow[2] = sBleed; aNow[3] = sRust; aNow[4] = sFlip; aNow[5] = sAge; aNow[6] = lowA;
        const float to[kRamps] = {sFb, sOn, sDry, sWet, sTrim, sTrails, preIn, preOut, sLineG, sLineM, sLp, sHp, sDuck, sStarve, sBleed, sRust, sFlip, sAge, lowA};
        const float was[kRamps] = {wasFb, wasOn, wasDry, wasWet, wasTrim, wasTrails, wasPreIn, wasPreOut, wasLine, wasMake, wasLp, wasHp, wasDuck, wasStarve, wasBleed, wasRust, wasFlip, wasAge, wasLow};
        for (int k = 0; k < kRamps; k++) { ramp[k] = first ? to[k] : was[k]; rampStep[k] = first ? 0 : (to[k] - was[k]) / kChunk; }

        // ---- clock and filters ----
        for (int c = 0; c < 2; c++)
        {
            Line& l = line[c];
            const float T = sT * (c ? 1 + sOff : 1.f);
            const float clk = kBuckets / T;                                   // samples a second, without modulation
            const float top = std::min(16000.f, .45f * sr);
            const float fcA = std::min(top, clk * (s.half ? .72f : .48f));
            const float fcR = std::min(top, clk * (s.half ? .60f : .49f)) / (1 + 3.f * sweep);
            // the filters' own delay is taken off the chips, so the echo lands on the beat
            const float gd = (2.613f / fcA + 3.864f / fcR) / (2 * kPi);
            // + up to 0.4 ms: the compander pulls a note a little earlier at every pass, so the first repeat is that much late
            const float oneTick = clampf((kBuckets / (T * sr) - .5f) * 4, 0, 1) * T / kBuckets;      // the output ramp's delay
            const float Tc = std::max(T - std::min(gd, T * .3f) - oneTick - 1.5f / sr + std::min(.0004f, T * .0009f), .003f);
            float ratio = kBuckets / Tc * std::exp2(total) / sr;
            ratio = clampf(ratio, .01f, 64);
            ratioStep[c] = first ? 0 : (ratio - ratioNow[c]) / kChunk;
            if (first) ratioNow[c] = ratio;
            const float ga = warp(fcA), gr = warp(fcR);
            l.aa1.set(ga, .5412f); l.aa2.set(ga, 1.3066f);
            l.rc1.set(gr, .5176f); l.rc2.set(gr, .7071f); l.rc3.set(gr, 1.9319f);
            l.lpf.set(warp(14000.f * std::pow(300.f / 14000.f, lpAmt)), .707f);
            l.hpf.set(warp(25.f * std::pow(2200.f / 25.f, hpAmt)), .707f);
        }
    }

    float preamp(int c, float x, float gainIn, float gainOut)
    {
        float u, v;
        line[c].os.up(x, u, v);
        u = shape(gainIn * u, kBias) * gainOut;
        v = shape(gainIn * v, kBias) * gainOut;
        const float y = line[c].os.down(u, v);
        line[c].dc += (y - line[c].dc) * (25.f / sr);          // the coupling capacitor (asymmetry leaves DC)
        return y - line[c].dc;
    }

    void run(const Settings& s, const float* inL, const float* inR, float* outL, float* outR, int n)
    {
        const bool bypassed = sOn == 0 && sTrails < 1e-4f && ramp[1] == 0;
        if (bypassed)
        {
            if (!cleared) { line[0].clear(); line[1].clear(); inGate = 0; cleared = true; }
            for (int i = 0; i < n; i++)
            {
                const float a = inL[i], b = inR[i];
                // the preamps keep listening (unheard), so switching back on does not start their filters from nothing
                const float in[2] = {a > -8 && a < 8 ? a : 0.f, b > -8 && b < 8 ? b : 0.f};
                for (int c = 0; c < 2; c++) preamp(c, in[c], preIn, preOut);
                outL[i] = a; outR[i] = b;
            }
            return;
        }
        cleared = false;
        const float aDuckUp = 1 - std::exp(-1.f / (.004f * sr)), aDuckDn = 1 - std::exp(-1.f / (.22f * sr));
        const float ref = .2f;
        const float aEv = 1 - std::exp(-1.f / (.0007f * sr));
        for (int i = 0; i < n; i++)
        {
            float x[2] = {inL[i], inR[i]};
            const float raw[2] = {x[0], x[1]};
            for (float& v : x) v = v > -8 && v < 8 ? v : 0.f;

            const float a = std::max(std::fabs(x[0]), std::fabs(x[1]));
            duckEnv += (a > duckEnv ? aDuckUp : aDuckDn) * (a - duckEnv);
            float duck = 1;
            // the governor: stacked repeats may not end up louder than what is being played
            const float p2 = .5f * (x[0] * x[0] + x[1] * x[1]);
            if (p2 > 1e-6f) inPow += (p2 > inPow ? aGovUp : aGovDn * .15f) * (p2 - inPow);
            const float room = !howl && wetPow > .9f * inPow && inPow > 1e-7f ? std::sqrt(.9f * inPow / wetPow) : 1.f;
            gov += (room < gov ? aGovUp : aGovDn) * (room - gov);
            duck *= gov;
            float cur[kRamps];
            for (int k = 0; k < kRamps; k++) { ramp[k] += rampStep[k]; cur[k] = ramp[k]; }
            if (cur[1] < 1e-4f && sOn == 0) cur[1] = ramp[1] = 0;
            duck *= 1 - cur[12] * clampf(duckEnv * 7, 0, 1) * .94f;
            const float starve = cur[13], bleed = cur[14], rust = cur[15], flip = cur[16], age = cur[17], aLow = cur[18];
            const float hiss = .00006f + age * age * .006f;
            // bend events fade in and out (two smoothers in a row: no corner) instead of switching
            auto glide = [aEv](float* z, float to) { z[0] += (to - z[0]) * aEv; z[1] += (z[0] - z[1]) * aEv; return z[1]; };
            const float stick = glide(stickZ, stuckLeft > 0 && s.stuck > 0 ? 1.f : 0.f);
            const float drop = glide(dropZ, dropLeft > 0 && s.rust > 0 ? 1.f : 0.f);
            keep += clampf(keepTo - keep, -1.f / (.012f * sr), 1.f / (.012f * sr));
            inGate += clampf((s.engage && !(keepTo > 0) ? 1.f : 0.f) - inGate, -1.f / (.012f * sr), 1.f / (.012f * sr));

            float pre[2], wet[2];
            for (int c = 0; c < 2; c++) pre[c] = preamp(c, x[c], cur[6], cur[7]);

            const float mono = .5f * (pre[0] + pre[1]);
            const float fbL = line[0].fb, fbR = line[1].fb;
            for (int c = 0; c < 2; c++)
            {
                Line& l = line[c];
                float in = lerp(pre[c], c ? 0.f : mono, sPing) * inGate;
                float back = lerp(c ? fbR : fbL, c ? fbL : fbR, sPing);
                back = lerp(back, -(c ? fbL : fbR), flip);
                float v = in + back * cur[0];
                v = ceiling(v * cur[8], kKnee, kRoom) / cur[8];
                v = l.aa2.lp(l.aa1.lp(v + 1e-20f));
                { const float a2 = std::fabs(v); l.envC += (a2 > l.envC ? aAtt : aRel) * (a2 - l.envC); }
                v *= std::sqrt(ref / std::max(std::max(l.envC, .5f * std::fabs(v)), 2e-5f));

                ratioNow[c] += ratioStep[c];
                float y = l.chips(v, ratioNow[c], std::max(keep, std::min(1.f, stick)), rng.bi() * hiss);
                if (bleed > 1e-5f || age > 1e-5f)                              // the clock leaks into the output
                {
                    const float wh = l.phase < .5f ? 1.f : -1.f;
                    y += wh * (bleed * bleed * .09f + age * .004f) * (.3f + std::min(1.f, l.envE * 3));
                }

                y = l.rc3.lp(l.rc2.lp(l.rc1.lp(y)));
                { const float a2 = std::fabs(y); l.envE += (a2 > l.envE ? aAtt : aRel) * (a2 - l.envE); }
                y *= std::min(l.envE / ref * (1 + starve * .5f * clampf(duckEnv * 4, 0, 1) - bleed * .15f), 8.f);

                const float lo = l.lpf.lp(y);
                y += (lo - y) * cur[10];
                const float hi = l.hpf.hp(y);
                y += (hi - y) * cur[11];
                l.lcut += aLow * (y - l.lcut);
                y -= l.lcut;
                if (!(std::fabs(y) < 8)) { y = 0; l.clear(); }
                l.fb = y;

                float o = y * cur[9];
                o *= 1 - drop * rust * .95f;
                wet[c] = o;
            }
            {
                const float wp = .5f * (wet[0] * wet[0] + wet[1] * wet[1]) * cur[3] * cur[3];
                wetPow += (wp > wetPow ? aGovUp : aGovDn) * (wp - wetPow);
            }
            if (rust > 1e-5f)
            {
                if (rng.uni() < rust * 25.f / sr) crackle = rng.bi() * rust * .3f;
                crackle *= .97f;
                const float c = glide(crackZ, crackle) * 2.f * clampf(duckEnv * 6 + .15f, 0, 1);
                wet[0] += c; wet[1] += c;
            }

            // Engage off + Trails: the preamp stays, the dry is at unity, the repeats ring out.
            // Engage off without Trails: the input, bit for bit.
            const float dry = lerp(1.f, cur[2], cur[1]), w = cur[3] * duck, blend = std::max(cur[1], cur[5]);
            for (int c = 0; c < 2; c++)
            {
                const float proc = ceiling((pre[c] * dry + wet[c] * w) * lerp(1.f, cur[4], cur[1]), .74f, .14f);
                const float out = x[c] + (proc - x[c]) * blend;
                (c ? outR : outL)[i] = blend == 0 ? raw[c] : out;
            }
        }
    }

    static constexpr float kKnee = .34f, kRoom = .42f;
    static constexpr int kRamps = 19;
    float ramp[kRamps]{}, rampStep[kRamps]{}, preIn = 1, preOut = 1, sFilt = 0;

    Line line[2];
    Rng rng;
    float sr = 44100, aAtt = 0, aRel = 0, aGovUp = 0, aGovDn = 0, inPow = 0, wetPow = 0, gov = 1;
    bool howl = false;
    float preMake[65]{}, lineMake[65]{};
    float logT = 0, sT = .375f, sOff = 0, sPing = 0, sFb = 0, sColor = 0, sPreG = 1, sPreM = 1, sLineG = 1, sLineM = 1;
    float sDry = 1, sWet = 0, sTrim = 1, sOn = 1, sTrails = 0, sLp = 0, sHp = 0, sArp = 0;
    float ratioNow[2]{1, 1}, ratioStep[2]{0, 0};
    float sDuck = 0, sStarve = 0, sBleed = 0, sRust = 0, sFlip = 0, sAge = 0, sLowLog = 2.5f, aNow[7]{};
    float stickZ[2]{}, dropZ[2]{}, crackZ[2]{}, sweep = 0;
    float lfoPh = 0, lfo = 0, lx = .9f, ly = 1.2f, lz = 21, wow = 0;
    float glitch[16]{};
    float duckEnv = 0, swell = 0, keep = 0, keepTo = 0, inGate = 1, crackle = 0;
    int silentFor = 0, skipLeft = 0, stuckLeft = 0, dropLeft = 0, tick = 0;
    bool snapped = false, cleared = false;
};

}  // namespace spz
