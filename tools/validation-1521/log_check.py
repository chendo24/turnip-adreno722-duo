#!/usr/bin/env python3
# SPDX-License-Identifier: MIT
"""Compile the logger with a deterministic clock and validate its output.
The wait entry points see stubbed results, no real device loss is induced.
"""
from pathlib import Path
import tempfile,subprocess,sys,runpy
folder=Path(sys.argv[1])/"src"/"freedreno"/"vulkan"
s=(folder/"tu_duo_log.cc").read_text()
stub=r"""
#include <cassert>
#include <cstring>
#include <thread>
#include "tu_duo_log.h"
#define VKAPI_ATTR
#define VKAPI_CALL
#define VK_FROM_HANDLE(type,name,value) type *name=(value)
#define MIN2(a,b) ((a)<(b)?(a):(b))
#define MAX2(a,b) ((a)>(b)?(a):(b))
#define PRINTFLIKE(i,j) __attribute__((format(printf,i,j)))
#define ARRAY_SIZE(x) (sizeof(x)/sizeof(x[0]))
#define unlikely(x) (x)
static int debug_get_num_option(const char *,int d){return d;}
struct kgsl_cmdstream_readtimestamp_ctxtid {unsigned context_id,type,timestamp;};
constexpr unsigned KGSL_TIMESTAMP_CONSUMED=1,KGSL_TIMESTAMP_RETIRED=2,
                   KGSL_TIMESTAMP_QUEUED=3,IOCTL_KGSL_CMDSTREAM_READTIMESTAMP_CTXTID=0;
struct global {uint32_t duo_progress[11];};
struct tu_device {tu_duo_log duo; unsigned submit_count; global *global_bo_map; int fd;};
struct tu_queue {tu_device *device; unsigned msm_queue_id;};
using VkDevice=tu_device*;
using VkResult=int;
using VkBool32=unsigned;
using VkFence=int;
constexpr VkResult VK_SUCCESS=0,VK_ERROR_DEVICE_LOST=-4,VK_TIMEOUT=2;
struct VkSemaphoreWaitInfo { unsigned semaphoreCount; uint64_t *pValues; };
static uint64_t now=1000000000;
static uint64_t os_time_get_nano(){return now;}
static VkResult simulated=VK_SUCCESS;
static VkResult vk_common_WaitSemaphores(VkDevice,const VkSemaphoreWaitInfo *,uint64_t t){now+=t;return simulated;}
static VkResult vk_common_WaitForFences(VkDevice,uint32_t,const VkFence *,VkBool32,uint64_t t){now+=t;return simulated;}
"""
post=r"""
int main(){
   tu_device d{};
   d.fd=-1;
   tu_queue q{&d,17};
   tu_duo_queue(&d,17,1,true);
   assert(d.duo.level==2 && d.duo.to_file);
   auto submit=[&](uint64_t duration,unsigned ibs){
      auto start=now; now+=duration;
      tu_duo_submit_done(&q,start,++d.submit_count,ibs,0,0,1,1);
   };
   uint64_t value=12;
   VkSemaphoreWaitInfo info{1,&value};
   VkFence f=2;
   errno=EDOM;
   submit(2100,10);
   submit(50000000,3);
   for(auto t:{frame_ns-1,frame_ns,two_frames_ns-1,two_frames_ns}) {
      assert(tu_WaitSemaphores(&d,&info,t)==VK_SUCCESS);
      simulated=VK_TIMEOUT;
      assert(tu_WaitForFences(&d,1,&f,1,t)==VK_TIMEOUT);
      simulated=VK_SUCCESS;
   }
   now+=pulse_ns;
   submit(1000,4);
   assert(errno==EDOM && !d.duo.window_cmds && !d.duo.max_us && !d.duo.max_ib);
   assert(!d.duo.slow && !d.duo.notes);
   std::thread workers[4];
   for (auto &t:workers) t=std::thread([&]{
      for (int i=0;i<10000;i++)
         duo_record_wait(&d.duo.sem_33ms,&d.duo.sem_67ms,i%2?frame_ns:two_frames_ns);
   });
   for (auto &t:workers) t.join();
   now+=pulse_ns;
   submit(2000,1);
   assert(!d.duo.sem_33ms && !d.duo.sem_67ms);
   simulated=VK_ERROR_DEVICE_LOST;
   assert(tu_WaitForFences(&d,1,&f,1,0)==VK_ERROR_DEVICE_LOST);
   assert(d.duo.failed==1 && !d.duo.slow);
   simulated=VK_TIMEOUT;
   assert(tu_WaitSemaphores(&d,&info,slow_ns)==VK_TIMEOUT);
   assert(d.duo.failed==1 && d.duo.slow==1);
   tu_duo_finish(&d);
}
"""
with tempfile.TemporaryDirectory() as work:
    cpp=Path(work)/'logger.cpp'
    cpp.write_text(s[:s.index('#define __user')]+stub+s[s.index('static constexpr uint64_t slow_ns'):]+post)
    exe=cpp.with_suffix('')
    subprocess.run(['g++','-std=c++20','-O1','-g','-pthread','-fsanitize=address,undefined',
                    '-fno-sanitize-recover=all','-no-pie','-Werror=format','-I'+str(folder),str(cpp),'-o',str(exe)],check=True)
    file=Path(work)/'trace.txt'
    with file.open('a') as out:
        r=subprocess.run([exe],stderr=out,timeout=45)
    if r.returncode: print(file.read_text()[-2000:]);r.check_returncode()
    lines=file.read_text().splitlines()
    clean=runpy.run_path(str(Path(__file__).resolve().parents[1]/'duo-logs'/'extract.py'))['clean']
    assert all(len(line)<480 and line==clean(line) for line in lines)
    assert all(line.startswith('[TurnipDuo] v=15.2.1 ') for line in lines)
    assert 'schema=3' in lines[0]
    assert clean('[nxlaunch] env DM_VK_DRIVER=/private/app/gpu_drivers/Turnip_Duo_v15.2.1')=='[Peanuts] selected=15.2.1'
    assert clean('[nxlaunch] env DM_VK_DRIVER=/private/app/gpu_drivers/Turnip_Duo_v15.2.1-suffix') is None
    assert clean('[TurnipDuo] v=15.2.12 event=sample') is None
    samples=[line for line in lines if 'event=sample ' in line]
    assert len(samples)==2
    assert samples[0].endswith('window_cmds=3 max_us=50000 max_ib=10 submit_33ms=1 sem_33ms=2 sem_67ms=1 fence_33ms=2 fence_67ms=1')
    assert samples[1].endswith('window_cmds=1 max_us=2 max_ib=1 submit_33ms=0 sem_33ms=20000 sem_67ms=20000 fence_33ms=0 fence_67ms=0')
    assert lines[-1].endswith('window_cmds=0 max_us=0 max_ib=0 submit_33ms=0 sem_33ms=0 sem_67ms=1 fence_33ms=0 fence_67ms=0')
    assert sum('event=incident ' in x for x in lines)==2
    assert clean('[nxlaunch] env DM_VK_DRIVER=/private/app/gpu_drivers/Turnip_Duo_v15.2-botsync')=='[Peanuts] selected=15.2-botsync'
    assert clean('[TurnipDuo] v=15.2 event=sample sem_33ms=../../test notes=private')=='[TurnipDuo] v=15.2 event=sample'
    assert clean('[TurnipDuo] v=15.2 event=unknown sem_33ms=1') is None
    lost = ("[dm] [RED] vk: GPU hang: the present's submission returned -4 "
            "(the device is lost); fence 73 not reached in 0.0 s "
            "(the timeline at 72, 73 handed to the queue, /private/app)")
    assert clean(lost)=='[Peanuts] present result=-4 fence=73 seconds=0.0 reached=72 submitted=73'
    assert clean(lost.replace('0.0','0...0')) is None
    recording = ('[dm] [RED] vk: GPU hang: the submission being recorded '
                 '(frame 10) had handed 8 parts to the queue, 5 of them seen finished')
    assert clean(recording)=='[Peanuts] recording frame=10 submitted_parts=8 finished_parts=5'
    assert clean(recording.replace('frame 10','frame ' + '1'*21)) is None
    print('PASS 2 windows, 40000 concurrent updates, final window, incident history and allowlist')
