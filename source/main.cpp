#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <thread>
#include <atomic>

#include <switch.h>

extern "C" {
#include "titles.h"
#include "transfer_progress.h"
}

#include "NspMtpDatabase.h"
#include "MtpServer.h"
#include "MtpStorage.h"
#include "usb.h"
#include "USBMtpInterface.h"
#include "log.h"

using namespace android;

static TitleList g_titles;
static std::atomic<bool> g_running{true};

/* ── ANSI color codes (work on Switch console + nxlink terminal) ──────────── */
#define C_RESET   "\x1b[0m"
#define C_BOLD    "\x1b[1m"
#define C_RED     "\x1b[31m"
#define C_GREEN   "\x1b[32m"
#define C_YELLOW  "\x1b[33m"
#define C_BLUE    "\x1b[34m"
#define C_MAGENTA "\x1b[35m"
#define C_CYAN    "\x1b[36m"
#define C_WHITE   "\x1b[37m"
#define C_DIM     "\x1b[2m"

/* ── progress bar drawing ─────────────────────────────────────────────────── */

static const int PROGRESS_ROW  = 28;
static const int BAR_WIDTH     = 30;

static void drawProgressBar(void) {
    if (!g_transfer.active) {
        printf("\x1b[%d;1H%-80s", PROGRESS_ROW,     "");
        printf("\x1b[%d;1H%-80s", PROGRESS_ROW + 1,  "");
        printf("\x1b[%d;1H%-80s", PROGRESS_ROW + 2,  "");
        printf("\x1b[%d;1H  " C_DIM "Idle - waiting for PC to copy files" C_RESET "%-30s", PROGRESS_ROW, "");
        return;
    }

    uint64_t sent  = g_transfer.bytes_sent;
    uint64_t total = g_transfer.total_bytes;
    if (total == 0) total = 1;

    int pct = (int)(sent * 100 / total);
    if (pct > 100) pct = 100;

    int filled = pct * BAR_WIDTH / 100;

    char bar[BAR_WIDTH + 1];
    for (int i = 0; i < BAR_WIDTH; i++)
        bar[i] = (i < filled) ? '#' : '-';
    bar[BAR_WIDTH] = 0;

    unsigned long sent_mb  = (unsigned long)(sent  / (1024ULL * 1024));
    unsigned long total_mb = (unsigned long)(total / (1024ULL * 1024));

    printf("\x1b[%d;1H  " C_CYAN "Dumping:" C_RESET " %.42s", PROGRESS_ROW, g_transfer.title_name);
    printf("\x1b[%d;1H  " C_GREEN "[%s]" C_RESET " %d%%  %lu / %lu MB     ",
           PROGRESS_ROW + 1, bar, pct, sent_mb, total_mb);
    printf("\x1b[%d;1H%-80s", PROGRESS_ROW + 2, "");
}

/* ── print the title list (to both Switch console and nxlink) ─────────────── */

static void printTitleList(void) {
    u64 total_sz = 0;

    printf(C_BOLD C_CYAN "  %-4s  %-36s  %8s" C_RESET "\n", "Type", "Title", "Size");
    printf(C_DIM "  ----  ------------------------------------  --------" C_RESET "\n");

    for (u32 i = 0; i < g_titles.count; i++) {
        TitleInfo *t = &g_titles.titles[i];
        total_sz += t->total_nsp_size;

        const char *tag, *tag_color;
        if (t->meta_type == NcmContentMetaType_Patch) {
            tag = "UPD"; tag_color = C_YELLOW;
        } else if (t->meta_type == NcmContentMetaType_AddOnContent) {
            tag = "DLC"; tag_color = C_MAGENTA;
        } else {
            tag = "BASE"; tag_color = C_GREEN;
        }

        unsigned long mb = (unsigned long)(t->total_nsp_size / (1024ULL * 1024));

        if (i < 22) {
            printf("  %s%-4s" C_RESET "  %-36.36s  " C_WHITE "%5lu MB" C_RESET "\n",
                   tag_color, tag, t->name, mb);
        }
    }

    if (g_titles.count > 22)
        printf(C_DIM "  ... and %u more" C_RESET "\n", g_titles.count - 22);

    printf("\n  Total: " C_YELLOW C_BOLD "%lu.%lu GB" C_RESET " across "
           C_YELLOW "%u" C_RESET " title(s)\n\n",
           (unsigned long)(total_sz / (1024ULL*1024*1024)),
           (unsigned long)((total_sz % (1024ULL*1024*1024)) * 10 / (1024ULL*1024*1024)),
           g_titles.count);
}

/* ── controller thread (+ progress updates) ───────────────────────────────── */

static void ui_thread(MtpServer* server) {
    padConfigureInput(1, HidNpadStyleSet_NpadStandard);
    PadState pad;
    padInitializeDefault(&pad);

    bool last_active = false;

    while (g_running && appletMainLoop()) {
        padUpdate(&pad);
        if (padGetButtonsDown(&pad) & HidNpadButton_Plus) {
            server->stop();
            g_running = false;
            break;
        }

        bool active = g_transfer.active;

        if (active || active != last_active) {
            drawProgressBar();
            consoleUpdate(NULL);

            if (active && !last_active) {
                printf("\r\n");
                fprintf(stderr,
                    C_CYAN "[TRANSFER]" C_RESET " Started: %s (%lu MB)\n",
                    g_transfer.title_name,
                    (unsigned long)(g_transfer.total_bytes / (1024ULL * 1024)));
            }
            if (!active && last_active) {
                fprintf(stderr,
                    C_GREEN "[TRANSFER]" C_RESET " Complete: %s\n",
                    g_transfer.title_name);
            }
        }

        last_active = active;
        svcSleepThread(active ? 100000000ULL : 200000000ULL);
    }
}

