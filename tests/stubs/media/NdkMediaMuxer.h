#pragma once
#include <sys/types.h>
#include "NdkMediaCodec.h"
struct AMediaMuxer; typedef int OutputFormat;
enum { AMEDIAMUXER_OUTPUT_FORMAT_MPEG_4 = 0 };
AMediaMuxer* AMediaMuxer_new(int fd, OutputFormat format);
ssize_t AMediaMuxer_addTrack(AMediaMuxer*, const AMediaFormat*);
media_status_t AMediaMuxer_start(AMediaMuxer*); media_status_t AMediaMuxer_stop(AMediaMuxer*); media_status_t AMediaMuxer_delete(AMediaMuxer*);
media_status_t AMediaMuxer_writeSampleData(AMediaMuxer*, size_t, const uint8_t*, const AMediaCodecBufferInfo*);
