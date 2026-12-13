#ifndef SD_LOGGER_H
#define SD_LOGGER_H
#include <stdbool.h>
bool SD_Logger_Init(void);                    // Mount FATFS, create next log_NNN.txt
bool SD_Logger_Write(const char *fmt, ...);   // printf-style append + \n
bool SD_Logger_Close(void);                   // Sync + close + unmount
#endif