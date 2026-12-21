#include "audio_voice.h"
#include <utility>

#include "audio_engine.h"
#include "audio_filter_resample.h"
#include "audio_mixer.h"
#include "halley/audio/audio_source.h"
#include "halley/support/logger.h"
#include "halley/support/profiler.h"

using namespace Halley;

AudioVoice::AudioVoice(AudioEngine& engine, std::shared_ptr<AudioSource> src, float gain, float pitch, float dopplerScale, uint32_t delaySamples, uint8_t bus) 
	: engine(engine)
	, bus(bus)
	, playing(false)
	, done(false)
	, waitingToApplyPauses(false)
	, isFirstUpdate(true)
	, suspended(false)
	, resumingFromSuspension(false)
	, baseGain(gain)
	, userGain(1.0f)
	, basePitch(pitch)
	, dopplerScale(dopplerScale)
	, delaySamples(delaySamples)
	, paused(0)
	, source(std::move(src))
{
	fader.stopAndSetValue(1);
	setPitch(basePitch);
}

AudioVoice::~AudioVoice() = default;

void AudioVoice::setIds(AudioEventId eventId, AudioObjectId audioObjectId)
{
	this->eventId = eventId;
	this->audioObjectId = audioObjectId;
}

AudioEventId AudioVoice::getEventId() const
{
	return eventId;
}

AudioObjectId AudioVoice::getAudioObjectId() const
{
	return audioObjectId;
}

void AudioVoice::setMixingProperties(AudioMixingProperties mixingProperties)
{
	this->mixingProperties = std::move(mixingProperties);
}

void AudioVoice::start()
{
	HalleyAssertDev(isReady());
	HalleyAssertDev(!playing);

	playing = true;
	nChannels = source ? source->getNumberOfChannels() : 0;
}

void AudioVoice::play(AudioFade fade)
{
	if (fade.hasFade()) {
		fader.startFade(0, 1, fade);
		fadeEnd = FadeEndBehaviour::None;
	}
}

void AudioVoice::stop(AudioFade fade)
{
	applyPendingPauses();

	// Check if the fade would be complete before a delayed voice would even start playing
	const float samplesToFade = (fade.getDelay() + fade.getLength()) * static_cast<float>(AudioConfig::sampleRate);

	if (!paused && fade.hasFade() && (samplesToFade > static_cast<float>(delaySamples))) {
		if (fadeEnd == FadeEndBehaviour::None) {
			// If we're fading to stop or pause, don't change the fade, just replace its behaviour
			fader.startFade(fader.getCurrentValue(), 0, fade);
		}
		fadeEnd = FadeEndBehaviour::Stop;
	} else {
		playing = false;
		done = true;
		paused = 0;
	}
}

void AudioVoice::pause(AudioFade fade)
{
	applyPendingPauses();

	if (!paused && fade.hasFade()) {
		++pendingPauses;
		if (fadeEnd == FadeEndBehaviour::None) {
			// If we're fading to stop or pause, don't do anything
			fader.startFade(fader.getCurrentValue(), 0, fade);
			fadeEnd = FadeEndBehaviour::Pause;
		}
	} else {
		++paused;
	}
}

void AudioVoice::resume(AudioFade fade, bool force)
{
	applyPendingPauses();

	if (paused) {
		paused = force ? 0 : paused - 1;
		if (paused == 0) {
			if (fade.hasFade()) {
				if (!fader.isFading() || fadeEnd == FadeEndBehaviour::Pause) {
					// If we're already fading, only override a pause
					fader.startFade(fader.getCurrentValue(), 1, fade);
					fadeEnd = FadeEndBehaviour::None;
				}
			} else {
				fader.stopAndSetValue(1);
				fadeEnd = FadeEndBehaviour::None;
			}
		}
	} else {
		// Resuming while halfway through a pause fade
		if (fader.isFading() && fadeEnd == FadeEndBehaviour::Pause) {
			fader.startFade(fader.getCurrentValue(), 1, fade);
			fadeEnd = FadeEndBehaviour::None;
			--pendingPauses;
		}
	}
}

void AudioVoice::suspend()
{
	if (!suspended && !resumingFromSuspension) {
		suspended = true;
		source->suspend();
	}
}

