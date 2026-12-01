#include "StretchEngine.h"
#include <cmath>

int StretchEngine::orderForSeconds (double seconds, double sampleRate)
{
    const double samples = juce::jmax (1.0, seconds * sampleRate);
    const int order = (int) std::lround (std::log2 (samples));
    return juce::jlimit (minOrder, maxOrder, order);
}

void StretchEngine::prepare (double sampleRate, int numChannels)
{
    sr = sampleRate;
    numCh = juce::jmax (1, numChannels);

    const int maxW = 1 << maxOrder;

    ringSize = juce::jmin ((juce::int64) (ringSeconds * sr), (juce::int64) 1 << 25);
    ring.setSize (numCh, (int) ringSize, false, false, false);
    frozenBuf.setSize (numCh, maxW, false, false, false);

    maxGrainLen = (int) (maxGrainSeconds * sr) + 2;
    grainSum.assign ((size_t) numCh, 0.0f);

    for (int o = minOrder; o <= maxOrder; ++o)
    {
        if (ffts[(size_t) o] == nullptr)
            ffts[(size_t) o] = std::make_unique<juce::dsp::FFT> (o);

        const int W = 1 << o;
        auto& w = windows[(size_t) o];
        w.resize ((size_t) W);
        double sumSq = 0.0;

        // Fenêtre de PaulStretch : (1 - x^2)^1.25
        for (int n = 0; n < W; ++n)
        {
            const double x = -1.0 + 2.0 * n / (double) (W - 1);
            const double v = std::pow (juce::jmax (0.0, 1.0 - x * x), 1.25);
            w[(size_t) n] = (float) v;
            sumSq += v * v;
        }
        windowNorm[(size_t) o] = (float) (1.0 / std::sqrt (sumSq / W));
    }

    fftData.assign ((size_t) numCh, std::vector<float> ((size_t) maxW * 2, 0.0f));
    phaseIdx.assign ((size_t) maxW / 2 + 1, 0);

    outAcc.setSize (numCh, maxW * 2, false, false, false);
    outMask = maxW * 2 - 1;

    cosTab.resize (phaseTableSize);
    sinTab.resize (phaseTableSize);
    for (int i = 0; i < phaseTableSize; ++i)
    {
        const double ph = juce::MathConstants<double>::twoPi * i / phaseTableSize;
        cosTab[(size_t) i] = (float) std::cos (ph);
        sinTab[(size_t) i] = (float) std::sin (ph);
    }

    warpAmount.reset (sr, 0.03);
    droneAmount.reset (sr, 0.05);

    reset();
}

void StretchEngine::reset()
{
    ring.clear();
    frozenBuf.clear();
    outAcc.clear();

    writePos = 0;
    readPos = 0.0;
    live = true;
    recordingPaused = false;
    droneCaptured = false;
    outReadIdx = 0;
    samplesToNextFrame = 0;
    samplesToNextGrain = 0;

    for (auto& g : grains)
        g.active = false;

    warpAmount.setCurrentAndTargetValue (0.0f);
    droneAmount.setCurrentAndTargetValue (0.0f);
}

float StretchEngine::readSource (int ch, juce::int64 index) const
{
    if (index < 0 || index >= writePos || index < writePos - ringSize)
        return 0.0f;

    return ring.getReadPointer (ch)[index % ringSize];
}

//==============================================================================
void StretchEngine::spawnGrain()
{
    const int L = curGrainLen;
    const int hop = L / 2;

    for (auto& g : grains)
    {
        if (! g.active)
        {
            // Le grain se termine sur la tête de lecture : il ne lit jamais le futur.
            g.start = (juce::int64) readPos - L;
            g.length = L;
            g.age = 0;
            g.active = true;
            break;
        }
    }

    if (! live)
    {
        readPos += (double) hop / (double) curSlow;
        readPos = juce::jmin (readPos, (double) writePos);
    }

    samplesToNextGrain = hop;
}

//==============================================================================
void StretchEngine::captureDrone()
{
    const int maxW = 1 << maxOrder;

    // Centre = milieu de ce que les grains jouent en ce moment.
    const juce::int64 centre = (juce::int64) readPos - curGrainLen / 2;
    juce::int64 start = centre - maxW / 2;
    if (start + maxW > writePos)
        start = writePos - maxW;

    for (int ch = 0; ch < numCh; ++ch)
    {
        auto* dst = frozenBuf.getWritePointer (ch);
        for (int n = 0; n < maxW; ++n)
            dst[n] = readSource (ch, start + n);
    }

    droneCenter = (int) (centre - start);
}

