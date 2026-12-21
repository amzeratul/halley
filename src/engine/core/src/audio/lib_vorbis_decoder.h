#pragma once

#include "halley/audio/audio_decoder.h"

struct OggVorbis_File;

#if defined(_MSC_VER) || defined(__clang__)
using OggOffsetType = int64_t;
#else
using OggOffsetType = long int;
#endif

namespace Halley {
	class LibVorbisDecoder : public IAudioDecoder {
	public:
		LibVorbisDecoder(const AudioDecoder& data);
		~LibVorbisDecoder() override;

		size_t read(AudioMultiChannelSamples dst, size_t nChannels) override;
		size_t getNumSamples() const override;
		int getSampleRate() const override;
		int getNumChannels() const override;
		void seek(size_t sample) override;
		size_t tell() const override;

	private:
		const AudioDecoder& data;

		OggVorbis_File* handle = nullptr;
		size_t pos = 0;
	
		static size_t vorbisRead(void* ptr, size_t size, size_t nmemb, void* datasource);
		static int vorbisSeek(void *datasource, OggOffsetType offset, int whence);
		static int vorbisClose(void *datasource);
		static long vorbisTell(void *datasource);
	};
}
