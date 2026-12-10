#pragma once
#include <cstdint>
struct AMediaFormat; typedef int32_t media_status_t;
#define AMEDIA_OK 0
AMediaFormat* AMediaFormat_new(); media_status_t AMediaFormat_delete(AMediaFormat*);
void AMediaFormat_setString(AMediaFormat*, const char*, const char*); void AMediaFormat_setInt32(AMediaFormat*, const char*, int32_t);
extern const char* AMEDIAFORMAT_KEY_MIME; extern const char* AMEDIAFORMAT_KEY_WIDTH; extern const char* AMEDIAFORMAT_KEY_HEIGHT;
extern const char* AMEDIAFORMAT_KEY_BIT_RATE; extern const char* AMEDIAFORMAT_KEY_FRAME_RATE; extern const char* AMEDIAFORMAT_KEY_I_FRAME_INTERVAL;
extern const char* AMEDIAFORMAT_KEY_COLOR_FORMAT;
