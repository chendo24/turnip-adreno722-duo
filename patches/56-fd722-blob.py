#!/usr/bin/env python3
"""FD722 (Retroid Pocket Duo, chip_id 0x43020100): own raw_magic_regs table, 32x16 tiles, no BV, no UBWC flag hint, QCTDD11168486 quirk.

Surgical edit of the FD722 add_gpus block in src/freedreno/common/freedreno_devices.py:
  1. adds a722_raw_magic_regs (38 entries, including REG_A6XX_RB_RBP_CNTL = 0x0)
     right before that block;
  2. in that block only, raw_magic_regs = a730_raw_magic_regs becomes a722_raw_magic_regs;
  3. in that block only, tile_align_w = 64 becomes tile_align_w = 32 (Mesa MR !47662,
     commit b374f8b63e);
  4. in that block only, [a7xx_base, a7xx_gen1] becomes
     [a7xx_base, a7xx_gen1, GPUProps(has_bv = False, enable_tp_ubwc_flag_hint = False, QCTDD11168486 = True)]
     (Mesa MR !47662, commit 65dba12a48: A722 has no separate BV pipe).

Provenance (audit C10 / P0-3 / v15.4 T1-1 + T1-12):
  The base 37 register entries in a722_raw_magic_regs and enable_tp_ubwc_flag_hint = False
  were inherited from the upstream fork base (sherft2607/turnip-adreno722-duo).
  REG_A6XX_RB_RBP_CNTL = 0x0 matches Qualcomm's Retroid Pocket Duo 512.800.73 blob and
  upstream a730/a740 tables (bmdhacks ee9ac13e29). QCTDD11168486 inserts a (sy)nop at the
  end of early preambles that write high draw constants (c256+) via ldc.k; A722 inherits
  has_early_preamble = True from a7xx_base.

Nothing else in the block is touched: num_ccu, tile_align_h, cs_shared_mem_size,
and gmem_size stay as upstream has them and are verified by 57-fd722-duo.py.

Strict: if the FD722 block or required anchors are not found exactly once, prints an
error and exits 1. Already applied: prints so and exits 0 without changing anything.
Also supports upgrading an already-applied v15.3 FD722 block cleanly without clobbering
d07's SP_CHICKEN_BITS_1 bit 13.

Run from the Mesa source root.
"""
import sys

NAME = "56-fd722-blob.py"
DEVICES = "src/freedreno/common/freedreno_devices.py"

CHIP_ANCHOR = "GPUId(chip_id=0x43020100"
OLD_REGS = "raw_magic_regs = a730_raw_magic_regs,"
NEW_REGS = "raw_magic_regs = a722_raw_magic_regs,"
OLD_PROPS = "[a7xx_base, a7xx_gen1],"
V153_PROPS = "[a7xx_base, a7xx_gen1, GPUProps(enable_tp_ubwc_flag_hint = False, QCTDD11168486 = True)],"
NEW_PROPS = "[a7xx_base, a7xx_gen1, GPUProps(has_bv = False, enable_tp_ubwc_flag_hint = False, QCTDD11168486 = True)],"
OLD_TILE_W = "tile_align_w = 64,"
NEW_TILE_W = "tile_align_w = 32,"
RB_RBP_LINE = "        [A6XXRegs.REG_A6XX_RB_RBP_CNTL,       0x00000000],\n"
RB_DBG_LINE = "        [A6XXRegs.REG_A6XX_RB_DBG_ECO_CNTL,   0x00000000],\n"
TABLE_HEAD = "a722_raw_magic_regs = [\n"

