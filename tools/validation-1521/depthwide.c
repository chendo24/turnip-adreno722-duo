/* SPDX-License-Identifier: MIT
 * Scope: D32 single-target and query batches, 12 passes and 150 draws per
 * submission, full depth readback. Not a game trace or a game benchmark.
 */
#define VK_NO_PROTOTYPES
#include <vulkan/vulkan.h>
#include <hardware/hwvulkan.h>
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

enum { W = 720, H = 720, BYTES = W * H * 4 };
static VkShaderModule shader(PFN_vkCreateShaderModule create, VkDevice dev, const char *path)
{
   FILE *file = fopen(path, "rb");
   uint32_t code[16384];
   if (!file)
      return VK_NULL_HANDLE;
   size_t n = fread(code, 1, sizeof(code), file);
   fclose(file);
   if (n < 20 || n == sizeof(code) || (n & 3))
      return VK_NULL_HANDLE;
   VkShaderModule result;
   VkShaderModuleCreateInfo info = {
       .sType = VK_STRUCTURE_TYPE_SHADER_MODULE_CREATE_INFO,
       .codeSize = n,
       .pCode = code,
   };
   return create(dev, &info, NULL, &result) == VK_SUCCESS ? result : VK_NULL_HANDLE;
}

static uint64_t now_ns(void)
{
   struct timespec ts;
   clock_gettime(CLOCK_MONOTONIC, &ts);
   return (uint64_t)ts.tv_sec * 1000000000 + ts.tv_nsec;
}

