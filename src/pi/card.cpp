// The SD card: our settings, the program of the Wi-Fi chip, and the recordings. FAT32, as the firmware of the Pi needs it.
#include "pi.h"
#include <SDCard/emmc.h>
#include <circle/interrupt.h>
#include <circle/timer.h>
#include <fatfs/ff.h>
#include <fatfs/diskio.h>

static CEMMCDevice *card;
static FATFS files;
static bool works;

bool card_works(void) { return works; }

// A card that did not answer may come back from another computer, or be another one. What FatFs still remembers of it, and wanted to write,
// must not get onto it then: it looks at the card anew the next time, and files that are open are none any more
bool card_ok(int result)
{
    if (result == FR_DISK_ERR || result == FR_INT_ERR || result == FR_NOT_READY) files.fs_type = 0;
    return result == FR_OK;
}

bool card_start(void)
{
    awake stay;
    card = new CEMMCDevice(CInterruptSystem::Get(), CTimer::Get());
    if (!card->Initialize()) return say("card: there is no SD card that answers"), false;
    FRESULT r = f_mount(&files, "SD:", 1);
    if (r != FR_OK) return say("card: its files cannot be read (FatFs error %d)", r), false;
    works = true;
    unsigned mb, free_mb;
    card_size(&mb, &free_mb);
    say("card: %u MB, %u MB free", mb, free_mb);
    return true;
}

void card_size(unsigned *mb, unsigned *free_mb)
{
    *mb = *free_mb = 0;
    if (!works || !files.fs_type) return;
    awake stay;
    DWORD clusters;
    FATFS *f;
    if (!card_ok(f_getfree("SD:", &clusters, &f))) return;     // it may have to count them, on the card
    *mb = (unsigned)((uint64_t)(f->n_fatent - 2) * f->csize / 2048);
    *free_mb = (unsigned)((uint64_t)clusters * f->csize / 2048);
}

char *card_read(const char *name, size_t *n)
{
    awake stay;
    FIL f;
    char path[280];
    text(path, sizeof path, "SD:/%s", name);
    if (!works || !card_ok(f_open(&f, path, FA_READ))) return NULL;
    size_t size = f_size(&f);
    if (size > CARD_READ) size = CARD_READ;
    char *all = new char[size + 1];
    UINT got = 0;
    if (all && (!card_ok(f_read(&f, all, size, &got)) || got != size)) {
        delete[] all;
        all = NULL;
    }
    f_close(&f);
    if (!all) return NULL;
    all[size] = 0;
    *n = size;
    return all;
}

// Whoever pulls the plug in the middle of this leaves the old file, or the new one, but never half of one. Between the last two steps there is
// for a moment only the one with the other name: who reads it has to look there, too
bool card_write(const char *name, const void *from, size_t n)
{
    awake stay;
    FIL f;
    UINT done = 0;
    char path[280], first[280];
    text(path, sizeof path, "SD:/%s", name);
    text(first, sizeof first, "SD:/%s.new", name);
    if (!works || !card_ok(f_open(&f, first, FA_WRITE | FA_CREATE_ALWAYS))) return false;
    bool ok = card_ok(f_write(&f, from, (UINT)n, &done)) && done == n;
    ok = card_ok(f_close(&f)) && ok;                           // it is on the card after this
    if (ok) f_unlink(path);
    return ok && card_ok(f_rename(first, path));
}

size_t card_file(const char *name)
{
    awake stay;
    FILINFO info;
    char path[280];
    text(path, sizeof path, "SD:/%s", name);
    return works && card_ok(f_stat(path, &info)) && !(info.fattrib & AM_DIR) ? info.fsize : 0;
}

// FatFs asks the card once for each cluster of a file, and clusters can be as small as 1 KB. Here it only says where they are, and all that
// lie one after the other come at once: 40 times faster. The others have to wait for as long as one piece takes. 64 KB are 3 ms with a good
// card, but in the emulator they can be a second: then the pieces get smaller
bool card_load(const char *name, char *to, size_t n)
{
    enum { MOST = 64 << 10, LEAST = 2 << 10 };
    size_t at_once = MOST;
    FIL f;
    char path[280];
    text(path, sizeof path, "SD:/%s", name);
    awake stay;
    if (!works || !card_ok(f_open(&f, path, FA_READ))) return false;
    const size_t cluster = (size_t)files.csize * FF_MAX_SS;
    DWORD first = 0;
    size_t run = 0;                                            // so many bytes from there on
    bool ok = f_size(&f) == n;
    for (size_t at = 0; ok && (at < n || run); at += cluster) {
        if (at < n) ok = card_ok(f_lseek(&f, at + FF_MAX_SS < n ? at + FF_MAX_SS : n));                   // so f.clust is the one at this place
        if (ok && at < n && run && run < at_once && f.clust == first + run / cluster) {
            run += cluster;
            continue;
        }
        if (ok && run) {
            ok = ff_mutex_take(files.ldrv);
            const uint64_t start = clock_us();
            if (ok) ok = card_ok(disk_read(files.pdrv, (BYTE *)to, files.database + (LBA_t)(first - 2) * files.csize, (UINT)(run / FF_MAX_SS)) ? FR_DISK_ERR : FR_OK);
            ff_mutex_give(files.ldrv);
            const uint64_t took = clock_us() - start;
            if (took > 10000 && at_once > LEAST) at_once /= 2;
            if (took < 4000 && at_once < MOST) at_once *= 2;
            to += run;
            let_others();
        }
        first = f.clust;
        run = at < n ? cluster : 0;
    }
    f_close(&f);
    return ok;
}