MAGIC_TABLE = TABLE_HEAD + """\
        [A6XXRegs.REG_A6XX_UCHE_CACHE_WAYS, 0x00040004],
        [A6XXRegs.REG_A6XX_TPL1_DBG_ECO_CNTL, 0x03000000],
        [A6XXRegs.REG_A6XX_TPL1_DBG_ECO_CNTL1, 0x00000700],

        [A6XXRegs.REG_A6XX_SP_CHICKEN_BITS, 0x00000400],
        [A6XXRegs.REG_A7XX_SP_CHICKEN_BITS_1, 0x01400400],
        [A6XXRegs.REG_A7XX_SP_CHICKEN_BITS_2, 0x00000010],
        [A6XXRegs.REG_A7XX_SP_CHICKEN_BITS_3, 0x00000000],

        [A6XXRegs.REG_A7XX_UCHE_UNKNOWN_0E10, 0x00000000],
        [A6XXRegs.REG_A7XX_UCHE_UNKNOWN_0E11, 0x00000000],
        [A6XXRegs.REG_A7XX_SP_HLSQ_DBG_ECO_CNTL, 0x00000000],
        [A6XXRegs.REG_A6XX_SP_DBG_ECO_CNTL, 0x11000000],

        [A6XXRegs.REG_A6XX_PC_MODE_CNTL, 0x00001f1f],
        [A6XXRegs.REG_A6XX_PC_DBG_ECO_CNTL, 0x20100000],
        [A6XXRegs.REG_A7XX_PC_UNKNOWN_9E24, 0x01fc7f00],

        [A6XXRegs.REG_A7XX_VFD_DBG_ECO_CNTL, 0x00000000],
        [A6XXRegs.REG_A7XX_SP_ISDB_CNTL, 0x00000000],
        [A6XXRegs.REG_A7XX_SP_UNKNOWN_AE6A, 0x00000000],
        [A6XXRegs.REG_A7XX_SP_HLSQ_TIMEOUT_THRESHOLD_DP, 0x00000080],
        [A6XXRegs.REG_A7XX_SP_HLSQ_DBG_ECO_CNTL_1, 0x00000000],
        [A6XXRegs.REG_A7XX_SP_HLSQ_MODE_CNTL, 0x00000000],

        [A6XXRegs.REG_A7XX_SP_UNKNOWN_AB01, 0x00000000],
        [A6XXRegs.REG_A7XX_SP_UNKNOWN_AB22, 0x00000000],
        [A6XXRegs.REG_A7XX_SP_UNKNOWN_B310, 0x00000000],

        [A6XXRegs.REG_A7XX_SP_UNKNOWN_0CE2,   0x00000000],
        [A6XXRegs.REG_A7XX_SP_UNKNOWN_0CE2+1, 0x00000000],
        [A6XXRegs.REG_A7XX_SP_UNKNOWN_0CE4,   0x00000000],
        [A6XXRegs.REG_A7XX_SP_UNKNOWN_0CE4+1, 0x00000000],
        [A6XXRegs.REG_A7XX_SP_UNKNOWN_0CE6,   0x00000000],
        [A6XXRegs.REG_A7XX_SP_UNKNOWN_0CE6+1, 0x00000000],

        [A6XXRegs.REG_A7XX_GRAS_ROTATION_CNTL, 0x00000000],
        [A6XXRegs.REG_A6XX_GRAS_DBG_ECO_CNTL,  0x00000800],

        [A6XXRegs.REG_A7XX_RB_UNKNOWN_8E79, 0x00000000],
        [A6XXRegs.REG_A7XX_RB_LRZ_CNTL2, 0x00000000],
        [A6XXRegs.REG_A7XX_RB_CCU_DBG_ECO_CNTL, 0x00080000],
        [A6XXRegs.REG_A6XX_VPC_DBG_ECO_CNTL, 0x02000000],
        [A6XXRegs.REG_A6XX_UCHE_UNKNOWN_0E12, 0x03200000],
        [A6XXRegs.REG_A6XX_RB_RBP_CNTL,       0x00000000],
        [A6XXRegs.REG_A6XX_RB_DBG_ECO_CNTL,   0x00000000],
]

"""


def fail(msg):
    print(f"{NAME}: ERROR {msg}")
    return 1


