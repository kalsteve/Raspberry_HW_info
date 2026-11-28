#include "hwmoniter.h"
#include "toJson.h"

#include <assert.h>
#include <stdio.h>

int main(void)
{
    HwInfo hw = {0};
    hw_read_board(&hw.board);
    assert(hw.board.linux_version[0]);

    for (int sample = 0; sample < 2; ++sample) {
        assert(hw_sample(&hw, "lo") == 0);
        assert(hw.cpu_count > 0 && hw.cpus[0].number == -1);
        assert(hw.ram.total > 0 && hw.ram.used <= hw.ram.total);
        assert(hw.network.has_sample);

        for (size_t i = 0; i < hw.cpu_count; ++i)
            assert(hw.cpus[i].usage >= 0 && hw.cpus[i].usage <= 100);

        struct json_object *root = hw_to_json(&hw);
        assert(root);
        struct json_object *cpus;
        assert(json_object_object_get_ex(root, "CPU_INFO", &cpus));
        assert(json_object_array_length(cpus) == hw.cpu_count);
        assert(json_object_to_json_string(root));
        json_object_put(root);
    }

    hw_clear(&hw);
    puts("Hardware sampling and JSON serialization passed.");
    return 0;
}
