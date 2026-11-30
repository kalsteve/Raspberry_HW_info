#include "toJson.h"

#include <stdio.h>

// 추가에 성공하면 부모가 value를 소유한다.
static int add_field(struct json_object *parent, const char *key, struct json_object *value)
{
    if (!value)
        return -1;
    if (json_object_object_add(parent, key, value) == 0)
        return 0;
    json_object_put(value);
    return -1;
}

static int add_string(struct json_object *object, const char *key, const char *value)
{
    return add_field(object, key, json_object_new_string(value));
}

static int add_integer(struct json_object *object, const char *key, unsigned long long value)
{
    char text[32];
    snprintf(text, sizeof(text), "%llu", value);
    return add_string(object, key, text);
}

static int add_decimal(struct json_object *object, const char *key, double value, int precision)
{
    char text[64];
    snprintf(text, sizeof(text), "%.*f", precision, value);
    return add_string(object, key, text);
}

static struct json_object *board_to_json(const BoardInfo *board)
{
    struct json_object *object = json_object_new_object();
    if (!object)
        return NULL;

    if (add_string(object, "model", board->model) ||
        add_string(object, "serial_number", board->serial_number) ||
        add_string(object, "hardware", board->hardware) ||
        add_string(object, "version", board->version) ||
        add_string(object, "linux_version", board->linux_version)) {
        json_object_put(object);
        return NULL;
    }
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
        if (!object ||
            add_integer(object, "CPU_ID", cpu->number + 1) ||
            add_decimal(object, "usage", cpu->usage, 2) ||
            add_integer(object, "clock", cpu->clock) ||
            add_decimal(object, "temp", hw->temperature, 2) ||
            json_object_array_add(array, object) != 0) {
            json_object_put(object);
            json_object_put(array);
            return NULL;
        }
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
        if (!object ||
            add_string(object, "DISK_ID", disk->name) ||
            add_decimal(object, "usage", disk->usage, 2) ||
            add_integer(object, "total_size", disk->total) ||
            add_integer(object, "used_size", disk->used) ||
            add_integer(object, "free_size", disk->free) ||
            json_object_array_add(array, object) != 0) {
            json_object_put(object);
            json_object_put(array);
            return NULL;
        }
    }
    return array;
}

static struct json_object *ram_to_json(const RamInfo *ram)
{
    struct json_object *object = json_object_new_object();
    if (!object)
        return NULL;

    if (add_decimal(object, "usage", ram->usage, 2) ||
        add_integer(object, "total", ram->total) ||
        add_integer(object, "used", ram->used) ||
        add_integer(object, "free", ram->free)) {
        json_object_put(object);
        return NULL;
    }
    return object;
}

static struct json_object *network_to_json(const NetworkInfo *network)
{
    struct json_object *object = json_object_new_object();
    if (!object)
        return NULL;

    if (add_integer(object, "receive_per_second", network->rx_rate) ||
        add_integer(object, "transmit_per_second", network->tx_rate) ||
        add_decimal(object, "receive_percent", network->rx_percent, 0) ||
        add_decimal(object, "transmit_percent", network->tx_percent, 0)) {
        json_object_put(object);
        return NULL;
    }
    return object;
}

struct json_object *hw_to_json(const HwInfo *hw)
{
    struct json_object *root = json_object_new_object();
    if (!root)
        return NULL;

    if (add_field(root, "BOARD_INFO", board_to_json(&hw->board)) ||
        add_field(root, "CPU_INFO", cpus_to_json(hw)) ||
        add_field(root, "DISK_INFO", disks_to_json(hw)) ||
        add_field(root, "RAM_INFO", ram_to_json(&hw->ram)) ||
        add_field(root, "NETWORK_INFO", network_to_json(&hw->network))) {
        json_object_put(root);
        return NULL;
    }
    return root;
}
