#include "toJson.h"

#include <stdio.h>

static void add_integer(struct json_object *object, const char *key, unsigned long long value)
{
    char text[32];
    snprintf(text, sizeof(text), "%llu", value);
    json_object_object_add(object, key, json_object_new_string(text));
}

static void add_decimal(struct json_object *object, const char *key, double value, int precision)
{
    char text[64];
    snprintf(text, sizeof(text), "%.*f", precision, value);
    json_object_object_add(object, key, json_object_new_string(text));
}

static struct json_object *board_to_json(const BoardInfo *board)
{
    struct json_object *object = json_object_new_object();
    if (!object)
        return NULL;
    json_object_object_add(object, "model", json_object_new_string(board->model));
    json_object_object_add(object, "serial_number", json_object_new_string(board->serial_number));
    json_object_object_add(object, "hardware", json_object_new_string(board->hardware));
    json_object_object_add(object, "version", json_object_new_string(board->version));
    json_object_object_add(object, "linux_version", json_object_new_string(board->linux_version));
    return object;
}

static struct json_object *cpus_to_json(const HwInfo *hw)
{
    struct json_object *array = json_object_new_array();
    if (!array)
        return NULL;
    for (size_t i = 0; i < hw->cpu_count; ++i) {
        const CpuInfo *cpu = &hw->cpus[i];
        struct json_object *object = json_object_new_object();
        if (!object || json_object_array_add(array, object) == -1) {
            json_object_put(object);
            json_object_put(array);
            return NULL;
        }
        add_integer(object, "CPU_ID", cpu->number + 1);
        add_decimal(object, "usage", cpu->usage, 2);
        add_integer(object, "clock", cpu->clock);
        add_decimal(object, "temp", hw->temperature, 2);
    }
    return array;
}

static struct json_object *disks_to_json(const HwInfo *hw)
{
    struct json_object *array = json_object_new_array();
    if (!array)
        return NULL;
    for (size_t i = 0; i < hw->disk_count; ++i) {
        const DiskInfo *disk = &hw->disks[i];
        struct json_object *object = json_object_new_object();
        if (!object || json_object_array_add(array, object) == -1) {
            json_object_put(object);
            json_object_put(array);
            return NULL;
        }
        json_object_object_add(object, "DISK_ID", json_object_new_string(disk->name));
        add_decimal(object, "usage", disk->usage, 2);
        add_integer(object, "total_size", disk->total);
        add_integer(object, "used_size", disk->used);
        add_integer(object, "free_size", disk->free);
    }
    return array;
}

static struct json_object *ram_to_json(const RamInfo *ram)
{
    struct json_object *object = json_object_new_object();
    if (!object)
        return NULL;
    add_decimal(object, "usage", ram->usage, 2);
    add_integer(object, "total", ram->total);
    add_integer(object, "used", ram->used);
    add_integer(object, "free", ram->free);
    return object;
}

static struct json_object *network_to_json(const NetworkInfo *network)
{
    struct json_object *object = json_object_new_object();
    if (!object)
        return NULL;
    add_integer(object, "receive_per_second", network->rx_rate);
    add_integer(object, "transmit_per_second", network->tx_rate);
    add_decimal(object, "receive_percent", network->rx_percent, 0);
    add_decimal(object, "transmit_percent", network->tx_percent, 0);
    return object;
}

struct json_object *hw_to_json(const HwInfo *hw)
{
    struct json_object *root = json_object_new_object();
    if (!root)
        return NULL;

    struct {
        const char *key;
        struct json_object *value;
    } sections[] = {
        {"BOARD_INFO", board_to_json(&hw->board)},
        {"CPU_INFO", cpus_to_json(hw)},
        {"DISK_INFO", disks_to_json(hw)},
        {"RAM_INFO", ram_to_json(&hw->ram)},
        {"NETWORK_INFO", network_to_json(&hw->network)}
    };

    int failed = 0;
    for (size_t i = 0; i < sizeof(sections) / sizeof(sections[0]); ++i) {
        if (!sections[i].value ||
            json_object_object_add(root, sections[i].key, sections[i].value) == -1) {
            json_object_put(sections[i].value);
            failed = 1;
        }
    }
    if (failed) {
        json_object_put(root);
        return NULL;
    }
    return root;
}
