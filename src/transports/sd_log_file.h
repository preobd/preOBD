/*
 * sd_log_file.h - The SD card as a LogFileSink (#692)
 *
 * The file half of SD logging: LOG####.CSV naming, create, write, flush,
 * close, write-failure detection and the media probe. The format half (what
 * goes in the file) is outputs/formats/output_sdlog.cpp; main.cpp joins them
 * with sdLogSetSink(sdLogFile()).
 */

#ifndef SD_LOG_FILE_H
#define SD_LOG_FILE_H

#include "../config.h"

#if INCLUDE_SD_LOGGING
#include "../core/log_file_sink.h"

// The one SD log file sink. Never null.
LogFileSink* sdLogFile();
#endif

#endif // SD_LOG_FILE_H
