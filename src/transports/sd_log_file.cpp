/*
 * sd_log_file.cpp - The SD card as a LogFileSink (#692)
 *
 * Moved out of output_sdlog.cpp so the format includes nothing from
 * transports/ (ARCHITECTURE.md §14.10). The behaviour is unchanged; the
 * comments explaining it came along.
 */

#include "sd_log_file.h"

#if INCLUDE_SD_LOGGING

#include "sd_fs.h"   // SD library for this platform (STM32: SDIO)
#include "sd_manager.h"
#include "../core/watchdog.h"
#include "../core/message_api.h"
#include "../core/log_tags.h"

#ifndef FLASHMEM
#define FLASHMEM
#endif

// Highest sequence number expressible as LOG####.CSV.
#define SDLOG_MAX_FILE_INDEX 9999

namespace {

// Has a write to this file failed? On STM32, FatFs latches the first disk
// error on the file object and refuses further writes.
inline bool fileWriteFailed(File& f) {
#if defined(ARDUINO_ARCH_STM32)
    return f._fil && f._fil->err;
#else
    return f.getWriteError();
#endif
}

// flush(), saying whether it reached the card. Elsewhere a failed flush shows
// up through getWriteError() on the next write, so this reports success.
//
// On STM32 one retry: f_sync() first checks the card with CMD13, and the card
// can answer with a stale "previous command's CRC was bad" flag that it clears
// on that same read. FatFs reports it as FR_INVALID_OBJECT, though the card
// and file are fine and an immediate second f_sync() succeeds. This hit the
// first flush of every log on the Feather (#583). A pulled card fails both.
inline bool fileFlush(File& f) {
#if defined(ARDUINO_ARCH_STM32)
    if (!f._fil) return false;
    FRESULT r = f_sync(f._fil);
    if (r == FR_INVALID_OBJECT || r == FR_NOT_READY) r = f_sync(f._fil);
    return r == FR_OK;
#else
    f.flush();
    return true;
#endif
}

class SdLogFile : public LogFileSink {
public:
    bool mounted() override      { return isSDInitialized(); }
    bool mediaPresent() override { return sdMediaPresent(); }
    bool isOpen() override       { return (bool)file_; }

    // Write through here instead of the File, so a write that loses bytes is
    // caught. FatFs f_write() runs the same CMD13 check as f_sync(), and when
    // the card's stale flag lands there (#583) it writes nothing and records
    // no error on the file, so fileWriteFailed() can't see it and a value,
    // comma or newline would vanish from a row. On STM32 a refused write
    // (0 bytes) is retried once; it was refused before anything was written,
    // so the retry can't duplicate data. Any write still short is remembered.
    size_t write(uint8_t c) override { return write(&c, 1); }
    size_t write(const uint8_t* buf, size_t n) override {
        size_t w = file_.write(buf, n);
#if defined(ARDUINO_ARCH_STM32)
        if (w == 0 && n) w = file_.write(buf, n);
#endif
        if (w != n) short_ = true;
        return w;
    }

    bool writeFailed() override { return short_ || (file_ && fileWriteFailed(file_)); }
    void clearError() override  { short_ = false; if (file_) file_.clearWriteError(); }

    FLASHMEM bool openNext(char* name, size_t len, bool& exhausted) override {
        WatchdogScope window(SD_WDT_WINDOW_MS, SD_WDT_TAG);   // name scan + create are card I/O
        exhausted = false;
        char next[13];   // 8.3 + NUL
        const NameScan scan = claimNextName(next, sizeof(next));
        if (len) {
            strncpy(name, next, len);
            name[len - 1] = '\0';
        }
        if (scan == NAME_EXHAUSTED) { exhausted = true; return false; }
        if (scan == NAME_READ_ERROR) {
            // Not "free": the card couldn't be read. Creating the file now could
            // overwrite an existing log (#700), so fail and let the logger stop.
            msg.debug.error(TAG_SD, "SD read failed checking %s - not creating a log", next);
            return false;
        }
        file_ = openNew(next);
        short_ = false;
        return (bool)file_;
    }

    bool sync() override {
        if (!file_) return true;
        WatchdogScope window(SD_WDT_WINDOW_MS, SD_WDT_TAG);   // blocks for seconds on a bad card
        return fileFlush(file_);
    }

