#!/usr/bin/env python3
# SPDX-License-Identifier: MIT
"""Compile Mesa's command builder, scratch reservation, empty submit path
and signal publication using mock kernel objects. Exercise the real
dynarray allocator with controlled failures. No commands go to hardware.
"""
from pathlib import Path
import tempfile,subprocess,sys
src=Path(sys.argv[1])/"src"
s=(src/"freedreno/vulkan/tu_knl_kgsl.cc").read_text()
def snippet(s,a,b):
    p=s.index(a)
    return s[p:s.index(b,p)]
pieces=[
 (src/"util/u_dynarray.h").read_text().replace('#include "ralloc.h"',''),
 (src/"util/u_dynarray.c").read_text().replace('#include "u_dynarray.h"',''),
 '#undef realloc\n',
 snippet(s,'struct tu_kgsl_queue_submit {','   bool profiling_submitted = false;'),
 '   return result;\n}\n',
 snippet(s,'static void\nkgsl_resolve_signal(','static int\nkgsl_read_calibrated_ts('),
]
pre=r"""
#include <cassert>
#include <cstdlib>
#include <cstddef>
#include <cstdint>
#include <climits>
#include <cstdio>
#include <cstring>
#include <cerrno>
#include <fcntl.h>
#include <sys/eventfd.h>
#include <unistd.h>
#include <vector>
#define MIN2(a,b) ((a)<(b)?(a):(b))
#define MAX2(a,b) ((a)>(b)?(a):(b))
#define MAX3(a,b,c) MAX2((a),MAX2((b),(c)))
#define likely(x) (x)
#define unlikely(x) (x)
#define MUST_CHECK
#define ATTRIBUTE_NOINLINE
#define container_of(p,type,f) ((type*)((char *)(p)-offsetof(type,f)))
#define ralloc_free(p) free(p)
#define reralloc_size(m,p,n) realloc(p,n)
#define vk_error(d,r) (r)
#define tu_duo_note(...)
#define vk_alloc(a,n,align,scope) malloc(n)
#define vk_zalloc(a,n,align,scope) calloc(1,n)
#define vk_free(a,p) free(p)
enum VkResult {VK_SUCCESS=0,VK_ERROR_OUT_OF_HOST_MEMORY=-1,VK_ERROR_TOO_MANY_OBJECTS=-10};
constexpr unsigned KGSL_CMDLIST_IB=1,KGSL_GPUMEM_RANGE_OP_BIND=2,KGSL_GPUMEM_RANGE_OP_UNBIND=3;
struct kgsl_command_object {uint64_t gpuaddr,size; unsigned flags,id;};
struct kgsl_gpu_aux_command_bind {uint64_t rangeslist; unsigned numranges,rangesize,target;};
struct kgsl_gpumem_bind_range {uint64_t child_offset,target_offset,length;unsigned child_id,op;};
struct tu_bo {uint64_t iova;unsigned gem_handle;};
struct tu_sparse_vma {struct {tu_bo *virtual_bo;} kgsl;};
struct tu_cs_entry {tu_bo *bo; unsigned offset,size;};
enum { KGSL_SYNCOBJ_STATE_UNSIGNALED, KGSL_SYNCOBJ_STATE_SIGNALED, KGSL_SYNCOBJ_STATE_TS, KGSL_SYNCOBJ_STATE_FD };
struct tu_device {struct tu_kgsl_queue_submit *kgsl_cached_submit;bool multi;};
struct kgsl_syncobj {int state;struct tu_queue *queue;int timestamp;int fd;};
struct tu_queue {tu_device *device;int fence;kgsl_syncobj *carried_wait;int vk;};
struct vk_sync {int id;};
struct vk_kgsl_syncobj {vk_sync vk;kgsl_syncobj syncobj;};
struct vk_sync_signal {vk_sync *sync;};
struct vk_sync_wait {vk_sync *sync;};
struct vk_queue_submit {unsigned signal_count;vk_sync_signal *signals;};
static int fail_at=-1,allocs,dups,dup_failure=-1;
static bool installed,use_fd;
static int source_fd=-1;
static std::vector<int> owned;
static std::vector<const kgsl_syncobj *> merged;
static void *fake_realloc(void *ptr,size_t bytes) {
   if (allocs++==fail_at)return nullptr;
   return std::realloc(ptr,bytes);
}
static void kgsl_syncobj_init(kgsl_syncobj *p,bool signaled){*p={int(signaled),nullptr,0,-1};}
static void kgsl_syncobj_destroy(kgsl_syncobj *p){
   if (p->state==KGSL_SYNCOBJ_STATE_FD) assert(!close(p->fd));
   kgsl_syncobj_init(p,false);
}
static int os_dupfd_cloexec(int fd) {
   if(dups++==dup_failure){errno=EMFILE;return -1;}
   int result=fcntl(fd,F_DUPFD_CLOEXEC,0);assert(result>=0);
   owned.push_back(result);return result;
}
static VkResult kgsl_sync_error(tu_device*,const char*,int e){assert(e==EMFILE);return VK_ERROR_TOO_MANY_OBJECTS;}
static VkResult kgsl_syncobj_merge(tu_device*,const kgsl_syncobj **p,uint32_t count,kgsl_syncobj *out) {
   merged.assign(p,p+count);
   kgsl_syncobj_init(out,true);
   if(use_fd){
      out->fd=dup(source_fd);assert(out->fd>=0);
      owned.push_back(out->fd);
      out->state=KGSL_SYNCOBJ_STATE_FD;
   }
   return VK_SUCCESS;
}
static bool tu_device_has_multi_queue(tu_device *d){return d->multi;}
static bool vk_queue_submit_signals_point(vk_queue_submit *,unsigned i){
   assert(!installed);return i%3==0;
}
static void vk_queue_submit_install_points(int *,vk_queue_submit *v) {
   for(unsigned i=0;i<v->signal_count;++i){
      auto *p=container_of(v->signals[i].sync,vk_kgsl_syncobj,vk);
      assert((p->syncobj.state!=0)==(i%3==0));
   }
   installed=true;
}
static void kgsl_syncobj_resolve(kgsl_syncobj *p,const kgsl_syncobj *x){
   assert(!p->state);*p=*x;
}
#define realloc(p,n) fake_realloc(p,n)
"""
post=r"""
int main() {
   tu_device d{};
   tu_queue q{&d,-1,nullptr,0},q2{&d,-1,nullptr,1};
   tu_bo bo{16384,8};
   tu_sparse_vma vma[2]={{{&bo}},{{&bo}}};
   tu_cs_entry cmd{&bo,128,64};
   using S=tu_kgsl_queue_submit;
   auto create=[&](){auto *s=(S*)kgsl_submit_create(&d);assert(s && !s->allocation_failed);return s;};
   auto add=[&](S *s){
      kgsl_submit_add_entries(&d,s,&cmd,1);
      kgsl_submit_mark_boundary(&d,s);
      kgsl_submit_add_bind(&d,s,vma,0,&bo,8192,4096);
      kgsl_submit_add_bind(&d,s,vma,4096,nullptr,0,4096);
      kgsl_submit_add_bind(&d,s,&vma[1],0,&bo,4096,4096);
   };
   auto finish=[&](S *s){
      kgsl_submit_finish(&d,s); assert(d.kgsl_cached_submit==s);
      assert(!s->allocation_failed && !s->signal_fds.size && !s->commands.size);
   };
   auto destroy=[&](){kgsl_submit_destroy(&d,d.kgsl_cached_submit);d.kgsl_cached_submit=nullptr;};
   for (int i=0;i<5;i++){
      allocs=0;fail_at=i;
      auto *s=create();
      add(s);
      assert(s->allocation_failed && allocs==i+1);
      assert(kgsl_queue_submit(&q,s,nullptr,0,nullptr,0,nullptr)==VK_ERROR_OUT_OF_HOST_MEMORY);
      finish(s);fail_at=-1;
      assert(create()==s);
      add(s);
      assert(kgsl_submit_prepare(s,2,2));
      auto *cmds=(kgsl_command_object*)s->commands.data;
      assert(s->commands.size==sizeof(*cmds) && cmds[0].gpuaddr==16512 && cmds[0].id==8);
      assert(*((uint32_t*)s->cmd_boundaries.data)==1);
      kgsl_bind_finalize(s);
      auto *b=(kgsl_gpu_aux_command_bind*)s->bind_cmds.data;
      auto *r=(kgsl_gpumem_bind_range*)s->ranges.data;
      assert(b[0].numranges==2 && b[1].numranges==1);
      assert(b[0].rangeslist==uintptr_t(r) && b[1].rangeslist==uintptr_t(&r[2]));
      assert(r[1].op==KGSL_GPUMEM_RANGE_OP_UNBIND && r[2].child_id==8);
      finish(s);destroy();
   }
   auto *s=create();
   kgsl_submit_add_entries(&d,s,nullptr,0);
   assert(kgsl_submit_prepare(s,6,64) && !s->extra.data);
   assert(!kgsl_submit_prepare(s,UINT32_MAX,0));
   kgsl_submit_add_entries(&d,s,nullptr,UINT_MAX);
   assert(!kgsl_submit_prepare(s,0,0));
   finish(s);destroy();
   puts("PASS 5 failed grows, empty entries, overflow rejection, clean reuse and sparse ranges");
   for(unsigned n:{1u,6u,7u,65u,8192u}){
      s=create();
      std::vector<vk_kgsl_syncobj> pts(n);
      std::vector<vk_sync_signal> signals(n);
      std::vector<vk_sync_wait> waits(n);
      for(unsigned i=0;i<n;++i){signals[i].sync=waits[i].sync=&pts[i].vk;}
      vk_queue_submit sub{n,signals.data()};
      if(n>6){
         allocs=0;fail_at=0;
         assert(kgsl_queue_submit(&q,s,waits.data(),n,nullptr,n,nullptr)==VK_ERROR_OUT_OF_HOST_MEMORY);
         finish(s);fail_at=-1;s=create();
      }
      assert(kgsl_queue_submit(&q,s,waits.data(),n,nullptr,n,nullptr)==VK_SUCCESS);
      assert(merged.size()==n+1);
      for(unsigned i=0;i<n;++i)assert(merged[i]==&pts[i].syncobj);
      installed=false;
      kgsl_queue_resolve_signals(&q,s,&sub);
      assert(installed);
      for(auto &p:pts)assert(p.syncobj.state==KGSL_SYNCOBJ_STATE_SIGNALED);
      finish(s);
      if(n==8192)assert(!s->extra.data);
      destroy();
   }
   s=create();
   d.multi=true;
   vk_kgsl_syncobj p[6]{};
   vk_sync_wait w[6]{};
   for(int i=0;i<6;i++){
      p[i].syncobj={i%3==0?KGSL_SYNCOBJ_STATE_SIGNALED:KGSL_SYNCOBJ_STATE_TS,
                    i%3==1?&q:&q2,i,-1};
      w[i].sync=&p[i].vk;
   }
   assert(!kgsl_queue_submit(&q,s,w,6,nullptr,0,nullptr));
   assert(merged.size()==2 && merged[0]==&p[2].syncobj && merged[1]==&p[5].syncobj);
   assert(q.carried_wait);
   finish(s);s=create();
   assert(!kgsl_queue_submit(&q,s,w,6,nullptr,0,nullptr));
   assert(merged.size()==3);
   kgsl_queue_drop_carried_wait(&q);
   d.multi=false;finish(s);destroy();
   puts("PASS 1-8192 signal ordering, bounded scratch, trim and mixed-queue carry");
   use_fd=true;
   source_fd=eventfd(0,EFD_CLOEXEC);assert(source_fd>=0);
   for (int i=-1;i<=7;i++){
      s=create();owned.clear();dups=allocs=0;
      fail_at=(i==-1)?0:-1;dup_failure=i;
      VkResult ret=kgsl_queue_submit(&q,s,nullptr,0,nullptr,8,nullptr);
      if(i<0)assert(ret==VK_ERROR_OUT_OF_HOST_MEMORY);
      else if(i<7)assert(ret==VK_ERROR_TOO_MANY_OBJECTS && s->signal_fds.size==unsigned(i)*sizeof(int));
      else {
         assert(ret==VK_SUCCESS);
         vk_kgsl_syncobj pts[8]{};
         vk_sync_signal signals[8]{};
         for(int j=0;j<8;j++)signals[j].sync=&pts[j].vk;
         vk_queue_submit sub{8,signals}; installed=false;
         kgsl_queue_resolve_signals(&q,s,&sub);
         assert(!s->signal_fds.size);
         for(auto &v:pts)kgsl_syncobj_destroy(&v.syncobj);
      }
      finish(s);destroy();
      for(int fd:owned)assert(fcntl(fd,F_GETFD)<0 && errno==EBADF);
      assert(fcntl(source_fd,F_GETFD)>=0);
   }
   close(source_fd);
   puts("PASS failed FD reservation, 7 partial duplication failures and successful transfer");
}
"""
with tempfile.TemporaryDirectory() as work:
    cpp=Path(work)/'submit.cpp'
    cpp.write_text(pre+'\n'.join(pieces)+post)
    exe=cpp.with_suffix('')
    subprocess.run(['g++','-std=c++20','-O1','-g','-pthread','-fsanitize=address,undefined',
                    '-fno-sanitize-recover=all','-no-pie',str(cpp),'-o',str(exe)],check=True)
    subprocess.run([exe],check=True,timeout=60)