void AudioVoice::resumeFromSuspension(AudioEngine& engine, AudioEmitter& emitter)
{
	if (suspended && !resumingFromSuspension) {
		resumingFromSuspension = true;
		source->resumeFromSuspension(engine, emitter);
	}
}

bool AudioVoice::isPlaying() const
{
	return playing;
}

bool AudioVoice::isReady() const
{
	return source && (source->isReady() || (suspended && !resumingFromSuspension));
}

bool AudioVoice::isDone() const
{
	return done;
}

bool AudioVoice::needsResumeFromSuspension() const
{
	return suspended && hasMixOutput;
}

uint8_t AudioVoice::getBus() const
{
	return bus;
}

float AudioVoice::getDistance() const
{
	return curDistance;
}

void AudioVoice::setBaseGain(float gain)
{
	baseGain = gain;
}

float AudioVoice::getBaseGain() const
{
	return baseGain;
}

void AudioVoice::setUserGain(float gain)
{
	userGain = gain;
	userGainFader.stopAndSetValue(gain);
}

void AudioVoice::fadeUserGain(const AudioFade& fade, float gain)
{
	userGainFader.startFade(userGain, gain, fade);
}

float AudioVoice::getUserGain() const
{
	return userGain;
}

void AudioVoice::setPitch(float pitch)
{
	const auto freq = source->getSampleRate() * pitch;

	if (resample || std::abs(freq - 48000.0f) > 1.0f) {
		lastPitch = pitch;
		
		if (resample) {
			resample->setFromHz(freq);
		} else {
			if (source) {
				resample = std::make_shared<AudioFilterResample>(source, freq, static_cast<float>(AudioConfig::sampleRate), engine.getPool());
				source = resample;
			}
		}
	}
}

size_t AudioVoice::getNumberOfChannels() const
{
	return nChannels;
}

void AudioVoice::update(gsl::span<const AudioChannelData> channels, const AudioPosition& sourcePos, const AudioListenerData& listener, float busGain)
{
	HalleyAssertDev(playing);

	applyPendingPauses();

	if (!source) {
		stop({});
		return;
	}

	if (resumingFromSuspension && source->isReady()) {
		nChannels = source->getNumberOfChannels();
		isFirstUpdate = true;
		resumingFromSuspension = false;
		suspended = false;
	}

	if (fader.isFading()) {
		if (fader.update(elapsedTime)) {
			onFadeEnd();
		}
	}
	if (userGainFader.isFading()) {
		userGainFader.update(elapsedTime);
		userGain = userGainFader.getCurrentValue();
	}

	// Doppler shift
	if (dopplerScale > 0) {
		const auto dopplerShift = sourcePos.getDopplerShift(listener) * dopplerScale;
		setPitch(clamp((dopplerShift + 1.0f) * basePitch, 0.1f, 4.0f));
	}

	// Find the target gain
	const float unpausedGain = baseGain * userGain * fader.getCurrentValue() * busGain;
	const float gain = paused ? 0.0f : unpausedGain;
	lastGain = gain;

	// Mix
	prevChannelMix = channelMix;
	curDistance = sourcePos.setMix(nChannels, channels, channelMix, gain, listener, mixingProperties);

	// Has any mix output?
	const auto nMix = static_cast<size_t>(nChannels) * channels.size();
	float totalMix = 0;
	for (size_t i = 0; i < nMix; ++i) {
		totalMix += channelMix[i];
		totalMix += prevChannelMix[i];
	}
	hasMixOutput = totalMix > 0.0001f;
		
	if (isFirstUpdate) {
		prevChannelMix = channelMix;
		isFirstUpdate = false;
	}

	elapsedTime = 0;
	
	if (!hasMixOutput && !paused && !suspended && !resumingFromSuspension) {
		if (source->isLooping()) {
			// "unpausedGain" being over 0 means that hasMixOutput is only false because of distance attenuation
			// Without that check, pausing would cull sounds that it shouldn't
			if (unpausedGain > 0 && silentTime > 2.5f) {
				suspend();
			}
		} else {
			stop({});
		}
	}
}

