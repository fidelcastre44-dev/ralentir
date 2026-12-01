#pragma once

#include <juce_dsp/juce_dsp.h>
#include <array>
#include <atomic>
#include <memory>
#include <vector>

/*
    Moteur d'étirement extrême en temps réel, d'après l'algorithme PaulStretch
    (Nasca Octavian Paul) : fenêtre FFT, phases randomisées, overlap-add.

    Différence avec PaulXStretch : la source est l'audio qui ENTRE dans l'effet.
    Tout ce qui arrive est enregistré dans un tampon ; une tête de lecture le relit.

      - Stretch = 1   -> la tête suit le direct, on entend le son sec (dry).
      - Stretch > 1   -> la tête prend du retard et avance à 1/stretch.
      - Freeze        -> la tête s'arrête, la fenêtre courante est figée et
                         re-synthétisée à l'infini.
      - Retour à x1   -> fondu vers le dry, puis la tête se recale sur le direct.
*/
class StretchEngine
{
public:
    static constexpr int minOrder = 9;    // 512 échantillons
    static constexpr int maxOrder = 18;   // 262144 échantillons
    static constexpr double ringSeconds = 300.0;  // 5 min de mémoire

    void prepare (double sampleRate, int numChannels);
    void reset();

    void process (juce::AudioBuffer<float>& buffer,
                  float stretch, bool freeze, float windowSeconds, float mix);

    // Infos pour l'interface (lues depuis le thread UI)
    std::atomic<float> lagSeconds { 0.0f };
    std::atomic<bool>  memoryFull { false };

    static int orderForSeconds (double seconds, double sampleRate);

private:
    void computeFrame();
    float readSource (int ch, juce::int64 index) const;
    void captureFreeze();

    double sr = 44100.0;
    int numCh = 2;

    // Tampon d'entrée circulaire
    juce::AudioBuffer<float> ring;
    juce::int64 ringSize = 0;
    juce::int64 writePos = 0;        // nb absolu d'échantillons enregistrés
    bool recordingPaused = false;

    // Tête de lecture (position absolue = fin de la fenêtre d'analyse)
    double readPos = 0.0;
    bool live = true;

    // Freeze : copie de la fenêtre max qui se termine à readPos
    bool frozen = false;
    juce::AudioBuffer<float> frozenBuf;

    // FFT et fenêtres
    std::array<std::unique_ptr<juce::dsp::FFT>, maxOrder + 1> ffts;
    std::array<std::vector<float>, maxOrder + 1> windows;
    std::array<float, maxOrder + 1> windowNorm {};
    std::vector<std::vector<float>> fftData;
    std::vector<juce::uint16> phaseIdx;

    // Overlap-add de sortie
    juce::AudioBuffer<float> outAcc;
    int outMask = 0;
    int outReadIdx = 0;
    int samplesToNextFrame = 0;

    // Paramètres figés au moment d'un calcul de trame
    float curStretch = 1.0f;
    int curOrder = 14;

    // Phases aléatoires
    static constexpr int phaseTableSize = 4096;
    std::vector<float> cosTab, sinTab;
    juce::uint32 rng = 0x9E3779B9u;

    // Fondu dry/wet
    juce::SmoothedValue<float> wetAmount, mixAmount;
};
