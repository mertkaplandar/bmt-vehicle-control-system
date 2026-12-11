#ifndef LOG_API_H
#define LOG_API_H
#include <stdbool.h>
bool Log_Init(void);                    // Mount FATFS, open log file
bool Log_Write(const char *fmt, ...);   // printf-style append + \n
bool Log_Close(void);                   // Sync + close + unmount
#endif