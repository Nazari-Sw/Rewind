#include "PluginProcessor.h"
#include "PluginEditor.h"

using namespace juce;

const StringArray RewindAudioProcessor::lengthNames { "1/4 BAR", "1/2 BAR", "1 BAR", "2 BARS" };

static const double lengthBars[] = { 0.25, 0.5, 1.0, 2.0 };

//==============================================================================
AudioProcessorValueTreeState::ParameterLayout RewindAudioProcessor::createLayout()
{
    AudioProcessorValueTreeState::ParameterLayout l;
    l.add (std::make_unique<AudioParameterChoice> (ParameterID { "mode", 1 }, "Mode",
                                                   StringArray { "Vox", "Inst" }, 0));
    l.add (std::make_unique<AudioParameterChoice> (ParameterID { "length", 1 }, "Length",
                                                   lengthNames, 1));
    l.add (std::make_unique<AudioParameterFloat> (ParameterID { "mix", 1 }, "Dry/Wet",
                                                  NormalisableRange<float> (0.0f, 1.0f), 1.0f));
    l.add (std::make_unique<AudioParameterFloat> (ParameterID { "size", 1 }, "Size",
                                                  NormalisableRange<float> (0.0f, 1.0f), 0.7f));
    l.add (std::make_unique<AudioParameterBool> (ParameterID { "phone", 1 },   "Phone",   false));
    l.add (std::make_unique<AudioParameterBool> (ParameterID { "chorus", 1 },  "Chorus",  false));
    l.add (std::make_unique<AudioParameterBool> (ParameterID { "drive", 1 },   "Drive",   false));
    l.add (std::make_unique<AudioParameterBool> (ParameterID { "tremolo", 1 }, "Tremolo", false));
    return l;
}

static const char* paramIds[] = { "mode", "length", "mix", "size", "phone", "chorus", "drive", "tremolo" };

RewindAudioProcessor::RewindAudioProcessor()
    : AudioProcessor (BusesProperties()
                        .withInput  ("Input",  AudioChannelSet::stereo(), true)
                        .withOutput ("Output", AudioChannelSet::stereo(), true)),
      apvts (*this, nullptr, "REWIND", createLayout())
{
    formatManager.registerBasicFormats();
    for (auto* id : paramIds)
        apvts.addParameterListener (id, this);
    startTimerHz (20);
}

RewindAudioProcessor::~RewindAudioProcessor()
{
    stopTimer();
    for (auto* id : paramIds)
        apvts.removeParameterListener (id, this);
}

bool RewindAudioProcessor::isBusesLayoutSupported (const BusesLayout& layouts) const
{
    const auto out = layouts.getMainOutputChannelSet();
    if (out != AudioChannelSet::mono() && out != AudioChannelSet::stereo())
        return false;
    return layouts.getMainInputChannelSet() == out;
}

void RewindAudioProcessor::prepareToPlay (double sampleRate, int)
{
    const bool rateChanged = std::abs (sampleRate - currentSampleRate) > 1.0;
    currentSampleRate = sampleRate;
    captureBuffer.setSize (2, (int) (maxCaptureSeconds * sampleRate), false, true, false);
    captureWritePos = 0;
    capturing.store (false);
    if (rateChanged)
        needsRender.store (true);
}

