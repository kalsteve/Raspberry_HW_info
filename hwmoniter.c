#include "hwmoniter.h"

#include <errno.h>
#include <mntent.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/statvfs.h>

static void trim_line(char *value)
{
    value[strcspn(value, "\r\n")] = '\0';
}

void hw_read_board(BoardInfo *board)
{
    char line[1024];
    FILE *file = fopen("/proc/cpuinfo", "r");
    if (file) {
        while (fgets(line, sizeof(line), file)) {
            char *value = strchr(line, ':');
            if (!value)
                continue;
            *value++ = '\0';
            line[strcspn(line, "\t")] = '\0';
            size_t key_length = strlen(line);
            while (key_length && line[key_length - 1] == ' ')
                line[--key_length] = '\0';
            value += strspn(value, " \t");
            trim_line(value);
            if (strcmp(line, "Model") == 0 ||
                (strcmp(line, "model name") == 0 && !board->model[0]))
                snprintf(board->model, sizeof(board->model), "%.255s", value);
            else if (strcmp(line, "Hardware") == 0)
                snprintf(board->hardware, sizeof(board->hardware), "%.255s", value);
            else if (strcmp(line, "Revision") == 0)
                snprintf(board->version, sizeof(board->version), "%.255s", value);
            else if (strcmp(line, "Serial") == 0)
                snprintf(board->serial_number, sizeof(board->serial_number), "%.255s", value);
        }
        fclose(file);
    }

    file = fopen("/proc/version", "r");
    if (file) {
        if (fgets(board->linux_version, sizeof(board->linux_version), file))
            trim_line(board->linux_version);
        fclose(file);
    }
}

static unsigned long long read_frequency(int number)
{
    char path[128];
    snprintf(path, sizeof(path), "/sys/devices/system/cpu/cpu%d/cpufreq/scaling_cur_freq", number);
    unsigned long long frequency = 0;
    FILE *file = fopen(path, "r");
    if (file) {
        if (fscanf(file, "%llu", &frequency) != 1)
            frequency = 0;
        fclose(file);
    }
    return frequency;
}

static double cpu_usage(const CpuInfo *current, const CpuInfo *previous)
{
    if (current->total_ticks <= previous->total_ticks ||
        current->idle_ticks < previous->idle_ticks)
        return 0.0;

    unsigned long long total = current->total_ticks - previous->total_ticks;
    unsigned long long idle = current->idle_ticks - previous->idle_ticks;
    return idle <= total ? 100.0 * (total - idle) / total : 0.0;
}

static double read_temperature(void)
{
    FILE *file = fopen("/sys/class/thermal/thermal_zone0/temp", "r");
    if (!file)
        return 0.0;

    long millidegrees = 0;
    if (fscanf(file, "%ld", &millidegrees) != 1)
        millidegrees = 0;
    fclose(file);
    return millidegrees / 1000.0;
}

static int sample_cpu(HwInfo *next, const HwInfo *previous)
{
    FILE *file = fopen("/proc/stat", "r");
    if (!file)
        return -1;

    char line[512];
    size_t capacity = 0;
    size_t prior = 0;
    while (fgets(line, sizeof(line), file) && strncmp(line, "cpu", 3) == 0) {
        char label[32];
        unsigned long long user, nice, system, idle, wait = 0, irq = 0, softirq = 0, steal = 0;
        if (sscanf(line, "%31s %llu %llu %llu %llu %llu %llu %llu %llu",
                   label, &user, &nice, &system, &idle, &wait, &irq, &softirq, &steal) < 5) {
            fclose(file);
            errno = EIO;
            return -1;
        }

        if (next->cpu_count == capacity) {
            capacity = capacity ? capacity * 2 : 8;
            CpuInfo *cpus = realloc(next->cpus, capacity * sizeof(*cpus));
            if (!cpus) {
                fclose(file);
                return -1;
            }
            next->cpus = cpus;
        }

        CpuInfo cpu = {
            .number = label[3] ? atoi(label + 3) : -1,
            // guest 시간은 이미 user와 nice에 포함되어 있다.
            .total_ticks = user + nice + system + idle + wait + irq + softirq + steal,
            .idle_ticks = idle + wait
        };
        while (prior < previous->cpu_count && previous->cpus[prior].number < cpu.number)
            ++prior;
        if (prior < previous->cpu_count && previous->cpus[prior].number == cpu.number)
            cpu.usage = cpu_usage(&cpu, &previous->cpus[prior]);
        if (cpu.number >= 0)
            cpu.clock = read_frequency(cpu.number);
        next->cpus[next->cpu_count++] = cpu;
    }
    int failed = ferror(file) || next->cpu_count == 0;
    fclose(file);
    if (failed) {
        errno = EIO;
        return -1;
    }

    next->temperature = read_temperature();
    return 0;
}

