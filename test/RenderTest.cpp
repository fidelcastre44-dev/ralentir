// Outil de test : génère un signal, le passe dans le moteur avec une
// automation (x1 -> x10000 -> freeze -> retour x1) et écrit un WAV.
#include <juce_audio_formats/juce_audio_formats.h>
#include "StretchEngine.h"
#include <cmath>
#include <cstdio>

int main (int argc, char** argv)
{
    const double sr = 48000.0;
    const int block = 512;
    const double seconds = 22.0;
    const int total = (int) (seconds * sr);

    // Signal : notes qui changent toutes les 0.5 s (A3 C4 E4 G4 ...) + clic
    const double notes[] { 220.0, 261.63, 329.63, 392.0, 440.0, 523.25, 659.25, 783.99 };
    juce::AudioBuffer<float> input (2, total);
    for (int i = 0; i < total; ++i)
    {
        const double t = i / sr;
        const int ni = (int) (t / 0.5) % 8;
        const double f = notes[ni];
        const double local = std::fmod (t, 0.5);
        double s = 0.0;
        for (int h = 1; h <= 4; ++h)
            s += std::sin (juce::MathConstants<double>::twoPi * f * h * t) / h;
        s *= 0.25 * std::exp (-local * 3.0);
        if (local < 0.004) s += 0.5 * (1.0 - local / 0.004);
        input.setSample (0, i, (float) s);
        input.setSample (1, i, (float) (s * 0.9));
    }

    StretchEngine engine;
    engine.prepare (sr, 2);

    juce::AudioBuffer<float> output (2, total);
    float maxAbs = 0.0f;
    bool nan = false;

    for (int pos = 0; pos < total; pos += block)
    {
        const int n = juce::jmin (block, total - pos);
        const double t = pos / sr;

        // Automation : ralenti 3->7 s, drone 10->12 s, retour 15->17 s
        float slow = 1.0f, drone = 0.0f;
        if (t >= 3.0 && t < 7.0)   slow = std::pow (10000.0f, (float) ((t - 3.0) / 4.0));
        if (t >= 7.0 && t < 15.0)  slow = 10000.0f;
        if (t >= 10.0 && t < 12.0) drone = (float) ((t - 10.0) / 2.0);
        if (t >= 12.0 && t < 15.0) drone = 1.0f;
        if (t >= 15.0 && t < 17.0) { drone = (float) (1.0 - (t - 15.0) / 2.0); }

        juce::AudioBuffer<float> buf (2, n);
        for (int ch = 0; ch < 2; ++ch)
            buf.copyFrom (ch, 0, input, ch, pos, n);

        engine.process (buf, slow, 0.08f, drone, 0.4f);

        for (int ch = 0; ch < 2; ++ch)
        {
            output.copyFrom (ch, pos, buf, ch, 0, n);
            for (int i = 0; i < n; ++i)
            {
                const float v = buf.getSample (ch, i);
                if (! std::isfinite (v)) nan = true;
                maxAbs = juce::jmax (maxAbs, std::abs (v));
            }
        }
    }

    // RMS par demi-seconde
    std::printf ("t(s)   dry_rms  out_rms\n");
    for (int seg = 0; seg < (int) (seconds * 2); ++seg)
    {
        const int s0 = (int) (seg * 0.5 * sr), len = (int) (0.5 * sr);
        double a = 0, b = 0;
        for (int i = s0; i < s0 + len; ++i)
        {
            a += input.getSample (0, i) * input.getSample (0, i);
            b += output.getSample (0, i) * output.getSample (0, i);
        }
        std::printf ("%5.1f  %7.4f  %7.4f\n", seg * 0.5, std::sqrt (a / len), std::sqrt (b / len));
    }
    std::printf ("max=%f nan=%d\n", maxAbs, (int) nan);

    const juce::File outFile (argc > 1 ? juce::String (argv[1]) : juce::String ("render.wav"));
    outFile.deleteFile();
    juce::WavAudioFormat wav;
    std::unique_ptr<juce::AudioFormatWriter> w (wav.createWriterFor (
        new juce::FileOutputStream (outFile), sr, 2, 24, {}, 0));
    w->writeFromAudioSampleBuffer (output, 0, total);

    juce::File dryFile (outFile.getSiblingFile ("dry.wav"));
    dryFile.deleteFile();
    std::unique_ptr<juce::AudioFormatWriter> w2 (wav.createWriterFor (
        new juce::FileOutputStream (dryFile), sr, 2, 24, {}, 0));
    w2->writeFromAudioSampleBuffer (input, 0, total);
    return nan ? 1 : 0;
}
