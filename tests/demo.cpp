// Listening demos (own synthesised drum loop, 808, chords, bass line) through every program: build/demos/*.wav
#include "../src/Spellz.cpp"
#include <cstdio>
#include <string>
static void wav(const std::string& p, const std::vector<float>& l, const std::vector<float>& r)
{
    FILE* f = std::fopen(p.c_str(), "wb"); if (!f) return;
    const uint32_t n = uint32_t(l.size()), d = n * 4, v[11] = {0x46464952, 36 + d, 0x45564157, 0x20746d66, 16, 0x00020001, 44100, 176400, 0x00100004, 0x61746164, d};
    std::fwrite(v, 4, 11, f);
    for (uint32_t i = 0; i < n; i++) { int16_t s[2] = {int16_t(std::max(-1.f, std::min(1.f, l[i])) * 32767), int16_t(std::max(-1.f, std::min(1.f, r[i])) * 32767)}; std::fwrite(s, 2, 2, f); }
    std::fclose(f);
}
int main(int, char** a)
{
    const float sr = 44100, bpm = 90, q = 60 / bpm * sr;
    const size_t N = size_t(q * 16 + 4 * sr);
    std::vector<float> drums(N), bass808(N), chords(N), bass(N);
    uint32_t rng = 5; auto noise = [&] { rng = rng * 1664525u + 1013904223u; return float(int32_t(rng)) / 2147483648.f; };
    auto add = [&](std::vector<float>& o, float at, float len, auto fn) { const size_t s = size_t(at * q); for (size_t i = 0; i < size_t(len * sr) && s + i < N; i++) o[s + i] += fn(float(i) / sr); };
    static const float ch[4][4] = {{220, 261.63f, 329.63f, 392}, {174.61f, 220, 261.63f, 329.63f}, {146.83f, 220, 261.63f, 349.23f}, {164.81f, 207.65f, 293.66f, 392}};
    for (int bar = 0; bar < 4; bar++)
    {
        for (float k : {0.f, 1.75f, 2.5f}) { float ph = 0; add(drums, bar * 4 + k, .3f, [&](float t) { ph += (48 + 110 * std::exp(-t * 32)) / sr; return .55f * std::sin(6.2832f * ph) * std::exp(-t * 11); }); }
        for (float k : {1.f, 3.f}) add(drums, bar * 4 + k, .22f, [&](float t) { return .28f * noise() * std::exp(-t * 22) + .25f * std::sin(6.2832f * 190 * t) * std::exp(-t * 28); });
        for (int h = 0; h < 8; h++) { float z = 0; add(drums, bar * 4 + h * .5f + (h & 1 ? .06f : 0), .05f, [&](float t) { const float n = noise(), y = n - z; z = n; return .08f * y * std::exp(-t * 90); }); }
        static const float root[4] = {55, 43.65f, 36.71f, 41.2f};
        { float ph = 0; add(bass808, bar * 4, 1.6f, [&](float t) { ph += root[bar] * (1 + 1.5f * std::exp(-t * 30)) / sr; return .5f * std::tanh(1.8f * std::sin(6.2832f * ph)) * std::exp(-t * 1.8f) * std::min(1.f, t * 400); }); }
        for (float at : {0.f, 1.5f}) for (int v = 0; v < 4; v++) { const float f = ch[bar][v]; add(chords, bar * 4 + at + v * .02f, 1.4f, [&](float t) { return .10f * std::sin(6.2832f * f * t + 1.6f * std::exp(-t * 5) * std::sin(6.2832f * f * t)) * std::min(1.f, t * 300) * std::exp(-t * 2.6f); }); }
        static const float line[6] = {1, 1, 1.5f, 2, 1.335f, 1.5f}; static const float when[6] = {0, .75f, 1.5f, 2, 2.75f, 3.5f};
        for (int k = 0; k < 6; k++) { float ph = 0; add(bass, bar * 4 + when[k], .4f, [&](float t) { ph += root[bar] * 2 * line[k] / sr; const float saw = 2 * (ph - std::floor(ph)) - 1; return .22f * saw * std::exp(-t * 6) * std::min(1.f, t * 500) + .2f * std::sin(6.2832f * ph) * std::exp(-t * 4); }); }
    }
    static Spellz g; g.prepare(sr, 128);
    const int np = g.numPrograms();
    for (int i = 0; i < np; i++)
    {
        g.setProgram(i); const std::string pn = g.programName(i);
        g.prepare(sr, 128); g.reset();
        const std::vector<float>* src = &chords;
        if (pn == "Boom Bap Note" || pn == "Stamp Slap" || pn == "Preamp Only Heat" || pn == "Bent: Stamp Jam" || pn == "Triplet Run" || pn == "First Class") src = &drums;
        if (pn == "Dub Courier" || pn == "Bright Dub" || pn == "Crushed Letter" || pn == "Half Clock Haze" || pn == "Bent: Wrong Address") src = &bass;
        if (pn == "Long Distance" || pn == "Bent: Low Battery") src = &bass808;
        std::vector<float> in = *src;
        if (pn == "Init") for (size_t k = 0; k < N; k++) in[k] = k < N / 2 ? drums[k] : chords[k];
        std::vector<float> l(N), r(N);
        for (size_t at = 0; at + 128 <= N; at += 128)
        {
            if (pn == "Hold The Line" && at / 128 == size_t(q * 6 / 128)) g.set(22, 1);
            float* i2[2] = {&in[at], &in[at]}; float* o2[2] = {&l[at], &r[at]};
            mpc::ProcessContext c; c.inputs = i2; c.outputs = o2; c.numInputs = c.numOutputs = 2; c.numFrames = 128;
            c.transport.valid = c.transport.tempoValid = true; c.transport.bpm = bpm;
            g.process(c);
        }
        std::string f = pn; for (char& c : f) if (c == ':' || c == ' ') c = '-';
        wav(std::string(a[1]) + "/" + f + ".wav", l, r);
        float pk = 0; double e = 0, ei = 0; for (size_t k = 0; k < N; k++) { pk = std::max(pk, std::max(std::fabs(l[k]), std::fabs(r[k]))); e += .5 * (double(l[k]) * l[k] + double(r[k]) * r[k]); ei += double(in[k]) * in[k]; }
        std::printf("%-22s peak %.2f  out-in %+.1f dB\n", pn.c_str(), pk, 10 * std::log10(e / ei));
    }
}
