#include "minimp3_decoder.h"

using namespace Halley;

MiniMP3Decoder::MiniMP3Decoder(const AudioDecoder& data)
{
	
}

MiniMP3Decoder::~MiniMP3Decoder()
{
	
}

size_t MiniMP3Decoder::read(AudioMultiChannelSamples dst, size_t nChannels)
{
	return 0;
}

size_t MiniMP3Decoder::getNumSamples() const
{
	return 0;
}

int MiniMP3Decoder::getSampleRate() const
{
	return 0;
}

int MiniMP3Decoder::getNumChannels() const
{
	return 0;
}

void MiniMP3Decoder::seek(size_t sample)
{
	
}

size_t MiniMP3Decoder::tell() const
{
	return 0;
}