/* ── main ─────────────────────────────────────────────────────────────────── */

int main(int argc, char* argv[]) {
    consoleInit(NULL);

    printf(C_BOLD C_CYAN);
    printf("  ========================================\n");
    printf("        DumpSwitch v2.0 (MTP)\n");
    printf("        USB NSP Dumper\n");
    printf("  ========================================" C_RESET "\n\n");

    fprintf(stderr, C_CYAN "[DumpSwitch]" C_RESET " Starting up...\n");

    printf("  Initializing services...\n");
    consoleUpdate(NULL);

    Result rc = titlesInit();
    if (R_FAILED(rc)) {
        printf(C_RED "  Failed to init: 0x%08X" C_RESET "\n", rc);
        printf("  Use title override (hold R when launching a game).\n");
        fprintf(stderr, C_RED "[ERROR]" C_RESET " titlesInit failed: 0x%08X\n", rc);
        consoleUpdate(NULL);
        goto wait_exit;
    }

    printf("  Enumerating installed titles...\n");
    consoleUpdate(NULL);

    rc = titlesEnumerate(&g_titles);
    if (R_FAILED(rc)) {
        printf(C_RED "  Failed to enumerate: 0x%08X" C_RESET "\n", rc);
        fprintf(stderr, C_RED "[ERROR]" C_RESET " titlesEnumerate failed: 0x%08X\n", rc);
        consoleUpdate(NULL);
        titlesExit();
        goto wait_exit;
    }

    printf("  Found " C_YELLOW "%u" C_RESET " title(s):\n\n", g_titles.count);
    printTitleList();

    fprintf(stderr, C_GREEN "[DumpSwitch]" C_RESET " Found %u title(s)\n", g_titles.count);
    for (u32 i = 0; i < g_titles.count; i++) {
        TitleInfo *t = &g_titles.titles[i];
        const char *tag = "BASE";
        if (t->meta_type == NcmContentMetaType_Patch)             tag = "UPD ";
        else if (t->meta_type == NcmContentMetaType_AddOnContent) tag = "DLC ";
        fprintf(stderr, "  [%s] %s (%lu MB)\n",
                tag, t->name, (unsigned long)(t->total_nsp_size / (1024ULL * 1024)));
    }

    {
        struct usb_device_descriptor device_descriptor = {};
        device_descriptor.bLength            = USB_DT_DEVICE_SIZE;
        device_descriptor.bDescriptorType    = USB_DT_DEVICE;
        device_descriptor.bcdUSB             = 0x0110;
        device_descriptor.bMaxPacketSize0    = 0x40;
        device_descriptor.idVendor           = 0x057e;
        device_descriptor.idProduct          = 0x4000;
        device_descriptor.bcdDevice          = 0x0100;
        device_descriptor.bNumConfigurations = 0x01;

        UsbInterfaceDesc infos[1];
        USBMtpInterface *mtp_intf = new USBMtpInterface(0, &infos[0]);

        rc = usbInitialize(&device_descriptor, 1, infos);
        if (R_FAILED(rc)) {
            printf(C_RED "  Failed to start USB: 0x%08X" C_RESET "\n", rc);
            fprintf(stderr, C_RED "[ERROR]" C_RESET " usbInitialize failed: 0x%08X\n", rc);
            consoleUpdate(NULL);
            titlesFree(&g_titles);
            titlesExit();
            delete mtp_intf;
            goto wait_exit;
        }

        mtpServerSetTitleList(&g_titles);

        MtpStorage* storage = new MtpStorage(
            0x00010001, "/virtual/", "Installed Titles",
            0, false, 0xFFFFFFFFFFFFFFFFULL);

        MtpDatabase* db = new NspMtpDatabase(&g_titles);
        db->addStoragePath("/virtual/", "Installed Titles", 0x00010001, false);

        MtpServer* server = new MtpServer(mtp_intf, db, false, 0, 0, 0);

        printf(C_GREEN "  Ready!" C_RESET " Connect USB cable to your PC.\n");
        printf("  The Switch will appear as a device in Explorer.\n");
        printf("  Copy .nsp files from it to dump your games.\n\n");
        printf("  Press " C_YELLOW "+" C_RESET " to exit.\n\n");

        fprintf(stderr, C_GREEN "[DumpSwitch]" C_RESET " MTP server ready, waiting for USB connection\n");

        consoleUpdate(NULL);

        std::thread th(ui_thread, server);
        server->addStorage(storage);
        server->run();
        g_running = false;
        th.join();

        fprintf(stderr, C_CYAN "[DumpSwitch]" C_RESET " Shutting down...\n");

        delete server;
        delete db;
        delete storage;
        delete mtp_intf;

        usbExit();
    }

    titlesFree(&g_titles);
    titlesExit();
    consoleExit(NULL);
    return 0;

wait_exit:
    {
        padConfigureInput(1, HidNpadStyleSet_NpadStandard);
        PadState pad;
        padInitializeDefault(&pad);
        printf("\n  Press + to exit.\n");
        consoleUpdate(NULL);
        while (appletMainLoop()) {
            padUpdate(&pad);
            if (padGetButtonsDown(&pad) & HidNpadButton_Plus) break;
            svcSleepThread(50000000ULL);
        }
    }
    consoleExit(NULL);
    return 1;
}
