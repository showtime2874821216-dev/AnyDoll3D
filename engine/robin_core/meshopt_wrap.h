/* meshopt_wrap.h: C facade over MIT meshoptimizer vertex-cache / overdraw passes. */
#ifndef ANYDOLL_MESHOPT_WRAP_H
#define ANYDOLL_MESHOPT_WRAP_H

#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

/* Reorder triangles inside [index_start, index_start+index_count) for mobile
 * vertex-cache and overdraw. Slot ranges stay intact so SlotDraw remains valid. */
void anydoll_meshopt_optimize_slot(uint32_t *indices, uint32_t index_start, uint32_t index_count,
                                   const float *positions_xyz, uint32_t vertex_count);

#ifdef __cplusplus
}
#endif
#endif
