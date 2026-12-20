/* SPDX-License-Identifier: MIT
 * Isolated KGSL synchronization workload with GPU readback.
 */
#define VK_NO_PROTOTYPES
#include <vulkan/vulkan.h>
#ifdef __ANDROID__
#include <hardware/hwvulkan.h>
#endif
#include <dlfcn.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <stdbool.h>
#include <pthread.h>
#include <unistd.h>
#include <string.h>
#include <time.h>
#include <inttypes.h>

#define CHECK(call)                                                                          \
   do {                                                                                      \
      VkResult result = (call);                                                              \
      if (result != VK_SUCCESS) {                                                            \
         fprintf(stderr, "%s returned %d\n", #call, (int)result);                            \
         return EXIT_FAILURE;                                                                \
      }                                                                                      \
   } while (0)

#define LOAD(fn, get, parent)                                                                \
   PFN_vk##fn fn = (PFN_vk##fn)get(parent, "vk" #fn);                                        \
   if (!fn) {                                                                                \
      fprintf(stderr, "Missing vk%s\n", #fn);                                                \
      return EXIT_FAILURE;                                                                   \
   }

static uint64_t now_ns(void)
{
   struct timespec ts;
   clock_gettime(CLOCK_MONOTONIC, &ts);
   return (uint64_t)ts.tv_sec * 1000000000 + ts.tv_nsec;
}

#define EXPECT(call,val) do { \
   VkResult actual=(call); if(actual!=(val)){ \
      fprintf(stderr,"%s gave %d, expected %d\n",#call,actual,(val));return 1; \
   } } while(0)

static int cmp(const void *pa,const void *pb)
{
   uint64_t a=*(const uint64_t *)pa,b=*(const uint64_t *)pb;
   return (a>b)-(a<b);
}

static void stats(const char *label,int n,uint64_t *v,unsigned count)
{
   qsort(v,count,sizeof(*v),cmp);
   printf("kind=%s n=%d median_ns=%"PRIu64" min_ns=%"PRIu64" max_ns=%"PRIu64"\n",
          label,n,v[count/2],v[0],v[count-1]);
}

struct signal_info {
   PFN_vkSignalSemaphore fn;
   VkDevice dev;
   VkSemaphore sem;
   VkResult result;
};
#ifdef DUO_SIGNAL_LATENCY
struct signal_sample {
   PFN_vkSignalSemaphore fn;
   VkDevice dev;
   VkSemaphore sem;
   uint64_t value;
   uint64_t begin;
   uint64_t end;
   unsigned delay;
   VkResult result;
};
static void *signal_one(void *data)
{
   struct signal_sample *p = data;
   VkSemaphoreSignalInfo si = {
      .sType = VK_STRUCTURE_TYPE_SEMAPHORE_SIGNAL_INFO,
      .semaphore = p->sem, .value = p->value
   };
   usleep(p->delay);
   p->begin = now_ns();
   p->result = p->fn(p->dev, &si);
   p->end = now_ns();
   return NULL;
}
#endif
static void *publish(void *data)
{
   struct signal_info *p=data;
   usleep(6500);
   VkSemaphoreSignalInfo si={.sType=VK_STRUCTURE_TYPE_SEMAPHORE_SIGNAL_INFO,
                              .semaphore=p->sem,.value=1};
   p->result=p->fn(p->dev,&si);
   return NULL;
}
#ifdef DUO_GPU_WAKE
struct delayed_submit {
   PFN_vkQueueSubmit fn;
   VkQueue queue;
   VkSubmitInfo submit;
   VkResult result;
};

static void *send_to_gpu(void *arg)
{
   struct delayed_submit *job = arg;
   /* Give the wait call time to register before any point exists. */
   usleep(1000);
   job->result = job->fn(job->queue, 1, &job->submit, VK_NULL_HANDLE);
   return NULL;
}
#endif

int main(int argc, char **argv)
{
   if (argc != 4)
      return 2;
   void *lib = dlopen(argv[1], RTLD_NOW | RTLD_LOCAL);
   if (!lib) {
      fprintf(stderr, "%s\n", dlerror());
      return EXIT_FAILURE;
   }
#ifdef __ANDROID__
   hwvulkan_module_t *module = dlsym(lib, HAL_MODULE_INFO_SYM_AS_STR);
   hw_device_t *hal = NULL;
   if (!module || !module->common.methods || !module->common.methods->open ||
       module->common.methods->open(&module->common, HWVULKAN_DEVICE_0, &hal) || !hal)
      return EXIT_FAILURE;
   PFN_vkGetInstanceProcAddr get = ((hwvulkan_device_t *)hal)->GetInstanceProcAddr;
#else
   PFN_vkGetInstanceProcAddr get = (PFN_vkGetInstanceProcAddr)dlsym(lib, "vkGetInstanceProcAddr");
#endif
   if (!get)
      return EXIT_FAILURE;

   LOAD(CreateInstance, get, VK_NULL_HANDLE);
   const VkApplicationInfo app = {
       .sType = VK_STRUCTURE_TYPE_APPLICATION_INFO,
       .pApplicationName = argv[3],
       .pEngineName = argv[3],
       .apiVersion = VK_API_VERSION_1_3,
   };
   const VkInstanceCreateInfo ci = {
       .sType = VK_STRUCTURE_TYPE_INSTANCE_CREATE_INFO,
       .pApplicationInfo = &app,
   };
   VkInstance instance;
   CHECK(CreateInstance(&ci, NULL, &instance));
   LOAD(EnumeratePhysicalDevices, get, instance);
   LOAD(GetPhysicalDeviceMemoryProperties, get, instance);
   LOAD(GetPhysicalDeviceQueueFamilyProperties, get, instance);
   LOAD(CreateDevice, get, instance);
   LOAD(GetDeviceProcAddr, get, instance);
   LOAD(DestroyInstance, get, instance);

   uint32_t count = 1;
   VkPhysicalDevice physical;
   CHECK(EnumeratePhysicalDevices(instance, &count, &physical));
   if (count != 1)
      return EXIT_FAILURE;
   count = 1;
   VkQueueFamilyProperties family;
   GetPhysicalDeviceQueueFamilyProperties(physical, &count, &family);
   if (count != 1 || !family.queueCount || !(family.queueFlags & VK_QUEUE_GRAPHICS_BIT))
      return EXIT_FAILURE;
   const float priority = 1.0f;
   const VkDeviceQueueCreateInfo qi = {
       .sType = VK_STRUCTURE_TYPE_DEVICE_QUEUE_CREATE_INFO,
       .queueCount = 1,
       .pQueuePriorities = &priority,
   };
   const VkPhysicalDeviceTimelineSemaphoreFeatures timeline = {
       .sType = VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_TIMELINE_SEMAPHORE_FEATURES,
       .timelineSemaphore = VK_TRUE,
   };
   const VkDeviceCreateInfo di = {
       .pNext = &timeline,
       .sType = VK_STRUCTURE_TYPE_DEVICE_CREATE_INFO,
       .queueCreateInfoCount = 1,
       .pQueueCreateInfos = &qi,
   };
   VkDevice dev;
   CHECK(CreateDevice(physical, &di, NULL, &dev));
#define DEVICE(fn) LOAD(fn, GetDeviceProcAddr, dev)
   DEVICE(GetDeviceQueue);
   DEVICE(CreateBuffer);
   DEVICE(GetBufferMemoryRequirements);
   DEVICE(AllocateMemory);
   DEVICE(BindBufferMemory);
   DEVICE(MapMemory);
   DEVICE(UnmapMemory);
   DEVICE(FreeMemory);
   DEVICE(DestroyBuffer);
   DEVICE(CreateCommandPool);
   DEVICE(AllocateCommandBuffers);
   DEVICE(BeginCommandBuffer);
   DEVICE(CmdFillBuffer);
   DEVICE(CmdPipelineBarrier);
   DEVICE(EndCommandBuffer);
   DEVICE(QueueSubmit);
   DEVICE(QueueWaitIdle);
   DEVICE(CreateFence);
   DEVICE(GetFenceStatus);
   DEVICE(WaitForFences);
   DEVICE(ResetFences);
   DEVICE(DestroyFence);
   DEVICE(CreateSemaphore);
   DEVICE(SignalSemaphore);
   DEVICE(WaitSemaphores);
   DEVICE(GetSemaphoreCounterValue);
   DEVICE(DestroySemaphore);
   DEVICE(DestroyCommandPool);
   DEVICE(DestroyDevice);
   VkQueue q;
   GetDeviceQueue(dev, 0, 0, &q);
   int rounds=atoi(argv[2]);
   if (rounds < 10 || rounds > 10000)
      return 2;
   enum { N=128, WORDS=64, BYTES=N*WORDS*4, GROUPS=7 };
   VkPhysicalDeviceMemoryProperties mp;
   GetPhysicalDeviceMemoryProperties(physical,&mp);
   VkBuffer b;
   VkDeviceMemory mem;
   VkBufferCreateInfo bi={.sType=VK_STRUCTURE_TYPE_BUFFER_CREATE_INFO,
      .size=BYTES,.usage=VK_BUFFER_USAGE_TRANSFER_DST_BIT};
   CHECK(CreateBuffer(dev,&bi,NULL,&b));
   VkMemoryRequirements req;
   GetBufferMemoryRequirements(dev,b,&req);
   unsigned mt=0;
   VkMemoryPropertyFlags coherent=VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT|VK_MEMORY_PROPERTY_HOST_COHERENT_BIT;
   while(mt<mp.memoryTypeCount && (!(req.memoryTypeBits&(1u<<mt)) ||
      (mp.memoryTypes[mt].propertyFlags&coherent)!=coherent))
      mt++;
   if(mt==mp.memoryTypeCount)
      return 3;
   VkMemoryAllocateInfo ai={.sType=VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_INFO,.allocationSize=req.size,.memoryTypeIndex=mt};
   CHECK(AllocateMemory(dev,&ai,NULL,&mem));
   CHECK(BindBufferMemory(dev,b,mem,0));
   uint32_t *mapped=NULL;
   CHECK(MapMemory(dev,mem,0,VK_WHOLE_SIZE,0,(void**)&mapped));
   VkCommandPool pool;
   VkCommandPoolCreateInfo pci={.sType=VK_STRUCTURE_TYPE_COMMAND_POOL_CREATE_INFO,.queueFamilyIndex=0};
   CHECK(CreateCommandPool(dev,&pci,NULL,&pool));
   VkCommandBuffer cmd[N];
   VkCommandBufferAllocateInfo cai={.sType=VK_STRUCTURE_TYPE_COMMAND_BUFFER_ALLOCATE_INFO,.commandPool=pool,
      .level=VK_COMMAND_BUFFER_LEVEL_PRIMARY,.commandBufferCount=N};
   CHECK(AllocateCommandBuffers(dev,&cai,cmd));
   VkFenceCreateInfo fi={.sType=VK_STRUCTURE_TYPE_FENCE_CREATE_INFO};
   VkFence fence[N],order[N],pending,ready;
   CHECK(CreateFence(dev,&fi,NULL,&pending));
   fi.flags=VK_FENCE_CREATE_SIGNALED_BIT;
   CHECK(CreateFence(dev,&fi,NULL,&ready));
   fi.flags=0;
   VkSemaphoreTypeCreateInfo ti={.sType=VK_STRUCTURE_TYPE_SEMAPHORE_TYPE_CREATE_INFO,.semaphoreType=VK_SEMAPHORE_TYPE_TIMELINE};
   VkSemaphoreCreateInfo si={.sType=VK_STRUCTURE_TYPE_SEMAPHORE_CREATE_INFO,.pNext=&ti};
   VkSemaphore sem[2];
   CHECK(CreateSemaphore(dev,&si,NULL,&sem[0]));
   CHECK(CreateSemaphore(dev,&si,NULL,&sem[1]));
   uint64_t values[2]={1,1};
   VkSemaphoreWaitInfo swi={.sType=VK_STRUCTURE_TYPE_SEMAPHORE_WAIT_INFO,.semaphoreCount=1,.pSemaphores=sem,.pValues=values};
   VkCommandBufferBeginInfo begin={.sType=VK_STRUCTURE_TYPE_COMMAND_BUFFER_BEGIN_INFO};
   VkMemoryBarrier mb={.sType=VK_STRUCTURE_TYPE_MEMORY_BARRIER,
      .srcAccessMask=VK_ACCESS_TRANSFER_WRITE_BIT,.dstAccessMask=VK_ACCESS_HOST_READ_BIT};
   for(unsigned i=0;i<N;i++){
      CHECK(CreateFence(dev,&fi,NULL,&fence[i]));
      CHECK(BeginCommandBuffer(cmd[i],&begin));
      CmdFillBuffer(cmd[i],b,i*WORDS*4,WORDS*4,0x72200000u+i);
      CmdPipelineBarrier(cmd[i],VK_PIPELINE_STAGE_TRANSFER_BIT,VK_PIPELINE_STAGE_HOST_BIT,
                         0,1,&mb,0,NULL,0,NULL);
      CHECK(EndCommandBuffer(cmd[i]));
      uint64_t value=i+1;
      VkTimelineSemaphoreSubmitInfo ts={.sType=VK_STRUCTURE_TYPE_TIMELINE_SEMAPHORE_SUBMIT_INFO,
         .signalSemaphoreValueCount=1,.pSignalSemaphoreValues=&value};
      VkSubmitInfo submit={.sType=VK_STRUCTURE_TYPE_SUBMIT_INFO,.pNext=&ts,
         .commandBufferCount=1,.pCommandBuffers=&cmd[i],.signalSemaphoreCount=1,.pSignalSemaphores=&sem[1]};
      CHECK(QueueSubmit(q,1,&submit,fence[i]));
   }
   for(unsigned i=0;i<N;i++)
      order[i]=fence[(i*37u+11u)%N];
   CHECK(WaitForFences(dev,N,order,VK_TRUE,5000000000ull));
   for(unsigned i=0;i<N*WORDS;i++)
      if(mapped[i]!=0x72200000u+i/WORDS){
         fprintf(stderr,"unexpected word %u\n",i);return 4;
      }
   printf("readback_words=%d timestamp_fences=%d\n",N*WORDS,N);
   VkFence mix[3]={fence[53],pending,ready};
   CHECK(WaitForFences(dev,3,mix,VK_FALSE,0));
   EXPECT(WaitForFences(dev,3,mix,VK_TRUE,0),VK_TIMEOUT);
   EXPECT(GetFenceStatus(dev,pending),VK_NOT_READY);
   uint64_t seen=0;
   CHECK(GetSemaphoreCounterValue(dev,sem[1],&seen));
   if(seen!=N) return 5;
   swi.semaphoreCount=2;
   swi.flags=VK_SEMAPHORE_WAIT_ANY_BIT;
   CHECK(WaitSemaphores(dev,&swi,0));
   swi.flags=0;
   EXPECT(WaitSemaphores(dev,&swi,0),VK_TIMEOUT);
   swi.semaphoreCount=1;
   uint64_t times[GROUPS];
   int sizes[]={1,2,8,32,N};
   for(unsigned i=0;i<sizeof(sizes)/sizeof(sizes[0]);i++){
      int n=sizes[i];
      for(int any=0;any<=1;any++){
         int it=rounds;
         if(n>8)it=rounds*8/n+1;
         for(int g=-1;g<GROUPS;g++){
            uint64_t start=now_ns();
            for(int j=0;j<it;j++)CHECK(WaitForFences(dev,n,order,!any,0));
            if(g>=0)times[g]=(now_ns()-start)/it;
         }
         stats(any?"any":"all",n,times,GROUPS);
      }
   }
   for(int g=-1;g<GROUPS;g++){
      uint64_t start=now_ns();
      for(int j=0;j<rounds;j++)EXPECT(WaitSemaphores(dev,&swi,0),VK_TIMEOUT);
      if(g>=0)times[g]=(now_ns()-start)/rounds;
   }
   stats("timeline-pending",1,times,GROUPS);
   for(int g=-1;g<GROUPS;g++){
      uint64_t start=now_ns();
      for(int j=0;j<rounds;j++)EXPECT(WaitForFences(dev,1,&pending,VK_TRUE,0),VK_TIMEOUT);
      if(g>=0)times[g]=(now_ns()-start)/rounds;
   }
   stats("fence-pending",1,times,GROUPS);
   uint64_t intervals[2]={43000000,79000000};
   for(int i=0;i<2;++i){
      uint64_t start=now_ns();
      EXPECT(WaitSemaphores(dev,&swi,intervals[i]),VK_TIMEOUT);
      uint64_t took=now_ns()-start;
      if(took<intervals[i])return 6;
      printf("sem_timeout_us=%"PRIu64"\n",took/1000);
      start=now_ns();
      EXPECT(WaitForFences(dev,1,&pending,VK_TRUE,intervals[i]),VK_TIMEOUT);
      took=now_ns()-start;
      if(took<intervals[i])return 7;
      printf("fence_timeout_us=%"PRIu64"\n",took/1000);
   }
   struct signal_info sig={.fn=SignalSemaphore,.dev=dev,.sem=sem[0],.result=VK_NOT_READY};
   pthread_t worker;
   if(pthread_create(&worker,NULL,publish,&sig)) return 8;
   CHECK(WaitSemaphores(dev,&swi,2000000000ull));
   if(pthread_join(worker,NULL))return 9;
   CHECK(sig.result);
   CHECK(WaitSemaphores(dev,&swi,0));
   /* A blocking ANY on two or more not-yet-submitted points used to hit
    * Mesa's poll-only fallback. Thread time excludes the producer. */
   VkSemaphore delayed[64];
   uint64_t goals[64];
   for (unsigned i = 0; i < 64; ++i) {
      CHECK(CreateSemaphore(dev, &si, NULL, &delayed[i]));
      goals[i] = 1;
   }
   VkSemaphoreWaitInfo multi = {
      .sType = VK_STRUCTURE_TYPE_SEMAPHORE_WAIT_INFO,
      .flags = VK_SEMAPHORE_WAIT_ANY_BIT,
      .pSemaphores = delayed, .pValues = goals,
   };
   const unsigned widths[] = {2, 8, 64};
   for (unsigned k = 0; k < 3; ++k) {
      multi.semaphoreCount = widths[k];
      EXPECT(WaitSemaphores(dev, &multi, 0), VK_TIMEOUT);
      struct timespec a, z;
      if (clock_gettime(CLOCK_THREAD_CPUTIME_ID, &a)) return 12;
      uint64_t start = now_ns();
      EXPECT(WaitSemaphores(dev, &multi, 12500000), VK_TIMEOUT);
      uint64_t wall = now_ns() - start;
      if (clock_gettime(CLOCK_THREAD_CPUTIME_ID, &z)) return 13;
      if (wall < 12500000) return 14;
      int64_t cpu = (int64_t)(z.tv_sec - a.tv_sec)*1000000000 + z.tv_nsec - a.tv_nsec;
      printf("any_unsubmitted=%u wall_ns=%"PRIu64" cpu_ns=%"PRId64"\n",
             widths[k], wall, cpu);
      unsigned j = widths[k] - 1;
      sig.sem = delayed[j];
      sig.result = VK_NOT_READY;
      if (pthread_create(&worker, NULL, publish, &sig)) return 15;
      CHECK(WaitSemaphores(dev, &multi, 2000000000ull));
      if (pthread_join(worker, NULL)) return 16;
      CHECK(sig.result);
      CHECK(WaitSemaphores(dev, &multi, 0));
      multi.flags = 0;
      EXPECT(WaitSemaphores(dev, &multi, 0), VK_TIMEOUT);
      multi.flags = VK_SEMAPHORE_WAIT_ANY_BIT;
      CHECK(GetSemaphoreCounterValue(dev, delayed[j], &seen));
      if (seen != 1) return 17;
      goals[j] = 2;
   }
#ifdef DUO_SIGNAL_LATENCY
   /* Signal before timing the return, with a different delay on each trial.
    * Only the last target changes. Every other target remains pending.
    * pthread_join orders reads of the publisher's timestamps. */
   for (unsigned k = 0; k < 3; ++k) {
      multi.semaphoreCount = widths[k];
      const unsigned j = widths[k] - 1;
      for (unsigned trial = 0; trial < 28; ++trial) {
         struct signal_sample sample = {
            .fn = SignalSemaphore, .dev = dev, .sem = delayed[j],
            .value = goals[j], .delay = 2250 + ((trial * 587) % 3100),
            .result = VK_NOT_READY
         };
         EXPECT(WaitSemaphores(dev, &multi, 0), VK_TIMEOUT);
         if (pthread_create(&worker, NULL, signal_one, &sample)) return 24;
         struct timespec a, z;
         if (clock_gettime(CLOCK_THREAD_CPUTIME_ID, &a)) return 25;
         uint64_t start = now_ns();
         VkResult waited = WaitSemaphores(dev, &multi, 2000000000ull);
         uint64_t finish = now_ns();
         if (clock_gettime(CLOCK_THREAD_CPUTIME_ID, &z)) return 26;
         if (pthread_join(worker, NULL)) return 27;
         CHECK(waited);
         CHECK(sample.result);
         CHECK(GetSemaphoreCounterValue(dev, delayed[j], &seen));
         if (seen != goals[j] || sample.begin > finish) return 28;
         ++goals[j];
         EXPECT(WaitSemaphores(dev, &multi, 0), VK_TIMEOUT);
         int64_t cpu = (int64_t)(z.tv_sec - a.tv_sec)*1000000000 + z.tv_nsec - a.tv_nsec;
         printf("wake width=%u trial=%u cpu_ns=%" PRId64 " lead_ns=%" PRId64
                " signal_call_ns=%" PRIu64 " return_ns=%" PRIu64 "\n",
                widths[k], trial, cpu, (int64_t)sample.begin - (int64_t)start,
                sample.end - sample.begin, finish - sample.begin);
      }
   }
#endif
   for (unsigned i = 0; i < 64; ++i)
      DestroySemaphore(dev, delayed[i], NULL);

#ifdef DUO_GPU_WAKE
   /* Cross the publication boundary on the real device. During the first
    * half the first target is never submitted. In the second half a single
    * submission signals both timelines. Read the results before queue idle.
    */
   memset(mapped, 0, BYTES);
   swi.semaphoreCount = 2;
   swi.flags = VK_SEMAPHORE_WAIT_ANY_BIT;
   for (unsigned i = 0; i < N; ++i) {
      unsigned offset = i < N / 2 ? 1 : 0;
      values[0] = i + 2;
      values[1] = N + i + 1;
      EXPECT(WaitSemaphores(dev, &swi, 0), VK_TIMEOUT);
      VkTimelineSemaphoreSubmitInfo signals = {
         .sType = VK_STRUCTURE_TYPE_TIMELINE_SEMAPHORE_SUBMIT_INFO,
         .signalSemaphoreValueCount = 2 - offset,
         .pSignalSemaphoreValues = values + offset,
      };
      struct delayed_submit job = {
         .fn = QueueSubmit, .queue = q, .result = VK_NOT_READY,
         .submit = {
            .sType = VK_STRUCTURE_TYPE_SUBMIT_INFO, .pNext = &signals,
            .commandBufferCount = 1, .pCommandBuffers = &cmd[i],
            .signalSemaphoreCount = 2 - offset,
            .pSignalSemaphores = sem + offset,
         },
      };
      if (pthread_create(&worker, NULL, send_to_gpu, &job)) return 18;
      VkResult wait_result = WaitSemaphores(dev, &swi, 2000000000ull);
      if (pthread_join(worker, NULL)) return 19;
      CHECK(job.result);
      CHECK(wait_result);
      for (unsigned j = 0; j < WORDS; ++j) {
         if (mapped[i * WORDS + j] != 0x72200000u + i) {
            fprintf(stderr, "bad GPU wake at fill %u word %u\n", i, j);
            return 20;
         }
      }
      swi.flags = 0;
      if (offset)
         EXPECT(WaitSemaphores(dev, &swi, 0), VK_TIMEOUT);
      else
         CHECK(WaitSemaphores(dev, &swi, 2000000000ull));
      swi.flags = VK_SEMAPHORE_WAIT_ANY_BIT;
   }
   printf("gpu_wake_mixed=%d paired=%d verified_words=%d\n", N/2, N/2, N*WORDS);
#endif
   CHECK(QueueWaitIdle(q));
   CHECK(ResetFences(dev,N,fence));
   EXPECT(WaitForFences(dev,N,order,VK_FALSE,0),VK_TIMEOUT);
   for(int i=0;i<N;i++)DestroyFence(dev,fence[i],NULL);
   DestroyFence(dev,pending,NULL);
   DestroyFence(dev,ready,NULL);
   DestroySemaphore(dev,sem[0],NULL);
   DestroySemaphore(dev,sem[1],NULL);
   DestroyCommandPool(dev,pool,NULL);
   UnmapMemory(dev,mem);
   DestroyBuffer(dev,b,NULL);
   FreeMemory(dev,mem,NULL);
   DestroyDevice(dev,NULL);
   DestroyInstance(instance,NULL);
   puts("PASS sync");
   return 0;
}
