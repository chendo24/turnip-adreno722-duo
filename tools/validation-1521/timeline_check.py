#!/usr/bin/env python3
# SPDX-License-Identifier: MIT
"""Compile Mesa's semaphore entry point and timeline wait with a single
stubbed timeline. Exercise real pthread wakeups on the host. This doesn't
measure phone performance or require any Android software.
"""
from pathlib import Path
import tempfile,subprocess,argparse
a=argparse.ArgumentParser()
a.add_argument("mesa",type=Path)
a.add_argument("--old",action="store_true")
args=a.parse_args()
src=args.mesa/"src"
timeline=(src/"vulkan/runtime/vk_sync_timeline.c").read_text()
semaphore=(src/"vulkan/runtime/vk_semaphore.c").read_text()
def snippet(s,a,b):
    p=s.index(a)
    return s[p:s.index(b,p)]
functions=snippet(timeline,'static VkResult\nvk_sync_timeline_get_value(', 'struct vk_sync_timeline_type\nvk_sync_timeline_get_type(')
entry=snippet(semaphore,'VKAPI_ATTR VkResult VKAPI_CALL\nvk_common_WaitSemaphores(','VKAPI_ATTR VkResult VKAPI_CALL\nvk_common_SignalSemaphore(')
pre=r"""
#include <cassert>
#include <chrono>
#include <cerrno>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <pthread.h>
#include <thread>
#include <unistd.h>
#include "util/stack_array.h"
enum VkResult {VK_SUCCESS=0,VK_TIMEOUT=2,VK_ERROR_OUT_OF_HOST_MEMORY=-1,VK_ERROR_DEVICE_LOST=-4,VK_ERROR_UNKNOWN=-13};
enum vk_sync_wait_flags {VK_SYNC_WAIT_COMPLETE=0,VK_SYNC_WAIT_PENDING=1,VK_SYNC_WAIT_ANY=2};
inline vk_sync_wait_flags &operator|=(vk_sync_wait_flags &a,vk_sync_wait_flags b) {
   return a=vk_sync_wait_flags(int(a)|int(b));
}
#define MIN2(a,b) ((a)<(b)?(a):(b))
#define unlikely(x) (x)
#define vk_error(d,r) (r)
#define vk_errorf(d,r,...) (r)
#define VKAPI_ATTR
#define VKAPI_CALL
#define MESA_TRACE_FUNC()
#define VK_FROM_HANDLE(type,name,value) type *name=(value)
struct vk_sync { unsigned data; };
struct vk_device { bool lost; };
struct vk_sync_wait { vk_sync *sync; uint64_t stage_mask; uint64_t wait_value; };
using VkDevice=vk_device*;
using VkPipelineStageFlags2=uint64_t;
struct vk_semaphore { unsigned type; vk_sync *sync; };
struct VkSemaphoreWaitInfo {
   unsigned semaphoreCount,flags;
   vk_semaphore **pSemaphores;
   uint64_t *pValues;
};
#define VK_SEMAPHORE_WAIT_ANY_BIT 1
#define VK_SEMAPHORE_TYPE_TIMELINE 1
#define thrd_success 0
#define thrd_timedout ETIMEDOUT
static vk_sync *vk_semaphore_get_active_sync(vk_semaphore *s){return s->sync;}
static bool vk_device_is_lost(vk_device *d){return d->lost;}
static VkResult vk_device_check_status(vk_device *d){return d->lost?VK_ERROR_DEVICE_LOST:VK_SUCCESS;}
struct vk_sync_timeline_point { vk_sync sync; int refs; };
struct vk_sync_timeline_state {
   pthread_mutex_t mutex;
   pthread_cond_t cond;
   uint64_t highest_past, highest_pending;
};
static vk_sync_timeline_state state;
static vk_sync_timeline_point point;
static unsigned sleeps,gcs,calls;
static bool update_on_unlock;
static VkResult gc_ret=VK_SUCCESS,point_ret=VK_SUCCESS;
static vk_sync_timeline_state *to_vk_sync_timeline_state(vk_sync*){return &state;}
static void mtx_lock(pthread_mutex_t *p) {pthread_mutex_lock(p);}
static void mtx_unlock(pthread_mutex_t *p) {
   pthread_mutex_unlock(p);
   if(update_on_unlock) {
      update_on_unlock=false;
      mtx_lock(p); state.highest_pending=++state.highest_past; pthread_mutex_unlock(p);
   }
}
static uint64_t os_time_get_nano(){ timespec t{};clock_gettime(CLOCK_MONOTONIC,&t);
   return uint64_t(t.tv_sec)*1000000000+t.tv_nsec; }
static uint64_t os_time_get_absolute_timeout(uint64_t ns){
   auto now=os_time_get_nano();
   return ns>INT64_MAX-now?UINT64_MAX:now+ns;
}
static void timespec_from_nsec(timespec *t,uint64_t v){t->tv_sec=v/1000000000;t->tv_nsec=v%1000000000;}
static int u_cnd_monotonic_timedwait(pthread_cond_t *c,pthread_mutex_t *m,const timespec *t){
   sleeps++;
   return pthread_cond_timedwait(c,m,t);
}
static VkResult vk_sync_timeline_gc_locked(vk_device*,vk_sync_timeline_state*,bool){gcs++;return gc_ret;}
static vk_sync_timeline_point *vk_sync_timeline_first_point(vk_sync_timeline_state *s){
   assert(s->highest_pending>s->highest_past);return &point;
}
static void vk_sync_timeline_ref_point_locked(vk_sync_timeline_point *p){++p->refs;}
static void vk_sync_timeline_unref_point_locked(vk_device*,vk_sync_timeline_state*,vk_sync_timeline_point *p){--p->refs;}
static void vk_sync_timeline_complete_point_locked(vk_device*,vk_sync_timeline_state *s,vk_sync_timeline_point *p){
   assert(!p->refs);s->highest_past=s->highest_pending;
}
static VkResult vk_sync_wait(vk_device*,vk_sync*,uint64_t,vk_sync_wait_flags,uint64_t) {
   calls++; return point_ret;
}
"""
adapter=r"""
static VkResult vk_sync_wait_many(vk_device *d,uint32_t count,const struct vk_sync_wait *w,vk_sync_wait_flags flags,uint64_t deadline) {
   assert(count==1);return vk_sync_timeline_wait(d,w->sync,w->wait_value,flags,deadline);
}
"""
post=r"""
int main(){
   vk_device d{};vk_sync sync{};
   vk_semaphore semaphore{1,&sync};vk_semaphore *p=&semaphore;
   uint64_t value=14;
   VkSemaphoreWaitInfo info{1,0,&p,&value};
   pthread_mutex_init(&state.mutex,nullptr);
   pthread_condattr_t attr;pthread_condattr_init(&attr);
   pthread_condattr_setclock(&attr,CLOCK_MONOTONIC);
   pthread_cond_init(&state.cond,&attr);
   pthread_condattr_destroy(&attr);
   state.highest_past=state.highest_pending=13;
   auto start=os_time_get_nano();
   for (unsigned i=0;i<2000;++i)
      assert(vk_common_WaitSemaphores(&d,&info,0)==VK_TIMEOUT);
   auto elapsed=os_time_get_nano()-start;
   printf("host-only polls 2000, pthread timed waits %u, ns/poll %llu\n",sleeps,(unsigned long long)(elapsed/2000));
   uint64_t snapshot=0;
   update_on_unlock=true;
   assert(vk_sync_timeline_get_value(&d,&sync,&snapshot)==VK_SUCCESS);
   assert(state.highest_past==14);
#ifdef EXPECT_OLD
   assert(sleeps==2000 && snapshot==14);
#else
   assert(sleeps==0 && snapshot==13);
#endif
   printf("snapshot when writer advances 13 to 14 at unlock: %llu\n",(unsigned long long)snapshot);
   gc_ret=VK_ERROR_DEVICE_LOST;
   assert(vk_sync_timeline_get_value(&d,&sync,&snapshot)==VK_ERROR_DEVICE_LOST && snapshot!=0);
   gc_ret=VK_SUCCESS;
   gcs=0;
   assert(vk_common_WaitSemaphores(&d,&info,0)==VK_SUCCESS && !calls);
#ifndef EXPECT_OLD
   assert(gcs==0);
#endif
   value=15;
   start=os_time_get_nano();
   assert(vk_common_WaitSemaphores(&d,&info,4000000)==VK_TIMEOUT);
   assert(os_time_get_nano()-start>=4000000);
   std::thread producer([]{
      usleep(3000);
      mtx_lock(&state.mutex);
      state.highest_pending=15;
      pthread_cond_broadcast(&state.cond);
      mtx_unlock(&state.mutex);
   });
   assert(vk_sync_timeline_wait(&d,&sync,15,VK_SYNC_WAIT_PENDING,
                               os_time_get_absolute_timeout(1000000000))==VK_SUCCESS);
   producer.join();
   assert(!calls && state.highest_past==14);
   point_ret=VK_TIMEOUT;
   assert(vk_common_WaitSemaphores(&d,&info,0)==VK_TIMEOUT && !point.refs);
   point_ret=VK_ERROR_DEVICE_LOST;
   assert(vk_common_WaitSemaphores(&d,&info,0)==VK_ERROR_DEVICE_LOST && !point.refs);
   point_ret=VK_SUCCESS;
   assert(vk_common_WaitSemaphores(&d,&info,1000000000)==VK_SUCCESS && !point.refs);
   assert(calls==3 && state.highest_past==15);
   d.lost=true; value=16;
   assert(vk_common_WaitSemaphores(&d,&info,0)==VK_ERROR_DEVICE_LOST);
#ifndef EXPECT_OLD
   assert(vk_sync_timeline_wait(&d,&sync,16,VK_SYNC_WAIT_COMPLETE,0)==VK_ERROR_DEVICE_LOST);
#endif
   pthread_cond_destroy(&state.cond);
   pthread_mutex_destroy(&state.mutex);
   printf("PASS completed, timed out, pending, delayed, failed and lost timeline checks\n");
}
"""
with tempfile.TemporaryDirectory() as work:
    cpp=Path(work)/'timeline.cpp'
    cpp.write_text(pre+functions+adapter+entry+post)
    exe=cpp.with_suffix('')
    subprocess.run(['g++','-std=c++20','-O1','-g','-pthread','-fsanitize=address,undefined',
                    '-fno-sanitize-recover=all','-no-pie','-I'+str(src),*(['-DEXPECT_OLD'] if args.old else []),
                    str(cpp),'-o',str(exe)],check=True)
    subprocess.run([exe],check=True,timeout=45)
