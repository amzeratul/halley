/*****************************************************************\
           __
          / /
		 / /                     __  __
		/ /______    _______    / / / / ________   __       __
	   / ______  \  /_____  \  / / / / / _____  | / /      / /
	  / /      | / _______| / / / / / / /____/ / / /      / /
	 / /      / / / _____  / / / / / / _______/ / /      / /
	/ /      / / / /____/ / / / / / / |______  / |______/ /
   /_/      /_/ |________/ / / / /  \_______/  \_______  /
                          /_/ /_/                     / /
			                                         / /
		       High Level Game Framework            /_/

  ---------------------------------------------------------------

  Copyright (c) 2007-2011 - Rodrigo Braz Monteiro.
  This file is subject to the terms of halley_license.txt.

\*****************************************************************/

#include "halley/utils/utils.h"
#include "halley/audio/audio_decoder.h"

#include "halley/resources/resource_data.h"
#include "halley/support/assert.h"

#include "lib_nogg_decoder.h"
#include "lib_vorbis_decoder.h"
#include "minimp3_decoder.h"

using namespace Halley;


AudioDecoder::AudioDecoder(std::shared_ptr<ResourceData> resource, AudioDecoderFormat format, bool doOpen)
	: resource(resource)
	, decoder(nullptr)
	, format(format)
	, streaming(std::dynamic_pointer_cast<ResourceDataStream>(resource))
{
	if (doOpen) {
		open();
	}
}

AudioDecoder::~AudioDecoder()
{
	close();
}

void AudioDecoder::open()
{
	close();

	if (stream && !stream->isAvailable()) {
		error = true;
		return;
	}

	if (error) {
		return;
	}

	if (streaming) {
		stream = std::dynamic_pointer_cast<ResourceDataStream>(resource)->getReader();
	}

	if (format == AudioDecoderFormat::Unknown) {
		// TODO: autodetect?
		format = AudioDecoderFormat::OggVorbis;
	}
	
	if (format == AudioDecoderFormat::OggVorbis) {
		#ifdef WITH_LIBNOGG
		decoder = std::make_unique<LibNoggDecoder>(*this);
		#else
		decoder = std::make_unique<LibVorbisDecoder>(*this);
		#endif
	} else if (format == AudioDecoderFormat::MP3) {
		decoder = std::make_unique<MiniMP3Decoder>(*this);
	}

	if (!decoder) {
		error = true;
	}
}

void AudioDecoder::close()
{
	decoder = {};
}

void AudioDecoder::reset()
{
	close();
	open();
}

size_t AudioDecoder::read(gsl::span<Vector<float>> dst)
{
	AudioMultiChannelSamples samplesSpan;
	for (size_t i = 0; i < dst.size(); ++i) {
		samplesSpan[i] = dst[i];
	}
	return read(samplesSpan, dst.size());
}

size_t AudioDecoder::read(AudioMultiChannelSamples dst, size_t nChannels)
{
	if (!decoder) {
		open();
	}

	if (stream && !stream->isAvailable()) {
		error = true;
		close();
	}

	if (!decoder || error) {
		return 0;
	}

	HalleyAssertDev(nChannels == getNumChannels());

	return decoder->read(dst, nChannels);
}

size_t AudioDecoder::getNumSamples() const
{
	if (!decoder || error || (stream && !stream->isAvailable())) {
		return 0;
	}

	return decoder->getNumSamples();
}

int AudioDecoder::getSampleRate() const
{
	if (!decoder || error || (stream && !stream->isAvailable())) {
		return 0;
	}

	return decoder->getSampleRate();
}

int AudioDecoder::getNumChannels() const
{
	if (error || (stream && !stream->isAvailable())) {
		return 0;
	}

	return decoder->getNumChannels();
}

void AudioDecoder::seek(size_t sample)
{
	if (!decoder) {
		open();
	}
	if (error) {
		return;
	}
	decoder->seek(sample);
}

size_t AudioDecoder::tell() const
{
	return decoder ? decoder->tell() : 0;
}

size_t AudioDecoder::getSizeBytes() const
{
	if (streaming) {
		return sizeof(ResourceDataStream);
	} else {
		auto res = std::dynamic_pointer_cast<ResourceDataStatic>(resource);
		return res->getSize() + sizeof(ResourceDataStatic);
	}
}

bool AudioDecoder::isStreaming() const
{
	return streaming;
}

const std::shared_ptr<ResourceData>& AudioDecoder::getResource() const
{
	return resource;
}

const std::shared_ptr<ResourceDataReader>& AudioDecoder::getStream() const
{
	return stream;
}
