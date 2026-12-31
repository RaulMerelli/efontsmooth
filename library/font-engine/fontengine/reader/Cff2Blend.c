#include "fontengine/reader/CffOutlineInternal.h"

int fe_cff2_blend(const Cff2VariationStore *store, uint32_t variation_index, double *stack,
                   uint32_t *stack_count)
{
    const Cff2VariationData *data;
    uint32_t value_count, region_count, required, base, value_index;
    double count_value;
    if (store == 0 || stack == 0 || stack_count == 0 || variation_index >= store->data_count ||
        *stack_count == 0u || *stack_count > 513u)
        return 0;
    count_value = stack[*stack_count - 1u];
    if (count_value < 1.0 || count_value > 513.0 || count_value != (double)(uint32_t)count_value)
        return 0;
    value_count = (uint32_t)count_value;
    data = &store->data[variation_index];
    region_count = data->region_count;
    if (value_count > (UINT32_MAX - 1u) / (region_count + 1u))
        return 0;
    required = value_count * (region_count + 1u) + 1u;
    if (required > *stack_count)
        return 0;
    base = *stack_count - required;
    for (value_index = 0u; value_index < value_count; ++value_index) {
        uint32_t region_index;
        double value = stack[base + value_index];
        for (region_index = 0u; region_index < region_count; ++region_index) {
            const uint16_t region = data->region_indices[region_index];
            const double delta = stack[base + value_count + value_index * region_count + region_index];
            value += delta * store->region_scalars[region];
        }
        stack[base + value_index] = value;
    }
    *stack_count = base + value_count;
    return 1;
}
