#pragma once

#include <juce_audio_processors/juce_audio_processors.h>
#include <juce_audio_formats/juce_audio_formats.h>
#include <juce_dsp/juce_dsp.h>

//==============================================================================
// Rewind — generador de risers invertidos (reverse reverb) de Nazari Software.
//
// Flujo:
//  1. Captura: cada vez que el transporte arranca, guarda el audio que entra
//     al plugin (o se suelta un archivo sobre la interfaz).
//  2. Render: reverb (solo cola) + invertido + efectos, ajustado al tempo.
//  3. Entrega: se arrastra a la playlist como .wav o se guarda en disco.
//==============================================================================
class RewindAudioProcessor : public juce::AudioProcessor,
                             private juce::AudioProcessorValueTreeState::Listener,
                             private juce::Timer
{
public:
    RewindAudioProcessor();
    ~RewindAudioProcessor() override;

    void prepareToPlay (double sampleRate, int samplesPerBlock) override;
    void releaseResources() override {}
    bool isBusesLayoutSupported (const BusesLayout&) const override;
    void processBlock (juce::AudioBuffer<float>&, juce::MidiBuffer&) override;

    juce::AudioProcessorEditor* createEditor() override;
    bool hasEditor() const override { return true; }

    const juce::String getName() const override { return "Rewind"; }
    bool acceptsMidi() const override { return false; }
    bool producesMidi() const override { return false; }
    bool isMidiEffect() const override { return false; }
    double getTailLengthSeconds() const override { return 0.0; }

    int getNumPrograms() override { return 1; }
    int getCurrentProgram() override { return 0; }
    void setCurrentProgram (int) override {}
    const juce::String getProgramName (int) override { return {}; }
    void changeProgramName (int, const juce::String&) override {}

    void getStateInformation (juce::MemoryBlock&) override;
    void setStateInformation (const void*, int) override;

    //==========================================================================
    juce::AudioProcessorValueTreeState apvts;
    static juce::AudioProcessorValueTreeState::ParameterLayout createLayout();

    static const juce::StringArray lengthNames;

    // Interfaz -> procesador (hilo de mensajes)
    void setListening (bool shouldPlay);
    bool isListening() const       { return previewPlaying.load(); }
    void setLooping (bool b)       { previewLoop.store (b); }
    bool isLooping() const         { return previewLoop.load(); }
    void setHold (bool b)          { captureHold.store (b); }
    bool isHolding() const         { return captureHold.load(); }
    bool loadSourceFile (const juce::File&);
    void resetAll();

    // Para dibujar y exportar
    bool hasRiser() const;
    void getRiserPeaks (std::vector<float>& peaks, int numBins) const;
    float getPreviewProgress() const;
    juce::File writeRiserToFile (const juce::File& destination) const;
    juce::File writeRiserToTempFile() const;
    double getHostBpm() const      { return hostBpm.load(); }
    int getRenderCounter() const   { return renderCounter.load(); }
    bool isCapturing() const       { return capturing.load(); }

private:
    void parameterChanged (const juce::String&, float) override;
    void timerCallback() override;
    void renderRiser();

    double currentSampleRate = 44100.0;

    // --- captura (hilo de audio escribe, hilo de mensajes lee al terminar)
    static constexpr double maxCaptureSeconds = 20.0;
    juce::AudioBuffer<float> captureBuffer;
    int captureWritePos = 0;
    bool wasPlaying = false;
    std::atomic<bool> capturing { false };
    std::atomic<bool> captureReady { false };
    std::atomic<int>  captureLength { 0 };
    std::atomic<bool> captureHold { false };

    // --- material fuente y riser renderizado (hilo de mensajes)
    juce::AudioBuffer<float> sourceBuffer;
    int sourceLength = 0;
    double sourceSampleRate = 44100.0;

    juce::AudioBuffer<float> riserBuffer;      // protegido por riserLock
    mutable juce::SpinLock riserLock;
    std::atomic<int> renderCounter { 0 };

    // --- preescucha
    std::atomic<bool> previewPlaying { false };
    std::atomic<bool> previewLoop { false };
    std::atomic<int>  previewPos { 0 };
    std::atomic<int>  riserLengthSamples { 0 };

    std::atomic<double> hostBpm { 120.0 };
    std::atomic<bool>   needsRender { false };
    double lastRenderedBpm = 0.0;

    juce::AudioFormatManager formatManager;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (RewindAudioProcessor)
};
