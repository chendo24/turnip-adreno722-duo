/* SPDX-License-Identifier: MIT
 * Split, stored HDR and depth render passes, derived from oqmany.c.
 * No game assets, captures or game-specific driver identifiers.
 * Run from the directory with tile.vert.spv and color.frag.spv.
 * hdr_reload driver.so iterations engine width height hdr|rgba|d32|blend
 */
#define VK_NO_PROTOTYPES
#include <vulkan/vulkan.h>
#include <hardware/hwvulkan.h>
#include <dlfcn.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include <inttypes.h>
#define CHECK(call)                                                                                          \
   do {                                                                                                      \
      VkResult r_ = (call);                                                                                  \
      if (r_ != VK_SUCCESS) {                                                                                \
         fprintf(stderr, "%s returned %d\n", #call, (int)r_);                                                \
         return EXIT_FAILURE;                                                                                \
      }                                                                                                      \
   } while (0)
#define LOAD(fn, get, parent)                                                                                \
   PFN_vk##fn fn = (PFN_vk##fn)get(parent, "vk" #fn);                                                        \
   if (!fn) {                                                                                                \
      fprintf(stderr, "Missing vk%s\n", #fn);                                                                \
      return EXIT_FAILURE;                                                                                   \
   }

static VkShaderModule shader(PFN_vkCreateShaderModule create, VkDevice dev, const char *path) {
   FILE *f = fopen(path, "rb");
   static uint32_t code[16384];
   if (!f)
      return VK_NULL_HANDLE;
   size_t n = fread(code, 1, sizeof(code), f);
   fclose(f);
   VkShaderModule m;
   VkShaderModuleCreateInfo i = {
       .sType = VK_STRUCTURE_TYPE_SHADER_MODULE_CREATE_INFO, .codeSize = n, .pCode = code};
   return n >= 20 && create(dev, &i, NULL, &m) == VK_SUCCESS ? m : VK_NULL_HANDLE;
}
static int cmpd(const void *a, const void *b) {
   double x = *(double *)a, y = *(double *)b;
   return (x > y) - (x < y);
}

int main(int argc, char **argv) {

   if (argc != 7)
      return 2;
   const int loops = atoi(argv[2]);
   const uint32_t W = atoi(argv[4]), H = atoi(argv[5]);
   if (loops < 2 || loops > 1500 || W < 64 || H < 32 || W > 2048 || H > 2048)
      return 2;
   const int rgba = !strcmp(argv[6], "rgba");
   const int d32 = !strcmp(argv[6], "d32");
   const int blend = !strcmp(argv[6], "blend");
   if (!blend && !rgba && !d32 && strcmp(argv[6], "hdr"))
      return 2;
   const VkDeviceSize BYTES = (VkDeviceSize)W * H * 4;
   void *lib = dlopen(argv[1], RTLD_NOW | RTLD_LOCAL);
   if (!lib) {
      fprintf(stderr, "%s\n", dlerror());
      return 1;
   }
   hwvulkan_module_t *module = dlsym(lib, HAL_MODULE_INFO_SYM_AS_STR);
   hw_device_t *hal = NULL;
   if (!module || module->common.methods->open(&module->common, HWVULKAN_DEVICE_0, &hal) || !hal)
      return 1;
   PFN_vkGetInstanceProcAddr get = ((hwvulkan_device_t *)hal)->GetInstanceProcAddr;
   LOAD(CreateInstance, get, VK_NULL_HANDLE);
   const VkApplicationInfo app = {.sType = VK_STRUCTURE_TYPE_APPLICATION_INFO,
                                  .pApplicationName = argv[3],
                                  .pEngineName = argv[3],
                                  .apiVersion = VK_API_VERSION_1_3};
   const VkInstanceCreateInfo ci = {.sType = VK_STRUCTURE_TYPE_INSTANCE_CREATE_INFO,
                                    .pApplicationInfo = &app};
   VkInstance instance;
   CHECK(CreateInstance(&ci, NULL, &instance));
   LOAD(EnumeratePhysicalDevices, get, instance);
   LOAD(GetPhysicalDeviceMemoryProperties, get, instance);
   LOAD(GetPhysicalDeviceProperties, get, instance);
   LOAD(CreateDevice, get, instance);
   LOAD(GetDeviceProcAddr, get, instance);
   uint32_t count = 1;
   VkPhysicalDevice phys;
   CHECK(EnumeratePhysicalDevices(instance, &count, &phys));
   VkPhysicalDeviceProperties props;
   GetPhysicalDeviceProperties(phys, &props);
   const float prio = 1;
   const VkDeviceQueueCreateInfo qi = {
       .sType = VK_STRUCTURE_TYPE_DEVICE_QUEUE_CREATE_INFO, .queueCount = 1, .pQueuePriorities = &prio};
   VkPhysicalDeviceVulkan13Features f13 = {.sType = VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_VULKAN_1_3_FEATURES,
                                           .dynamicRendering = VK_TRUE,
                                           .synchronization2 = VK_TRUE};
   VkPhysicalDeviceFeatures en = {.robustBufferAccess = VK_TRUE};
   const VkDeviceCreateInfo di = {.sType = VK_STRUCTURE_TYPE_DEVICE_CREATE_INFO,
                                  .pNext = &f13,
                                  .pEnabledFeatures = &en,
                                  .queueCreateInfoCount = 1,
                                  .pQueueCreateInfos = &qi};
   VkDevice dev;
   CHECK(CreateDevice(phys, &di, NULL, &dev));
#define D(fn) LOAD(fn, GetDeviceProcAddr, dev)
   D(GetDeviceQueue);
   D(CreateBuffer);
   D(GetBufferMemoryRequirements);
   D(AllocateMemory);
   D(BindBufferMemory);
   D(MapMemory);
   D(CreateCommandPool);
   D(AllocateCommandBuffers);
   D(BeginCommandBuffer);
   D(EndCommandBuffer);
   D(CreateImage);
   D(GetImageMemoryRequirements);
   D(BindImageMemory);
   D(CreateImageView);
   D(CreateShaderModule);
   D(CreatePipelineLayout);
   D(CreateGraphicsPipelines);
   D(CmdBeginRendering);
   D(CmdEndRendering);
   D(CmdDraw);
   D(CreateQueryPool);
   D(CmdResetQueryPool);
   D(CmdWriteTimestamp);
   D(GetQueryPoolResults);
   D(CreateFence);
   D(ResetFences);
   D(WaitForFences);
   D(QueueSubmit);
   D(CmdPipelineBarrier);
   D(CmdCopyImageToBuffer);
   D(CmdSetScissor);
   D(CmdSetViewport);
   D(CmdPushConstants);
   D(CmdBindPipeline);
   D(DeviceWaitIdle);
   VkQueue q;
   GetDeviceQueue(dev, 0, 0, &q);
   VkPhysicalDeviceMemoryProperties mp;
   GetPhysicalDeviceMemoryProperties(phys, &mp);
   VkImage img[2];
   VkImageView view[2];
   VkBuffer buf[2];
   uint32_t *gpu = NULL;
   uint32_t *zdata = NULL;

   const VkFormat fmt[2] = {rgba ? VK_FORMAT_R8G8B8A8_UNORM : VK_FORMAT_B10G11R11_UFLOAT_PACK32,
                            d32 ? VK_FORMAT_D32_SFLOAT : VK_FORMAT_D24_UNORM_S8_UINT};
   const VkImageAspectFlags asp[2] = {VK_IMAGE_ASPECT_COLOR_BIT,
                                      VK_IMAGE_ASPECT_DEPTH_BIT | (d32 ? 0 : VK_IMAGE_ASPECT_STENCIL_BIT)};
   VkDeviceMemory memory[4];
   for (int j = 0; j < 4; j++) {
      VkMemoryRequirements req;
      if (j < 2) {
         VkImageCreateInfo ii = {.sType = VK_STRUCTURE_TYPE_IMAGE_CREATE_INFO,
                                 .imageType = VK_IMAGE_TYPE_2D,
                                 .format = fmt[j],
                                 .extent = {W, H, 1},
                                 .mipLevels = 1,
                                 .arrayLayers = 1,
                                 .samples = 1,
                                 .usage = VK_IMAGE_USAGE_TRANSFER_SRC_BIT | VK_IMAGE_USAGE_SAMPLED_BIT |
                                          (j ? VK_IMAGE_USAGE_DEPTH_STENCIL_ATTACHMENT_BIT
                                             : VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT)};
         CHECK(CreateImage(dev, &ii, NULL, &img[j]));
         GetImageMemoryRequirements(dev, img[j], &req);
      } else {
         VkBufferCreateInfo bi = {.sType = VK_STRUCTURE_TYPE_BUFFER_CREATE_INFO,
                                  .size = BYTES,
                                  .usage = VK_BUFFER_USAGE_TRANSFER_DST_BIT};
         CHECK(CreateBuffer(dev, &bi, NULL, &buf[j - 2]));
         GetBufferMemoryRequirements(dev, buf[j - 2], &req);
      }
      VkMemoryPropertyFlags fl =
          j < 2 ? VK_MEMORY_PROPERTY_DEVICE_LOCAL_BIT
                : VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT | VK_MEMORY_PROPERTY_HOST_COHERENT_BIT;
      uint32_t mt = 0;
      while (mt < mp.memoryTypeCount &&
             !((req.memoryTypeBits >> mt & 1) && (mp.memoryTypes[mt].propertyFlags & fl) == fl))
         mt++;
      if (mt == mp.memoryTypeCount)
         return 3;
      VkMemoryAllocateInfo ai = {
          .sType = VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_INFO, .allocationSize = req.size, .memoryTypeIndex = mt};
      VkDeviceMemory mem;
      CHECK(AllocateMemory(dev, &ai, NULL, &mem));
      memory[j] = mem;
      if (j < 2) {
         CHECK(BindImageMemory(dev, img[j], mem, 0));
         VkImageViewCreateInfo v = {.sType = VK_STRUCTURE_TYPE_IMAGE_VIEW_CREATE_INFO,
                                    .image = img[j],
                                    .viewType = VK_IMAGE_VIEW_TYPE_2D,
                                    .format = fmt[j],
                                    .subresourceRange = {asp[j], 0, 1, 0, 1}};
         CHECK(CreateImageView(dev, &v, NULL, &view[j]));
      } else {
         CHECK(BindBufferMemory(dev, buf[j - 2], mem, 0));
         CHECK(MapMemory(dev, mem, 0, VK_WHOLE_SIZE, 0, j == 2 ? (void **)&gpu : (void **)&zdata));
      }
   }
   VkShaderModule vs = shader(CreateShaderModule, dev, "tile.vert.spv"),
                  fs = shader(CreateShaderModule, dev, "color.frag.spv");
   if (!vs || !fs)
      return 4;
   uint32_t pc = 0;
   VkPushConstantRange pr = {VK_SHADER_STAGE_FRAGMENT_BIT, 0, sizeof(pc)};
   VkPipelineLayoutCreateInfo pli = {.sType = VK_STRUCTURE_TYPE_PIPELINE_LAYOUT_CREATE_INFO,
                                     .pushConstantRangeCount = 1,
                                     .pPushConstantRanges = &pr};
   VkPipelineLayout pl;
   CHECK(CreatePipelineLayout(dev, &pli, NULL, &pl));
   /* The optional blend workload reads the destination with opaque source alpha.
    * Loaded passes test depth and keep the original depth image unchanged. */
   VkPipeline pipeline[2];
   for (int idx = 0; idx <= blend; ++idx) {
      const VkPipelineShaderStageCreateInfo st[2] = {
          {.sType = VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO,
           .stage = VK_SHADER_STAGE_VERTEX_BIT,
           .module = vs,
           .pName = "main"},
          {.sType = VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO,
           .stage = VK_SHADER_STAGE_FRAGMENT_BIT,
           .module = fs,
           .pName = "main"}};
      const VkPipelineRenderingCreateInfo ri = {.sType = VK_STRUCTURE_TYPE_PIPELINE_RENDERING_CREATE_INFO,
                                                .colorAttachmentCount = 1,
                                                .pColorAttachmentFormats = fmt,
                                                .depthAttachmentFormat = fmt[1],
                                                .stencilAttachmentFormat =
                                                    d32 ? VK_FORMAT_UNDEFINED : fmt[1]};
      const VkPipelineVertexInputStateCreateInfo vi = {
          .sType = VK_STRUCTURE_TYPE_PIPELINE_VERTEX_INPUT_STATE_CREATE_INFO};
      const VkPipelineInputAssemblyStateCreateInfo ia = {
          .sType = VK_STRUCTURE_TYPE_PIPELINE_INPUT_ASSEMBLY_STATE_CREATE_INFO,
          .topology = VK_PRIMITIVE_TOPOLOGY_TRIANGLE_LIST};
      const VkPipelineViewportStateCreateInfo vps = {
          .sType = VK_STRUCTURE_TYPE_PIPELINE_VIEWPORT_STATE_CREATE_INFO,
          .viewportCount = 1,
          .scissorCount = 1};
      const VkPipelineRasterizationStateCreateInfo rs = {
          .sType = VK_STRUCTURE_TYPE_PIPELINE_RASTERIZATION_STATE_CREATE_INFO, .lineWidth = 1};
      const VkPipelineMultisampleStateCreateInfo ms = {
          .sType = VK_STRUCTURE_TYPE_PIPELINE_MULTISAMPLE_STATE_CREATE_INFO, .rasterizationSamples = 1};
      const VkPipelineDepthStencilStateCreateInfo ds = {
          .sType = VK_STRUCTURE_TYPE_PIPELINE_DEPTH_STENCIL_STATE_CREATE_INFO,
          .depthTestEnable = VK_TRUE,
          .depthWriteEnable = idx == 0,
          .depthCompareOp = VK_COMPARE_OP_LESS_OR_EQUAL};
      const VkPipelineColorBlendAttachmentState ba = {.blendEnable = idx != 0,
                                                      .srcColorBlendFactor = VK_BLEND_FACTOR_ONE,
                                                      .dstColorBlendFactor =
                                                          VK_BLEND_FACTOR_ONE_MINUS_SRC_ALPHA,
                                                      .colorBlendOp = VK_BLEND_OP_ADD,
                                                      .colorWriteMask = 15};
      const VkPipelineColorBlendStateCreateInfo cb = {
          .sType = VK_STRUCTURE_TYPE_PIPELINE_COLOR_BLEND_STATE_CREATE_INFO,
          .attachmentCount = 1,
          .pAttachments = &ba};
      const VkDynamicState dyn[2] = {VK_DYNAMIC_STATE_SCISSOR, VK_DYNAMIC_STATE_VIEWPORT};
      const VkPipelineDynamicStateCreateInfo dy = {.sType =
                                                       VK_STRUCTURE_TYPE_PIPELINE_DYNAMIC_STATE_CREATE_INFO,
                                                   .dynamicStateCount = 2,
                                                   .pDynamicStates = dyn};
      const VkGraphicsPipelineCreateInfo gp = {.sType = VK_STRUCTURE_TYPE_GRAPHICS_PIPELINE_CREATE_INFO,
                                               .pNext = &ri,
                                               .stageCount = 2,
                                               .pStages = st,
                                               .pVertexInputState = &vi,
                                               .pInputAssemblyState = &ia,
                                               .pViewportState = &vps,
                                               .pRasterizationState = &rs,
                                               .pMultisampleState = &ms,
                                               .pDepthStencilState = &ds,
                                               .pColorBlendState = &cb,
                                               .pDynamicState = &dy,
                                               .layout = pl};
      CHECK(CreateGraphicsPipelines(dev, VK_NULL_HANDLE, 1, &gp, NULL, &pipeline[idx]));
   }
   VkCommandPoolCreateInfo cpi = {.sType = VK_STRUCTURE_TYPE_COMMAND_POOL_CREATE_INFO,
                                  .flags = VK_COMMAND_POOL_CREATE_RESET_COMMAND_BUFFER_BIT};
   VkCommandPool cp;
   CHECK(CreateCommandPool(dev, &cpi, NULL, &cp));
   VkCommandBuffer cmd;
   VkCommandBufferAllocateInfo cai = {
       .sType = VK_STRUCTURE_TYPE_COMMAND_BUFFER_ALLOCATE_INFO, .commandPool = cp, .commandBufferCount = 1};
   CHECK(AllocateCommandBuffers(dev, &cai, &cmd));
   VkFenceCreateInfo fi = {.sType = VK_STRUCTURE_TYPE_FENCE_CREATE_INFO};
   VkFence fence;
   CHECK(CreateFence(dev, &fi, NULL, &fence));
   D(ResetCommandBuffer);
   D(DestroyShaderModule);
   D(DestroyPipeline);
   D(DestroyPipelineLayout);
   D(DestroyCommandPool);
   D(UnmapMemory);
   D(DestroyBuffer);
   D(DestroyImageView);
   D(DestroyImage);
   D(FreeMemory);
   D(DestroyFence);
   D(DestroyQueryPool);
   D(DestroyDevice);
   LOAD(DestroyInstance, get, instance);
   VkQueryPool tp;
   VkQueryPoolCreateInfo qc = {.sType = VK_STRUCTURE_TYPE_QUERY_POOL_CREATE_INFO,
                               .queryType = VK_QUERY_TYPE_TIMESTAMP,
                               .queryCount = 2};
   CHECK(CreateQueryPool(dev, &qc, NULL, &tp));
   const VkPipelineStageFlags stages = VK_PIPELINE_STAGE_COLOR_ATTACHMENT_OUTPUT_BIT |
                                       VK_PIPELINE_STAGE_EARLY_FRAGMENT_TESTS_BIT |
                                       VK_PIPELINE_STAGE_LATE_FRAGMENT_TESTS_BIT;
   const VkAccessFlags writes =
       VK_ACCESS_DEPTH_STENCIL_ATTACHMENT_WRITE_BIT | VK_ACCESS_COLOR_ATTACHMENT_WRITE_BIT;
   const VkAccessFlags rw =
       writes | VK_ACCESS_COLOR_ATTACHMENT_READ_BIT | VK_ACCESS_DEPTH_STENCIL_ATTACHMENT_READ_BIT;
   const VkImageLayout gen = VK_IMAGE_LAYOUT_GENERAL;
   uint64_t bad = 0, depth_bad = 0;
   double *times = calloc(loops, sizeof(*times));
   if (!times)
      return 2;
   for (int rep = 0; rep < loops; rep++) {
      CHECK(ResetCommandBuffer(cmd, 0));
      VkCommandBufferBeginInfo begin = {.sType = VK_STRUCTURE_TYPE_COMMAND_BUFFER_BEGIN_INFO,
                                        .flags = VK_COMMAND_BUFFER_USAGE_ONE_TIME_SUBMIT_BIT};
      CHECK(BeginCommandBuffer(cmd, &begin));
      CmdResetQueryPool(cmd, tp, 0, 2);
      VkImageMemoryBarrier barriers[2];
      for (int i = 0; i < 2; ++i)
         barriers[i] = (VkImageMemoryBarrier){.sType = VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER,
                                              .srcQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED,
                                              .dstQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED,
                                              .dstAccessMask = rw,
                                              .newLayout = gen,
                                              .image = img[i],
                                              .subresourceRange = {asp[i], 0, 1, 0, 1}};
      CmdPipelineBarrier(cmd, VK_PIPELINE_STAGE_TOP_OF_PIPE_BIT, stages, 0, 0, NULL, 0, NULL, 2, barriers);
      CmdWriteTimestamp(cmd, VK_PIPELINE_STAGE_TOP_OF_PIPE_BIT, tp, 0);
      VkRenderingAttachmentInfo color = {.sType = VK_STRUCTURE_TYPE_RENDERING_ATTACHMENT_INFO,
                                         .imageView = view[0],
                                         .imageLayout = gen,
                                         .loadOp = VK_ATTACHMENT_LOAD_OP_CLEAR,
                                         .storeOp = VK_ATTACHMENT_STORE_OP_STORE,
                                         .clearValue.color.float32 = {0.0f, 0.0f, 0.0f, 1.0f}};
      VkRenderingAttachmentInfo depth = color;
      depth.imageView = view[1];
      depth.clearValue.depthStencil = (VkClearDepthStencilValue){1.0f, 19};
      VkRenderingInfo rendering = {.sType = VK_STRUCTURE_TYPE_RENDERING_INFO,
                                   .renderArea = {{0, 0}, {W, H}},
                                   .layerCount = 1,
                                   .colorAttachmentCount = 1,
                                   .pColorAttachments = &color,
                                   .pDepthAttachment = &depth,
                                   .pStencilAttachment = d32 ? NULL : &depth};
      VkMemoryBarrier order = {
          .sType = VK_STRUCTURE_TYPE_MEMORY_BARRIER, .srcAccessMask = writes, .dstAccessMask = rw};
      const uint32_t ndraw[4] = {1, 39 + rep % 31, 1, 14};
      const uint32_t rgb[4] = {0xff0000ffu, 0xff00ff00u, 0xffff0000u, 0xffffffffu};
      VkViewport vp = {0.0f, 0.0f, (float)W, (float)H, 0.0f, 1.0f};
      for (uint32_t p = 0; p < 4; ++p) {
         if (p) {
            CmdPipelineBarrier(cmd, stages, stages, VK_DEPENDENCY_BY_REGION_BIT, 1, &order, 0, NULL, 0, NULL);
            color.loadOp = depth.loadOp = VK_ATTACHMENT_LOAD_OP_LOAD;
         }
         CmdBeginRendering(cmd, &rendering);
         CmdBindPipeline(cmd, VK_PIPELINE_BIND_POINT_GRAPHICS, pipeline[blend && p > 0]);
         CmdSetViewport(cmd, 0, 1, &vp);
         pc = rgb[p];
         CmdPushConstants(cmd, pl, VK_SHADER_STAGE_FRAGMENT_BIT, 0, 4, &pc);
         const VkRect2D rect = {{(int32_t)(p * W / 4), 0}, {(p + 1) * W / 4 - p * W / 4, H - 1}};
         CmdSetScissor(cmd, 0, 1, &rect);
         for (uint32_t j = 0; j < ndraw[p]; ++j)
            CmdDraw(cmd, 3, 1, 0, 0);
         CmdEndRendering(cmd);
      }
      CmdWriteTimestamp(cmd, VK_PIPELINE_STAGE_BOTTOM_OF_PIPE_BIT, tp, 1);
      order.dstAccessMask = VK_ACCESS_TRANSFER_READ_BIT;
      CmdPipelineBarrier(cmd, stages, VK_PIPELINE_STAGE_TRANSFER_BIT, 0, 1, &order, 0, NULL, 0, NULL);
      for (int i = 0; i < 2; ++i) {
         VkBufferImageCopy copy = {
             .imageSubresource = {i ? VK_IMAGE_ASPECT_DEPTH_BIT : VK_IMAGE_ASPECT_COLOR_BIT, 0, 0, 1},
             .imageExtent = {W, H, 1}};
         CmdCopyImageToBuffer(cmd, img[i], gen, buf[i], 1, &copy);
      }
      order.srcAccessMask = VK_ACCESS_TRANSFER_WRITE_BIT;
      order.dstAccessMask = VK_ACCESS_HOST_READ_BIT;
      CmdPipelineBarrier(cmd, VK_PIPELINE_STAGE_TRANSFER_BIT, VK_PIPELINE_STAGE_HOST_BIT, 0, 1, &order, 0,
                         NULL, 0, NULL);
      CHECK(EndCommandBuffer(cmd));
      VkSubmitInfo sub = {
          .sType = VK_STRUCTURE_TYPE_SUBMIT_INFO, .commandBufferCount = 1, .pCommandBuffers = &cmd};
      CHECK(ResetFences(dev, 1, &fence));
      CHECK(QueueSubmit(q, 1, &sub, fence));
      CHECK(WaitForFences(dev, 1, &fence, VK_TRUE, 4000000000ull));
      uint64_t stamps[2];
      CHECK(GetQueryPoolResults(dev, tp, 0, 2, sizeof(stamps), stamps, 8,
                                VK_QUERY_RESULT_64_BIT | VK_QUERY_RESULT_WAIT_BIT));
      times[rep] = (double)(stamps[1] - stamps[0]) * props.limits.timestampPeriod * 1e-6;
      const uint32_t packed[4] = {0x3c0u, 0x3c0u << 11, 0x1e0u << 22,
                                  0x3c0u | (0x3c0u << 11) | (0x1e0u << 22)};
      for (uint32_t y = 0; y < H; y++)
         for (uint32_t x = 0; x < W; x++) {
            unsigned i = y * W + x;
            unsigned band = (x >= W / 4) + (x >= 2 * W / 4) + (x >= 3 * W / 4);
            uint32_t want_color = y == H - 1 ? (rgba ? 0xff000000u : 0u) : (rgba ? rgb[band] : packed[band]);
            uint32_t want_z = (y == H - 1 || (blend && band)) ? (d32 ? 0x3f800000u : 0xffffffu) : 0;
            if (gpu[i] != want_color && ++bad <= 2)
               fprintf(stderr, "color mismatch %u,%u got %08x expected %08x\n", x, y, gpu[i], want_color);
            if ((zdata[i] & (d32 ? 0xffffffffu : 0xffffffu)) != want_z && ++depth_bad <= 2)
               fprintf(stderr, "depth mismatch %u,%u got %08x expected %08x\n", x, y, zdata[i], want_z);
         }
      if (bad || depth_bad)
         break;
   }
   qsort(times + 1, loops - 1, sizeof(double), cmpd);
   printf("hdr_reload engine=%s fmt=%s size=%ux%u iterations=%d color_bad=%" PRIu64 " depth_bad=%" PRIu64
          " gpu_p50_ms=%.4f gpu_p90_ms=%.4f\n",
          argv[3], argv[6], W, H, loops, bad, depth_bad, times[1 + (loops - 2) / 2],
          times[1 + (loops - 2) * 9 / 10]);
   free(times);
   CHECK(DeviceWaitIdle(dev));
   DestroyFence(dev, fence, NULL);
   DestroyCommandPool(dev, cp, NULL);
   DestroyQueryPool(dev, tp, NULL);
   for (int idx = 0; idx <= blend; idx++)
      DestroyPipeline(dev, pipeline[idx], NULL);
   DestroyPipelineLayout(dev, pl, NULL);
   DestroyShaderModule(dev, vs, NULL);
   DestroyShaderModule(dev, fs, NULL);
   for (int i = 0; i < 2; ++i) {
      UnmapMemory(dev, memory[i + 2]);
      DestroyBuffer(dev, buf[i], NULL);
      DestroyImageView(dev, view[i], NULL);
      DestroyImage(dev, img[i], NULL);
      FreeMemory(dev, memory[i + 2], NULL);
      FreeMemory(dev, memory[i], NULL);
   }
   DestroyDevice(dev, NULL);
   DestroyInstance(instance, NULL);
   return (bad || depth_bad) ? EXIT_FAILURE : EXIT_SUCCESS;
}