void StretchEngine::computeDroneFrame()
{
    const int maxW = 1 << maxOrder;
    const int W = 1 << curOrder;
    const int half = W / 2;
    const auto& win = windows[(size_t) curOrder];
    auto& fft = *ffts[(size_t) curOrder];
    const int offset = juce::jlimit (0, maxW - W, droneCenter - half);

    // Mêmes phases aléatoires sur tous les canaux : compatible mono.
    for (int k = 0; k <= half; ++k)
    {
        rng ^= rng << 13;
        rng ^= rng >> 17;
        rng ^= rng << 5;
        phaseIdx[(size_t) k] = (juce::uint16) (rng & (phaseTableSize - 1));
    }

    for (int ch = 0; ch < numCh; ++ch)
    {
        float* d = fftData[(size_t) ch].data();
        const float* src = frozenBuf.getReadPointer (ch) + offset;
        double energyIn = 0.0;

        for (int n = 0; n < W; ++n)
        {
            const float x = src[n] * win[(size_t) n];
            d[n] = x;
            energyIn += (double) x * x;
        }

        if (energyIn < 1.0e-18)
            continue;

        std::fill (d + W, d + 2 * W, 0.0f);
        fft.performRealOnlyForwardTransform (d, true);

        for (int k = 0; k <= half; ++k)
        {
            const float re = d[2 * k], im = d[2 * k + 1];
            const float mag = std::sqrt (re * re + im * im);

            if (k == 0)            { d[0] = 0.0f; d[1] = 0.0f; }
            else if (k == half)    { d[2 * k] = mag; d[2 * k + 1] = 0.0f; }
            else
            {
                const auto p = phaseIdx[(size_t) k];
                d[2 * k]     = mag * cosTab[p];
                d[2 * k + 1] = mag * sinTab[p];
            }
        }

        fft.performRealOnlyInverseTransform (d);

        double energyOut = 0.0;
        for (int n = 0; n < W; ++n)
            energyOut += (double) d[n] * d[n];

        if (energyOut < 1.0e-24)
            continue;

        const float g = (float) std::sqrt (energyIn / energyOut) * windowNorm[(size_t) curOrder];

        auto* acc = outAcc.getWritePointer (ch);
        for (int n = 0; n < W; ++n)
            acc[(outReadIdx + n) & outMask] += d[n] * win[(size_t) n] * g;
    }

    samplesToNextFrame = half;
}

//==============================================================================
void StretchEngine::process (juce::AudioBuffer<float>& buffer,
                             float slow, float grainSeconds, float drone, float smoothSeconds)
{
    const int numSamples = buffer.getNumSamples();
    const int chans = juce::jmin (buffer.getNumChannels(), numCh);
    const int maxW = 1 << maxOrder;

    slow = juce::jlimit (1.0f, 100000.0f, slow);
    drone = juce::jlimit (0.0f, 1.0f, drone);
    const int grainLen = juce::jlimit (64, maxGrainLen, (int) (grainSeconds * sr)) & ~1;
    const int targetOrder = orderForSeconds (smoothSeconds, sr);

    // Ralenti : son direct à x1, warp complet dès x1.25
    float t = std::log (slow) / std::log (1.25f);
    t = juce::jlimit (0.0f, 1.0f, t);
    t = t * t * (3.0f - 2.0f * t);
    warpAmount.setTargetValue (t);

    // Drone : capture de l'instant au moment où le potard quitte 0
    if (drone > 0.0005f && ! droneCaptured)
    {
        curGrainLen = grainLen;
        captureDrone();
        droneCaptured = true;
        outAcc.clear();
        samplesToNextFrame = 0;
    }
    droneAmount.setTargetValue (drone);

    // Mémoire : ne pas écraser le son sous la tête de lecture
    if (! live && writePos + numSamples - ringSize > (juce::int64) readPos - maxW)
        recordingPaused = true;

    for (int i = 0; i < numSamples; ++i)
    {
        if (! recordingPaused)
        {
            const auto idx = writePos % ringSize;
            for (int ch = 0; ch < numCh; ++ch)
                ring.getWritePointer (ch)[idx] = buffer.getSample (juce::jmin (ch, chans - 1), i);
            ++writePos;
        }

        const float a = warpAmount.getNextValue();
        const float d = droneAmount.getNextValue();

        // Direct tant que la couche Ralenti est totalement fermée
        if (t <= 0.0f && a < 1.0e-4f)
        {
            live = true;
            recordingPaused = false;
        }
        else
        {
            live = false;
        }

        if (live)
            readPos = (double) writePos;

        // Libère le drone quand il est complètement redescendu
        if (droneCaptured && drone <= 0.0005f && d < 1.0e-4f)
            droneCaptured = false;

        // --- Grains ---
        if (--samplesToNextGrain <= 0)
        {
            curSlow = slow;
            curGrainLen = grainLen;
            spawnGrain();
        }

        std::fill (grainSum.begin(), grainSum.end(), 0.0f);
        for (auto& g : grains)
        {
            if (! g.active)
                continue;

            const float w = 0.5f - 0.5f * std::cos (juce::MathConstants<float>::twoPi * (float) g.age / (float) g.length);
            const auto idx = g.start + g.age;
            for (int ch = 0; ch < numCh; ++ch)
                grainSum[(size_t) ch] += readSource (ch, idx) * w;

            if (++g.age >= g.length)
                g.active = false;
        }

        // --- Drone ---
        if (droneCaptured && --samplesToNextFrame <= 0)
        {
            curOrder = targetOrder;
            computeDroneFrame();
        }

        const float dryG   = std::cos (a * juce::MathConstants<float>::halfPi);
        const float warpG  = std::sin (a * juce::MathConstants<float>::halfPi);
        const float layerG = std::cos (d * juce::MathConstants<float>::halfPi);
        const float droneG = std::sin (d * juce::MathConstants<float>::halfPi);

        for (int ch = 0; ch < chans; ++ch)
        {
            auto* acc = outAcc.getWritePointer (ch);
            const float droneS = acc[outReadIdx];
            acc[outReadIdx] = 0.0f;

            auto* io = buffer.getWritePointer (ch);
            const float layer = io[i] * dryG + grainSum[(size_t) ch] * warpG;
            io[i] = layer * layerG + droneS * droneG;
        }

        for (int ch = chans; ch < numCh; ++ch)
            outAcc.getWritePointer (ch)[outReadIdx] = 0.0f;

        outReadIdx = (outReadIdx + 1) & outMask;
    }

    lagSeconds.store ((float) (((double) writePos - readPos) / sr));
    memoryFull.store (recordingPaused);
    droneHeld.store (droneCaptured);
}
