#include "SD_Logger.h"
#include "fatfs.h"
#include <stdarg.h>
#include <stdio.h>
#include <string.h>

static FIL *g_log_file = NULL;

static uint16_t prv_FindNextLogNumber(void) {
    uint16_t max_num = 0;
    FILINFO fno;
    DIR dir;
    FRESULT fr = f_opendir(&dir, "");
    if (fr != FR_OK) return 1;
    while (1) {
        fr = f_readdir(&dir, &fno);
        if (fr != FR_OK || fno.fname[0] == 0) break;
        // Check for pattern "log_XXX.txt"
        if (strlen(fno.fname) == 11 && strncmp(fno.fname, "log_", 4) == 0 && strcmp(fno.fname + 7, ".txt") == 0) {
            char num_str[4] = { fno.fname[4], fno.fname[5], fno.fname[6], 0 };
            uint16_t num = (uint16_t)atoi(num_str);
            if (num > max_num) max_num = num;
        }
    }
    f_closedir(&dir);
    return max_num + 1;
}

bool SD_Logger_Init(void) {
    FRESULT fr = f_mount(&USERFatFS, USERPath, 1);
    if (fr != FR_OK) return false;
    uint16_t next = prv_FindNextLogNumber();
    char filename[16];
    snprintf(filename, sizeof(filename), "log_%03u.txt", next);
    fr = f_open(&USERFile, filename, FA_CREATE_ALWAYS | FA_WRITE);
    if (fr != FR_OK) return false;
    g_log_file = &USERFile;
    return true;
}

bool SD_Logger_Write(const char *fmt, ...) {
    if (!g_log_file) return false;
    char buf[256];
    va_list args;
    va_start(args, fmt);
    int len = vsnprintf(buf, sizeof(buf), fmt, args);
    va_end(args);
    if (len <= 0 || len >= (int)sizeof(buf)) return false;
    // Append newline if not present
    if (buf[len-1] != '\n') {
        buf[len++] = '\n';
        buf[len] = '\0';
    }
    UINT bw;
    FRESULT fr = f_write(g_log_file, buf, len, &bw);
    if (fr != FR_OK || bw != (UINT)len) return false;
    fr = f_sync(g_log_file);
    return fr == FR_OK;
}

bool SD_Logger_Close(void) {
    if (!g_log_file) return true;
    FRESULT fr = f_close(g_log_file);
    g_log_file = NULL;
    f_mount(NULL, USERPath, 0);
    return fr == FR_OK;
}