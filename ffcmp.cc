/*
    ffcmp: compares two media files decoded with FFmpeg, for DCP-o-matic's check_ffmpeg() (test/test.cc).

    Usage: ffcmp [-t <dB>] <file-a> <file-b>

    This is a stand-in written from how the tests call it, not Carl's ffcmp (git.carlh.net/git/ffcmp.git, whose
    source was unreachable when this was written). Its rules:

    - both files must have the same audio and video streams, in the same order;
    - an audio stream must have the same sample rate, channel count and number of samples; every sample is decoded
      to a float in [-1, 1] and the largest absolute difference, as 20 * log10(difference) dB relative to full scale,
      must not exceed the -t threshold (default: any difference fails);
    - a video stream must have the same size, pixel format and number of frames, and every frame's visible pixels
      must be identical.

    Exit status: 0 equal, 1 different, 2 error (unreadable file, unknown codec, bad arguments).
*/

extern "C" {
#include <libavcodec/avcodec.h>
#include <libavformat/avformat.h>
#include <libavutil/imgutils.h>
#include <libavutil/pixdesc.h>
}
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <limits>
#include <string>
#include <vector>


struct StreamData
{
	AVMediaType type = AVMEDIA_TYPE_UNKNOWN;
	AVCodecContext* context = nullptr;
	/* Audio */
	int sample_rate = 0;
	int channels = 0;
	std::vector<std::vector<float>> samples;
	/* Video */
	int width = 0;
	int height = 0;
	int pixel_format = -1;
	std::vector<uint64_t> frame_hashes;
};


[[noreturn]] static void
fail(std::string const& message)
{
	fprintf(stderr, "ffcmp: %s\n", message.c_str());
	exit(2);
}


static float
sample_value(AVFrame const* frame, int channel, int index)
{
	auto const format = static_cast<AVSampleFormat>(frame->format);
	int const bytes = av_get_bytes_per_sample(format);
	int const channels = frame->ch_layout.nb_channels;
	uint8_t const* p = av_sample_fmt_is_planar(format)
		? frame->extended_data[channel] + static_cast<size_t>(index) * bytes
		: frame->extended_data[0] + (static_cast<size_t>(index) * channels + channel) * bytes;

	switch (av_get_packed_sample_fmt(format)) {
	case AV_SAMPLE_FMT_U8:
		return (p[0] - 128) / 128.0f;
	case AV_SAMPLE_FMT_S16: {
		int16_t v;
		memcpy(&v, p, sizeof(v));
		return v / 32768.0f;
	}
	case AV_SAMPLE_FMT_S32: {
		int32_t v;
		memcpy(&v, p, sizeof(v));
		return static_cast<float>(v / 2147483648.0);
	}
	case AV_SAMPLE_FMT_S64: {
		int64_t v;
		memcpy(&v, p, sizeof(v));
		return static_cast<float>(v / 9223372036854775808.0);
	}
	case AV_SAMPLE_FMT_FLT: {
		float v;
		memcpy(&v, p, sizeof(v));
		return v;
	}
	case AV_SAMPLE_FMT_DBL: {
		double v;
		memcpy(&v, p, sizeof(v));
		return static_cast<float>(v);
	}
	default:
		fail(std::string("unsupported sample format ") + av_get_sample_fmt_name(format));
	}
}


/** FNV-1a over the visible bytes of every plane, so that line padding does not count */
static uint64_t
frame_hash(AVFrame const* frame)
{
	auto const format = static_cast<AVPixelFormat>(frame->format);
	auto const descriptor = av_pix_fmt_desc_get(format);
	int row_bytes[4];
	if (av_image_fill_linesizes(row_bytes, format, frame->width) < 0) {
		fail("cannot size frame planes");
	}

	uint64_t hash = 14695981039346656037ULL;
	for (int plane = 0; plane < av_pix_fmt_count_planes(format); ++plane) {
		int const rows = (plane == 1 || plane == 2) ? -((-frame->height) >> descriptor->log2_chroma_h) : frame->height;
		for (int y = 0; y < rows; ++y) {
			uint8_t const* p = frame->data[plane] + static_cast<ptrdiff_t>(y) * frame->linesize[plane];
			for (int x = 0; x < row_bytes[plane]; ++x) {
				hash = (hash ^ p[x]) * 1099511628211ULL;
			}
		}
	}
	return hash;
}


