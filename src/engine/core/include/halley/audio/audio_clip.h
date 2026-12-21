#pragma once
#include "halley/resources/resource.h"
#include "halley/resources/resource_data.h"
#include "halley/api/audio_api.h"
#include "audio_buffer.h"

namespace Halley
{
	class AudioBuffersRef;
	class AudioBufferPool;
	class ResourceLoader;
	class AudioDecoder;
	class AudioClipStreamHandle;

	class IAudioClipStreamHandle {
	public:
		virtual ~IAudioClipStreamHandle() = default;
	};

	class IAudioClip
	{
	public:
		virtual ~IAudioClip() = default;

		virtual bool isLoaded() const { return true; }
		virtual const String& getName() const { return String::emptyString(); }

		virtual uint8_t getNumberOfChannels() const = 0;
		virtual size_t getLength() const = 0; // in samples
		virtual size_t getLoopPoint() const { return 0; } // in samples
		virtual int getSampleRate() const { return AudioConfig::sampleRate; }

		virtual bool hasStreamHandles() const { return false; }
		virtual bool isLive() const { return false; }
		virtual std::unique_ptr<IAudioClipStreamHandle> makeStreamHandle(size_t startPos = 0) const { return {}; }

		virtual void prepareChannelData(size_t pos, size_t len, IAudioClipStreamHandle* streamHandle) const = 0;
		virtual size_t copyChannelData(size_t channelN, size_t pos, size_t len, float gain0, float gain1, AudioSamples dst) const = 0;

		virtual void incUseCounter() const {}
		virtual void decUseCounter() const {}
	};

	class AudioClip final : public AsyncResource, public IAudioClip, public std::enable_shared_from_this<AudioClip>
	{
		friend class AudioClipStreamHandle;

	public:
		AudioClip(uint8_t numChannels);
		AudioClip(gsl::span<const std::byte> bytes, const Metadata& meta = {});
		~AudioClip() override;

		AudioClip& operator=(AudioClip&& other) noexcept;

		void loadFromStatic(std::shared_ptr<ResourceDataStatic> data, const Metadata& meta);
		void loadFromStream(std::shared_ptr<ResourceDataStream> data, const Metadata& meta);

		bool isLoaded() const override;
		const String& getName() const override;

		uint8_t getNumberOfChannels() const override;
		size_t getLength() const override; // in samples
		size_t getLoopPoint() const override; // in samples
		int getSampleRate() const override;

		bool hasStreamHandles() const override;
		std::unique_ptr<IAudioClipStreamHandle> makeStreamHandle(size_t startPos) const override;

		void prepareChannelData(size_t pos, size_t len, IAudioClipStreamHandle* streamHandle) const override;
		size_t copyChannelData(size_t channelN, size_t pos, size_t len, float gain0, float gain1, AudioSamples dst) const override;

		ResourceMemoryUsage getMemoryUsage() const override;
		ResourceMemoryUsage getEstimatedMemoryUsage() const override;

		void incUseCounter() const override;
		void decUseCounter() const override;

		static std::shared_ptr<AudioClip> loadResource(ResourceLoader& loader);
		constexpr static AssetType getAssetType() { return AssetType::AudioClip; }
		void reload(Resource&& resource) override;

	protected:
		bool canUnload() const override;
		bool doRequestLoading() override;
		bool doRequestUnloading() override;

	private:
		size_t sampleLength = 0;
		size_t loopPoint = 0;
		uint8_t numChannels = 0;
		bool streaming = false;
		int sampleRate = AudioConfig::sampleRate;

		[[maybe_unused]] mutable uint8_t readsWithSeek = 0;
		[[maybe_unused]] mutable uint8_t readsWithoutSeek = 0;

		mutable std::atomic<uint32_t> useCount;

		std::shared_ptr<ResourceData> streamingResource;

		mutable Vector<Vector<AudioSample>> samples;
		mutable Vector<Vector<AudioSample>> buffer;
		
		ResourceLoader::LoaderFunc loaderFunc;
		std::optional<ResourceMemoryUsage> lastLoadedMemoryUsage;

		void load(std::shared_ptr<ResourceData> data, const Metadata& metadata, bool stream);
	};

	class AudioClipStreamHandle : public IAudioClipStreamHandle {
	public:
		AudioClipStreamHandle(const AudioClip& parent);

		void seek(size_t pos);
		size_t read(gsl::span<Vector<float>> dst);

	private:
		std::unique_ptr<AudioDecoder> audioData;
		size_t streamPos = 0;
	};
}