void AudioVoice::render(size_t numSamplesRequested, AudioBufferPool& pool)
{
	startDstSample = 0;
	numSamplesRendered = 0;
	mixAmount = 0;

	if (paused || !source) {
		return;
	}

	const auto trace = StackDebugTrace("audioVoice", source->getName());

	ProfilerEvent event(ProfilerEventType::AudioRenderVoice, source->getName(), reinterpret_cast<uint64_t>(this));

	// Check delay
	size_t numSamples = numSamplesRequested;
	if (delaySamples > 0) {
		const size_t delayNow = std::min(static_cast<size_t>(delaySamples), numSamples);
		delaySamples -= static_cast<uint32_t>(delayNow);
		startDstSample += delayNow;
		numSamples -= delayNow;
	}

	// Get sample data
	bool isPlaying = true;
	bool outputting = false;
	if (numSamples > 0 && !suspended && !resumingFromSuspension) {
		audioData = pool.getBuffers(getNumberOfChannels(), numSamples);
		if (hasMixOutput) {
			isPlaying = source->getAudioData(numSamples, audioData.getSampleSpans());
			outputting = true;
			numSamplesRendered = numSamples;
		}
	}

	// Advance playback state
	advancePlayback(numSamples, outputting);
	if (!isPlaying) {
		stop(AudioFade());
	}
}

void AudioVoice::mixTo(gsl::span<AudioBuffer*> dst, float prevGain, float gain)
{
	HalleyAssertDev(!dst.empty());

	if (paused || !source || !hasMixOutput) {
		return;
	}

	// Figure out the total mix in the previous update, and now. If it's zero, then there's nothing to listen here.
	const size_t nSrcChannels = getNumberOfChannels();
	const auto nDstChannels = dst.size();
	lastDstChannels = static_cast<uint8_t>(nDstChannels);
	float totalMix = 0.0f;
	const size_t nMixes = nSrcChannels * nDstChannels;
	HalleyAssertDev(nMixes <= 16);
	for (size_t i = 0; i < nMixes; ++i) {
		totalMix += prevChannelMix[i] * prevGain + channelMix[i] * gain;
	}

	// If we're audible, mix
	lastPostGain = gain;
	if (numSamplesRendered > 0 && totalMix >= 0.0001f) {
		// Mix each emitter channel
		for (size_t srcChannel = 0; srcChannel < nSrcChannels; ++srcChannel) {
			// Read to buffer
			for (size_t dstChannel = 0; dstChannel < nDstChannels; ++dstChannel) {
				// Compute mix
				const size_t mixIndex = (srcChannel * nChannels) + dstChannel;
				const float gain0 = prevChannelMix[mixIndex] * prevGain;
				const float gain1 = channelMix[mixIndex] * gain;

				// Mix to destination
				if (gain0 + gain1 > 0.0001f) {
					const auto dstBuffer = AudioSamples(dst[dstChannel]->samples).subspan(startDstSample);
					AudioMixer::mixAudio(audioData[srcChannel].samples, dstBuffer, gain0, gain1);
					mixAmount += (gain0 + gain1) / 2;
				}
			}
		}
	}
}

void AudioVoice::clearBuffers()
{
	audioData = {};
}

void AudioVoice::advancePlayback(size_t samples, bool outputting)
{
	if (!paused) {
		const float dt = static_cast<float>(samples) / AudioConfig::sampleRate;
		elapsedTime += dt;
		if (outputting) {
			silentTime = 0;
		} else {
			silentTime += dt;
		}
	}
}

void AudioVoice::onFadeEnd()
{
	switch (fadeEnd) {
	case FadeEndBehaviour::Pause:
		waitingToApplyPauses = true;
		break;
	case FadeEndBehaviour::Stop:
		done = true;
		break;
	default:
		break;
	}
}

void AudioVoice::applyPendingPauses()
{
	if (waitingToApplyPauses) {
		paused += pendingPauses;
		pendingPauses = 0;
		waitingToApplyPauses = false;
	}
}

AudioDebugData::VoiceData AudioVoice::getDebugData() const
{
	const int nSrc = static_cast<int>(getNumberOfChannels());

	AudioDebugData::VoiceData result;

	result.gain = lastGain;
	result.playing = playing;
	result.paused = paused;
	result.objectId = audioObjectId;
	result.srcChannels = static_cast<uint8_t>(nSrc);
	result.dstChannels = lastDstChannels;
	result.pitch = lastPitch;
	result.mixAmount = mixAmount;
	result.channelMix = channelMix;

	return result;
}