static void
take_frame(StreamData& stream, AVFrame const* frame)
{
	if (stream.type == AVMEDIA_TYPE_AUDIO) {
		if (frame->ch_layout.nb_channels != stream.channels) {
			fail("channel count changes inside an audio stream");
		}
		for (int c = 0; c < stream.channels; ++c) {
			auto& out = stream.samples[c];
			for (int i = 0; i < frame->nb_samples; ++i) {
				out.push_back(sample_value(frame, c, i));
			}
		}
	} else {
		if (frame->width != stream.width || frame->height != stream.height || frame->format != stream.pixel_format) {
			fail("frame size or pixel format changes inside a video stream");
		}
		stream.frame_hashes.push_back(frame_hash(frame));
	}
}


static void
drain(StreamData& stream, AVFrame* frame)
{
	while (avcodec_receive_frame(stream.context, frame) == 0) {
		take_frame(stream, frame);
		av_frame_unref(frame);
	}
}


static std::vector<StreamData>
decode(char const* filename)
{
	AVFormatContext* format = nullptr;
	if (avformat_open_input(&format, filename, nullptr, nullptr) < 0) {
		fail(std::string("cannot open ") + filename);
	}
	if (avformat_find_stream_info(format, nullptr) < 0) {
		fail(std::string("cannot read stream information from ") + filename);
	}

	/* index in the file -> index in streams, or -1 for streams that are not compared */
	std::vector<int> map(format->nb_streams, -1);
	std::vector<StreamData> streams;
	for (unsigned i = 0; i < format->nb_streams; ++i) {
		auto const parameters = format->streams[i]->codecpar;
		if (parameters->codec_type != AVMEDIA_TYPE_AUDIO && parameters->codec_type != AVMEDIA_TYPE_VIDEO) {
			continue;
		}
		auto codec = avcodec_find_decoder(parameters->codec_id);
		if (!codec) {
			fail(std::string("no decoder for ") + avcodec_get_name(parameters->codec_id) + " in " + filename);
		}
		StreamData stream;
		stream.type = parameters->codec_type;
		stream.context = avcodec_alloc_context3(codec);
		if (avcodec_parameters_to_context(stream.context, parameters) < 0 || avcodec_open2(stream.context, codec, nullptr) < 0) {
			fail(std::string("cannot open decoder in ") + filename);
		}
		if (stream.type == AVMEDIA_TYPE_AUDIO) {
			stream.sample_rate = stream.context->sample_rate;
			stream.channels = stream.context->ch_layout.nb_channels;
			stream.samples.resize(stream.channels);
		} else {
			stream.width = stream.context->width;
			stream.height = stream.context->height;
			stream.pixel_format = stream.context->pix_fmt;
		}
		map[i] = static_cast<int>(streams.size());
		streams.push_back(std::move(stream));
	}

	auto packet = av_packet_alloc();
	auto frame = av_frame_alloc();
	while (av_read_frame(format, packet) >= 0) {
		int const index = map[packet->stream_index];
		if (index >= 0) {
			auto& stream = streams[index];
			if (avcodec_send_packet(stream.context, packet) < 0) {
				fail(std::string("decode error in ") + filename);
			}
			drain(stream, frame);
		}
		av_packet_unref(packet);
	}
	for (auto& stream: streams) {
		avcodec_send_packet(stream.context, nullptr);
		drain(stream, frame);
		avcodec_free_context(&stream.context);
	}
	av_frame_free(&frame);
	av_packet_free(&packet);
	avformat_close_input(&format);
	return streams;
}