//==============================================================================
void RewindAudioProcessor::processBlock (AudioBuffer<float>& buffer, MidiBuffer&)
{
    ScopedNoDenormals noDenormals;
    const int numSamples = buffer.getNumSamples();
    const int numCh = buffer.getNumChannels();

    for (int ch = getTotalNumInputChannels(); ch < getTotalNumOutputChannels(); ++ch)
        buffer.clear (ch, 0, numSamples);

    // --- transporte y tempo del host
    bool playing = false;
    if (auto* ph = getPlayHead())
    {
        if (auto pos = ph->getPosition())
        {
            playing = pos->getIsPlaying();
            if (auto bpm = pos->getBpm())
                if (*bpm > 20.0 && *bpm < 400.0)
                    hostBpm.store (*bpm);
        }
    }

    // --- captura: empieza con cada play y termina con stop o buffer lleno
    if (playing && ! wasPlaying && ! captureHold.load() && ! captureReady.load())
    {
        captureWritePos = 0;
        capturing.store (true);
    }

    if (capturing.load())
    {
        const int room = captureBuffer.getNumSamples() - captureWritePos;
        const int n = jmin (room, numSamples);
        for (int ch = 0; ch < 2; ++ch)
            captureBuffer.copyFrom (ch, captureWritePos, buffer, jmin (ch, numCh - 1), 0, n);
        captureWritePos += n;

        if (! playing || captureWritePos >= captureBuffer.getNumSamples())
        {
            capturing.store (false);
            captureLength.store (captureWritePos);
            captureReady.store (true);
        }
    }
    wasPlaying = playing;

    // --- preescucha: se suma a la salida (la señal original pasa intacta)
    if (previewPlaying.load())
    {
        const SpinLock::ScopedTryLockType lock (riserLock);
        if (lock.isLocked() && riserBuffer.getNumSamples() > 0)
        {
            const int len = riserBuffer.getNumSamples();
            int pos = previewPos.load();
            for (int i = 0; i < numSamples; ++i)
            {
                if (pos >= len)
                {
                    if (previewLoop.load()) pos = 0;
                    else { previewPlaying.store (false); break; }
                }
                for (int ch = 0; ch < numCh; ++ch)
                    buffer.addSample (ch, i, riserBuffer.getSample (jmin (ch, 1), pos));
                ++pos;
            }
            previewPos.store (pos);
        }
    }
}

//==============================================================================
void RewindAudioProcessor::parameterChanged (const String&, float)
{
    needsRender.store (true);
}

void RewindAudioProcessor::timerCallback()
{
    if (captureReady.load())
    {
        const int len = captureLength.load();
        // Ignora capturas mudas o demasiado cortas (no pisa el riser anterior)
        float peak = 0.0f;
        for (int ch = 0; ch < 2; ++ch)
            peak = jmax (peak, captureBuffer.getMagnitude (ch, 0, len));

        if (len > (int) (0.1 * currentSampleRate) && peak > 0.001f)
        {
            sourceBuffer.makeCopyOf (captureBuffer, true);
            sourceLength = len;
            sourceSampleRate = currentSampleRate;
            needsRender.store (true);
        }
        captureReady.store (false);
    }

    if (std::abs (hostBpm.load() - lastRenderedBpm) > 0.01 && sourceLength > 0)
        needsRender.store (true);

    if (needsRender.exchange (false))
        renderRiser();
}

