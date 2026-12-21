#define MINIMP3_IMPLEMENTATION
#define MINIMP3_NO_STDIO
#define MINIMP3_FLOAT_OUTPUT

#include "minimp3/minimp3_ex.h"
#include "minimp3_decoder.h"

#include "halley/resources/resource_data.h"

using namespace Halley;

MiniMP3Decoder::MiniMP3Decoder(const AudioDecoder& data)
{
	if (data.isStreaming()) {
		throw Exception("MP3 streaming not supported at the moment", HalleyExceptions::AudioEngine);
	}
	auto res = std::dynamic_pointer_cast<ResourceDataStatic>(data.getResource());

	mp3dec_t dec;
	mp3dec_file_info_t info;
	const auto result = mp3dec_load_buf(&dec, static_cast<const uint8_t*>(res->getData()), res->getSize(), &info, nullptr, nullptr);
	if (result != 0) {
		throw Exception("Unable to decode MP3 file", HalleyExceptions::AudioEngine);
	}

	nChannels = info.channels;
	sampleRate = info.hz;

	const auto nSamples = info.samples / nChannels;
	samples.resize(nChannels);
	for (auto& s: samples) {
		s.resize(nSamples);
	}

	size_t readPos = 0;
	for (size_t i = 0; i < nSamples; ++i) {
		for (int c = 0; c < nChannels; ++c) {
			samples[c][i] = info.buffer[readPos++];
		}
	}

	free(info.buffer);
}

MiniMP3Decoder::~MiniMP3Decoder()
{
}

size_t MiniMP3Decoder::read(AudioMultiChannelSamples dst, size_t nChannels)
{
	const size_t toRead = std::min(dst[0].size(), getNumSamples() - pos);
	for (size_t i = 0; i < toRead; ++i) {
		for (size_t c = 0; c < nChannels; ++c) {
			dst[c][i] = samples[c][i + pos];
		}
	}
	pos += toRead;
	return toRead;
}

size_t MiniMP3Decoder::getNumSamples() const
{
	return samples.empty() ? 0 : samples[0].size();
}

int MiniMP3Decoder::getSampleRate() const
{
	return sampleRate;
}

int MiniMP3Decoder::getNumChannels() const
{
	return nChannels;
}

void MiniMP3Decoder::seek(size_t sample)
{
	pos = std::min(sample, getNumSamples());
}

size_t MiniMP3Decoder::tell() const
{
	return pos;
}
