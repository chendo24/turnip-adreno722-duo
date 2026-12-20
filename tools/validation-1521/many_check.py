#!/usr/bin/env python3
# SPDX-License-Identifier: MIT
"""Compile Mesa's emulated timeline and Linux futex path, including the
publisher and blocking wait. Model the kernel's binary points in memory."""
import argparse,subprocess,tempfile
from pathlib import Path
p=argparse.ArgumentParser()
p.add_argument('mesa',type=Path)
p.add_argument('--threads',action='store_true')
args=p.parse_args()
src=args.mesa/'src'
vk=src/'vulkan/runtime'
h=(vk/'vk_sync_timeline.h').read_text()
c=(vk/'vk_sync_timeline.c').read_text()
def extract(s,a,b):
    start=s.index(a)
    return s[start:s.index(b,start)]
structs=extract(h,'struct vk_sync_timeline_point {','/** Implements a timeline vk_sync type')
first=extract(c,'static struct vk_sync_timeline_point *\nvk_sync_timeline_first_point(', 'static VkResult\nvk_sync_timeline_alloc_point_locked(')
implementation=extract(c,'static void\nvk_sync_timeline_ref_point_locked(', 'struct vk_sync_timeline_type\nvk_sync_timeline_get_type(')
assert 'timeline_wait_any_blocking' in implementation
pre=r"""
#include <stdint.h>
#include <stdlib.h>
#include <errno.h>
#include <assert.h>
#include <pthread.h>
#include <time.h>
#include <unistd.h>
#include <stdio.h>
#include <stdatomic.h>
#include "util/futex.h"
#include "util/u_atomic.h"
#include "util/list.h"
#include "util/stack_array.h"

#if !UTIL_FUTEX_SUPPORTED
#error Requires Linux futex support
#endif
enum vk_sync_wait_flags { VK_SYNC_WAIT_COMPLETE=0,VK_SYNC_WAIT_PENDING=1,VK_SYNC_WAIT_ANY=2 };
typedef enum { VK_ERROR_UNKNOWN=-13,VK_ERROR_DEVICE_LOST=-4,VK_ERROR_OUT_OF_HOST_MEMORY=-1,
               VK_SUCCESS=0,VK_NOT_READY=1,VK_TIMEOUT=2 } VkResult;
struct vk_device { atomic_bool lost; };
struct vk_sync { struct vk_sync_timeline_state *state; atomic_int result; };
struct vk_sync_timeline { struct vk_sync sync; struct vk_sync_timeline_state *state; };
struct vk_sync_wait { struct vk_sync *sync; uint64_t stage_mask,wait_value; };
typedef pthread_mutex_t mtx_t;
struct u_cnd_monotonic {pthread_cond_t cond;};
#define mtx_lock pthread_mutex_lock
#define mtx_unlock pthread_mutex_unlock
#define thrd_timedout ETIMEDOUT
#define thrd_success 0
#define thrd_error EINVAL
#define u_cnd_monotonic_broadcast(c) pthread_cond_broadcast(&(c)->cond)
#define u_cnd_monotonic_timedwait(c,m,t) pthread_cond_timedwait(&(c)->cond,m,t)
#define MIN2(a,b) ((a)<(b)?(a):(b))
#define unlikely(x) (x)
#define container_of(p,t,f) ((t *)((char *)(p)-offsetof(t,f)))
#define vk_errorf(d,r,...) (r)
#define vk_device_set_lost(d,...) (VK_ERROR_DEVICE_LOST)
#define vk_device_is_lost(d) atomic_load(&(d)->lost)
static uint64_t ns(clockid_t id) {
   struct timespec t;
   assert(!clock_gettime(id,&t));
   return (uint64_t)t.tv_sec*1000000000+t.tv_nsec;
}
#define os_time_get_nano() ns(CLOCK_MONOTONIC)
static uint64_t os_time_get_absolute_timeout(uint64_t delta) {
   uint64_t now=os_time_get_nano();
   return UINT64_MAX-now<delta?UINT64_MAX:now+delta;
}
static void timespec_from_nsec(struct timespec *t,uint64_t v) {
   t->tv_sec=v/1000000000;t->tv_nsec=v%1000000000;
}
static VkResult vk_sync_wait(struct vk_device *d,struct vk_sync *s,
                             uint64_t value, enum vk_sync_wait_flags flags, uint64_t timeout) {
   assert(!value && !flags && !s->state);
   for(;;) {
      if(vk_device_is_lost(d))return VK_ERROR_DEVICE_LOST;
      int r=atomic_load(&s->result);
      if(r!=VK_TIMEOUT||os_time_get_nano()>=timeout)return r;
      usleep(25);
   }
}
static atomic_int n_groups,n_polls;
static VkResult vk_sync_wait_many(struct vk_device *d,uint32_t count,const struct vk_sync_wait *waits,
                                  enum vk_sync_wait_flags flags,uint64_t deadline) {
   assert(flags==VK_SYNC_WAIT_ANY&&count>0);
   if(deadline)n_groups++;else n_polls++;
   for(;;) {
      for(unsigned i=0;i<count;i++) {
         VkResult r=vk_sync_wait(d,waits[i].sync,waits[i].wait_value,0,0);
         if(r!=VK_TIMEOUT)return r;
      }
      if(os_time_get_nano()>=deadline)return VK_TIMEOUT;
      usleep(25);
   }
}
static int fail_at,allocations;
static void *test_malloc(size_t size) {
   if(fail_at&&++allocations==fail_at)return NULL;
   return malloc(size);
}
#define malloc test_malloc
"""
stubs=r"""
static struct vk_sync_timeline_state *to_vk_sync_timeline_state(struct vk_sync *sync){
   assert(sync->state);return sync->state;
}
static void vk_sync_timeline_state_unref(struct vk_device *d,struct vk_sync_timeline_state *s){
   assert(__atomic_fetch_sub(&s->refcount,1,__ATOMIC_ACQ_REL)>1);
}
"""
post=r"""
#undef malloc
enum {N=64};
static struct vk_device dev;
static struct vk_sync_timeline_state states[N];
static struct vk_sync timelines[N];
static struct vk_sync_wait item[N];
static struct vk_sync_timeline_point points[N];
static void setup(void) {
   pthread_condattr_t a;
   assert(!pthread_condattr_init(&a));
   assert(!pthread_condattr_setclock(&a,CLOCK_MONOTONIC));
   for(unsigned i=0;i<N;i++) {
      struct vk_sync_timeline_state *s=&states[i];
      *s=(struct vk_sync_timeline_state){.refcount=1};
      assert(!pthread_cond_init(&s->cond.cond,&a));assert(!pthread_mutex_init(&s->mutex,NULL));
      list_inithead(&s->pending_points);list_inithead(&s->free_points);list_inithead(&s->observers);
      timelines[i].state=s;
      item[i]=(struct vk_sync_wait){&timelines[i],UINT64_MAX,1};
   }
   pthread_condattr_destroy(&a);
}
static void cleanup(void) {
   dev.lost=false;
   for(unsigned i=0;i<N;i++) {
      struct vk_sync_timeline_state *s=&states[i];
      assert(list_is_empty(&s->observers));
      if(!list_is_empty(&s->pending_points)) {
         assert(points[i].refcount==1);
         points[i].sync.result=VK_SUCCESS;
         uint64_t v=0;
         assert(vk_sync_timeline_get_value(&dev,&timelines[i],&v)==VK_SUCCESS);
         assert(v==s->highest_pending);
      }
      assert(s->refcount==1 && list_is_empty(&s->pending_points));
      assert(!pthread_cond_destroy(&s->cond.cond));assert(!pthread_mutex_destroy(&s->mutex));
   }
}
static void install(unsigned i) {
   struct vk_sync_timeline_state *s=&states[i];
   struct vk_sync_timeline_point *p=&points[i];
   *p=(struct vk_sync_timeline_point){.timeline_state=s,.value=1,.refcount=1};
   p->sync.result=VK_TIMEOUT;
   p_atomic_inc(&s->refcount);
   assert(vk_sync_timeline_point_install(&dev,p)==VK_SUCCESS);
}
enum action {HOST,GPU,INSTALL,INSTALL_DONE,LOSE};
struct task {unsigned index,delay;enum action action;uint64_t when,value;};
static void *publish(void *data) {
   struct task *t=data;
   if(t->delay)usleep(t->delay);
   t->when=os_time_get_nano();
   switch(t->action) {
   case HOST: assert(vk_sync_timeline_signal(&dev,&timelines[t->index],t->value?t->value:1)==VK_SUCCESS);break;
   case INSTALL: install(t->index);break;
   case INSTALL_DONE:install(t->index);usleep(250);points[t->index].sync.result=VK_SUCCESS;break;
   case GPU:points[t->index].sync.result=VK_SUCCESS;break;
   case LOSE:dev.lost=true;break;
   }
   return NULL;
}
static pthread_t start(struct task *t) {
   pthread_t th;
   assert(!pthread_create(&th,NULL,publish,t));return th;
}
static VkResult waitn(unsigned n,unsigned flags,uint64_t limit) {
   return vk_sync_timeline_wait_many(&dev,n,item,flags,limit);
}
static atomic_int completed;
static void *consume(void *arg) {
   unsigned n=*(unsigned*)arg;
   assert(waitn(n,2,os_time_get_absolute_timeout(2000000000))==VK_SUCCESS);
   completed++;
   return NULL;
}
int main(void) {
   unsigned widths[]={2,8,64};
   for(unsigned k=0;k<3;k++) {
      unsigned n=widths[k];setup();
      uint64_t begin=os_time_get_nano(),cpu=ns(CLOCK_THREAD_CPUTIME_ID);
      assert(waitn(n,2,begin+50000000)==VK_TIMEOUT);
      uint64_t end=os_time_get_nano();cpu=ns(CLOCK_THREAD_CPUTIME_ID)-cpu;
      assert(end-begin>=50000000);assert(waitn(n,2,0)==VK_TIMEOUT);
      struct task signal={n-1,3000,HOST,0,1};
      pthread_t thread=start(&signal);
      assert(waitn(n,2,UINT64_MAX)==VK_SUCCESS);
      uint64_t wake=os_time_get_nano();
      assert(!pthread_join(thread,NULL)&&wake>=signal.when);
      assert(waitn(n,2,0)==VK_SUCCESS && waitn(n,0,0)==VK_TIMEOUT);
      assert(waitn(n,3,0)==VK_SUCCESS);
      printf("n=%u wall_us=%.2f cpu_us=%.2f cpu_percent=%.2f wake_us=%.2f\n",
         n,(end-begin)/1e3,cpu/1e3,100.*cpu/(end-begin),(wake-signal.when)/1e3);
      cleanup();
   }
   for(int f=1;f<=2;f++) {
      setup();allocations=0;fail_at=f;
      assert(waitn(64,2,UINT64_MAX)==VK_ERROR_OUT_OF_HOST_MEMORY);
      assert(waitn(64,2,0)==VK_TIMEOUT);
      fail_at=0;cleanup();
   }
   puts("PASS positive timeouts, last signal, ANY/ALL, zero and both failed allocations");
   for(unsigned i=0;i<8;i++) {
      setup();
      if(i!=3 && i!=4)install(0);
      if(i==2||i==5)install(1);
      unsigned j=i==0||i==2||i==7?0:1;
      enum action a[]={GPU,HOST,GPU,INSTALL,INSTALL_DONE,LOSE,INSTALL_DONE,LOSE};
      struct task t={j,1800,a[i],0,1};
      pthread_t th=start(&t);
      VkResult r=waitn(2,i==3?3:2,os_time_get_absolute_timeout(2000000000));
      assert(!pthread_join(th,NULL));
      assert(r==((i==5||i==7)?VK_ERROR_DEVICE_LOST:VK_SUCCESS));
      assert(i!=3||points[1].sync.result==VK_TIMEOUT);
      cleanup();
   }
   assert(n_polls>0 && n_groups>0);
   puts("PASS armed and mixed waits, publication, kernel completion and device loss");
   setup();install(0);install(1);
   points[1].sync.result=VK_ERROR_DEVICE_LOST;
   assert(waitn(2,2,0)==VK_ERROR_DEVICE_LOST);
   cleanup();
   setup();item[0].wait_value=3;item[1].wait_value=3;
   struct task a={1,500,HOST,0,1};
   pthread_t th=start(&a);
   assert(waitn(2,2,os_time_get_absolute_timeout(4500000))==VK_TIMEOUT);
   assert(!pthread_join(th,NULL));cleanup();
   setup();item[1].sync=item[0].sync;item[0].wait_value=2;
   struct task b={0,500,HOST,0,1};th=start(&b);
   assert(waitn(2,2,UINT64_MAX)==VK_SUCCESS);
   assert(!pthread_join(th,NULL));cleanup();
   for(unsigned j=0;j<20;j++) {
      setup();
      unsigned width=16;
      pthread_t readers[8];completed=0;
      for(unsigned i=0;i<8;i++) assert(!pthread_create(&readers[i],NULL,consume,&width));
      for(unsigned i=0;i<5000;i++){
         struct vk_sync_timeline_state *s=&states[15];unsigned registered=0;
         mtx_lock(&s->mutex);
         list_for_each_entry(struct timeline_observer,obs,&s->observers,link)registered++;
         mtx_unlock(&s->mutex);
         if(registered==8) break;
         assert(i!=4999);
         usleep(100);
      }
      struct task p1={15,1,HOST,0,1},p2={0,1,HOST,0,1};
      pthread_t t1=start(&p1),t2=start(&p2);
      assert(!pthread_join(t1,NULL));assert(!pthread_join(t2,NULL));
      for(unsigned i=0;i<8;i++)assert(!pthread_join(readers[i],NULL));
      assert(completed==8);cleanup();
   }
   puts("PASS duplicate references, below-target publication and 160 concurrent consumer wakeups");
   for(unsigned j=0;j<1500;j++) {
      setup();struct task task={(j*41)%64,j%7?(j%30):0,HOST,0,1};
      th=start(&task);
      VkResult r=waitn(64,2,os_time_get_absolute_timeout(j%3==0?25000:500000000));
      assert(!pthread_join(th,NULL));
      assert(r==VK_SUCCESS||(j%3==0&&r==VK_TIMEOUT));
      assert(waitn(64,2,0)==VK_SUCCESS);cleanup();
   }
   puts("PASS 1500 publication and timeout races, all observers and point references released");
}
"""
with tempfile.TemporaryDirectory() as work:
    file=Path(work)/'many.c'
    file.write_text(pre+structs+stubs+first+implementation+post)
    exe=file.with_suffix('')
    subprocess.run(['gcc','-std=gnu11','-O1','-g','-pthread','-DUSE_GCC_ATOMIC_BUILTINS',
        '-DHAVE_LINUX_FUTEX_H','-DHAVE_STRUCT_TIMESPEC','-DHAVE_TIMESPEC_GET',
        '-fsanitize='+('thread' if args.threads else 'address,undefined'),
        '-fno-sanitize-recover=all','-no-pie','-I'+str(src),'-I'+str(src.parent/'include'),str(file),str(src/'util/futex.c'),'-o',str(exe)],check=True)
    subprocess.run([exe],check=True,timeout=45)