static bool
compare_audio(size_t index, StreamData const& a, StreamData const& b, double threshold)
{
	if (a.sample_rate != b.sample_rate || a.channels != b.channels) {
		printf("stream %zu: audio %d Hz %d channels vs %d Hz %d channels\n", index, a.sample_rate, a.channels, b.sample_rate, b.channels);
		return false;
	}
	if (a.samples.empty() || a.samples[0].size() != b.samples[0].size()) {
		printf("stream %zu: %zu samples vs %zu\n", index, a.samples.empty() ? 0 : a.samples[0].size(), b.samples.empty() ? 0 : b.samples[0].size());
		return a.samples.empty() && b.samples.empty();
	}

	double worst = 0;
	int worst_channel = 0;
	size_t worst_sample = 0;
	for (int c = 0; c < a.channels; ++c) {
		for (size_t i = 0; i < a.samples[c].size(); ++i) {
			double const d = std::fabs(static_cast<double>(a.samples[c][i]) - b.samples[c][i]);
			if (d > worst) {
				worst = d;
				worst_channel = c;
				worst_sample = i;
			}
		}
	}

	double const db = worst > 0 ? 20 * std::log10(worst) : -std::numeric_limits<double>::infinity();
	printf("stream %zu: audio, %zu samples x %d channels, largest difference %.2f dB", index, a.samples[0].size(), a.channels, db);
	if (worst > 0) {
		printf(" (channel %d, sample %zu)", worst_channel, worst_sample);
	}
	printf("\n");
	return db <= threshold;
}


static bool
compare_video(size_t index, StreamData const& a, StreamData const& b)
{
	if (a.width != b.width || a.height != b.height || a.pixel_format != b.pixel_format) {
		printf("stream %zu: video %dx%d %s vs %dx%d %s\n", index,
		       a.width, a.height, av_get_pix_fmt_name(static_cast<AVPixelFormat>(a.pixel_format)),
		       b.width, b.height, av_get_pix_fmt_name(static_cast<AVPixelFormat>(b.pixel_format)));
		return false;
	}
	if (a.frame_hashes.size() != b.frame_hashes.size()) {
		printf("stream %zu: %zu video frames vs %zu\n", index, a.frame_hashes.size(), b.frame_hashes.size());
		return false;
	}
	size_t differing = 0;
	size_t first = 0;
	for (size_t i = 0; i < a.frame_hashes.size(); ++i) {
		if (a.frame_hashes[i] != b.frame_hashes[i]) {
			if (differing++ == 0) {
				first = i;
			}
		}
	}
	printf("stream %zu: video, %zu frames, %zu differ", index, a.frame_hashes.size(), differing);
	if (differing) {
		printf(" (first: frame %zu)", first);
	}
	printf("\n");
	return differing == 0;
}


int
main(int argc, char* argv[])
{
	double threshold = -std::numeric_limits<double>::infinity();
	int arg = 1;
	if (arg + 1 < argc && std::string(argv[arg]) == "-t") {
		char* end = nullptr;
		threshold = strtod(argv[arg + 1], &end);
		if (end == argv[arg + 1] || *end != '\0') {
			fail(std::string("bad threshold ") + argv[arg + 1]);
		}
		arg += 2;
	}
	if (argc - arg != 2) {
		fprintf(stderr, "usage: %s [-t <dB>] <file-a> <file-b>\n", argv[0]);
		return 2;
	}

	av_log_set_level(AV_LOG_ERROR);
	auto const a = decode(argv[arg]);
	auto const b = decode(argv[arg + 1]);

	if (a.size() != b.size()) {
		printf("%zu audio/video streams vs %zu\n", a.size(), b.size());
		return 1;
	}

	bool same = true;
	for (size_t i = 0; i < a.size(); ++i) {
		if (a[i].type != b[i].type) {
			printf("stream %zu: %s vs %s\n", i, av_get_media_type_string(a[i].type), av_get_media_type_string(b[i].type));
			same = false;
		} else if (a[i].type == AVMEDIA_TYPE_AUDIO) {
			same = compare_audio(i, a[i], b[i], threshold) && same;
		} else {
			same = compare_video(i, a[i], b[i]) && same;
		}
	}
	return same ? 0 : 1;
}