static int sample_ram(RamInfo *ram)
{
    FILE *file = fopen("/proc/meminfo", "r");
    if (!file)
        return -1;
    char line[256];
    unsigned long long available = 0;
    int has_available = 0;
    while (fgets(line, sizeof(line), file)) {
        if (sscanf(line, "MemTotal: %llu", &ram->total) == 1)
            continue;
        if (sscanf(line, "MemFree: %llu", &ram->free) == 1)
            continue;
        if (sscanf(line, "MemAvailable: %llu", &available) == 1)
            has_available = 1;
    }
    int failed = ferror(file) || ram->total == 0;
    fclose(file);
    if (failed) {
        errno = EIO;
        return -1;
    }
    if (!has_available)
        available = ram->free;
    ram->used = available < ram->total ? ram->total - available : 0;
    ram->usage = 100.0 * ram->used / ram->total;
    return 0;
}

static int sample_disks(HwInfo *hw)
{
    FILE *file = setmntent("/proc/mounts", "r");
    if (!file)
        return -1;
    struct mntent *entry;
    while ((entry = getmntent(file))) {
        const char *device = entry->mnt_fsname;
        if (strncmp(device, "/dev/", 5) != 0)
            continue;

        size_t index = 0;
        while (index < hw->disk_count && strcmp(hw->disks[index].name, device + 5) != 0)
            ++index;
        if (index < hw->disk_count)
            continue;

        struct statvfs stats;
        if (statvfs(entry->mnt_dir, &stats) == -1 || !stats.f_blocks)
            continue;
        DiskInfo *disks = realloc(hw->disks, (hw->disk_count + 1) * sizeof(*disks));
        if (!disks) {
            endmntent(file);
            return -1;
        }
        hw->disks = disks;
        char *name = strdup(device + 5);
        if (!name) {
            endmntent(file);
            return -1;
        }

        unsigned long long block_size = stats.f_frsize ? stats.f_frsize : stats.f_bsize;
        hw->disks[hw->disk_count++] = (DiskInfo){
            .name = name,
            .total = stats.f_blocks * block_size / 1024,
            .used = (stats.f_blocks - stats.f_bavail) * block_size / 1024,
            .free = stats.f_bavail * block_size / 1024,
            .usage = 100.0 * (stats.f_blocks - stats.f_bavail) / stats.f_blocks
        };
    }
    int failed = ferror(file);
    endmntent(file);
    if (failed) {
        errno = EIO;
        return -1;
    }
    return 0;
}

static int sample_network(NetworkInfo *next, const NetworkInfo *previous, const char *interface)
{
    FILE *file = fopen("/proc/net/dev", "r");
    if (!file)
        return -1;

    char line[512];
    while (fgets(line, sizeof(line), file)) {
        char *separator = strchr(line, ':');
        if (!separator)
            continue;
        *separator = '\0';
        char *name = line + strspn(line, " \t");
        if (strcmp(name, interface) != 0)
            continue;

        // /proc/net/dev는 수신 통계 8개 뒤에 송신 바이트를 기록한다.
        unsigned long long rx_bytes, tx_bytes;
        if (sscanf(separator + 1, "%llu %*s %*s %*s %*s %*s %*s %*s %llu",
                   &rx_bytes, &tx_bytes) == 2) {
            next->rx = rx_bytes;
            next->tx = tx_bytes;
            next->has_sample = 1;
        }
        break;
    }
    int failed = ferror(file);
    fclose(file);
    if (failed) {
        errno = EIO;
        return -1;
    }
    if (clock_gettime(CLOCK_MONOTONIC, &next->sampled_at) == -1)
        return -1;
    double seconds = (double)(next->sampled_at.tv_sec - previous->sampled_at.tv_sec) +
                     (next->sampled_at.tv_nsec - previous->sampled_at.tv_nsec) / 1e9;
    if (next->has_sample && previous->has_sample && seconds > 0) {
        if (next->rx >= previous->rx)
            next->rx_rate = (next->rx - previous->rx) / seconds;
        if (next->tx >= previous->tx)
            next->tx_rate = (next->tx - previous->tx) / seconds;
        if (previous->rx_rate)
            next->rx_percent = 100.0 * next->rx_rate / previous->rx_rate;
        if (previous->tx_rate)
            next->tx_percent = 100.0 * next->tx_rate / previous->tx_rate;
    }
    return 0;
}

void hw_clear(HwInfo *hw)
{
    free(hw->cpus);
    for (size_t i = 0; i < hw->disk_count; ++i)
        free(hw->disks[i].name);
    free(hw->disks);
    *hw = (HwInfo){0};
}

int hw_sample(HwInfo *hw, const char *interface)
{
    // 수집에 실패하면 직전 스냅샷을 그대로 제공한다.
    HwInfo next = {.board = hw->board};
    if (sample_cpu(&next, hw) == -1 || sample_ram(&next.ram) == -1 ||
        sample_disks(&next) == -1 ||
        sample_network(&next.network, &hw->network, interface) == -1) {
        int error = errno;
        hw_clear(&next);
        errno = error;
        return -1;
    }
    hw_clear(hw);
    *hw = next;
    return 0;
}
