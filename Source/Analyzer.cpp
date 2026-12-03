#include "Analyzer.h"
#include <algorithm>
#include <cmath>

namespace tl
{
namespace
{
constexpr int kOrder = 10;
constexpr int kSize = 1 << kOrder;      // FFT de detección
constexpr int kHop = 256;
constexpr int kFeatOrder = 11;
constexpr int kFeatSize = 1 << kFeatOrder; // FFT de características
constexpr int kBands = 24;
constexpr float kPi = 3.14159265f;
constexpr float kTwoPi = 6.2831853f;

using Spec = std::array<float, kBands>;

struct Hit
{
    int start = 0;
    int length = 0;
    int type = Other;
    Spec spec {};
};

struct Features
{
    float band[6] {};
    float centroid = 0.f, flatness = 1.f, decay = 0.f;
    Spec spec {};
};

struct Cluster
{
    int type = Other;
    std::vector<int> members;
    Spec sum {};
};

inline bool isCancelled (const Control& c) { return c.cancelled && c.cancelled(); }
inline void report (const Control& c, float p) { if (c.progress) c.progress (p); }

//==============================================================================
// 1) Detección de golpes: flujo espectral + umbral adaptativo
std::vector<int> detectOnsets (const std::vector<float>& x, double sr, float sens, const Control& ctl)
{
    const int n = (int) x.size();
    if (n < kSize * 4)
        return {};

    juce::dsp::FFT fft (kOrder);
    std::vector<float> win ((size_t) kSize), buf ((size_t) kSize * 2);
    for (int i = 0; i < kSize; ++i)
        win[(size_t) i] = 0.5f - 0.5f * std::cos (kTwoPi * (float) i / (float) (kSize - 1));

    const int frames = (n - kSize) / kHop + 1;
    const int minBin = std::max (1, (int) (40.0 * kSize / sr));
    const int maxBin = std::min (kSize / 2 - 1, (int) (12000.0 * kSize / sr));

    std::vector<float> prev ((size_t) kSize / 2 + 1, 0.f), flux ((size_t) frames, 0.f);

    for (int f = 0; f < frames; ++f)
    {
        if ((f & 511) == 0)
        {
            if (isCancelled (ctl)) return {};
            report (ctl, 0.4f * (float) f / (float) frames);
        }

        const float* src = x.data() + (size_t) f * kHop;
        for (int i = 0; i < kSize; ++i)
            buf[(size_t) i] = src[i] * win[(size_t) i];
        std::fill (buf.begin() + kSize, buf.end(), 0.f);
        fft.performFrequencyOnlyForwardTransform (buf.data());

        float sum = 0.f;
        int rising = 0;
        for (int b = minBin; b <= maxBin; ++b)
        {
            const float v = std::log1p (20.f * buf[(size_t) b]);
            const float d = v - prev[(size_t) b];
            if (d > 0.f) { sum += d; ++rising; }
            prev[(size_t) b] = v;
        }

        if (f > 0)
        {
            const float broad = (float) rising / (float) (maxBin - minBin + 1);
            flux[(size_t) f] = sum * (0.4f + broad); // favorece eventos de banda ancha (percusión)
        }
    }

    std::vector<float> sorted (flux);
    const size_t k95 = (size_t) ((double) sorted.size() * 0.95);
    std::nth_element (sorted.begin(), sorted.begin() + (long) k95, sorted.end());
    const float p95 = sorted[k95];
    if (p95 <= 1e-6f)
        return {};

    std::vector<double> cs ((size_t) frames + 1, 0.0);
    for (int i = 0; i < frames; ++i)
        cs[(size_t) i + 1] = cs[(size_t) i] + flux[(size_t) i];

    const int W = 16;
    const float minRel = juce::jmap (sens, 0.45f, 0.10f);
    const float mult = 1.1f + (1.f - sens) * 1.4f;
    const int minDist = std::max (1, (int) std::ceil (0.04 * sr / kHop));

    std::vector<int> peaks;
    for (int f = 1; f < frames - 1; ++f)
    {
        const float v = flux[(size_t) f];
        if (! (v > flux[(size_t) f - 1] && v >= flux[(size_t) f + 1])) continue;
        if (v / p95 < minRel) continue;

        const int a = std::max (0, f - W), b = std::min (frames, f + W + 1);
        const float mean = (float) ((cs[(size_t) b] - cs[(size_t) a]) / (double) (b - a));
        if (v < mean * mult) continue;

        if (! peaks.empty() && f - peaks.back() < minDist)
        {
            if (v > flux[(size_t) peaks.back()]) peaks.back() = f;
            continue;
        }
        peaks.push_back (f);
    }

    // Refinar la posición al ataque real (primera diferencia)
    std::vector<int> onsets;
    const int minGap = (int) (0.02 * sr);
    for (int f : peaks)
    {
        const int a = std::max (1, f * kHop + 128);
        const int b = std::min (n - 1, f * kHop + 1280);
        if (b <= a) continue;

        float m = 0.f;
        for (int i = a; i <= b; ++i)
            m = std::max (m, std::abs (x[(size_t) i] - x[(size_t) i - 1]));
        if (m <= 1e-6f) continue;

        int s = a;
        for (int i = a; i <= b; ++i)
            if (std::abs (x[(size_t) i] - x[(size_t) i - 1]) > 0.25f * m) { s = i; break; }

        s = std::max (0, s - 24);
        if (! onsets.empty() && s - onsets.back() < minGap) continue;
        onsets.push_back (s);
    }
    return onsets;
}

//==============================================================================
// 2) Características y clasificación
Features computeFeatures (const std::vector<float>& x, int start, int hitLen, double sr,
                          juce::dsp::FFT& fft, std::vector<float>& buf)
{
    Features F;
    const int n = (int) x.size();
    std::fill (buf.begin(), buf.end(), 0.f);

    const int avail = std::max (0, std::min ({ kFeatSize, hitLen, n - start }));
    for (int i = 0; i < avail; ++i)
    {
        float w = 1.f;
        if (i >= kFeatSize / 2)
            w = 0.5f + 0.5f * std::cos (kPi * (float) (i - kFeatSize / 2) / (float) (kFeatSize / 2));
        if (avail < kFeatSize && i >= avail - 64)
            w *= (float) (avail - i) / 64.f;
        buf[(size_t) i] = x[(size_t) (start + i)] * w;
    }
    fft.performFrequencyOnlyForwardTransform (buf.data());

    const int nb = kFeatSize / 2;
    const double binHz = sr / (double) kFeatSize;
    static const double edges[7] = { 20, 100, 250, 800, 3000, 7000, 16000 };
    const double hi = std::min (16000.0, 0.45 * sr);

    double bandE[6] = {}, total = 0, cw = 0, lsum = 0, asum = 0, specE[kBands] = {};
    int cnt = 0;

    for (int b = 1; b < nb; ++b)
    {
        const double f = b * binHz;
        const double P = (double) buf[(size_t) b] * (double) buf[(size_t) b];

        if (f >= 20 && f < 16000)
        {
            for (int k = 0; k < 6; ++k)
                if (f >= edges[k] && f < edges[k + 1]) { bandE[k] += P; break; }
            total += P;
            cw += f * P;
        }
        if (f >= 200 && f <= 12000) { lsum += std::log (P + 1e-10); asum += P + 1e-10; ++cnt; }
        if (f >= 40 && f < hi)
        {
            int k = (int) (std::log (f / 40.0) / std::log (hi / 40.0) * kBands);
            specE[juce::jlimit (0, kBands - 1, k)] += P;
        }
    }

    for (int k = 0; k < 6; ++k) F.band[k] = (float) (bandE[k] / (total + 1e-12));
    F.centroid = (float) (cw / (total + 1e-12));
    if (cnt > 0) F.flatness = (float) (std::exp (lsum / cnt) / (asum / cnt));

    // Espectro log (centrado y normalizado -> correlación de Pearson)
    double v[kBands], vmax = -1e30, mean = 0;
    for (int k = 0; k < kBands; ++k) { v[k] = std::log (specE[k] + 1e-12); vmax = std::max (vmax, v[k]); }
    for (int k = 0; k < kBands; ++k) { v[k] = std::max (v[k], vmax - 8.0); mean += v[k]; }
    mean /= kBands;
    double norm = 0;
    for (int k = 0; k < kBands; ++k) { v[k] -= mean; norm += v[k] * v[k]; }
    norm = std::sqrt (norm) + 1e-12;
    for (int k = 0; k < kBands; ++k) F.spec[(size_t) k] = (float) (v[k] / norm);

    // Decaimiento: tiempo hasta caer 20 dB desde el pico
    const int hs = std::max (1, (int) (0.002 * sr));
    const int segMax = std::max (0, std::min ({ hitLen, (int) (1.5 * sr), n - start }));
    const int nBlocks = segMax / hs;
    F.decay = (float) segMax / (float) sr;
    if (nBlocks >= 2)
    {
        std::vector<float> env ((size_t) nBlocks);
        for (int j = 0; j < nBlocks; ++j)
        {
            double e = 0;
            for (int i = 0; i < hs; ++i) { const float s = x[(size_t) (start + j * hs + i)]; e += (double) s * s; }
            env[(size_t) j] = (float) std::sqrt (e / hs);
        }
        int peakIdx = 0;
        const int look = std::min (nBlocks, 15);
        for (int j = 1; j < look; ++j) if (env[(size_t) j] > env[(size_t) peakIdx]) peakIdx = j;
        const float pv = env[(size_t) peakIdx];
        for (int j = peakIdx + 1; j < nBlocks; ++j)
            if (env[(size_t) j] < 0.1f * pv) { F.decay = (float) (j * hs) / (float) sr; break; }
    }
    return F;
}

int classify (const Features& f)
{
    const float low = f.band[0] + f.band[1];     // 20-250
    const float lowMid = f.band[2];              // 250-800
    const float mid = f.band[3];                 // 800-3k
    const float hiMid = f.band[4];               // 3k-7k
    const float hi = f.band[5];                  // 7k-16k

    if (low > 0.55f && f.centroid < 400.f)
        return Kick;

    if ((hiMid + hi) > 0.6f && f.centroid > 4500.f && (low + lowMid) < 0.2f)
    {
        if (f.decay < 0.14f) return Hat;
        if (f.decay < 0.7f)  return OpenHat;
        return Cymbal;
    }

    if ((low + lowMid) > 0.6f && f.centroid < 1500.f && f.flatness < 0.05f)
        return Tom;

    if ((low + lowMid) > 0.15f && f.centroid > 800.f && f.centroid < 8000.f)
        return Snare;

    if ((mid + hiMid) > 0.45f && f.decay < 0.5f)
        return Clap;

    return Perc;
}

//==============================================================================
// 3) Aislamiento del one-shot: alinear, apilar y quedarse con la mediana
int bestShift (const std::vector<float>& x, int refStart, int start)
{
    constexpr int W = 1024, R = 48;
    const int n = (int) x.size();
    if (refStart + W >= n) return 0;
    double best = -1e30;
    int bs = 0;
    for (int s = -R; s <= R; ++s)
    {
        const int st = start + s;
        if (st < 0 || st + W >= n) continue;
        double sum = 0;
        for (int i = 0; i < W; ++i) sum += (double) x[(size_t) (refStart + i)] * x[(size_t) (st + i)];
        if (sum > best) { best = sum; bs = s; }
    }
    return bs;
}

std::shared_ptr<Sample> isolate (const juce::AudioBuffer<float>& audio, const std::vector<float>& mono,
                                 const std::vector<Hit>& hits, const std::vector<int>& members,
                                 int type, double sr)
{
    static const float maxSec[NumTypes] = { 0.6f, 0.35f, 0.3f, 0.12f, 0.7f, 0.7f, 0.3f, 1.4f, 0.5f };
    const int n = (int) mono.size();
    const int outCh = std::min (audio.getNumChannels(), 2);
    const int maxLen = (int) (maxSec[type] * sr);

    std::vector<int> pick;
    const size_t cap = 32;
    if (members.size() <= cap) pick = members;
    else for (size_t i = 0; i < cap; ++i) pick.push_back (members[i * members.size() / cap]);

    struct Seg { int start, len; float gain; };
    std::vector<Seg> segs;
    const int refStart = hits[(size_t) pick[0]].start;

    for (int h : pick)
    {
        const Hit& hit = hits[(size_t) h];
        const int shift = (h == pick[0]) ? 0 : bestShift (mono, refStart, hit.start);
        const int st = std::max (0, hit.start + shift);
        const int len = std::min ({ maxLen, hit.length, n - st });
        if (len < 64) continue;

        const int g = std::min (len, (int) (0.02 * sr));
        double e = 0;
        for (int i = 0; i < g; ++i) e += (double) mono[(size_t) (st + i)] * mono[(size_t) (st + i)];
        const float rms = (float) std::sqrt (e / g);
        if (rms < 1e-4f) continue;
        segs.push_back ({ st, len, 0.1f / rms });
    }
    if (segs.empty()) return nullptr;

    const int need = std::max (1, ((int) segs.size() + 2) / 3);
    std::vector<int> lens;
    for (auto& s : segs) lens.push_back (s.len);
    std::sort (lens.begin(), lens.end(), std::greater<int>());
    const int effLen = lens[(size_t) need - 1];

    auto out = std::make_shared<Sample>();
    out->sampleRate = sr;
    out->data.setSize (outCh, effLen);
    std::vector<float> vals;
    vals.reserve (segs.size());

    for (int ch = 0; ch < outCh; ++ch)
    {
        const float* src = audio.getReadPointer (ch);
        float* dst = out->data.getWritePointer (ch);
        for (int pos = 0; pos < effLen; ++pos)
        {
            vals.clear();
            for (auto& s : segs)
                if (s.len > pos) vals.push_back (src[s.start + pos] * s.gain);

            float v = 0.f;
            const size_t m = vals.size();
            if (m == 1) v = vals[0];
            else if (m == 2) v = 0.5f * (vals[0] + vals[1]);
            else if (m > 2)
            {
                std::nth_element (vals.begin(), vals.begin() + (long) (m / 2), vals.end());
                v = vals[m / 2];
            }
            dst[pos] = v;
        }
    }

    const float peak = out->data.getMagnitude (0, effLen);
    if (peak < 1e-5f) return nullptr;
    out->data.applyGain (1.f / peak);

    // Recortar cola por debajo de -60 dB
    int last = effLen - 1;
    while (last > 0)
    {
        bool loud = false;
        for (int ch = 0; ch < outCh; ++ch)
            if (std::abs (out->data.getSample (ch, last)) > 0.001f) { loud = true; break; }
        if (loud) break;
        --last;
    }
    const int newLen = std::max (64, std::min (effLen, last + 1 + (int) (0.005 * sr)));
    out->data.setSize (outCh, newLen, true, false, false);

    const int fade = std::min (newLen / 4, (int) (0.008 * sr));
    for (int ch = 0; ch < outCh; ++ch)
    {
        float* d = out->data.getWritePointer (ch);
        for (int i = 0; i < fade; ++i)
            d[newLen - 1 - i] *= (float) i / (float) fade;
    }
    out->data.applyGain (0.9f);
    return out;
}
} // namespace

//==============================================================================
bool analyse (const juce::AudioBuffer<float>& audio, double sr, float sens, const Control& ctl, AnalysisResult& out)
{
    const int n = audio.getNumSamples();
    const int nch = audio.getNumChannels();
    if (n <= 0 || nch <= 0) return false;

    std::vector<float> mono ((size_t) n, 0.f);
    for (int ch = 0; ch < nch; ++ch)
    {
        const float* s = audio.getReadPointer (ch);
        for (int i = 0; i < n; ++i) mono[(size_t) i] += s[i] / (float) nch;
    }

    // Forma de onda para el display
    const int np = 900;
    out.peaks.assign ((size_t) np, 0.f);
    float pmax = 1e-9f;
    for (int p = 0; p < np; ++p)
    {
        const int a = (int) ((juce::int64) p * n / np), b = (int) ((juce::int64) (p + 1) * n / np);
        float m = 0.f;
        for (int i = a; i < b; ++i) m = std::max (m, std::abs (mono[(size_t) i]));
        out.peaks[(size_t) p] = m;
        pmax = std::max (pmax, m);
    }
    for (auto& p : out.peaks) p /= pmax;
    out.seconds = (double) n / sr;

    const auto onsets = detectOnsets (mono, sr, sens, ctl);
    if (isCancelled (ctl)) return false;
    if (onsets.empty()) return true;

    // Características de cada golpe
    juce::dsp::FFT fft (kFeatOrder);
    std::vector<float> fbuf ((size_t) kFeatSize * 2);
    std::vector<Hit> hits;
    hits.reserve (onsets.size());

    for (size_t i = 0; i < onsets.size(); ++i)
    {
        if ((i & 63) == 0)
        {
            if (isCancelled (ctl)) return false;
            report (ctl, 0.4f + 0.3f * (float) i / (float) onsets.size());
        }
        Hit h;
        h.start = onsets[i];
        const int next = (i + 1 < onsets.size()) ? onsets[i + 1] : n;
        h.length = std::min (next - h.start, (int) (1.5 * sr));
        const Features F = computeFeatures (mono, h.start, h.length, sr, fft, fbuf);
        h.type = classify (F);
        h.spec = F.spec;
        hits.push_back (h);
    }

    // Agrupar golpes parecidos dentro de cada tipo
    std::vector<Cluster> clusters;
    for (size_t hi = 0; hi < hits.size(); ++hi)
    {
        int best = -1;
        float bestSim = 0.90f;
        for (size_t ci = 0; ci < clusters.size(); ++ci)
        {
            if (clusters[ci].type != hits[hi].type) continue;
            float dot = 0.f, nn = 0.f;
            for (int k = 0; k < kBands; ++k)
            {
                dot += hits[hi].spec[(size_t) k] * clusters[ci].sum[(size_t) k];
                nn += clusters[ci].sum[(size_t) k] * clusters[ci].sum[(size_t) k];
            }
            const float sim = dot / (std::sqrt (nn) + 1e-9f);
            if (sim > bestSim) { bestSim = sim; best = (int) ci; }
        }
        if (best < 0)
        {
            Cluster c;
            c.type = hits[hi].type;
            clusters.push_back (c);
            best = (int) clusters.size() - 1;
        }
        auto& c = clusters[(size_t) best];
        c.members.push_back ((int) hi);
        for (int k = 0; k < kBands; ++k) c.sum[(size_t) k] += hits[hi].spec[(size_t) k];
    }

    const size_t minMembers = hits.size() >= 12 ? 2 : 1;
    clusters.erase (std::remove_if (clusters.begin(), clusters.end(),
                                    [=] (const Cluster& c) { return c.members.size() < minMembers; }),
                    clusters.end());
    std::stable_sort (clusters.begin(), clusters.end(),
                      [] (const Cluster& a, const Cluster& b) { return a.members.size() > b.members.size(); });

    // Asignar a pads (mapa tipo Drum Rack: C1 kick, D1 snare, F#1 hat, A#1 open hat)
    static const int anchor[NumTypes] = { 0, 2, 3, 6, 10, 5, 1, 13, 14 };
    static const int overflow[16] = { 4, 7, 8, 9, 11, 12, 15, 14, 1, 13, 3, 5, 6, 10, 2, 0 };
    bool used[kNumPads] = {};
    int ordinal[NumTypes] = {};
    std::vector<int> unplaced;
    std::vector<int> slotOf (clusters.size(), -1);

    for (size_t ci = 0; ci < clusters.size(); ++ci)
    {
        const int t = clusters[ci].type;
        if (! used[anchor[t]]) { used[anchor[t]] = true; slotOf[ci] = anchor[t]; }
        else unplaced.push_back ((int) ci);
    }
    for (int ci : unplaced)
        for (int s : overflow)
            if (! used[s]) { used[s] = true; slotOf[(size_t) ci] = s; break; }

    for (size_t ci = 0; ci < clusters.size(); ++ci)
    {
        if (isCancelled (ctl)) return false;
        report (ctl, 0.7f + 0.3f * (float) ci / (float) std::max<size_t> (1, clusters.size()));

        const int slot = slotOf[ci];
        if (slot < 0) continue;
        auto smp = isolate (audio, mono, hits, clusters[ci].members, clusters[ci].type, sr);
        if (! smp) continue;

        const int t = clusters[ci].type;
        const int ord = ++ordinal[t];
        auto& pad = out.pads[(size_t) slot];
        pad.type = t;
        pad.name = juce::String (typeName (t)) + (ord > 1 ? " " + juce::String (ord) : juce::String());
        pad.sample = smp;
        pad.hits = (int) clusters[ci].members.size();
        ++out.soundCount;
    }

    for (auto& h : hits)
        out.marks.push_back ({ (double) h.start / (double) n, h.type });
    out.hitCount = (int) hits.size();
    report (ctl, 1.f);
    return true;
}
}
