#ifndef TO_JSON_H
#define TO_JSON_H

#include <json-c/json_object.h>

#include "hwmoniter.h"

struct json_object *hw_to_json(const HwInfo *hw);

#endif
