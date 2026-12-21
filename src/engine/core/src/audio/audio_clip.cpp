#include "halley/audio/audio_clip.h"

#include "audio_mixer.h"
#include "halley/resources/resource_data.h"
#include "halley/audio/audio_decoder.h"
#include "halley/resources/metadata.h"
#include "halley/concurrency/concurrent.h"
#include "halley/support/debug.h"
#include "halley/text/string_converter.h"
#include "halley/utils/memory_usage_calculator.h"

using namespace Halley;

AudioClip::AudioClip(uint8_t numChannels)
	: numChannels(numChannels)
	, useCount(0)
{
}

AudioClip::AudioClip(gsl::span<const std::byte> bytes, const Metadata& metadata)
	: numChannels(1)
	, useCount(0)
{
	loadFromStatic(std::make_shared<ResourceDataStatic>(bytes, "", false), metadata);
}

AudioClip::~AudioClip()
{
}

AudioClip& AudioClip::operator=(AudioClip&& other) noexcept
{
	AsyncResource::operator=(std::move(other));

	lastLoadedMemoryUsage.reset();

	sampleLength = other.sampleLength;
	numChannels = other.numChannels;
	loopPoint = other.loopPoint;
	streaming = other.streaming;
	
	samples = std::move(other.samples);
	buffer = std::move(other.buffer);
	streamingResource = std::move(other.streamingResource);

	loaderFunc = std::move(other.loaderFunc);

	doneLoading();

	return *this;
}

std::shared_ptr<AudioClip> AudioClip::loadResource(ResourceLoader& loader)
{
	auto meta = loader.getMeta();

	const bool streaming = meta.getBool("streaming", false);
	const auto channels = static_cast<uint8_t>(meta.getInt("channels", 1));
	const auto nSamples = meta.getInt("samples", 0);

	auto clip = std::make_shared<AudioClip>(channels);
	clip->setMeta(meta);

	if (streaming) {
		clip->streaming = true;
		clip->startLoading();
		std::shared_ptr<ResourceDataStream> stream = loader.getStream();
		Concurrent::execute([stream, clip, meta] () {
			clip->loadFromStream(stream, meta);
		});
	} else {
		clip->loaderFunc = loader.getLoaderFunction();
		clip->sampleLength = nSamples;
	}

	return clip;
}

bool AudioClip::canUnload() const
{
	return !streaming && useCount.load(std::memory_order::relaxed) == 0;
}

bool AudioClip::doRequestLoading()
{
	if (!loaderFunc) {
		return false;
	}

	startLoading();
	auto clip = shared_from_this();
	
	Concurrent::execute(Executors::getDiskIO(), loaderFunc)
		.then(Executors::getCPU(), [clip] (std::unique_ptr<ResourceDataStatic> data)
	{	
		clip->loadFromStatic(std::shared_ptr<ResourceDataStatic>(std::move(data)), clip->getMeta());
	});

	return true;
}

bool AudioClip::doRequestUnloading()
{
	lastLoadedMemoryUsage = getMemoryUsage();
	streamingResource = {};
	samples.clear();
	samples.shrink_to_fit();
	buffer.clear();
	buffer.shrink_to_fit();
	doneUnloading();
	return true;
}

void AudioClip::loadFromStatic(std::shared_ptr<ResourceDataStatic> data, const Metadata& metadata)
{
	load(std::move(data), metadata, false);
}

void AudioClip::loadFromStream(std::shared_ptr<ResourceDataStream> data, const Metadata& metadata)
{
	this->streamingResource = data;
	load(std::move(data), metadata, true);
}

void AudioClip::load(std::shared_ptr<ResourceData> data, const Metadata& metadata, bool stream)
{
	auto decoder = AudioDecoder(std::move(data), metadata.getValue("format").asEnum(AudioDecoderFormat::Unknown), true);
	if (decoder.getSampleRate() != AudioConfig::sampleRate) {
		throw Exception("Sound clip should be " + toString(AudioConfig::sampleRate) + " Hz.", HalleyExceptions::AudioEngine);
	}
	numChannels = static_cast<uint8_t>(decoder.getNumChannels());
	sampleLength = decoder.getNumSamples();
	loopPoint = metadata.getInt("loopPoint", 0);
	streaming = stream;

	samples.resize(numChannels);

	if (!stream) {
		for (size_t i = 0; i < numChannels; ++i) {
			samples[i].resize(sampleLength);
		}
		decoder.read(samples);
	}
	
	decoder.close();

	doneLoading();
}

