// The TAP / HOLD switch as the MPC drives it: quick taps, long presses, Sync, a project saved with the key down.
#include "../src/Spellz.cpp"
#include <cstdio>
static int fails = 0;
static void check(bool ok, const char* what) { std::printf("  %s  %s\n", ok ? "ok  " : "FAIL", what); if (!ok) ++fails; }
struct Rig
{
    Spellz g; std::vector<float> l; double bpm = 0;
    Rig() { g.prepare(48000, 128); set(pDepth, 0); set(pSpread, 0); set(pMix, 100); set(pFeedback, 0); set(pMixMode, 0); set(pTime, zoneMs(4)); }
    void set(int i, float v) { g.set(i, v); g.parameterChanged(i, v); }          // as the framework does for a write by the host
    void play(float sec, bool click = false)
    {
        for (int n = int(sec * 48000 / 128), k = 0; k < n; k++)
        {
            float a[128]{}, b[128]{}; if (click && k == 0) for (int i = 0; i < 48; i++) a[i] = b[i] = .3f * std::sin(3.14159f * i / 48);
            const float* in[] = {a, b}; float* out[] = {a, b};
            mpc::ProcessContext c; c.inputs = in; c.outputs = out; c.numInputs = c.numOutputs = 2; c.numFrames = 128; c.sampleRate = 48000;
            if (bpm > 0) { c.transport.valid = c.transport.tempoValid = true; c.transport.bpm = bpm; }
            g.process(c); l.insert(l.end(), a, a + 128);
        }
    }
    float echo() { play(2.f); l.clear(); play(2.2f, true); size_t k = 0; for (size_t i = 0; i < l.size(); i++) if (std::fabs(l[i]) > std::fabs(l[k])) k = i; return (float(k) - 24) / 48; }
    float loud(float sec) { l.clear(); play(sec); double e = 0; for (float v : l) e += double(v) * v; return float(std::sqrt(e / double(l.size()))); }
    void tapAt(float gap) { set(pTap, 1); play(.06f); set(pTap, 0); play(gap - .06f); }
    void quick(float gap) { set(pTap, 1); set(pTap, 0); play(gap); }             // over before the next block
};
static bool isMs(float a, float b) { std::printf("  %.1f ms (want %.1f)\n", a, b); return std::fabs(a - b) < 6; }
int main()
{
    std::printf("tap\n");
    { Rig q; q.set(pSync, TapTempo); q.play(.5f); for (int i = 0; i < 4; i++) q.tapAt(.4f); check(isMs(q.echo(), 400), "Sync Tap: four taps set the time"); }
    { Rig q; q.set(pSync, TapTempo); q.play(.5f); for (int i = 0; i < 4; i++) q.quick(.4f); check(isMs(q.echo(), 400), "taps that are over before the next block count"); }
    { Rig q; q.set(pSync, Free); q.play(.5f); for (int i = 0; i < 4; i++) q.quick(.4f); check(isMs(q.echo(), 400), "Sync Free: tapping works"); }
    { Rig q; q.bpm = 120; q.play(.5f); q.tapAt(3); check(q.g.getInt(pSync) == Clock, "Sync MPC (the default): one tap changes nothing");
      for (int i = 0; i < 4; i++) q.tapAt(.4f); check(q.g.getInt(pSync) == TapTempo && isMs(q.echo(), 400), "a second tap takes over: Sync goes to Tap");
      q.set(pSync, Clock); check(isMs(q.echo(), 500), "and MPC takes the project tempo back"); }
    { Rig q; q.bpm = 120; q.play(.5f); for (int i = 0; i < 3; i++) { q.set(pTap, 1); q.play(.8f); q.set(pTap, 0); q.play(.3f); } check(q.g.getInt(pSync) == Clock, "long presses are no tempo"); }
    std::printf("hold\n");
    for (int mode : {0, 1})
    {
        float got[2];
        for (int down : {0, 1})
        { Rig q; q.set(pSync, Free); q.set(pTime, 300); q.set(pHold, float(mode)); q.set(pFeedback, 40); q.set(pSwellTime, 20); q.play(.4f, true); if (down) q.set(pTap, 1); q.play(3.5f); got[down] = q.loud(1);
          if (down) { q.set(pTap, 0); q.play(8); check(q.loud(1) < .1f * got[1], "and dies when let go"); } }
        std::printf("  %s: %.6f left alone, %.6f held\n", mode ? "Hold" : "Swell", got[0], got[1]); check(got[1] > 5 * got[0] && got[1] > 1e-4f, "the key holds the repeats while it is down");
    }
    { Rig q; q.set(pSync, Free); q.set(pTime, 300); q.set(pHold, 1); q.set(pFeedback, 40); q.set(pTap, 1); q.g.reset(); q.play(.4f, true); q.play(8); check(q.loud(1) < 1e-4f, "a project saved with the key down does not hang"); }
    std::printf("the touch pad: the finger's place is the value\n");
    for (float at : {.05f, .3f, .95f})
    { Rig q; q.set(pSync, TapTempo); q.play(.5f); for (int i = 0; i < 4; i++) { q.set(pTouchX, .4f); q.set(pTouch, at); q.play(.05f); q.set(pTouch, at + .03f); q.play(.02f); q.set(pTouchX, 0); q.set(pTouch, 0); q.play(.33f); } check(isMs(q.echo(), 400), "taps count once each, wherever the finger lands"); }
    { float got[2]; for (int down : {0, 1}) { Rig q; q.set(pSync, Free); q.set(pTime, 300); q.set(pHold, 1); q.set(pFeedback, 40); q.play(.4f, true); if (down) q.set(pTouch, .1f); for (int i = 0; i < 20; i++) { if (down) q.set(pTouch, .1f + .03f * float(i % 5)); q.play(.2f); } got[down] = q.loud(1); }
      check(got[1] > 5 * got[0] && got[1] > 1e-4f, "a finger low on the key that wanders keeps holding"); }
    std::printf(fails ? "%d FAILED\n" : "all passed\n", fails);
    return fails ? 1 : 0;
}
