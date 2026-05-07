#include "plugin-support.h"

#include <obs.h>
#include <stdarg.h>
#include <stdio.h>
#include <string.h>

void obs_log(int log_level, const char *format, ...)
{
	size_t length = 4 + strlen(PLUGIN_NAME) + strlen(format) + 1;
	char *fmt = (char *)malloc(length);
	if (!fmt)
		return;

	snprintf(fmt, length, "[%s] %s", PLUGIN_NAME, format);

	va_list args;
	va_start(args, format);
	blogva(log_level, fmt, args);
	va_end(args);

	free(fmt);
}