void AudioClip::reload(Resource&& resource)
{
	*this = std::move(dynamic_cast<AudioClip&>(resource));
}

const String& AudioClip::getName() const
{
	return getAssetId();
}

bool AudioClip::hasStreamHandles() const
{
	return streaming;
}

std::unique_ptr<IAudioClipStreamHandle> AudioClip::makeStreamHandle(size_t startPos) const
{
	auto handle = std::make_unique<AudioClipStreamHandle>(*this);
	handle->seek(startPos);
	return handle;
}

void AudioClip::prepareChannelData(size_t pos, size_t len, IAudioClipStreamHandle* streamHandle) const
{
	markActivelyInUse();

	if (!streaming) {
		return;
	}

	if (!streamHandle) {
		Logger::logError("Stream handle not provided to AudioClip, but is a streaming clip", true);
		return;
	}

	const auto trace = StackDebugTrace("audioClip", getAssetId());
	try {
		HalleyAssertDev(pos + len <= sampleLength);

		if (buffer.size() != numChannels) {
			buffer.resize(numChannels);
		}
		for (auto& b: buffer) {
			b.resize(len);
		}

		auto& handle = *dynamic_cast<AudioClipStreamHandle*>(streamHandle);
		handle.seek(pos);
		handle.read(buffer);
	} catch (std::exception& e) {
		Logger::logError("Exception while trying to read data from AudioClip \"" + getAssetId() + "\":");
		Logger::logException(e);
	} catch (...) {
		Logger::logError("Unknown exception while trying to read data from AudioClip \"" + getAssetId() + "\"");
	}
}

size_t AudioClip::copyChannelData(size_t channelN, size_t pos, size_t len, float gain0, float gain1, AudioSamples dst) const
{
	const auto trace = StackDebugTrace("audioClip", getAssetId());
	waitForLoad();

	HalleyAssertDev(pos + len <= sampleLength);

	if (streaming) {
		AudioMixer::copy(dst, AudioSamples(buffer[channelN]).subspan(0, len), gain0, gain1);
	} else {
		AudioMixer::copy(dst, AudioSamples(samples.at(channelN)).subspan(pos, len), gain0, gain1);
	}
	return len;
}

size_t AudioClip::getLength() const
{
	HalleyAssertDev(isLoaded());
	return sampleLength;
}

uint8_t AudioClip::getNumberOfChannels() const
{
	return numChannels;
}

size_t AudioClip::getLoopPoint() const
{
	HalleyAssertDev(isLoaded());
	return loopPoint;
}

bool AudioClip::isLoaded() const
{
	markActivelyInUse();
	return AsyncResource::isLoaded();
}

ResourceMemoryUsage AudioClip::getMemoryUsage() const
{
	MemoryUsageCounter counter;
	counter.total += sizeof(*this);

	counter << samples;
	counter << buffer;

	ResourceMemoryUsage result;
	result.ramUsage = counter.total;
	return result;
}

ResourceMemoryUsage AudioClip::getEstimatedMemoryUsage() const
{
	if (lastLoadedMemoryUsage) {
		return *lastLoadedMemoryUsage;
	}

	ResourceMemoryUsage result;
	result.ramUsage = numChannels * sampleLength * sizeof(AudioSample);
	return result;
}

void AudioClip::incUseCounter() const
{
	++useCount;
	markActivelyInUse();
}

void AudioClip::decUseCounter() const
{
	--useCount;
}

AudioClipStreamHandle::AudioClipStreamHandle(const AudioClip& parent)
{
	const auto& path = parent.streamingResource->getPath();
	AudioDecoderFormat format = AudioDecoderFormat::Unknown;
	if (path.endsWith("ogg")) {
		format = AudioDecoderFormat::OggVorbis;
	} else if (path.endsWith("mp3")) {
		format = AudioDecoderFormat::MP3;
	}
	audioData = std::make_unique<AudioDecoder>(parent.streamingResource, format, true);
}

void AudioClipStreamHandle::seek(size_t pos)
{
	if (streamPos != pos) {
		audioData->seek(pos);
		streamPos = pos;
	}
}

size_t AudioClipStreamHandle::read(gsl::span<Vector<float>> dst)
{
	if (dst.size() > 0) {
		auto n = audioData->read(dst);
		streamPos += dst[0].size();
		return n;
	}
	return 0;
}