    FLASHMEM void close(bool flushFirst) override {
        if (!file_) return;
        // flush()/close() are card I/O and block for seconds on a card that has
        // gone away; a closing path is exactly when the card is most likely to
        // be missing (#331).
        //
        // flushFirst=false is the pulled-card path: the flush is both
        // redundant (close() syncs anyway) and the single most dangerous call
        // available, since a cache flush to a dead card is what blocks past
        // even the wide window. What makes the remaining close() survivable is
        // that the logger flushes at the end of every row, so the block cache
        // is normally already clean when removal is detected.
        WatchdogScope window(SD_WDT_WINDOW_MS, SD_WDT_TAG);
        if (flushFirst) file_.flush();
        closedBytes_ += file_.position();   // in the handle, no card I/O
        file_.close();
    }

    // position(), not size(): every log file is new and written sequentially,
    // so they agree, but on ESP32 size() stat()s the card after a write and
    // position() is in memory on both platforms. A status poll must not touch
    // the card.
    uint64_t bytesWritten() override {
        return closedBytes_ + (file_ ? (uint64_t)file_.position() : 0);
    }

private:
    /**
     * Claim the next unused LOG####.CSV.
     *
     * Sequential rather than millis()-derived: millis() restarts at 0 every
     * boot, so the old scheme regenerated the same name after a power cycle
     * and FILE_WRITE appended, interleaving two drives in one file. It also
     * produced a 10-character basename once millis() reached 100000, which the
     * SD library's 8.3 short-name limit rejects outright.
     *
     * index_ persists across calls so a rotation or a re-enable resumes the
     * scan instead of restarting it. A card holding thousands of logs makes
     * this a long run of lookups, inside openNext()'s watchdog window.
     */
    enum NameScan : uint8_t { NAME_FREE, NAME_TAKEN, NAME_EXHAUSTED, NAME_READ_ERROR };

    NameScan claimNextName(char* name, size_t len) {
        for (uint16_t i = index_ + 1; i <= SDLOG_MAX_FILE_INDEX; i++) {
            snprintf(name, len, "LOG%04u.CSV", (unsigned)i);
            switch (nameState(name)) {
                case NAME_FREE:       index_ = i; return NAME_FREE;
                case NAME_READ_ERROR: return NAME_READ_ERROR;
                default:              break;   // NAME_TAKEN: try the next one
            }
            watchdogReset();
        }
        return NAME_EXHAUSTED;
    }

    // Free, taken, or unreadable.
    // STM32SD's SD.exists() returns false on ANY error, so a failed read of a
    // directory sector looked like a free name, and the logger overwrote that
    // log (#700). Ask FatFs directly and keep "no such file" apart from errors.
    // Elsewhere SD.exists() is the only call, so openNew() never truncates:
    // a false "free" there appends to a log instead of destroying it.
    static NameScan nameState(const char* name) {
#if defined(ARDUINO_ARCH_STM32)
        FILINFO fi;
        const FRESULT r = f_stat(name, &fi);
        if (r == FR_NO_FILE) return NAME_FREE;
        if (r == FR_OK)      return NAME_TAKEN;
        return NAME_READ_ERROR;
#else
        return SD.exists(name) ? NAME_TAKEN : NAME_FREE;
#endif
    }

    // Create a new, empty file without ever truncating one that exists (#700).
    // STM32: FA_CREATE_NEW, so FatFs refuses an existing name; passing a mode
    // other than FILE_WRITE also skips STM32SD's own exists() check, the one
    // that turned a read error into FA_CREATE_ALWAYS. ESP32: its FILE_WRITE is
    // "w", which truncates; FILE_APPEND creates a missing file the same way.
    // Teensy: FILE_WRITE already appends.
    static File openNew(const char* name) {
#if defined(ARDUINO_ARCH_STM32)
        return SD.open(name, FA_WRITE | FA_CREATE_NEW);
#elif defined(ESP32)
        return SD.open(name, FILE_APPEND);
#else
        return SD.open(name, FILE_WRITE);
#endif
    }

    File     file_;
    bool     short_       = false;
    uint16_t index_       = 0;   // last sequence number handed out
    uint64_t closedBytes_ = 0;   // sizes of this session's closed files (#536)
};

SdLogFile s_sdLogFile;

}  // namespace

LogFileSink* sdLogFile() { return &s_sdLogFile; }

#endif // INCLUDE_SD_LOGGING
