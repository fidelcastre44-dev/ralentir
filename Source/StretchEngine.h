#pragma once

#include <juce_dsp/juce_dsp.h>
#include <array>
#include <atomic>
#include <memory>
#include <vector>

/*
    Générateur de ralenti + drone, en temps réel sur l'audio qui entre dans l'effet.

    Tout ce qui arrive est enregistré dans un tampon ; une tête de lecture le relit.

    Couche 1 - RALENTI (warp granulaire, façon warp extrême d'Ableton)
      Des grains de taille fixe sont relus à vitesse normale (hauteur conservée)
      pendant que la tête de lecture avance à 1/ralenti. Plus on ralentit, plus les
      grains se répètent : son déformé, métallique, dissonant.
      Ralenti = x1 -> son direct, intact.

    Couche 2 - DRONE (PaulStretch figé)
      Quand Drone quitte 0, l'instant où se trouve la tête est capturé sur l'audio
      d'origine (vitesse réelle, pas la version warpée) et re-synthétisé à l'infini
      par l'algorithme PaulStretch (FFT, phases aléatoires). Le potard Drone fait
      le fondu de la couche Ralenti vers ce drone.

    Retour : Drone à 0 + Ralenti à x1 -> fondu, la tête se recale sur le direct.
*/
class StretchEngine
{
public:
    static constexpr int minOrder = 9;    // 512 échantillons
    static constexpr int maxOrder = 18;   // 262144 échantillons
    static constexpr double ringSeconds = 300.0;
    static constexpr double maxGrainSeconds = 0.25;

    void prepare (double sampleRate, int numChannels);
    void reset();

    void process (juce::AudioBuffer<float>& buffer,
                  float slow, float grainSeconds, float drone, float smoothSeconds);

    // Infos pour l'interface
    std::atomic<float> lagSeconds { 0.0f };
    std::atomic<bool>  memoryFull { false };
    std::atomic<bool>  droneHeld  { false };

    static int orderForSeconds (double seconds, double sampleRate);

private:
    float readSource (int ch, juce::int64 index) const;
    void spawnGrain();
    void captureDrone();
    void computeDroneFrame();

    double sr = 44100.0;
    int numCh = 2;

    // Tampon d'entrée
    juce::AudioBuffer<float> ring;
    juce::int64 ringSize = 0;
    juce::int64 writePos = 0;
    bool recordingPaused = false;

    // Tête de lecture
    double readPos = 0.0;
    bool live = true;

    // Grains (couche Ralenti)
    struct Grain { juce::int64 start = 0; int length = 0; int age = 0; bool active = false; };
    std::array<Grain, 8> grains;
    int samplesToNextGrain = 0;
    int curGrainLen = 4096;
    int maxGrainLen = 12000;
    float curSlow = 1.0f;
    std::vector<float> grainSum;

    // Drone (PaulStretch figé)
    bool droneCaptured = false;
    juce::AudioBuffer<float> frozenBuf;
    int droneCenter = 0;
    std::array<std::unique_ptr<juce::dsp::FFT>, maxOrder + 1> ffts;
    std::array<std::vector<float>, maxOrder + 1> windows;
    std::array<float, maxOrder + 1> windowNorm {};
    std::vector<std::vector<float>> fftData;
    std::vector<juce::uint16> phaseIdx;
    juce::AudioBuffer<float> outAcc;
    int outMask = 0;
    int outReadIdx = 0;
    int samplesToNextFrame = 0;
    int curOrder = 14;

    static constexpr int phaseTableSize = 4096;
    std::vector<float> cosTab, sinTab;
    juce::uint32 rng = 0x9E3779B9u;

    // Fondus
    juce::SmoothedValue<float> warpAmount, droneAmount;
};
