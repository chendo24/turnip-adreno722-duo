#!/usr/bin/env python3
"""FD722 (Retroid Pocket Duo, chip_id 0x43020100): read-only invariant guard.

Runs after 56-fd722-blob.py and fails the build if the FD722, a722_raw_magic_regs,
a7xx_gen1, or a7xx_base blocks in src/freedreno/common/freedreno_devices.py drift
from the hardware parameters and critical A7xx gen1 silicon invariants for Adreno 722:

  FD722 block:
    gmem_size = 1024 * 1024
    num_ccu = 2                  (2 CCUs / 2 SPs; 1 causes spilling corruption)
    tile_align_w = 32            (Mesa MR !47662 b374f8b63e: 32x16 GMEM tiles)
    tile_align_h = 16
    cs_shared_mem_size = 32 * 1024 (matches OEM blob maxComputeSharedMemorySize)
    raw_magic_regs = a722_raw_magic_regs
    has_bv = False               (Mesa MR !47662 65dba12a48: no separate BV pipe)
    enable_tp_ubwc_flag_hint = False
    QCTDD11168486 = True         (early-preamble ldc.k c256+ sync quirk)

  a722_raw_magic_regs table:
    REG_A6XX_RB_RBP_CNTL = 0x0   (matches Duo 512.800.73 blob & a730/a740 tables)

  a7xx_gen1 block:
    max_desc_prefetches_fs = 4
    max_desc_prefetches_non_fs = 8
    max_desc_prefetches_binning_vs = 16
    QCTDD07824087 = True
    QCTDD08049535 = True
    has_subpass_fence != True    (A7xx gen1 silicon has no SUBPASS_FENCE)
    has_fsr_attachment_tile_mode != True (A7xx gen1 requires linear FSR)

  a7xx_base block:
    has_generic_clear = True
    has_early_preamble = True

Never edits files. Prints "guard ok (...)" and exits 0, or exits 1 on mismatch.
Run from the Mesa source root.
"""
import re
import sys

NAME = "57-fd722-duo.py"
DEVICES_PY = "src/freedreno/common/freedreno_devices.py"

EXPECT_FD722 = (
    ("gmem_size", r"gmem_size\s*=\s*1024\s*\*\s*1024\s*,", "gmem_size = 1024 * 1024"),
    ("num_ccu", r"num_ccu\s*=\s*2\s*,", "num_ccu = 2"),
    ("tile_align_w", r"tile_align_w\s*=\s*32\s*,", "tile_align_w = 32"),
    ("tile_align_h", r"tile_align_h\s*=\s*16\s*,", "tile_align_h = 16"),
    ("cs_shared_mem_size", r"cs_shared_mem_size\s*=\s*32\s*\*\s*1024\s*,", "cs_shared_mem_size = 32 * 1024"),
    ("raw_magic_regs", r"raw_magic_regs\s*=\s*a722_raw_magic_regs\s*,", "raw_magic_regs = a722_raw_magic_regs"),
    ("has_bv", r"has_bv\s*=\s*False\b", "has_bv = False"),
    ("enable_tp_ubwc_flag_hint", r"enable_tp_ubwc_flag_hint\s*=\s*False\b", "enable_tp_ubwc_flag_hint = False"),
    ("QCTDD11168486", r"QCTDD11168486\s*=\s*True\b", "QCTDD11168486 = True"),
)

EXPECT_MAGIC = (
    ("REG_A6XX_RB_RBP_CNTL", r"\[A6XXRegs\.REG_A6XX_RB_RBP_CNTL\s*,\s*0x0+\s*\]", "RB_RBP_CNTL = 0x0"),
)

EXPECT_GEN1 = (
    ("max_desc_prefetches_fs", r"max_desc_prefetches_fs\s*=\s*4\s*,", "max_desc_prefetches_fs = 4"),
    ("max_desc_prefetches_non_fs", r"max_desc_prefetches_non_fs\s*=\s*8\s*,", "max_desc_prefetches_non_fs = 8"),
    ("max_desc_prefetches_binning_vs", r"max_desc_prefetches_binning_vs\s*=\s*16\s*,", "max_desc_prefetches_binning_vs = 16"),
    ("QCTDD07824087", r"QCTDD07824087\s*=\s*True\s*,", "QCTDD07824087 = True"),
    ("QCTDD08049535", r"QCTDD08049535\s*=\s*True\s*,", "QCTDD08049535 = True"),
)

