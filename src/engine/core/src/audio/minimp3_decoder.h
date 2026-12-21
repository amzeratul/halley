#pragma once

#include "halley/audio/audio_decoder.h"

namespace Halley {
	class MiniMP3Decoder : public IAudioDecoder {
	public:
		MiniMP3Decoder(const AudioDecoder& data);
		~MiniMP3Decoder() override;

		size_t read(AudioMultiChannelSamples dst, size_t nChannels) override;
		size_t getNumSamples() const override;
		int getSampleRate() const override;
		int getNumChannels() const override;
		void seek(size_t sample) override;
		size_t tell() const override;

	private:
		int sampleRate = 0;
		int nChannels = 0;
		size_t pos = 0;

		Vector<Vector<float>> samples;
	};
}
