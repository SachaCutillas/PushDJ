#pragma once
#include "../Core/Project.h"

namespace signalsmith { namespace stretch { template<typename, class> struct SignalsmithStretch; } }

namespace pushdj
{
    //==============================================================================
    // Base commune des instruments / effets intégrés (paramètres automatiquement
    // exposés au Push 2 comme ceux des plugins VST3/AU).
    class BuiltinProcessor : public juce::AudioProcessor
    {
    public:
        BuiltinProcessor (const juce::String& id, const juce::String& displayName, bool instrument);

        const juce::String getName() const override { return displayName; }
        bool acceptsMidi() const override { return isInstrument; }
        bool producesMidi() const override { return false; }
        double getTailLengthSeconds() const override { return 2.0; }
        int getNumPrograms() override { return 1; }
        int getCurrentProgram() override { return 0; }
        void setCurrentProgram (int) override {}
        const juce::String getProgramName (int) override { return {}; }
        void changeProgramName (int, const juce::String&) override {}
        bool hasEditor() const override { return true; }
        juce::AudioProcessorEditor* createEditor() override;
        void getStateInformation (juce::MemoryBlock&) override;
        void setStateInformation (const void*, int) override;
        bool isBusesLayoutSupported (const BusesLayout&) const override { return true; }
        void releaseResources() override {}

        const juce::String builtinId, displayName;
        const bool isInstrument;

    protected:
        juce::AudioParameterFloat* addFloat (const juce::String& id, const juce::String& name,
                                             float mn, float mx, float def, float skew = 1.0f,
                                             const juce::String& label = {});
        juce::AudioParameterChoice* addChoice (const juce::String& id, const juce::String& name,
                                               const juce::StringArray& items, int def);
        juce::AudioParameterBool* addBool (const juce::String& id, const juce::String& name, bool def);
        virtual void stateLoaded() {}
    };

    //==============================================================================
    class SamplerProcessor : public BuiltinProcessor
    {
    public:
        SamplerProcessor();
        void prepareToPlay (double sr, int bs) override;
        void processBlock (juce::AudioBuffer<float>&, juce::MidiBuffer&) override;

        void setSample (SampleData::Ptr s);
        SampleData::Ptr getSample() const { return sample; }
        void getStateInformation (juce::MemoryBlock&) override;
        void setStateInformation (const void*, int) override;
        std::function<SampleData::Ptr (const juce::String&)> sampleResolver;   // pour la restauration

        // SLICER : la note 36 (C1) joue la slice 1, 37 la slice 2... (comme le Simpler en mode Slice)
        enum SliceMode { SliceOff = 0, SliceGrid, SliceTransients };
        void setSliceMode (int mode, int gridDivisions = 16);
        int getSliceMode() const { return sliceMode->getIndex(); }
        int getNumSlices() const;
        std::vector<int> getSliceStarts() const;            // en échantillons
        static std::vector<int> detectTransients (const juce::AudioBuffer<float>& b, double sr, int maxSlices);

        // BOUCLE SYNCHRO (comme le Warp d'Ableton) : la note lance la boucle, étirée au tempo du DAW
        // sans changer la hauteur, et (option) transposée vers la tonalité du set. La note relâchée l'arrête.
        void setLoopInfo (double bpm, int beats, int key);
        double getLoopBpm() const { return loopBpm.load(); }
        int getLoopBeats() const { return loopBeats.load(); }
        int getLoopKey() const { return loopKey.load(); }
        bool isWarp() const { return warp->get(); }
        void setWarp (bool on);
        bool isKeyFollow() const { return keyFollow->get(); }
        void setKeyFollow (bool on) { keyFollow->setValueNotifyingHost (on ? 1.0f : 0.0f); }
        bool isOneShot() const { return oneShot->get(); }
        void setOneShot (bool on) { oneShot->setValueNotifyingHost (on ? 1.0f : 0.0f); }
        int keyTranspose() const;                  // demi-tons appliqués pour suivre la tonalité du set
        bool isLoopPlaying() const { return wActive.load(); }
        // Tonalité du set (deck MASTER, Keys : 0..23, -1 = aucune) : mise à jour par Studio
        static inline std::atomic<int> setKey { -1 };

        ~SamplerProcessor() override;

