#pragma once

#ifdef __cplusplus
extern "C" {
#endif

#define PLUGIN_NAME "tally-obs"

void obs_log(int log_level, const char *format, ...);

#ifdef __cplusplus
}
#endif