FORBID_GEN1 = (
    ("has_subpass_fence", r"has_subpass_fence\s*=\s*True\b"),
    ("has_fsr_attachment_tile_mode", r"has_fsr_attachment_tile_mode\s*=\s*True\b"),
)

EXPECT_BASE = (
    ("has_generic_clear", r"has_generic_clear\s*=\s*True\s*,", "has_generic_clear = True"),
    ("has_early_preamble", r"has_early_preamble\s*=\s*True\s*,", "has_early_preamble = True"),
)


def extract_gpuprops_block(src, name):
    m = re.search(rf"^{name}\s*=\s*GPUProps\((.*?)\n\s*\)", src, re.M | re.S)
    return m.group(1) if m else None


def extract_magic_table(src, name):
    m = re.search(rf"^{name}\s*=\s*\[(.*?)\n\]", src, re.M | re.S)
    return m.group(1) if m else None


def check_expect(scope, block, checks):
    bad = False
    for key, pattern, text in checks:
        if not re.search(r"\b" + pattern if not pattern.startswith(r"\[") else pattern, block):
            m = re.search(rf"\b{key}\s*=\s*([^,\n)]+)", block)
            print(
                f"{NAME}: ERROR {scope} {key} is "
                f"{m.group(1).strip() if m else 'missing'}, "
                f"expected {text.split('= ', 1)[1]}",
                file=sys.stderr,
            )
            bad = True
    return bad


def main():
    try:
        with open(DEVICES_PY, encoding="utf-8") as f:
            src = f.read()
    except OSError as e:
        print(f"{NAME}: ERROR cannot read {DEVICES_PY}: {e}", file=sys.stderr)
        return 1

    idx = src.find("GPUId(chip_id=0x43020100")
    start = src.rfind("add_gpus([", 0, idx) if idx != -1 else -1
    end = src.find("\n    ))", idx) if idx != -1 else -1
    if start == -1 or end == -1:
        print(f"{NAME}: ERROR FD722 (0x43020100) block not found", file=sys.stderr)
        return 1
    fd722_block = src[start:end]

    magic_block = extract_magic_table(src, "a722_raw_magic_regs")
    gen1_block = extract_gpuprops_block(src, "a7xx_gen1")
    base_block = extract_gpuprops_block(src, "a7xx_base")
    if magic_block is None:
        print(f"{NAME}: ERROR a722_raw_magic_regs table not found", file=sys.stderr)
        return 1
    if gen1_block is None:
        print(f"{NAME}: ERROR a7xx_gen1 GPUProps block not found", file=sys.stderr)
        return 1
    if base_block is None:
        print(f"{NAME}: ERROR a7xx_base GPUProps block not found", file=sys.stderr)
        return 1

    bad = False
    bad |= check_expect("FD722", fd722_block, EXPECT_FD722)
    bad |= check_expect("a722_raw_magic_regs", magic_block, EXPECT_MAGIC)
    bad |= check_expect("a7xx_gen1", gen1_block, EXPECT_GEN1)
    bad |= check_expect("a7xx_base", base_block, EXPECT_BASE)

    for key, pattern in FORBID_GEN1:
        if re.search(r"\b" + pattern, gen1_block) or re.search(r"\b" + pattern, fd722_block):
            print(f"{NAME}: ERROR {key} must not be True on FD722 / a7xx_gen1", file=sys.stderr)
            bad = True

    if bad:
        return 1

    summary = ", ".join(t for _, _, t in EXPECT_FD722 + EXPECT_MAGIC)
    print(f"guard ok ({summary}; a7xx_gen1 & a7xx_base verified)")
    return 0


if __name__ == "__main__":
    sys.exit(main())
