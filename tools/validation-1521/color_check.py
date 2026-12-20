#!/usr/bin/env python3
# SPDX-License-Identifier: MIT
"""Compile the new rule in isolation and verify its scope and fallback."""
from pathlib import Path
import tempfile
import subprocess
import sys

relative = Path('src/freedreno/vulkan/tu_autotune.cc')
src = (Path(sys.argv[1]) / relative).read_text()
a = src.index("   /* The same query stream can alternate")
b = src.index("   bool tune_small_a722 = false;", a)
rule = src[a:b]
assert src.count('return forced("A722 queried depth store"') == 1
assert src.count('return forced("A722 queried color store"') == 1
if len(sys.argv) > 2:
    assert src[:a] + src[b:] == (Path(sys.argv[2]) / relative).read_text()

stub = r"""
#include <cassert>
#include <cstdint>
#include <cstring>

enum class algorithm { BANDWIDTH };
enum class mod_flag { BIG_GMEM };
enum class render_mode { SYSMEM, NORMAL };
constexpr uint32_t VK_SAMPLE_COUNT_1_BIT = 1;
constexpr uint32_t VK_ATTACHMENT_UNUSED = ~0u;
struct Config {
   bool enabled, big;
   bool is_enabled(algorithm) const { return enabled; }
   bool test(mod_flag) const { return big; }
};
struct Device {
   struct Instance { struct { struct { const char *engine_name; } app_info; } vk; } *instance;
};
struct Pass {
   uint32_t subpass_count, attachment_count;
   struct Sub { unsigned color_count; bool feedback_loop_color, feedback_loop_ds, feedback_invalidate; struct { uint32_t attachment; } depth_stencil_attachment; } subpasses[1];
   struct Att { bool store; uint32_t samples; bool will_be_resolved; } attachments[2];
};
struct State { uint32_t occlusion_query_count_in_rp; };
static render_mode choose(bool small_gmem, bool small_draw_candidate, uint32_t tile_count,
                          Config config, State *rp_state, Pass *pass, Device *device,
                          bool has_gmem_input_att, bool has_transient_msaa_resolve)
{
   auto forced = [](const char *, render_mode mode) { return mode; };
""" + rule + r"""
   return render_mode::NORMAL;
}
int main()
{
   Device::Instance instance{};
   Device dev{&instance};
   unsigned direct = 0;
   for (unsigned m=0; m < (1u << 19); ++m) {
      auto f = [m](unsigned bit) -> bool { return (m & (1u << bit)) != 0; };
      instance.vk.app_info.engine_name = f(0) ? "nxnative" : (f(1) ? "other" : nullptr);
      Config cfg{f(1), !f(2)};
      State r{f(3)};
      Pass p{};
      p.subpass_count = f(4) ? 1 : 2;
      p.attachment_count = 2;
      p.subpasses[0] = {f(5), !f(6), !f(7), !f(8), {1}};
      p.attachments[0] = {f(17), f(9) ? 1u : 2u, !f(10)};
      p.attachments[1] = {f(18), f(11) ? 1u : 4u, !f(12)};
      auto result = choose(f(13),f(14),f(15)?2:1,cfg,&r,&p,&dev,!f(16),false);
      bool expected = (m & 0x1ffffu) == 0x1ffffu && (m >> 17) != 0;
      assert((result == render_mode::SYSMEM) == expected);
      if (expected) {
         assert(choose(true,true,2,cfg,&r,&p,&dev,false,true) == render_mode::NORMAL);
         p.subpasses[0].depth_stencil_attachment.attachment = VK_ATTACHMENT_UNUSED;
         assert(choose(true,true,2,cfg,&r,&p,&dev,false,false) == render_mode::NORMAL);
         p.attachment_count = 1;
         assert(choose(true,true,2,cfg,&r,&p,&dev,false,false) == render_mode::NORMAL);
         p.subpasses[0].depth_stencil_attachment.attachment = 1;
         p.subpasses[0].color_count = 2;
         p.attachment_count = 3;
         assert(choose(true,true,2,cfg,&r,&p,&dev,false,false) == render_mode::NORMAL);
         p.attachment_count = 2;
         assert(choose(true,true,2,cfg,&r,&p,&dev,false,false) == render_mode::NORMAL);
         p.subpasses[0].color_count = 1;
         p.attachment_count = 3;
         assert(choose(true,true,2,cfg,&r,&p,&dev,false,false) == render_mode::NORMAL);
         ++direct;
      }
   }
   assert(direct == 3);
}
"""
with tempfile.TemporaryDirectory() as d:
    name = Path(d) / 'selector'
    subprocess.run(['g++', '-std=c++17', '-Wall', '-Wextra', '-Werror', '-O1',
                    '-fsanitize=address,undefined', '-fno-sanitize-recover=all',
                    '-no-pie', '-x', 'c++', '-', '-o', name], input=stub, text=True, check=True)
    subprocess.run([name], check=True)
print('PASS 524288 selector combinations plus MRT, color-only, unused depth and resolve exclusions')