    private:
        using Stretch = signalsmith::stretch::SignalsmithStretch<float, void>;
        juce::AudioParameterBool *warp = nullptr, *keyFollow = nullptr;
        std::atomic<double> loopBpm { 0.0 };
        std::atomic<int> loopBeats { 0 }, loopKey { -1 };
        std::unique_ptr<Stretch> stretch;
        juce::AudioBuffer<float> wIn;
        std::atomic<bool> wActive { false };
        bool wReleasing = false;
        int wReleaseIn = -1;                 // relâchement différé (une note suivante l'annule : boucle sans coupure)
        float wEnv = 0.0f, wTr = 0.0f;
        double wOut = 0, wFeed = 0, wFrac = 0;
        void ensureStretch();
        void warpStart (double hostBpm);
        void renderWarp (float* L, float* R, int n, double hostBpm);

        struct Voice { bool active = false; int key = 0; double pos = 0, inc = 1, end = -1; float gain = 0, env = 0; bool releasing = false; };
        std::array<Voice, 24> voices;
        SampleData::Ptr sample;
        juce::SpinLock sampleLock;
        double outRate = 44100.0;
        juce::AudioParameterFloat *tune, *fine, *attack, *release, *gain, *pan;
        juce::AudioParameterBool *oneShot, *reverse, *choke;
        juce::AudioParameterChoice *sliceMode, *sliceGrid;
        std::vector<int> transients;                         // calculés au chargement (thread UI)
        double loopLenSrc() const;
        void startVoice (int key, float vel);
        void sliceBounds (int index, int len, double& start, double& end) const;
        void stateLoaded() override;
    };

    //==============================================================================
    class SynthProcessor : public BuiltinProcessor
    {
    public:
        SynthProcessor();
        void prepareToPlay (double sr, int bs) override;
        void processBlock (juce::AudioBuffer<float>&, juce::MidiBuffer&) override;

    private:
        struct Voice
        {
            bool active = false; int key = 0; float vel = 0;
            std::array<double, 7> phase {};
            juce::ADSR amp, filt;
            float ic1L = 0, ic2L = 0, ic1R = 0, ic2R = 0;
            double glideFreq = 0;
        };
        std::array<Voice, 16> voices;
        double rate = 44100.0;
        float pitchBend = 0, modWheel = 0;
        int lastKey = 60;
        juce::AudioParameterChoice* wave;
        juce::AudioParameterFloat *octave, *detune, *attack, *decay, *sustain, *release,
                                  *cutoff, *reso, *envAmt, *fAttack, *fDecay, *gain, *glide;
        juce::AudioParameterBool* mono;
        void noteOn (int key, float vel);
        void noteOff (int key);
    };

    //==============================================================================
    // Effets intégrés
    class FxProcessor : public BuiltinProcessor
    {
    public:
        FxProcessor (const juce::String& id, const juce::String& name);
        void prepareToPlay (double sr, int bs) override;
        void processBlock (juce::AudioBuffer<float>&, juce::MidiBuffer&) override;

    private:
        double rate = 44100.0;
        // paramètres génériques (sens selon l'effet)
        std::vector<juce::AudioParameterFloat*> p;
        juce::AudioParameterChoice* choice = nullptr;
        // états DSP
        juce::dsp::IIR::Filter<float> eq[3][2];
        juce::Reverb reverb;
        juce::dsp::Compressor<float> comp;
        juce::dsp::Limiter<float> limiter;
        juce::dsp::Chorus<float> chorus;
        juce::AudioBuffer<float> delayBuf;
        int delayWrite = 0;
        float svf[2][2] {};
        float lastEq[3] { -999, -999, -999 };
        double bpmForDelay() const;
    };

    //==============================================================================
    struct BuiltinInfo { juce::String id, name; bool instrument; };
    // Identifiants d'avant le renommage (TornaDAW) : "torna.synth" -> "pushdj.synth" (projets et kits LIVE anciens)
    inline juce::String canonicalBuiltinId (const juce::String& id) { return id.startsWith ("torna.") ? "pushdj." + id.substring (6) : id; }
    const std::vector<BuiltinInfo>& builtinList();
    std::unique_ptr<juce::AudioProcessor> createBuiltin (const juce::String& id);

    // Kit de batterie synthétisé (pour démarrer sans aucun sample)
    SampleData::Ptr makeBuiltinDrum (const juce::String& builtinId);
    // Copie étirée d'un son (tempo x rate, hauteur inchangée) : écoute d'une boucle au BPM du MASTER. nullptr si trop court.
    SampleData::Ptr stretchedCopy (const SampleData& s, double rate);
    juce::StringArray builtinDrumIds();
}
