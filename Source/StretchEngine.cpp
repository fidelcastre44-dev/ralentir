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

    for (int o = minOrder; o <= maxOrder; ++o)
    {
        if (ffts[(size_t) o] == nullptr)
            ffts[(size_t) o] = std::make_unique<juce::dsp::FFT> (o);

        const int W = 1 << o;
        auto& w = windows[(size_t) o];
        w.resize ((size_t) W);
        double sumSq = 0.0;

        // Fenêtre de PaulStretch : (1 - x^2)^1.25, x dans [-1, 1]
        for (int n = 0; n < W; ++n)
        {
            const double x = -1.0 + 2.0 * n / (double) (W - 1);
            const double v = std::pow (juce::jmax (0.0, 1.0 - x * x), 1.25);
            w[(size_t) n] = (float) v;
            sumSq += v * v;
        }

        // Compense la perte de niveau (fenêtre d'analyse + de synthèse,
        // trames décorrélées) pour qu'à x1 le wet ait le niveau du dry.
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

    wetAmount.reset (sr, 0.08);
    mixAmount.reset (sr, 0.05);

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
    frozen = false;
    recordingPaused = false;
    outReadIdx = 0;
    samplesToNextFrame = 0;

    wetAmount.setCurrentAndTargetValue (0.0f);
    mixAmount.setCurrentAndTargetValue (1.0f);
}

float StretchEngine::readSource (int ch, juce::int64 index) const
{
    if (index < 0 || index >= writePos || index < writePos - ringSize)
        return 0.0f;

    return ring.getReadPointer (ch)[index % ringSize];
}

void StretchEngine::captureFreeze()
{
    const int maxW = 1 << maxOrder;
    const auto end = (juce::int64) readPos;

    for (int ch = 0; ch < numCh; ++ch)
    {
        auto* dst = frozenBuf.getWritePointer (ch);
        for (int n = 0; n < maxW; ++n)
            dst[n] = readSource (ch, end - maxW + n);
    }
}

void StretchEngine::computeFrame()
{
    const int maxW = 1 << maxOrder;
    const int W = 1 << curOrder;
    const int half = W / 2;
    const auto& win = windows[(size_t) curOrder];
    auto& fft = *ffts[(size_t) curOrder];
    const auto end = (juce::int64) readPos;

    // Mêmes phases aléatoires sur tous les canaux : reste compatible mono.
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
        double energyIn = 0.0;

        if (frozen)
        {
            const float* src = frozenBuf.getReadPointer (ch) + (maxW - W);
            for (int n = 0; n < W; ++n)
            {
                const float x = src[n] * win[(size_t) n];
                d[n] = x;
                energyIn += (double) x * x;
            }
        }
        else
        {
            for (int n = 0; n < W; ++n)
            {
                const float x = readSource (ch, end - W + n) * win[(size_t) n];
                d[n] = x;
                energyIn += (double) x * x;
            }
        }

        if (energyIn < 1.0e-18)
            continue;

        std::fill (d + W, d + 2 * W, 0.0f);
        fft.performRealOnlyForwardTransform (d, true);

        // On garde les amplitudes, on jette les phases.
        for (int k = 0; k <= half; ++k)
        {
            const float re = d[2 * k], im = d[2 * k + 1];
            const float mag = std::sqrt (re * re + im * im);

            if (k == 0)
            {
                d[0] = 0.0f;
                d[1] = 0.0f;
            }
            else if (k == half)
            {
                d[2 * k] = mag;
                d[2 * k + 1] = 0.0f;
            }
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

        // Normalisation par l'énergie : indépendante de l'échelle du moteur FFT.
        const float g = (float) std::sqrt (energyIn / energyOut) * windowNorm[(size_t) curOrder];

        auto* acc = outAcc.getWritePointer (ch);
        for (int n = 0; n < W; ++n)
            acc[(outReadIdx + n) & outMask] += d[n] * win[(size_t) n] * g;
    }

    if (! frozen && ! live)
    {
        readPos += (double) half / (double) curStretch;
        readPos = juce::jmin (readPos, (double) writePos);
    }

    samplesToNextFrame = half;
}

void StretchEngine::process (juce::AudioBuffer<float>& buffer,
                             float stretch, bool freeze, float windowSeconds, float mix)
{
    const int numSamples = buffer.getNumSamples();
    const int chans = juce::jmin (buffer.getNumChannels(), numCh);
    const int maxW = 1 << maxOrder;

    stretch = juce::jlimit (1.0f, 100000.0f, stretch);
    const int targetOrder = orderForSeconds (windowSeconds, sr);

    // --- Freeze on / off ---
    if (freeze && ! frozen)
    {
        if (live)
            readPos = (double) writePos;

        captureFreeze();
        frozen = true;
        live = false;
    }
    else if (! freeze && frozen)
    {
        frozen = false;

        // Si le freeze a duré plus que la mémoire, le son d'origine n'existe plus :
        // on repart du direct.
        if ((juce::int64) readPos - maxW < writePos - ringSize)
            readPos = (double) writePos;
    }

    // --- Courbe du fondu automatique : dry à x1, 100 % stretch dès x2 ---
    float t = std::log2 (stretch);
    t = juce::jlimit (0.0f, 1.0f, t);
    t = t * t * (3.0f - 2.0f * t);

    const float target = frozen ? 1.0f : t;
    wetAmount.setTargetValue (target);
    mixAmount.setTargetValue (juce::jlimit (0.0f, 1.0f, mix));

    // --- Mémoire : pendant un freeze, la fenêtre est copiée, on peut continuer
    //     d'enregistrer. Sinon on ne doit pas écraser le son sous la tête. ---
    if (frozen)
        recordingPaused = false;
    else if (! live && writePos + numSamples - ringSize > (juce::int64) readPos - maxW)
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

        const float a = wetAmount.getNextValue();
        const float m = mixAmount.getNextValue();

        if (! frozen)
        {
            if (target <= 0.0f && a < 1.0e-4f)
            {
                live = true;
                recordingPaused = false;
            }
            else
            {
                live = false;
            }
        }

        if (live)
            readPos = (double) writePos;

        if (--samplesToNextFrame <= 0)
        {
            curStretch = stretch;
            curOrder = targetOrder;
            computeFrame();
        }

        const float w = a * m;
        const float dryG = std::cos (w * juce::MathConstants<float>::halfPi);
        const float wetG = std::sin (w * juce::MathConstants<float>::halfPi);

        for (int ch = 0; ch < chans; ++ch)
        {
            auto* acc = outAcc.getWritePointer (ch);
            const float wet = acc[outReadIdx];
            acc[outReadIdx] = 0.0f;

            auto* io = buffer.getWritePointer (ch);
            io[i] = io[i] * dryG + wet * wetG;
        }

        for (int ch = chans; ch < numCh; ++ch)
            outAcc.getWritePointer (ch)[outReadIdx] = 0.0f;

        outReadIdx = (outReadIdx + 1) & outMask;
    }

    lagSeconds.store ((float) (((double) writePos - readPos) / sr));
    memoryFull.store (recordingPaused);
}