def main():
    try:
        with open(DEVICES, encoding="utf-8", newline="") as f:
            s = f.read()
    except OSError as e:
        return fail(f"cannot read {DEVICES}: {e}")

    if s.count(CHIP_ANCHOR) != 1:
        return fail(f"FD722 chip_id 0x43020100 found {s.count(CHIP_ANCHOR)} times, expected 1")
    idx = s.index(CHIP_ANCHOR)
    start = s.rfind("add_gpus([", 0, idx)
    end = s.find("\n    ))", idx)
    if start == -1 or end == -1:
        return fail("cannot delimit the FD722 add_gpus block")
    end += len("\n    ))")
    if "add_gpus(" in s[start + 1:idx]:
        return fail("another add_gpus( sits between the block start and the FD722 chip_id")
    block = s[start:end]

    has_table = s.count(TABLE_HEAD)
    done_regs = block.count(NEW_REGS)
    done_props = block.count(NEW_PROPS)
    done_tile_w = block.count(NEW_TILE_W)
    has_rb_rbp = False
    if has_table == 1:
        t_start = s.index(TABLE_HEAD)
        t_end = s.find("\n]\n", t_start)
        if t_end != -1:
            has_rb_rbp = "REG_A6XX_RB_RBP_CNTL" in s[t_start:t_end]

    if has_table == 1 and done_regs == 1 and done_props == 1 and done_tile_w == 1 and has_rb_rbp:
        print(f"{NAME}: already applied")
        return 0

    # Clean upgrade path from already-applied v15.3 tree (preserves d07 SP_CHICKEN_BITS_1)
    if has_table == 1 and done_regs == 1 and block.count(V153_PROPS) == 1 and block.count(OLD_TILE_W) == 1 and not has_rb_rbp:
        t_start = s.index(TABLE_HEAD)
        t_end = s.find("\n]\n", t_start)
        if t_end == -1:
            return fail("cannot delimit existing a722_raw_magic_regs table")
        table_str = s[t_start:t_end + 3]
        if table_str.count(RB_DBG_LINE) != 1:
            return fail("cannot locate RB_DBG_ECO_CNTL anchor in existing a722_raw_magic_regs")
        new_table_str = table_str.replace(RB_DBG_LINE, RB_RBP_LINE + RB_DBG_LINE, 1)
        new_block = block.replace(V153_PROPS, NEW_PROPS, 1).replace(OLD_TILE_W, NEW_TILE_W, 1)
        s = s[:t_start] + new_table_str + s[t_end + 3:start] + new_block + s[end:]
        with open(DEVICES, "w", encoding="utf-8", newline="") as f:
            f.write(s)
        print(f"{NAME}: upgraded v15.3 FD722 block (RB_RBP_CNTL = 0x0, tile_align_w = 32, has_bv = False)")
        return 0

    if has_table or done_regs or done_props:
        return fail(f"partially applied (table={has_table}, regs={done_regs}, props={done_props}, tile_w={done_tile_w}, rb_rbp={has_rb_rbp})")

    for anchor in (OLD_REGS, OLD_PROPS, OLD_TILE_W):
        n = block.count(anchor)
        if n != 1:
            return fail(f"anchor {anchor!r} found {n} times in the FD722 block, expected 1")

    new_block = (
        block.replace(OLD_REGS, NEW_REGS, 1)
             .replace(OLD_PROPS, NEW_PROPS, 1)
             .replace(OLD_TILE_W, NEW_TILE_W, 1)
    )
    s = s[:start] + MAGIC_TABLE + new_block + s[end:]

    with open(DEVICES, "w", encoding="utf-8", newline="") as f:
        f.write(s)
    print(f"{NAME}: applied (a722_raw_magic_regs + RB_RBP_CNTL = 0x0, tile_align_w = 32, has_bv = False, enable_tp_ubwc_flag_hint = False, QCTDD11168486 = True)")
    return 0


if __name__ == "__main__":
    sys.exit(main())
