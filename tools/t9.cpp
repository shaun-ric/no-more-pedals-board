// Invalid audio never latches an output (README section 43). Before the fix, one NaN or infinity from any node
// went into the output limiter, whose envelope then stayed NaN for good; the hard clip after it turned every NaN
// into +0.98, a full-scale DC level, until the app restarted.
//
// A real Graph and a real OutputNode (with its juce::dsp::Limiter). A node writes one bad sample in block 10.
// Expected: no sample stuck at the clip, the output stays finite, the node's fault count is 1, it was reset once,
// and the guitar is back on the very next block.
#include "Core/Graph.h"
#include "Core/SampleGuard.h"
#include "Nodes/IoNodes.h"

#include <cmath>
#include <cstdio>
#include <limits>

struct In : Node
{
    In (ParamRegistry& r) : Node ("in", "in", "input", r, true) {}
    bool isInput() const override { return true; }
    int deviceInputChannel() const override { return 0; }
    void process (juce::AudioBuffer<float>&, int) override {}
};

// Passes audio through; in block `atBlock` it writes `value` into one sample. Counts its resets.
struct Bad : Node
{
    float value; int atBlock; int block = 0; int resets = 0;
    Bad (ParamRegistry& r, float v, int at) : Node ("bad", "Bad pedal", "test", r, true), value (v), atBlock (at) {}
    void process (juce::AudioBuffer<float>& b, int) override
    {
        if (block++ == atBlock)
            b.getWritePointer (0)[5] = value;
    }
    void onActivate() override { ++resets; }
};

static void runCase (const char* label, float value)
{
    ParamRegistry reg;
    Graph g (reg);
    auto bad = std::make_shared<Bad> (reg, value, 10);
    g.addNode (std::make_shared<In> (reg));
    g.addNode (bad);
    g.addNode (std::make_shared<OutputNode> ("out", "Out", reg, true, 0.0f));
    g.connect ("in", "bad");
    g.connect ("bad", "out");

    const int n = 128, blocks = 3750;   // 10 s at 48 kHz
    g.prepare (48000.0, n);
    juce::String err;
    if (! g.commit (err)) { std::printf ("%s: commit failed %s\n", label, err.toRawUTF8()); return; }

    long stuck = 0;
    bool finite = true, resumed = false;
    double phase = 0.0;

    for (int b = 0; b < blocks; ++b)
    {
        float in[n], out[n] = {};
        for (int i = 0; i < n; ++i) { in[i] = 0.1f * (float) std::sin (phase); phase += 2.0 * 3.14159265 * 220.0 / 48000.0; }
        const float* ins[1] = { in };
        float* outs[1] = { out };
        g.process (ins, 1, outs, 1, n);

        float peak = 0.0f;
        for (int i = 0; i < n; ++i)
        {
            if (! std::isfinite (out[i])) finite = false;
            if (std::abs (out[i]) >= 0.979f) ++stuck;
            peak = std::max (peak, std::abs (out[i]));
        }
        if (b == 11 && peak > 0.01f)   // the block straight after the faulty one
            resumed = true;
    }

    // resets: once at start (the node starts switched on), once after the fault.
    std::printf ("%s: stuck %ld finite %d faults %u resets %d resumed %d\n",
                 label, stuck, (int) finite, bad->faultCount(), bad->resets - 1, (int) resumed);
}

int main()
{
    runCase ("nan", std::numeric_limits<float>::quiet_NaN());
    runCase ("inf", std::numeric_limits<float>::infinity());
    runCase ("huge", 1.0e30f);

    // The output's own guard, with no graph in front of it: a NaN handed straight to the OutputNode.
    {
        ParamRegistry reg;
        OutputNode out ("out", "Out", reg, true, 0.0f);
        out.prepare (48000.0, 128);
        juce::AudioBuffer<float> b (1, 128);
        bool finite = true; long stuck = 0;
        for (int k = 0; k < 400; ++k)
        {
            for (int i = 0; i < 128; ++i) b.setSample (0, i, 0.1f * (float) std::sin (0.03 * (k * 128 + i)));
            if (k == 3) b.setSample (0, 7, std::numeric_limits<float>::quiet_NaN());
            out.run (b, 128);
            for (int i = 0; i < 128; ++i)
            {
                const float y = b.getSample (0, i);
                if (! std::isfinite (y)) finite = false;
                if (std::abs (y) >= 0.979f) ++stuck;
            }
        }
        std::printf ("output alone: trips %u finite %d stuck %ld\n", out.guardTrips.load(), (int) finite, stuck);
    }

    // The test itself: the edges of what counts as bad.
    using sampleguard::isBad;
    std::printf ("guard: zero %d 1e4 %d over %d -inf %d nan %d denormal %d neg %d\n",
                 (int) isBad (0.0f), (int) isBad (1.0e4f), (int) isBad (1.001e4f),
                 (int) isBad (-std::numeric_limits<float>::infinity()), (int) isBad (std::numeric_limits<float>::quiet_NaN()),
                 (int) isBad (1.0e-40f), (int) isBad (-0.5f));
}
