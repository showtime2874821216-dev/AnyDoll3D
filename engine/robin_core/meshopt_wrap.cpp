/* meshopt_wrap.cpp: per-slot meshoptimizer passes (MIT). */
#include "meshopt_wrap.h"
#include "../third_party/meshoptimizer/meshoptimizer.h"

#include <stdlib.h>
#include <string.h>

extern "C" void anydoll_meshopt_optimize_slot(uint32_t *indices, uint32_t index_start, uint32_t index_count,
                                              const float *positions_xyz, uint32_t vertex_count)
{
    if (!indices || !positions_xyz || index_count < 3 || (index_count % 3u) != 0u || vertex_count == 0)
        return;
    uint32_t *slot = indices + index_start;
    uint32_t *tmp = (uint32_t *)malloc((size_t)index_count * sizeof(uint32_t));
    if (!tmp) return;
    meshopt_optimizeVertexCache(tmp, slot, index_count, vertex_count);
    meshopt_optimizeOverdraw(slot, tmp, index_count, positions_xyz, vertex_count, sizeof(float) * 3, 1.05f);
    free(tmp);
}
