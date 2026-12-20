#!/usr/bin/env python3
# SPDX-License-Identifier: MIT
"""Compile the selected Mesa tree's actual cache publication and drain paths.
Only device plumbing and memory objects are stubs. A mutex hook forces
a pressure drain immediately after publishing the BO, including in the
otherwise hard-to-hit interval before the freeing call returns.
"""
from pathlib import Path
import tempfile, subprocess, argparse

ap=argparse.ArgumentParser()
ap.add_argument("mesa",type=Path)
ap.add_argument("--old",action="store_true",help="require the old accounting failure")
ap.add_argument("--tight",action="store_true",help="also exercise eviction at 8 BOs or 1 MiB")
args=ap.parse_args()
src=args.mesa/"src"
kgsl=(src/"freedreno/vulkan/tu_knl_kgsl.cc").read_text()
budget=(src/"vulkan/runtime/vk_memory.h").read_text()
def snippet(s,a,b):
    p=s.index(a)
    return s[p:s.index(b,p)]
budget=snippet(budget,'static inline uint64_t\nvk_memory_budget_used(','#ifdef __cplusplus')
drain=snippet(kgsl,('void\ntu_kgsl_bo_cache_drain(' if args.old else 'static bool\nkgsl_drain_cached_bos('),'static VkResult\nkgsl_bo_init(')
finish=snippet(kgsl,'static void\nkgsl_bo_finish(','static VkResult\nkgsl_sparse_vma_init(')
pre=r"""
#include <cassert>
#include <atomic>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <mutex>
#include <thread>
#include <vector>
#include <unistd.h>
#include <sys/mman.h>
#define VK_MAX_MEMORY_HEAPS 1
#define TU_KGSL_BO_CACHE_MAX_BOS 8
#define TU_KGSL_BO_CACHE_MAX_BYTES (1024*1024)
#define IOCTL_KGSL_GPUMEM_FREE_ID 19
#define TU_RMV(...)
#define tu_dump_bo_del(...)
#define tu_debug_bos_del(...)
#define p_atomic_dec_zero(p) (__atomic_sub_fetch((p),1,__ATOMIC_ACQ_REL)==0)
#define p_atomic_read(p) __atomic_load_n((p),__ATOMIC_ACQUIRE)
#define p_atomic_add(p,v) ((void)__atomic_add_fetch((p),(v),__ATOMIC_ACQ_REL))
#define p_atomic_add_return(p,v) __atomic_add_fetch((p),(v),__ATOMIC_ACQ_REL)
struct vk_memory_budget { alignas(8) uint64_t heap_used[1]; };
struct kgsl_gpumem_free_id { unsigned id; };
struct tu_bo {
   uint32_t gem_handle,refcnt;
   uint64_t size;
   void *map,*host_ptr,*base;
   const char *name;
   int shared_fd;
   bool kgsl_cacheable, kgsl_was_mapped, never_unmap, lazy, dump;
};
struct physical_dev {
   struct { uint64_t size; } heap;
   vk_memory_budget *memory_budget;
   int local_fd;
};
struct tu_device {
   physical_dev *physical_device;
   struct {
      std::mutex mtx;
      bool initialized;
      uint32_t count;
      uint64_t total_bytes;
      tu_bo *bos[TU_KGSL_BO_CACHE_MAX_BOS];
   } kgsl_bo_cache;
};
static std::atomic<unsigned> frees;
static tu_device *drain_on_unlock;
void tu_kgsl_bo_cache_drain(tu_device *);
static void mtx_lock(std::mutex *m) { m->lock(); }
static void mtx_unlock(std::mutex *m) {
   m->unlock();
   if (drain_on_unlock) {
      auto *d=drain_on_unlock;
      drain_on_unlock=nullptr;
      tu_kgsl_bo_cache_drain(d);
   }
}
static int safe_ioctl(int,int op,kgsl_gpumem_free_id *req) {
   assert(op==IOCTL_KGSL_GPUMEM_FREE_ID && req->id);
   frees++;
   return 0;
}
"""
post=r"""
int main() {
   vk_memory_budget budget{};
   physical_dev p{{536870912},&budget,1};
   tu_device d{};
   d.physical_device=&p;
   d.kgsl_bo_cache.initialized=true;
   auto init=[](tu_bo &b,uint32_t id){
      b={};
      b.gem_handle=id; b.refcnt=1; b.kgsl_cacheable=true;
      b.size=65536; b.shared_fd=-1;
   };
   tu_bo b;
   init(b,1);
   drain_on_unlock=&d;
   kgsl_bo_finish(&d,&b);
   assert(d.kgsl_bo_cache.count==0 && !b.gem_handle && frees==1);
   auto used=vk_memory_budget_used(&budget,0);
   printf("drain at unlock, 65536 bytes, reported after drain: %llu\n",
          (unsigned long long)used);
#ifdef EXPECT_OLD
   assert(used==uint64_t(0)-65536);
   return 0;
#else
   assert(!used && !kgsl_drain_cached_bos(&d));
   init(b,2);
   kgsl_bo_finish(&d,&b);
   assert(vk_memory_budget_used(&budget,0)==65536 && d.kgsl_bo_cache.count==1);
   assert(kgsl_drain_cached_bos(&d) && !vk_memory_budget_used(&budget,0));
   constexpr unsigned threads=6,n=10000;
   std::vector<tu_bo> v(threads*n);
   std::vector<std::thread> workers;
   std::atomic<bool> bad{false};
   for (unsigned j=0;j<threads;j++) {
      workers.emplace_back([&,j](){
         for(unsigned i=0;i<n;i++) {
            auto k=j*n+i;
            init(v[k],3+k);
            v[k].size*=1+(i%6);
            kgsl_bo_finish(&d,&v[k]);
            if (i%37==0) tu_kgsl_bo_cache_drain(&d);
            if (vk_memory_budget_used(&budget,0)>p.heap.size) bad=true;
         }
      });
   }
   for (auto &t:workers) t.join();
   tu_kgsl_bo_cache_drain(&d);
   for (auto &bo:v) assert(!bo.gem_handle);
   assert(!v.empty() && !bad && frees==v.size()+2 && !vk_memory_budget_used(&budget,0));
   printf("PASS %u threads, %zu BOs, zero residual charge, all freed\n",threads,v.size());
#endif
}
"""
if not args.tight:
    constants=(src/"freedreno/vulkan/tu_device.h").read_text().splitlines()
    for symbol in ("TU_KGSL_BO_CACHE_MAX_BOS","TU_KGSL_BO_CACHE_MAX_BYTES"):
        prefix="#define "+symbol+" "
        [definition]=[line for line in constants if line.startswith(prefix)]
        [stub]=[line for line in pre.splitlines() if line.startswith(prefix)]
        pre=pre.replace(stub,definition)
print("tight limits" if args.tight else "driver cache limits",flush=True)
with tempfile.TemporaryDirectory() as work:
    cpp=Path(work)/'cache.cpp'
    cpp.write_text(pre+budget+drain+finish+post)
    exe=cpp.with_suffix('')
    subprocess.run(['g++','-std=c++20','-O1','-g','-pthread','-fsanitize=address,undefined',
                    '-fno-sanitize-recover=all','-no-pie',*(['-DEXPECT_OLD'] if args.old else []),
                    str(cpp),'-o',str(exe)],check=True)
    subprocess.run([exe],check=True,timeout=45)
