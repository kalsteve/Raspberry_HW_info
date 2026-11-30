#ifndef HWMONITER_H
#define HWMONITER_H

#include <stddef.h>
#include <time.h>

typedef struct {
    char model[256];
    char hardware[256];
    char version[256];
    char serial_number[256];
    char linux_version[1024];
} BoardInfo;

typedef struct {
    int number;
    unsigned long long total_ticks;
    unsigned long long idle_ticks;
    unsigned long long clock;
    double usage;
} CpuInfo;

typedef struct {
    char *name;
    unsigned long long total;
    unsigned long long used;
    unsigned long long free;
    double usage;
} DiskInfo;

typedef struct {
    unsigned long long total;
    unsigned long long used;
    unsigned long long free;
    double usage;
} RamInfo;

typedef struct {
    unsigned long long rx;
    unsigned long long tx;
    unsigned long long rx_rate;
    unsigned long long tx_rate;
    double rx_percent;
    double tx_percent;
    struct timespec sampled_at;
    int has_sample;
} NetworkInfo;

typedef struct {
    BoardInfo board;
    CpuInfo *cpus;
    size_t cpu_count;
    double temperature;
    DiskInfo *disks;
    size_t disk_count;
    RamInfo ram;
    NetworkInfo network;
} HwInfo;

void hw_read_board(BoardInfo *board);
int hw_sample(HwInfo *hw, const char *interface);
void hw_clear(HwInfo *hw);

#endif