//==============================================================================
void RewindAudioProcessor::renderRiser()
{
    const double sr = currentSampleRate;
    const double bpm = hostBpm.load();
    lastRenderedBpm = bpm;

    if (sourceLength <= 0)
    {
        const SpinLock::ScopedLockType lock (riserLock);
        riserBuffer.setSize (2, 0);
        riserLengthSamples.store (0);
        ++renderCounter;
        return;
    }

    const int mode   = (int) apvts.getRawParameterValue ("mode")->load();
    const int lenIdx = jlimit (0, 3, (int) apvts.getRawParameterValue ("length")->load());
    const float mix  = apvts.getRawParameterValue ("mix")->load();
    const float size = apvts.getRawParameterValue ("size")->load();
    const bool phone   = apvts.getRawParameterValue ("phone")->load() > 0.5f;
    const bool chorus  = apvts.getRawParameterValue ("chorus")->load() > 0.5f;
    const bool drive   = apvts.getRawParameterValue ("drive")->load() > 0.5f;
    const bool tremolo = apvts.getRawParameterValue ("tremolo")->load() > 0.5f;

    const int N = jmax (64, (int) std::round (lengthBars[lenIdx] * 4.0 * 60.0 / bpm * sr));
    const int srcUse = jmin (sourceLength, N);

    AudioBuffer<float> dry (2, N), wet (2, N);
    dry.clear();
    for (int ch = 0; ch < 2; ++ch)
        dry.copyFrom (ch, 0, sourceBuffer, ch, 0, srcUse);
    // micro fade al final del trozo usado, para que la cola no arranque con un clic
    const int fadeLen = jmin (srcUse, (int) (0.01 * sr));
    if (fadeLen > 0)
        for (int ch = 0; ch < 2; ++ch)
            dry.applyGainRamp (ch, srcUse - fadeLen, fadeLen, 1.0f, 0.0f);

    // --- reverb, solo la cola. Se calcula con margen extra y se salta la
    // subida inicial de la reverb, así el riser termina en su punto más alto.
    const int extra = (int) (0.3 * sr);
    AudioBuffer<float> wetFull (2, N + extra);
    {
        Reverb rv;
        Reverb::Parameters p;
        if (mode == 0) { p.roomSize = 0.55f + 0.44f * size; p.damping = 0.55f; } // Vox: amplio y suave
        else           { p.roomSize = 0.35f + 0.55f * size; p.damping = 0.30f; } // Inst: más brillante
        p.wetLevel = 1.0f; p.dryLevel = 0.0f; p.width = 1.0f; p.freezeMode = 0.0f;
        rv.setParameters (p);
        rv.setSampleRate (sr);
        wetFull.clear();
        for (int ch = 0; ch < 2; ++ch)
            wetFull.copyFrom (ch, 0, dry, ch, 0, N);
        const int block = 512;
        for (int pos = 0; pos < N + extra; pos += block)
        {
            const int n = jmin (block, N + extra - pos);
            rv.processStereo (wetFull.getWritePointer (0, pos), wetFull.getWritePointer (1, pos), n);
        }
    }

    // punto donde la cola llega a su máximo (envolvente en bloques de 5 ms)
    int offset = 0;
    {
        const int win = jmax (1, (int) (0.005 * sr));
        float best = 0.0f;
        for (int pos = 0; pos + win <= jmin (extra, N + extra); pos += win)
        {
            const float m = jmax (wetFull.getMagnitude (0, pos, win), wetFull.getMagnitude (1, pos, win));
            if (m > best) { best = m; offset = pos; }
        }
    }
    for (int ch = 0; ch < 2; ++ch)
        wet.copyFrom (ch, 0, wetFull, ch, offset, N);

    // --- mezcla dry/wet (el wet se compensa porque Freeverb sale muy bajo)
    float dryPeak = dry.getMagnitude (0, N);
    float wetPeak = wet.getMagnitude (0, N);
    const float wetGain = wetPeak > 1.0e-6f ? jmax (dryPeak, 0.25f) / wetPeak : 1.0f;
    AudioBuffer<float> out (2, N);
    for (int ch = 0; ch < 2; ++ch)
    {
        auto* o = out.getWritePointer (ch);
        auto* d = dry.getReadPointer (ch);
        auto* w = wet.getReadPointer (ch);
        for (int i = 0; i < N; ++i)
            o[i] = w[i] * wetGain * mix + d[i] * (1.0f - mix);
    }

    // --- invertir
    out.reverse (0, N);

    // --- limpieza de graves (menos barro en el riser)
    {
        const double hpf = mode == 0 ? 250.0 : 120.0;
        for (int ch = 0; ch < 2; ++ch)
        {
            dsp::IIR::Filter<float> f;
            f.coefficients = dsp::IIR::Coefficients<float>::makeHighPass (sr, hpf);
            auto* x = out.getWritePointer (ch);
            for (int i = 0; i < N; ++i) x[i] = f.processSample (x[i]);
        }
    }

    // --- efectos
    if (phone)
    {
        for (int ch = 0; ch < 2; ++ch)
        {
            dsp::IIR::Filter<float> hp, lp;
            hp.coefficients = dsp::IIR::Coefficients<float>::makeHighPass (sr, 600.0, 0.9);
            lp.coefficients = dsp::IIR::Coefficients<float>::makeLowPass (sr, 3000.0, 0.9);
            auto* x = out.getWritePointer (ch);
            for (int i = 0; i < N; ++i) x[i] = std::tanh (1.5f * lp.processSample (hp.processSample (x[i])));
        }
    }

    if (chorus)
    {
        dsp::Chorus<float> c;
        c.prepare ({ sr, (uint32) 512, 2 });
        c.setRate (0.9f); c.setDepth (0.45f); c.setCentreDelay (9.0f);
        c.setFeedback (0.1f); c.setMix (0.5f);
        for (int pos = 0; pos < N; pos += 512)
        {
            const int n = jmin (512, N - pos);
            float* chans[] = { out.getWritePointer (0, pos), out.getWritePointer (1, pos) };
            dsp::AudioBlock<float> blk (chans, 2, (size_t) n);
            c.process (dsp::ProcessContextReplacing<float> (blk));
        }
    }

    if (drive)
    {
        const float pk = jmax (1.0e-6f, out.getMagnitude (0, N));
        const float pre = 3.5f / pk;
        const float norm = 1.0f / std::tanh (3.5f);
        for (int ch = 0; ch < 2; ++ch)
        {
            auto* x = out.getWritePointer (ch);
            for (int i = 0; i < N; ++i) x[i] = std::tanh (x[i] * pre) * norm * pk;
        }
    }

    if (tremolo)
    {
        const double rate = bpm / 60.0 * 4.0; // semicorcheas
        for (int i = 0; i < N; ++i)
        {
            const float lfo = 0.5f + 0.5f * (float) std::cos (MathConstants<double>::twoPi * rate * i / sr);
            const float g = 1.0f - 0.85f * (1.0f - lfo);
            out.setSample (0, i, out.getSample (0, i) * g);
            out.setSample (1, i, out.getSample (1, i) * g);
        }
    }

    // --- forma de riser: entra suave, termina justo en el golpe
    const int fadeIn = jmin (N / 2, (int) (0.02 * sr));
    const int fadeOut = jmin (N / 4, (int) (0.004 * sr));
    for (int ch = 0; ch < 2; ++ch)
    {
        out.applyGainRamp (ch, 0, fadeIn, 0.0f, 1.0f);
        out.applyGainRamp (ch, N - fadeOut, fadeOut, 1.0f, 0.0f);
    }

    // --- normalizar a -1 dBFS
    const float peak = out.getMagnitude (0, N);
    if (peak > 1.0e-6f)
        out.applyGain (0.891f / peak);

    {
        const SpinLock::ScopedLockType lock (riserLock);
        std::swap (riserBuffer, out);
        riserLengthSamples.store (N);
        if (previewPos.load() >= N) previewPos.store (0);
    }
    ++renderCounter;
}

