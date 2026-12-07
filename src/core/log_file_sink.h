/*
 * log_file_sink.h - Where a logging format writes its files (#692)
 *
 * ARCHITECTURE.md §14.10: a format in outputs/formats/ never reaches into
 * transports/. The SD logger decides WHAT goes in a file (columns, rows, when
 * to roll to a new file, when to give up); this interface is HOW a file is
 * named, created, written, flushed and closed, and whether the card is there.
 *
 * It lives in core/ because both sides include it and both sit above core/:
 * the format (outputs/) uses it, the SD transport (transports/sd_log_file.*)
 * implements it, and main.cpp hands one to the other (sdLogSetSink()). A
 * native test hands the format a fake one.
 *
 * Every call that can block on a card (open, flush, close) holds its own
 * watchdog window inside the implementation; status calls never touch the card.
 */

#ifndef LOG_FILE_SINK_H
#define LOG_FILE_SINK_H

#include <Arduino.h>

// Watchdog scope for card I/O. A single SD operation on a marginal or absent
// card blocks for seconds inside the library while it retries, and RUN holds a
// 2 s watchdog (#243), so every blocking card access sits inside
//     WatchdogScope wd(SD_WDT_WINDOW_MS, SD_WDT_TAG);
// or the board resets (#331). Scopes nest; see core/watchdog.h (#541).
#define SD_WDT_WINDOW_MS 20000
#define SD_WDT_TAG       "SD"

class LogFileSink : public Print {
public:
    // A card was mounted at boot. Cards are only ever mounted then.
    virtual bool mounted() = 0;

    // Is the card still in the slot? Cheap; true where the platform has no
    // probe. Not idempotent on Teensy (see sdMediaPresent()): call it while the
    // answer is actionable and stop once it says no.
    virtual bool mediaPresent() = 0;

    // Claim the next unused log name and create it, empty, for writing.
    // Writes the name tried (8.3 + NUL) into `name`, also on a failed create,
    // for the message. Clears the write-failure state. False: names exhausted
    // or the create failed; `exhausted` says which.
    virtual bool openNext(char* name, size_t len, bool& exhausted) = 0;

    virtual bool isOpen() = 0;

    // Flush to the card; false when it didn't reach it. Not named flush():
    // Print has a void flush() on some cores.
    virtual bool sync() = 0;

    // Close the open file (no-op when none). flushFirst=false for a card known
    // to be gone: a cache flush to a dead card is what blocks longest.
    virtual void close(bool flushFirst) = 0;

    // A write since the open (or the last clearError) failed or came up short.
    virtual bool writeFailed() = 0;
    virtual void clearError() = 0;

    // Bytes in every file this session, the open one included. No card I/O.
    virtual uint64_t bytesWritten() = 0;

    using Print::write;
};

#endif // LOG_FILE_SINK_H
