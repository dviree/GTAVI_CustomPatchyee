/* cp_patches.h -- Modular stock-checked patcher for GTA VI (PPSA38500 01.002.002). */
#ifndef CP_PATCHES_H
#define CP_PATCHES_H

#include "cp_config.h"
#include <stddef.h>
#include <stdint.h>

/* Safety checks also enforced across modules */
int cp_is_cave_blacklisted(uint32_t rva, size_t len);
int cp_is_profix_stub_got(uint32_t rva);

/* Apply all static/early patches for this GTA VI launch.
 * Returns count of successfully active/applied patch groups. */
int cp_apply_all_patches(uint32_t pid, uint64_t base, struct cp_config *cfg);

/* Apply own_block-dependent patches once 0x0e800000..0x0e840000 is mapped.
 * Returns count of successfully active/applied own_block groups. */
int cp_apply_ownblock_patches(uint32_t pid, uint64_t base, struct cp_config *cfg);

#endif /* CP_PATCHES_H */