//==============================================================================
void RewindAudioProcessor::setListening (bool shouldPlay)
{
    if (shouldPlay && ! hasRiser()) shouldPlay = false;
    previewPos.store (0);
    previewPlaying.store (shouldPlay);
}

bool RewindAudioProcessor::hasRiser() const
{
    return riserLengthSamples.load() > 0;
}

float RewindAudioProcessor::getPreviewProgress() const
{
    const int len = riserLengthSamples.load();
    if (! previewPlaying.load() || len <= 0) return -1.0f;
    return jlimit (0.0f, 1.0f, (float) previewPos.load() / (float) len);
}

void RewindAudioProcessor::getRiserPeaks (std::vector<float>& peaks, int numBins) const
{
    peaks.assign ((size_t) numBins, 0.0f);
    const SpinLock::ScopedLockType lock (riserLock);
    const int len = riserBuffer.getNumSamples();
    if (len <= 0) return;
    for (int b = 0; b < numBins; ++b)
    {
        const int s0 = (int) ((int64) b * len / numBins);
        const int s1 = jmax (s0 + 1, (int) ((int64) (b + 1) * len / numBins));
        float m = 0.0f;
        for (int ch = 0; ch < riserBuffer.getNumChannels(); ++ch)
            m = jmax (m, riserBuffer.getMagnitude (ch, s0, s1 - s0));
        peaks[(size_t) b] = m;
    }
}