int main(int argc, char **argv)
{
   if (argc != 4)
      return 2;
   void *lib = dlopen(argv[1], RTLD_NOW | RTLD_LOCAL);
   if (!lib) {
      fprintf(stderr, "%s\n", dlerror());
      return EXIT_FAILURE;
   }
   hwvulkan_module_t *module = dlsym(lib, HAL_MODULE_INFO_SYM_AS_STR);
   hw_device_t *hal = NULL;
   if (!module || !module->common.methods || !module->common.methods->open ||
       module->common.methods->open(&module->common, HWVULKAN_DEVICE_0, &hal) || !hal)
      return EXIT_FAILURE;
   PFN_vkGetInstanceProcAddr get = ((hwvulkan_device_t *)hal)->GetInstanceProcAddr;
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
   LOAD(GetPhysicalDeviceFormatProperties, get, instance);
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
   const VkPhysicalDeviceVulkan13Features render = {
       .sType = VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_VULKAN_1_3_FEATURES,
       .dynamicRendering = VK_TRUE,
   };
   VkPhysicalDeviceFeatures enabled = {.occlusionQueryPrecise = VK_TRUE};
   const VkDeviceCreateInfo di = {
       .pEnabledFeatures = &enabled,
       .pNext = &render,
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
   DEVICE(CreateCommandPool);
   DEVICE(AllocateCommandBuffers);
   DEVICE(ResetCommandBuffer);
   DEVICE(BeginCommandBuffer);
   DEVICE(CreateImage);
   DEVICE(GetImageMemoryRequirements);
   DEVICE(BindImageMemory);
   DEVICE(CreateImageView);
   DEVICE(CreateShaderModule);
   DEVICE(CreatePipelineLayout);
   DEVICE(CreateGraphicsPipelines);
   DEVICE(CmdBeginRendering);
   DEVICE(CmdEndRendering);
   DEVICE(CmdDraw);
   DEVICE(CreateQueryPool);
   DEVICE(DestroyQueryPool);
   DEVICE(CmdResetQueryPool);
   DEVICE(CmdBeginQuery);
   DEVICE(CmdEndQuery);
   DEVICE(GetQueryPoolResults);
   DEVICE(CreateFence);
   DEVICE(ResetFences);
   DEVICE(WaitForFences);
   DEVICE(EndCommandBuffer);
   DEVICE(QueueSubmit);
   DEVICE(DeviceWaitIdle);
   DEVICE(CmdPipelineBarrier);
   DEVICE(CmdCopyImageToBuffer);
   DEVICE(CmdSetScissor);
   DEVICE(CmdBindPipeline);
   DEVICE(DestroyDevice);
   DEVICE(FreeMemory);
   DEVICE(UnmapMemory);
   DEVICE(DestroyBuffer);
   DEVICE(DestroyCommandPool);
   DEVICE(DestroyShaderModule);
   DEVICE(DestroyImage);
   DEVICE(DestroyImageView);
   DEVICE(DestroyPipeline);
   DEVICE(DestroyPipelineLayout);
   DEVICE(DestroyFence);
   VkQueue q;
   GetDeviceQueue(dev, 0, 0, &q);
   enum { NQ = 12 };
   const int counts[NQ] = {1, 1, 1, 68, 1, 1, 1, 1, 1, 72, 1, 1};
   uint64_t expected[NQ] = {0};
   uint32_t *cpu = malloc(BYTES);
   if (!cpu)
      return 1;
   int loops = atoi(argv[2]);
   if (loops < 1 || loops > 100000)
      return 2;
   VkImage img;
   VkBuffer buf;
   VkDeviceMemory mem[2];
   VkPhysicalDeviceMemoryProperties mp;
   GetPhysicalDeviceMemoryProperties(physical, &mp);
   VkImageCreateInfo ici = {
       .sType = VK_STRUCTURE_TYPE_IMAGE_CREATE_INFO,
       .imageType = VK_IMAGE_TYPE_2D,
       .format = VK_FORMAT_D32_SFLOAT,
       .extent = {W, H, 1},
       .mipLevels = 1,
       .arrayLayers = 1,
       .samples = VK_SAMPLE_COUNT_1_BIT,
       .tiling = VK_IMAGE_TILING_OPTIMAL,
       .usage = VK_IMAGE_USAGE_DEPTH_STENCIL_ATTACHMENT_BIT | VK_IMAGE_USAGE_TRANSFER_SRC_BIT,
       .initialLayout = VK_IMAGE_LAYOUT_UNDEFINED,
   };
   CHECK(CreateImage(dev,&ici,NULL,&img));
   VkBufferCreateInfo bci = {.sType = VK_STRUCTURE_TYPE_BUFFER_CREATE_INFO,
                             .size = BYTES,
                             .usage = VK_BUFFER_USAGE_TRANSFER_DST_BIT};
   CHECK(CreateBuffer(dev,&bci,NULL,&buf));
   for (int j = 0; j < 2; j++) {
      VkMemoryRequirements req;
      if (j == 0)
         GetImageMemoryRequirements(dev, img, &req);
      else
         GetBufferMemoryRequirements(dev, buf, &req);
      uint32_t mt;
      VkMemoryPropertyFlags flags =
          j == 0 ? VK_MEMORY_PROPERTY_DEVICE_LOCAL_BIT
                 : VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT | VK_MEMORY_PROPERTY_HOST_COHERENT_BIT;
      for (mt = 0; mt < mp.memoryTypeCount; ++mt)
         if ((req.memoryTypeBits & (1u << mt)) &&
             (mp.memoryTypes[mt].propertyFlags & flags) == flags)
            break;
      if (mt >= mp.memoryTypeCount)
         return 3;
      VkMemoryAllocateInfo ai = {.sType = VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_INFO,
                                 .allocationSize = req.size,
                                 .memoryTypeIndex = mt};
      CHECK(AllocateMemory(dev,&ai,NULL,&mem[j]));
   }
   CHECK(BindImageMemory(dev,img,mem[0],0));
   CHECK(BindBufferMemory(dev,buf,mem[1],0));
   uint32_t *gpu = NULL;
   CHECK(MapMemory(dev,mem[1],0,VK_WHOLE_SIZE,0,(void**)&gpu));
   VkImageSubresourceRange range = {VK_IMAGE_ASPECT_DEPTH_BIT, 0, 1, 0, 1};
   VkImageView view;
   VkImageViewCreateInfo vci = {.sType = VK_STRUCTURE_TYPE_IMAGE_VIEW_CREATE_INFO,
                                .image = img,
                                .viewType = VK_IMAGE_VIEW_TYPE_2D,
                                .format = VK_FORMAT_D32_SFLOAT,
                                .subresourceRange = range};
   CHECK(CreateImageView(dev,&vci,NULL,&view));
   VkQueryPool qp;
   VkQueryPoolCreateInfo qc = {.sType = VK_STRUCTURE_TYPE_QUERY_POOL_CREATE_INFO,
                               .queryType = VK_QUERY_TYPE_OCCLUSION,
                               .queryCount = NQ};
   CHECK(CreateQueryPool(dev,&qc,NULL,&qp));
   VkShaderModule vs = shader(CreateShaderModule, dev, "tile.vert.spv");
   if (!vs)
      return 4;
   VkPipelineLayout pl;
   VkPipelineLayoutCreateInfo pci = {.sType = VK_STRUCTURE_TYPE_PIPELINE_LAYOUT_CREATE_INFO};
   CHECK(CreatePipelineLayout(dev,&pci,NULL,&pl));
   const VkPipelineShaderStageCreateInfo stage = {
       .sType = VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO,
       .stage = VK_SHADER_STAGE_VERTEX_BIT,
       .module = vs,
       .pName = "main"};
   const VkPipelineRenderingCreateInfo pri = {
       .sType = VK_STRUCTURE_TYPE_PIPELINE_RENDERING_CREATE_INFO,
       .depthAttachmentFormat = VK_FORMAT_D32_SFLOAT};
   const VkPipelineVertexInputStateCreateInfo vi = {
       .sType = VK_STRUCTURE_TYPE_PIPELINE_VERTEX_INPUT_STATE_CREATE_INFO};
   const VkPipelineInputAssemblyStateCreateInfo ia = {
       .sType = VK_STRUCTURE_TYPE_PIPELINE_INPUT_ASSEMBLY_STATE_CREATE_INFO,
       .topology = VK_PRIMITIVE_TOPOLOGY_TRIANGLE_LIST};
   const VkViewport vp = {0, 0, W, H, 0, 1};
   const VkPipelineViewportStateCreateInfo vps = {
       .sType = VK_STRUCTURE_TYPE_PIPELINE_VIEWPORT_STATE_CREATE_INFO,
       .viewportCount = 1,
       .pViewports = &vp,
       .scissorCount = 1};
   const VkPipelineRasterizationStateCreateInfo rs = {
       .sType = VK_STRUCTURE_TYPE_PIPELINE_RASTERIZATION_STATE_CREATE_INFO,
       .lineWidth = 1,
       .cullMode = VK_CULL_MODE_NONE,
       .polygonMode = VK_POLYGON_MODE_FILL};
   const VkPipelineMultisampleStateCreateInfo ms = {
       .sType = VK_STRUCTURE_TYPE_PIPELINE_MULTISAMPLE_STATE_CREATE_INFO,
       .rasterizationSamples = VK_SAMPLE_COUNT_1_BIT};
   const VkPipelineDepthStencilStateCreateInfo ds = {
       .sType = VK_STRUCTURE_TYPE_PIPELINE_DEPTH_STENCIL_STATE_CREATE_INFO,
       .depthTestEnable = VK_TRUE,
       .depthWriteEnable = VK_TRUE,
       .depthCompareOp = VK_COMPARE_OP_LESS_OR_EQUAL};
   const VkPipelineColorBlendStateCreateInfo cb = {
       .sType = VK_STRUCTURE_TYPE_PIPELINE_COLOR_BLEND_STATE_CREATE_INFO};
   VkDynamicState dyn = VK_DYNAMIC_STATE_SCISSOR;
   const VkPipelineDynamicStateCreateInfo dy = {
       .sType = VK_STRUCTURE_TYPE_PIPELINE_DYNAMIC_STATE_CREATE_INFO,
       .dynamicStateCount = 1,
       .pDynamicStates = &dyn};
   const VkGraphicsPipelineCreateInfo gp = {
       .sType = VK_STRUCTURE_TYPE_GRAPHICS_PIPELINE_CREATE_INFO,
       .pNext = &pri,
       .stageCount = 1,
       .pStages = &stage,
       .pVertexInputState = &vi,
       .pInputAssemblyState = &ia,
       .pViewportState = &vps,
       .pRasterizationState = &rs,
       .pMultisampleState = &ms,
       .pDepthStencilState = &ds,
       .pColorBlendState = &cb,
       .pDynamicState = &dy,
       .layout = pl};
   VkPipeline pipe;
   CHECK(CreateGraphicsPipelines(dev,VK_NULL_HANDLE,1,&gp,NULL,&pipe));
   VkCommandPool cp;
   VkCommandPoolCreateInfo cpi = {.sType = VK_STRUCTURE_TYPE_COMMAND_POOL_CREATE_INFO,
                                  .queueFamilyIndex = 0,
                                  .flags = VK_COMMAND_POOL_CREATE_RESET_COMMAND_BUFFER_BIT};
   CHECK(CreateCommandPool(dev,&cpi,NULL,&cp));
   VkCommandBuffer cmd;
   VkCommandBufferAllocateInfo cai = {.sType = VK_STRUCTURE_TYPE_COMMAND_BUFFER_ALLOCATE_INFO,
                                      .commandPool = cp,
                                      .level = VK_COMMAND_BUFFER_LEVEL_PRIMARY,
                                      .commandBufferCount = 1};
   CHECK(AllocateCommandBuffers(dev,&cai,&cmd));
   VkFence fence;
   VkFenceCreateInfo fci = {.sType = VK_STRUCTURE_TYPE_FENCE_CREATE_INFO};
   CHECK(CreateFence(dev,&fci,NULL,&fence));
   uint64_t bad = 0, qb = 0, total = 0, draws = 0, worst = 0;
   VkImageLayout al = VK_IMAGE_LAYOUT_DEPTH_STENCIL_ATTACHMENT_OPTIMAL;
   const VkPipelineStageFlags zs =
       VK_PIPELINE_STAGE_EARLY_FRAGMENT_TESTS_BIT | VK_PIPELINE_STAGE_LATE_FRAGMENT_TESTS_BIT;
   const VkAccessFlags zw = VK_ACCESS_DEPTH_STENCIL_ATTACHMENT_WRITE_BIT;
   VkImageMemoryBarrier bar = {.sType = VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER,
                               .srcQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED,
                               .dstQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED,
                               .image = img,
                               .subresourceRange = range};
   for (int rep = 0; rep < loops; rep++) {
      for (unsigned j = 0; j < W * H; ++j)
         cpu[j] = 0x3f800000u;
      VkCommandBufferBeginInfo begin = {.sType = VK_STRUCTURE_TYPE_COMMAND_BUFFER_BEGIN_INFO,
                                        .flags = VK_COMMAND_BUFFER_USAGE_ONE_TIME_SUBMIT_BIT};
      CHECK(BeginCommandBuffer(cmd,&begin));
      CmdResetQueryPool(cmd, qp, 0, NQ);
      CmdBindPipeline(cmd, VK_PIPELINE_BIND_POINT_GRAPHICS, pipe);
      for (int pass = 0; pass < NQ; ++pass) {
         bar.srcAccessMask = pass ? zw : 0;
         bar.dstAccessMask = zw | VK_ACCESS_DEPTH_STENCIL_ATTACHMENT_READ_BIT;
         bar.oldLayout = pass ? al : VK_IMAGE_LAYOUT_UNDEFINED;
         bar.newLayout = al;
         CmdPipelineBarrier(cmd, pass ? zs : VK_PIPELINE_STAGE_TOP_OF_PIPE_BIT, zs, 0, 0,
                            NULL, 0, NULL, 1, &bar);
         VkRenderingAttachmentInfo za = {.sType = VK_STRUCTURE_TYPE_RENDERING_ATTACHMENT_INFO,
                                         .imageView = view,
                                         .imageLayout = al,
                                         .loadOp = pass ? VK_ATTACHMENT_LOAD_OP_LOAD
                                                        : VK_ATTACHMENT_LOAD_OP_CLEAR,
                                         .storeOp = VK_ATTACHMENT_STORE_OP_STORE,
                                         .clearValue = {.depthStencil = {1, 0}}};
         VkRenderingInfo ri = {.sType = VK_STRUCTURE_TYPE_RENDERING_INFO,
                               .renderArea = {{0, 0}, {W, H}},
                               .layerCount = 1,
                               .pDepthAttachment = &za};
         CmdBeginRendering(cmd, &ri);
         CmdBeginQuery(cmd, qp, pass, VK_QUERY_CONTROL_PRECISE_BIT);
         expected[pass] = 0;
         for (int j = 0; j < counts[pass]; ++j) {
            const int sz = (counts[pass] > 1 ? 222 : 8) + ((j * 11 + pass * 5) % 41);
            const int x = (37 * rep + 39 * j + 71 * pass) % (W - sz + 1);
            const int y = (19 * rep + 53 * j + 83 * pass) % (H - sz + 1);
            const VkRect2D rect = {{x, y}, {sz, sz}};
            CmdSetScissor(cmd, 0, 1, &rect);
            CmdDraw(cmd, 3, 1, 0, 0);
            expected[pass] += (uint64_t)(sz * sz);
            draws++;
            for (int t = y; t < y + sz; ++t)
               memset(cpu + t * W + x, 0, sz * sizeof(uint32_t));
         }
         CmdEndQuery(cmd, qp, pass);
         CmdEndRendering(cmd);
      }
      bar.srcAccessMask = zw;
      bar.dstAccessMask = VK_ACCESS_TRANSFER_READ_BIT;
      bar.oldLayout = al;
      bar.newLayout = VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL;
      CmdPipelineBarrier(cmd, zs, VK_PIPELINE_STAGE_TRANSFER_BIT, 0, 0, NULL, 0, NULL, 1,
                         &bar);
      const VkBufferImageCopy copy = {
          .imageSubresource = {VK_IMAGE_ASPECT_DEPTH_BIT, 0, 0, 1}, .imageExtent = {W, H, 1}};
      CmdCopyImageToBuffer(cmd, img, bar.newLayout, buf, 1, &copy);
      const VkMemoryBarrier end = {.sType = VK_STRUCTURE_TYPE_MEMORY_BARRIER,
                                   .srcAccessMask = VK_ACCESS_TRANSFER_WRITE_BIT,
                                   .dstAccessMask = VK_ACCESS_HOST_READ_BIT};
      CmdPipelineBarrier(cmd, VK_PIPELINE_STAGE_TRANSFER_BIT, VK_PIPELINE_STAGE_HOST_BIT, 0,
                         1, &end, 0, NULL, 0, NULL);
      CHECK(EndCommandBuffer(cmd));
      VkSubmitInfo si = {.sType = VK_STRUCTURE_TYPE_SUBMIT_INFO,
                         .commandBufferCount = 1,
                         .pCommandBuffers = &cmd};
      uint64_t start = now_ns();
      CHECK(QueueSubmit(q,1,&si,fence));
      CHECK(WaitForFences(dev,1,&fence,VK_TRUE,6000000000ULL));
      uint64_t dur = now_ns() - start;
      total += dur;
      if (dur > worst)
         worst = dur;
      uint64_t got[NQ];
      CHECK(GetQueryPoolResults(dev,qp,0,NQ,sizeof(got),got,sizeof(uint64_t),VK_QUERY_RESULT_64_BIT|VK_QUERY_RESULT_WAIT_BIT));
      for (int k = 0; k < NQ; ++k)
         if (got[k] != expected[k]) {
            if (qb < 4)
               fprintf(stderr, "query %d/%d got=%" PRIu64 " exp=%" PRIu64 "\n", rep, k,
                       got[k], expected[k]);
            qb++;
         }
      for (unsigned j = 0; j < W * H; ++j)
         if (cpu[j] != gpu[j]) {
            if (bad < 4)
               fprintf(stderr, "pixel %d/%u got=%08x exp=%08x\n", rep, j, gpu[j], cpu[j]);
            bad++;
         }
      CHECK(ResetFences(dev,1,&fence));
      CHECK(ResetCommandBuffer(cmd,0));
   }
   CHECK(DeviceWaitIdle(dev));
   printf("render=%dx%d loops=%d passes=%d draws=%" PRIu64 " pixels=%" PRIu64 " bad=%" PRIu64
          " queries_bad=%" PRIu64 " gpu_and_wait_us_mean=%.1f max=%.1f\n",
          W, H, loops, loops * NQ, draws, (uint64_t)loops * W * H, bad, qb,
          total / 1000.0 / loops, worst / 1000.0);
   DestroyFence(dev, fence, NULL);
   DestroyCommandPool(dev, cp, NULL);
   DestroyQueryPool(dev, qp, NULL);
   DestroyPipeline(dev, pipe, NULL);
   DestroyPipelineLayout(dev, pl, NULL);
   DestroyShaderModule(dev, vs, NULL);
   DestroyImageView(dev, view, NULL);
   DestroyImage(dev, img, NULL);
   UnmapMemory(dev, mem[1]);
   DestroyBuffer(dev, buf, NULL);
   FreeMemory(dev, mem[0], NULL);
   FreeMemory(dev, mem[1], NULL);
   DestroyDevice(dev, NULL);
   DestroyInstance(instance, NULL);
   free(cpu);
   return (bad || qb) ? 6 : 0;
}
