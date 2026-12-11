#ifndef LOGGER_H
#define LOGGER_H
#include <stdbool.h>
bool Logger_Init(void);                    // Mount FATFS, create next log_NN.txt
bool Logger_Write(const char *fmt, ...);   // printf-style append + \n
bool Logger_Close(void);                   // Sync + close + unmount
#endif