bool RewindAudioProcessor::loadSourceFile (const File& file)
{
    std::unique_ptr<AudioFormatReader> reader (formatManager.createReaderFor (file));
    if (reader == nullptr) return false;

    const double fileSr = reader->sampleRate;
    const int maxIn = (int) jmin ((int64) (maxCaptureSeconds * fileSr), reader->lengthInSamples);
    if (maxIn <= 0) return false;

    AudioBuffer<float> raw (2, maxIn);
    reader->read (&raw, 0, maxIn, 0, true, true);
    if (reader->numChannels == 1)
        raw.copyFrom (1, 0, raw, 0, 0, maxIn);

    const double ratio = fileSr / currentSampleRate;
    const int outLen = (int) std::floor (maxIn / ratio);
    AudioBuffer<float> res (2, outLen);
    for (int ch = 0; ch < 2; ++ch)
    {
        LagrangeInterpolator interp;
        interp.process (ratio, raw.getReadPointer (ch), res.getWritePointer (ch), outLen);
    }

    sourceBuffer = std::move (res);
    sourceLength = outLen;
    sourceSampleRate = currentSampleRate;
    renderRiser();
    return true;
}

void RewindAudioProcessor::resetAll()
{
    for (auto* id : paramIds)
        if (auto* p = apvts.getParameter (id))
            p->setValueNotifyingHost (p->getDefaultValue());
    previewPlaying.store (false);
    previewLoop.store (false);
    captureHold.store (false);
}

File RewindAudioProcessor::writeRiserToFile (const File& destination) const
{
    AudioBuffer<float> copy;
    {
        const SpinLock::ScopedLockType lock (riserLock);
        copy.makeCopyOf (riserBuffer);
    }
    if (copy.getNumSamples() <= 0) return {};

    destination.deleteFile();
    std::unique_ptr<OutputStream> stream (destination.createOutputStream());
    if (stream == nullptr) return {};

    WavAudioFormat wav;
    std::unique_ptr<AudioFormatWriter> writer (wav.createWriterFor (stream.get(), currentSampleRate,
                                                                    2, 24, {}, 0));
    if (writer == nullptr) return {};
    stream.release(); // ahora el writer es dueño del stream
    writer->writeFromAudioSampleBuffer (copy, 0, copy.getNumSamples());
    writer.reset();
    return destination;
}

File RewindAudioProcessor::writeRiserToTempFile() const
{
    auto dir = File::getSpecialLocation (File::tempDirectory).getChildFile ("Nazari Software").getChildFile ("Rewind");
    dir.createDirectory();
    const int lenIdx = jlimit (0, 3, (int) apvts.getRawParameterValue ("length")->load());
    String name = "Rewind Riser " + lengthNames[lenIdx].replace ("/", "-") + " "
                  + Time::getCurrentTime().formatted ("%H%M%S") + ".wav";
    return writeRiserToFile (dir.getChildFile (name));
}

//==============================================================================
void RewindAudioProcessor::getStateInformation (MemoryBlock& destData)
{
    auto state = apvts.copyState();
    std::unique_ptr<XmlElement> xml (state.createXml());
    copyXmlToBinary (*xml, destData);
}

void RewindAudioProcessor::setStateInformation (const void* data, int sizeInBytes)
{
    std::unique_ptr<XmlElement> xml (getXmlFromBinary (data, sizeInBytes));
    if (xml != nullptr && xml->hasTagName (apvts.state.getType()))
        apvts.replaceState (ValueTree::fromXml (*xml));
}

AudioProcessorEditor* RewindAudioProcessor::createEditor()
{
    return new RewindAudioProcessorEditor (*this);
}

AudioProcessor* JUCE_CALLTYPE createPluginFilter()
{
    return new RewindAudioProcessor();
}
