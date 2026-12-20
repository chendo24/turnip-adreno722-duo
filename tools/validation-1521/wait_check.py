#!/usr/bin/env python3
# SPDX-License-Identifier: MIT
"""Compile the KGSL wait functions from the patched source, with stubbed
Vulkan objects, KGSL timestamps and allocation failures. Real poll, eventfd
and pthread condition waits run on Linux. No Android device is required.
"""
from pathlib import Path
import tempfile,subprocess,sys
src=Path(sys.argv[1])/"src"
kgsl=(src/"freedreno/vulkan/tu_knl_kgsl.cc").read_text()
fence=(src/"vulkan/runtime/vk_fence.c").read_text()
def snippet(s,a,b):
    p=s.index(a)
    return s[p:s.index(b,p)]
pieces=[
    snippet(kgsl,'enum kgsl_syncobj_state {','static VkResult\nkgsl_syncobj_dup('),
    snippet(kgsl,'/* return true if timestamp a','static VkResult\nkgsl_syncobj_export('),
    snippet(kgsl,'struct vk_kgsl_syncobj\n{','static VkResult\nvk_kgsl_sync_init('),
    snippet(kgsl,'static VkResult\nvk_kgsl_sync_wait_many(','static VkResult\nvk_kgsl_sync_import_sync_file('),
    snippet(fence,'VKAPI_ATTR VkResult VKAPI_CALL\nvk_common_WaitForFences(','VKAPI_ATTR void VKAPI_CALL\nvk_common_GetPhysicalDeviceExternalFenceProperties(')
]
pre=r"""
#include <algorithm>
#include <array>
#include <atomic>
#include <cassert>
#include <cerrno>
#include <cstddef>
#include <climits>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <fcntl.h>
#include <poll.h>
#include <pthread.h>
#include <random>
#include <sys/eventfd.h>
#include <thread>
#include <unistd.h>
#include <vector>
#include "util/stack_array.h"

enum VkResult {VK_SUCCESS=0,VK_TIMEOUT=2,VK_ERROR_OUT_OF_HOST_MEMORY=-1,VK_ERROR_DEVICE_LOST=-4,
               VK_ERROR_UNKNOWN=-13,VK_ERROR_TOO_MANY_OBJECTS=-10};
enum vk_sync_wait_flags {VK_SYNC_WAIT_COMPLETE=0,VK_SYNC_WAIT_PENDING=1,VK_SYNC_WAIT_ANY=2};
inline vk_sync_wait_flags &operator|=(vk_sync_wait_flags &a,vk_sync_wait_flags b) {
   return a=vk_sync_wait_flags(int(a)|int(b));
}
#define UNREACHABLE(...) abort()
#define ASSERTED
#define MIN2(a,b) ((a)<(b)?(a):(b))
#define unlikely(x) (x)
#define container_of(ptr,type,field) ((type*)((char *)(ptr)-offsetof(type,field)))
#define p_atomic_set(p,v) __atomic_store_n((p),(v),__ATOMIC_RELEASE)
#define p_atomic_read(p) __atomic_load_n((p),__ATOMIC_ACQUIRE)
#define vk_error(d,r) (r)
#define vk_errorf(d,r,...) (r)
#define tu_duo_note(...)
#define VKAPI_ATTR
#define VKAPI_CALL
#define MESA_TRACE_FUNC()
#define VK_FROM_HANDLE(type,name,value) type *name=(value)
struct vk_object_base { uint64_t data[8]; };
struct vk_sync { unsigned data; };
struct vk_device { bool lost; };
struct tu_device { vk_device vk; int fd; pthread_mutex_t submit_mutex; pthread_cond_t timeline_cond;
                   uint32_t timeline_waiters; };
struct tu_queue { tu_device *device; unsigned msm_queue_id; };
struct vk_sync_wait { vk_sync *sync; uint64_t stage_mask; uint64_t wait_value; };
using VkDevice=vk_device*;
using VkBool32=uint32_t;
using VkPipelineStageFlags2=uint64_t;
struct vk_fence { vk_sync *active; };
using VkFence=vk_fence*;
static vk_sync *vk_fence_get_active_sync(vk_fence *f){return f->active;}
static bool vk_device_is_lost(vk_device *d){return d->lost;}
static VkResult vk_device_check_status(vk_device *d){return d->lost?VK_ERROR_DEVICE_LOST:VK_SUCCESS;}
static VkResult vk_device_set_lost(vk_device *d,const char *,...){d->lost=true;return VK_ERROR_DEVICE_LOST;}
static unsigned wakeups,incidents;
static const char *why;
static void tu_duo_incident(tu_device*,const char *op,unsigned,unsigned,VkResult,int,int){
   incidents++; why=op;
}
#define mtx_lock pthread_mutex_lock
#define mtx_unlock pthread_mutex_unlock
#define thrd_success 0
#define thrd_timedout ETIMEDOUT
#define u_cnd_monotonic_timedwait pthread_cond_timedwait
static void u_cnd_monotonic_broadcast(pthread_cond_t *c){wakeups++;pthread_cond_broadcast(c);}
static uint64_t os_time_get_nano(){ timespec t{};clock_gettime(CLOCK_MONOTONIC,&t);
   return uint64_t(t.tv_sec)*1000000000+t.tv_nsec; }
static uint64_t os_time_get_absolute_timeout(uint64_t ns){
   if (!ns) return 0;
   auto now=os_time_get_nano();
   return ns>UINT64_MAX-now?UINT64_MAX:now+ns;
}
static void timespec_from_nsec(timespec *t,uint64_t v){t->tv_sec=v/1000000000;t->tv_nsec=v%1000000000;}
constexpr int KGSL_TIMESTAMP_RETIRED=2, IOCTL_KGSL_CMDSTREAM_READTIMESTAMP_CTXTID=3,
              IOCTL_KGSL_DEVICE_WAITTIMESTAMP_CTXTID=4;
struct kgsl_cmdstream_readtimestamp_ctxtid {unsigned context_id,type,timestamp;};
struct kgsl_device_waittimestamp_ctxtid {unsigned context_id,timestamp,timeout;};
static unsigned retired[3],reads,blocks,inject,interrupted;
static int safe_ioctl(int,int op,kgsl_cmdstream_readtimestamp_ctxtid *p){
   assert(op==3 && p->context_id<3); reads++;
   if(inject){errno=inject;return -1;}
   p->timestamp=retired[p->context_id];return 0;
}
static int ioctl(int,int op,kgsl_device_waittimestamp_ctxtid *p){
   assert(op==4 && p->context_id<3 && p->timeout); blocks++;
   if(interrupted){--interrupted;errno=EINTR;return -1;}
   if(inject){errno=inject;return -1;}
   if(int32_t(retired[p->context_id]-p->timestamp)>=0)return 0;
   errno=ETIMEDOUT;return -1;
}
static int sync_wait(int fd, int timeout) {
   struct pollfd p{fd,POLLIN,0};int r=poll(&p,1,timeout);
   if (r==0) errno=ETIME;
   return (r>0 && (p.revents&POLLIN))?0:-1;
}
static int exports[64];
static int n_exports,export_error_at=-1;
static int timestamp_to_fd(tu_queue *q,uint32_t ts){
   if(n_exports==export_error_at){errno=EMFILE;return -1;}
   int fd=eventfd(int32_t(retired[q->msm_queue_id]-ts)>=0,EFD_NONBLOCK|EFD_CLOEXEC);
   assert(fd>=0 && n_exports<64);
   exports[n_exports++]=fd;
   return fd;
}
static int fail_at=-1,allocs;
static void *fake_malloc(size_t n){
   if (allocs++==fail_at) return nullptr;
   return std::malloc(n);
}
#define malloc(n) fake_malloc(n)
"""
adapter=r"""
static VkResult vk_sync_wait_many(vk_device *v,uint32_t n,const vk_sync_wait *w,
                                  vk_sync_wait_flags flags,uint64_t t) {
   return vk_kgsl_sync_wait_many(v,n,w,flags,t);
}
"""
post=r"""
#undef malloc
int main(){
   tu_device d{};
   pthread_mutex_init(&d.submit_mutex,nullptr);
   pthread_condattr_t attr;pthread_condattr_init(&attr);
   pthread_condattr_setclock(&attr,CLOCK_MONOTONIC);
   pthread_cond_init(&d.timeline_cond,&attr);
   pthread_condattr_destroy(&attr);
   tu_queue q[2]={{&d,1},{&d,2}};
   vk_kgsl_syncobj pts[128]{};
   vk_sync_wait waits[128]{};
   vk_fence slots[128]{};
   VkFence fences[128]{};
   for(unsigned i=0;i<128;++i) {
      waits[i].sync=&pts[i].vk;
      slots[i].active=&pts[i].vk;
      fences[i]=&slots[i];
   }
   auto point=[&](unsigned i,tu_queue *queue,unsigned ts){
      auto &p=pts[i].syncobj;
      kgsl_syncobj_init(&p,false);
      p.queue=queue;p.timestamp=ts;p.state=KGSL_SYNCOBJ_STATE_TS;
   };
   auto wait=[&](unsigned n, vk_sync_wait_flags flags, uint64_t ns=0) {
      return vk_kgsl_sync_wait_many(&d.vk,n,waits,flags,os_time_get_absolute_timeout(ns));
   };
   const auto ALL=VK_SYNC_WAIT_COMPLETE,ANY=VK_SYNC_WAIT_ANY,PENDING=VK_SYNC_WAIT_PENDING;
   assert(wait(0,ALL)==VK_SUCCESS && wait(0,ANY)==VK_TIMEOUT);
   for (unsigned i=0;i<128;i++) point(i,q,UINT32_MAX-31u+(i*37u)%128u);
   retired[1]=95;
   for (auto mask:{ALL,ANY}) {
      reads=0;
      assert(wait(128,mask)==VK_SUCCESS && reads==1);
   }
   retired[1]=94;
   assert(wait(128,ALL)==VK_TIMEOUT && wait(128,ANY)==VK_SUCCESS);
   reads=0;
   assert(wait(128,PENDING)==VK_SUCCESS && !reads);
   retired[1]=95;
   blocks=0;interrupted=2;
   assert(wait(128,ALL,100000000)==VK_SUCCESS && blocks==3);
   printf("PASS wrap and reorder, 128 timestamps -> 1 read, EINTR retried\n");
   const int off=eventfd(0,EFD_CLOEXEC|EFD_NONBLOCK),on=eventfd(1,EFD_CLOEXEC|EFD_NONBLOCK);
   assert(off>=0 && on>=0);
   auto as_fd=[&](unsigned i,int fd) {
      auto &p=pts[i].syncobj;
      kgsl_syncobj_init(&p,false);
      assert(!p.queue && p.fd==-1);
      p.state=KGSL_SYNCOBJ_STATE_FD;p.fd=fd;
   };
   auto check_fds=[&](){
      for(int i=0;i<n_exports;i++){assert(fcntl(exports[i],F_GETFD)==-1 && errno==EBADF);}
      assert(fcntl(on,F_GETFD)>=0 && fcntl(off,F_GETFD)>=0);
      n_exports=0;
   };
   std::mt19937 rng(0x722);
   for (unsigned iter=0;iter<50000;++iter) {
      bool any=false,all=true,some_submitted=false,all_submitted=true;
      unsigned n=2+rng()%23;
      retired[1]=rng(); retired[2]=rng();
      for(unsigned i=0;i<n;++i) {
         bool ready=false,pending=true;
         switch(rng()%12){
         case 0:
            kgsl_syncobj_init(&pts[i].syncobj,false);
            pending=false;break;
         case 1:
            kgsl_syncobj_init(&pts[i].syncobj,true);
            ready=true;break;
         case 2:
         case 3:
            ready=rng()&1;
            as_fd(i,ready?on:off);break;
         default:
            unsigned j=(iter%3)?0:(rng()&1);
            int offset=int(rng()%301)-150;
            point(i,&q[j],retired[j+1]+offset);
            ready=offset<=0;
         }
         any|=ready; all&=ready;
         some_submitted|=pending;all_submitted&=pending;
      }
      assert(wait(n,ANY)==(any?VK_SUCCESS:VK_TIMEOUT));check_fds();
      assert(wait(n,ALL)==(all?VK_SUCCESS:VK_TIMEOUT));check_fds();
      assert(wait(n,PENDING)==(all_submitted?VK_SUCCESS:VK_TIMEOUT));
      assert(wait(n,vk_sync_wait_flags(ANY|PENDING))==(some_submitted?VK_SUCCESS:VK_TIMEOUT));
   }
   puts("PASS 50000 deterministic sets x ALL, ANY, PENDING, PENDING_ANY");
   for(unsigned i=0;i<16;++i)point(i,&q[i%2],1);
   as_fd(15,on);
   retired[1]=retired[2]=0;
   for (int i=0;i<5;i++){
      allocs=0;fail_at=i;
      assert(vk_common_WaitForFences(&d.vk,16,fences,0,0)==VK_ERROR_OUT_OF_HOST_MEMORY);
      assert(n_exports==0 && allocs>=i+1);
      check_fds();
   }
   fail_at=-1;
   allocs=0;
   assert(vk_common_WaitForFences(&d.vk,16,fences,0,0)==VK_SUCCESS);
   assert(allocs==5 && n_exports==15);
   check_fds();
   for(int i=0;i<15;i++){
      export_error_at=i;
      assert(wait(16,ANY)==VK_ERROR_TOO_MANY_OBJECTS);
      assert(n_exports==i);check_fds();
   }
   export_error_at=-1;
   for (int i=0;i<15;i++)point(i,q,100+i);
   assert(wait(16,ANY)==VK_SUCCESS && n_exports==1);check_fds();
   assert(wait(16,ALL)==VK_TIMEOUT);
   puts("PASS 5 allocation failures, 15 export failures and borrowed FD ownership");
   for (auto mask:{ALL,ANY}) {
      for (int i=0;i<2;++i)kgsl_syncobj_init(&pts[i].syncobj,false);
      std::thread publisher([&]{
         usleep(3000);
         pthread_mutex_lock(&d.submit_mutex);
         kgsl_syncobj payload{};
         kgsl_syncobj_init(&payload,true);
         kgsl_syncobj_resolve(&pts[1].syncobj,&payload);
         if(mask==ALL) kgsl_syncobj_resolve(&pts[0].syncobj,&payload);
         pthread_cond_broadcast(&d.timeline_cond);
         pthread_mutex_unlock(&d.submit_mutex);
      });
      assert(wait(2,mask,1000000000)==VK_SUCCESS);
      publisher.join();
      assert(!d.timeline_waiters);
   }
   for (auto mask:{ALL,ANY}) {
      for(int i=0;i<2;++i)kgsl_syncobj_init(&pts[i].syncobj,false);
      uint64_t start=os_time_get_nano();
      assert(wait(2,mask,3000000)==VK_TIMEOUT);
      assert(os_time_get_nano()-start>=3000000);
   }
   puts("PASS asynchronous signal and finite deadlines");
   point(0,q,1); point(1,q,2);
   for (auto err:{EDEADLK,EPROTO,ENOENT,EINVAL,ETIMEDOUT}){
      VkResult expected=err==ETIMEDOUT?VK_TIMEOUT:err==EINVAL?VK_ERROR_UNKNOWN:VK_ERROR_DEVICE_LOST;
      for(int i=0;i<4;i++){
         d.vk.lost=false; wakeups=incidents=0;
         inject=err;
         auto result=i<2?wait(2,i==0?ALL:ANY):i==2?kgsl_queue_wait_fence(q,2,0):wait(2,ALL,10000000);
         assert(result==expected);
         assert(wakeups==unsigned(expected==VK_ERROR_DEVICE_LOST));
         assert(d.vk.lost==(expected==VK_ERROR_DEVICE_LOST));
         assert(incidents==unsigned(expected!=VK_TIMEOUT));
         if (incidents)assert(!strcmp(why,i==3?"timestamp":"timestamp-read"));
      }
   }
   puts("PASS 20 read/wait error combinations including device loss and timeout");
   close(on);close(off);
   pthread_mutex_destroy(&d.submit_mutex);
   pthread_cond_destroy(&d.timeline_cond);
}
"""
with tempfile.TemporaryDirectory() as work:
    cpp=Path(work)/'sync.cpp'
    cpp.write_text(pre+'\n'.join(pieces[:-1])+adapter+pieces[-1]+post)
    exe=cpp.with_suffix('')
    subprocess.run(['g++','-std=c++20','-O1','-g','-pthread','-fsanitize=address,undefined',
                    '-fno-sanitize-recover=all','-no-pie','-I'+str(src),str(cpp),'-o',str(exe)],check=True)
    subprocess.run([exe],check=True,timeout=60)
