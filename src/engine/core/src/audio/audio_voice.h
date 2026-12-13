#pragma once
#include "halley/audio/audio_position.h"
#include "halley/audio/audio_buffer.h"
#include <limits>

#include "halley/audio/audio_attenuation.h"
#include "halley/audio/audio_fade.h"
#include "halley/audio/audio_object.h"

namespace Halley {
	class AudioFilterResample;
	class AudioBufferPool;
	class AudioMixer;
	class AudioVoiceBehaviour;
	class AudioSource;

	class AudioVoice {
    public:
		AudioVoice(AudioEngine& engine, std::shared_ptr<AudioSource> source, float gain, float pitch, float dopplerScale, uint32_t delaySamples, uint8_t bus);
		~AudioVoice();

		void start();

		void play(AudioFade fade);
		void stop(AudioFade fade);
		void pause(AudioFade fade);
		void resume(AudioFade fade, bool force = false);

		void suspend();
		void resumeFromSuspension(AudioEngine& engine, AudioEmitter& emitter);

		bool isPlaying() const;
		bool isReady() const;
		bool isDone() const;
		bool needsResumeFromSuspension() const;

		void setBaseGain(float gain);
		float getBaseGain() const;
		void setUserGain(float gain);
		void fadeUserGain(const AudioFade& fade, float gain);
		float getUserGain() const;

		void setPitch(float pitch);

		size_t getNumberOfChannels() const;

		void update(gsl::span<const AudioChannelData> channels, const AudioPosition& sourcePos, const AudioListenerData& listener, float busGain);
		void render(size_t numSamples, AudioBufferPool& pool);
		void mixTo(gsl::span<AudioBuffer*> dst, float prevGain, float gain);
		void clearBuffers();
		
		void setIds(AudioEventId eventId, AudioObjectId audioObjectId = 0);
		AudioEventId getEventId() const;
		AudioObjectId getAudioObjectId() const;
		void setMixingProperties(AudioMixingProperties mixingProperties);
		
		uint8_t getBus() const;

		float getDistance() const;

		AudioDebugData::VoiceData getDebugData() const;

	private:
		enum class FadeEndBehaviour : uint8_t {
			None,
			Pause,
			Stop
		};
		
		AudioEngine& engine;
		
		AudioEventId eventId = std::numeric_limits<AudioEventId>::max();
		AudioObjectId audioObjectId = 0;
		uint8_t bus = 0;
		uint8_t nChannels = 0;
		bool playing : 1;
		bool done : 1;
		bool waitingToApplyPauses : 1;
		bool isFirstUpdate : 1;
		bool suspended : 1;
		bool resumingFromSuspension : 1;
    	float baseGain = 1.0f;
		float userGain = 1.0f;
		float basePitch = 1.0f;
		float dopplerScale = 0.0f;
		float elapsedTime = 0.0f;
		float silentTime = 0.0f;
		uint32_t delaySamples = 0;
		uint32_t paused = 0;
		uint32_t pendingPauses = 0;

		AudioFader fader;
		AudioFader userGainFader;
		FadeEndBehaviour fadeEnd = FadeEndBehaviour::None;

		std::shared_ptr<AudioSource> source;
		std::shared_ptr<AudioFilterResample> resample;

		std::array<float, 16> channelMix = {};
		std::array<float, 16> prevChannelMix = {};
		float lastGain = 0;
		float lastPostGain = 0;
		float lastPitch = 1;
		uint8_t lastDstChannels = 0;
		bool hasMixOutput = false;

		size_t startDstSample = 0;
		size_t numSamplesRendered = 0;
		float mixAmount = 0;

		AudioMixingProperties mixingProperties;
		float curDistance = 0;

		AudioBuffersRef audioData;

		void advancePlayback(size_t samples, bool outputting);
		void onFadeEnd();
		void applyPendingPauses();
	};
}
