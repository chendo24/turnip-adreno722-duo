/* SPDX-License-Identifier: MIT
 * Does a render pass survive the CP switching to a context of a higher priority
 * and back? The victim renders passes that clear, draw and clear parts of the
 * attachments again (vkCmdClearAttachments), and compares every frame with a
 * reference. The hog keeps submitting small jobs on a high-priority queue.
 * usage: preempt driver.so hog seconds
 *        preempt driver.so victim frames shader_loops reference_file (written if missing)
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
#define CHECK(call) do { VkResult r_ = (call); if (r_ != VK_SUCCESS) { \
   fprintf(stderr, "%s returned %d\n", #call, (int)r_); return EXIT_FAILURE; } } while (0)
#define LOAD(fn, get, parent) PFN_vk##fn fn = (PFN_vk##fn)get(parent, "vk" #fn); \
   if (!fn) { fprintf(stderr, "Missing vk%s\n", #fn); return EXIT_FAILURE; }
enum { W = 1600, H = 900, BYTES = W * H * 4, MAXQ = 8192, STEPS = 12 };

static VkShaderModule shader(PFN_vkCreateShaderModule create, VkDevice dev, const char *path)
{
   FILE *f = fopen(path, "rb"); static uint32_t code[16384];
   if (!f) return VK_NULL_HANDLE;
   size_t n = fread(code, 1, sizeof(code), f); fclose(f);
   VkShaderModule m; VkShaderModuleCreateInfo i = {.sType = VK_STRUCTURE_TYPE_SHADER_MODULE_CREATE_INFO, .codeSize = n, .pCode = code};
   return n >= 20 && create(dev, &i, NULL, &m) == VK_SUCCESS ? m : VK_NULL_HANDLE;
}
int main(int argc, char **argv)
{
   if (argc < 4) return 2;
   const int hog = !strcmp(argv[2], "hog"), loops = atoi(argv[3]), SL = hog ? 200 : atoi(argv[4]);
   void *lib = dlopen(argv[1], RTLD_NOW | RTLD_LOCAL);
   if (!lib) { fprintf(stderr, "%s\n", dlerror()); return 1; }
   hwvulkan_module_t *module = dlsym(lib, HAL_MODULE_INFO_SYM_AS_STR);
   hw_device_t *hal = NULL;
   if (!module || module->common.methods->open(&module->common, HWVULKAN_DEVICE_0, &hal) || !hal) return 1;
   PFN_vkGetInstanceProcAddr get = ((hwvulkan_device_t *)hal)->GetInstanceProcAddr;
   LOAD(CreateInstance, get, VK_NULL_HANDLE);
   const VkApplicationInfo app = {.sType = VK_STRUCTURE_TYPE_APPLICATION_INFO, .pApplicationName = "nxnative", .pEngineName = "nxnative", .apiVersion = VK_API_VERSION_1_3};
   const VkInstanceCreateInfo ci = {.sType = VK_STRUCTURE_TYPE_INSTANCE_CREATE_INFO, .pApplicationInfo = &app};
   VkInstance instance; CHECK(CreateInstance(&ci, NULL, &instance));
   LOAD(EnumeratePhysicalDevices, get, instance); LOAD(GetPhysicalDeviceMemoryProperties, get, instance);
   LOAD(CreateDevice, get, instance); LOAD(GetDeviceProcAddr, get, instance);
   uint32_t count = 1; VkPhysicalDevice phys; CHECK(EnumeratePhysicalDevices(instance, &count, &phys));
   const VkDeviceQueueGlobalPriorityCreateInfoKHR gpi = {.sType = VK_STRUCTURE_TYPE_DEVICE_QUEUE_GLOBAL_PRIORITY_CREATE_INFO_KHR,
      .globalPriority = hog ? VK_QUEUE_GLOBAL_PRIORITY_HIGH_KHR : VK_QUEUE_GLOBAL_PRIORITY_MEDIUM_KHR};
   const float prio = 1; const VkDeviceQueueCreateInfo qi = {.sType = VK_STRUCTURE_TYPE_DEVICE_QUEUE_CREATE_INFO, .pNext = &gpi, .queueCount = 1, .pQueuePriorities = &prio};
   VkPhysicalDeviceVulkan13Features f13 = {.sType = VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_VULKAN_1_3_FEATURES, .dynamicRendering = VK_TRUE, .synchronization2 = VK_TRUE};
   const char *ext[] = {"VK_KHR_global_priority"};
   const VkDeviceCreateInfo di = {.sType = VK_STRUCTURE_TYPE_DEVICE_CREATE_INFO, .pNext = &f13, .enabledExtensionCount = 1, .ppEnabledExtensionNames = ext, .queueCreateInfoCount = 1, .pQueueCreateInfos = &qi};
   VkDevice dev; CHECK(CreateDevice(phys, &di, NULL, &dev));
#define D(fn) LOAD(fn, GetDeviceProcAddr, dev)
   D(GetDeviceQueue); D(CreateBuffer); D(GetBufferMemoryRequirements); D(AllocateMemory); D(BindBufferMemory); D(MapMemory);
   D(CreateCommandPool); D(AllocateCommandBuffers); D(BeginCommandBuffer); D(EndCommandBuffer); D(CmdClearAttachments);
   D(CreateImage); D(GetImageMemoryRequirements); D(BindImageMemory); D(CreateImageView); D(CreateShaderModule);
   D(CreatePipelineLayout); D(CreateGraphicsPipelines); D(CmdBeginRendering); D(CmdEndRendering); D(CmdDraw);
   D(CreateFence); D(ResetFences); D(WaitForFences); D(QueueSubmit); D(CmdPipelineBarrier); D(CmdCopyImageToBuffer);
   D(CmdSetScissor); D(CmdSetViewport); D(CmdPushConstants); D(CmdBindPipeline); D(DeviceWaitIdle);
   VkQueue q; GetDeviceQueue(dev, 0, 0, &q);
   VkPhysicalDeviceMemoryProperties mp; GetPhysicalDeviceMemoryProperties(phys, &mp);
   VkImage img[2]; VkImageView view[2]; VkBuffer buf[2]; uint32_t *gpu[2] = {0};
   const VkFormat fmt[2] = {VK_FORMAT_R8G8B8A8_UNORM, VK_FORMAT_D32_SFLOAT};
   const VkImageAspectFlags asp[2] = {VK_IMAGE_ASPECT_COLOR_BIT, VK_IMAGE_ASPECT_DEPTH_BIT};
   for (int j = 0; j < 4; j++) {
      VkMemoryRequirements req;
      if (j < 2) {
         VkImageCreateInfo ii = {.sType = VK_STRUCTURE_TYPE_IMAGE_CREATE_INFO, .imageType = VK_IMAGE_TYPE_2D, .format = fmt[j], .extent = {W, H, 1},
            .mipLevels = 1, .arrayLayers = 1, .samples = 1, .usage = VK_IMAGE_USAGE_TRANSFER_SRC_BIT | VK_IMAGE_USAGE_SAMPLED_BIT |
            (j ? VK_IMAGE_USAGE_DEPTH_STENCIL_ATTACHMENT_BIT : VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT)};
         CHECK(CreateImage(dev, &ii, NULL, &img[j])); GetImageMemoryRequirements(dev, img[j], &req);
      } else {
         VkBufferCreateInfo bi = {.sType = VK_STRUCTURE_TYPE_BUFFER_CREATE_INFO, .size = BYTES, .usage = VK_BUFFER_USAGE_TRANSFER_DST_BIT};
         CHECK(CreateBuffer(dev, &bi, NULL, &buf[j - 2])); GetBufferMemoryRequirements(dev, buf[j - 2], &req);
      }
      VkMemoryPropertyFlags fl = j < 2 ? VK_MEMORY_PROPERTY_DEVICE_LOCAL_BIT : VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT | VK_MEMORY_PROPERTY_HOST_COHERENT_BIT;
      uint32_t mt = 0; while (mt < mp.memoryTypeCount && !((req.memoryTypeBits >> mt & 1) && (mp.memoryTypes[mt].propertyFlags & fl) == fl)) mt++;
      if (mt == mp.memoryTypeCount) return 3;
      VkMemoryAllocateInfo ai = {.sType = VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_INFO, .allocationSize = req.size, .memoryTypeIndex = mt};
      VkDeviceMemory mem; CHECK(AllocateMemory(dev, &ai, NULL, &mem));
      if (j < 2) {
         CHECK(BindImageMemory(dev, img[j], mem, 0));
         VkImageViewCreateInfo v = {.sType = VK_STRUCTURE_TYPE_IMAGE_VIEW_CREATE_INFO, .image = img[j], .viewType = VK_IMAGE_VIEW_TYPE_2D, .format = fmt[j], .subresourceRange = {asp[j], 0, 1, 0, 1}};
         CHECK(CreateImageView(dev, &v, NULL, &view[j]));
      } else {
         CHECK(BindBufferMemory(dev, buf[j - 2], mem, 0));
         CHECK(MapMemory(dev, mem, 0, VK_WHOLE_SIZE, 0, (void **)&gpu[j - 2]));
      }
   }
   VkShaderModule vs = shader(CreateShaderModule, dev, "tile.vert.spv"), fs = shader(CreateShaderModule, dev, "heavy.frag.spv");
   if (!vs || !fs) return 4;
   struct { float c[4]; int loops; } pc = {{.1f, .2f, .3f, .4f}, SL};
   VkPushConstantRange pr = {VK_SHADER_STAGE_FRAGMENT_BIT, 0, sizeof(pc)};
   VkPipelineLayoutCreateInfo pli = {.sType = VK_STRUCTURE_TYPE_PIPELINE_LAYOUT_CREATE_INFO, .pushConstantRangeCount = 1, .pPushConstantRanges = &pr};
   VkPipelineLayout pl; CHECK(CreatePipelineLayout(dev, &pli, NULL, &pl));
   VkPipeline pipe[2];
   for (int j = 0; j < 2; j++) { /* 0: shaded, writes depth, 1: the same and blends */
      const VkPipelineShaderStageCreateInfo st[2] = {
         {.sType = VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO, .stage = VK_SHADER_STAGE_VERTEX_BIT, .module = vs, .pName = "main"},
         {.sType = VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO, .stage = VK_SHADER_STAGE_FRAGMENT_BIT, .module = fs, .pName = "main"}};
      const VkPipelineRenderingCreateInfo ri = {.sType = VK_STRUCTURE_TYPE_PIPELINE_RENDERING_CREATE_INFO, .colorAttachmentCount = 1, .pColorAttachmentFormats = fmt, .depthAttachmentFormat = fmt[1]};
      const VkPipelineVertexInputStateCreateInfo vi = {.sType = VK_STRUCTURE_TYPE_PIPELINE_VERTEX_INPUT_STATE_CREATE_INFO};
      const VkPipelineInputAssemblyStateCreateInfo ia = {.sType = VK_STRUCTURE_TYPE_PIPELINE_INPUT_ASSEMBLY_STATE_CREATE_INFO, .topology = VK_PRIMITIVE_TOPOLOGY_TRIANGLE_LIST};
      const VkPipelineViewportStateCreateInfo vps = {.sType = VK_STRUCTURE_TYPE_PIPELINE_VIEWPORT_STATE_CREATE_INFO, .viewportCount = 1, .scissorCount = 1};
      const VkPipelineRasterizationStateCreateInfo rs = {.sType = VK_STRUCTURE_TYPE_PIPELINE_RASTERIZATION_STATE_CREATE_INFO, .lineWidth = 1};
      const VkPipelineMultisampleStateCreateInfo ms = {.sType = VK_STRUCTURE_TYPE_PIPELINE_MULTISAMPLE_STATE_CREATE_INFO, .rasterizationSamples = 1};
      const VkPipelineDepthStencilStateCreateInfo ds = {.sType = VK_STRUCTURE_TYPE_PIPELINE_DEPTH_STENCIL_STATE_CREATE_INFO, .depthTestEnable = VK_TRUE, .depthWriteEnable = VK_TRUE, .depthCompareOp = VK_COMPARE_OP_LESS_OR_EQUAL};
      const VkPipelineColorBlendAttachmentState ba = {.blendEnable = j, .srcColorBlendFactor = VK_BLEND_FACTOR_CONSTANT_ALPHA, .dstColorBlendFactor = VK_BLEND_FACTOR_ONE_MINUS_CONSTANT_ALPHA, .srcAlphaBlendFactor = VK_BLEND_FACTOR_ONE, .colorWriteMask = 15};
      const VkPipelineColorBlendStateCreateInfo cb = {.sType = VK_STRUCTURE_TYPE_PIPELINE_COLOR_BLEND_STATE_CREATE_INFO, .attachmentCount = 1, .pAttachments = &ba, .blendConstants = {.5f, .5f, .5f, .5f}};
      const VkDynamicState dyn[2] = {VK_DYNAMIC_STATE_SCISSOR, VK_DYNAMIC_STATE_VIEWPORT};
      const VkPipelineDynamicStateCreateInfo dy = {.sType = VK_STRUCTURE_TYPE_PIPELINE_DYNAMIC_STATE_CREATE_INFO, .dynamicStateCount = 2, .pDynamicStates = dyn};
      const VkGraphicsPipelineCreateInfo gp = {.sType = VK_STRUCTURE_TYPE_GRAPHICS_PIPELINE_CREATE_INFO, .pNext = &ri, .stageCount = 2, .pStages = st, .pVertexInputState = &vi, .pInputAssemblyState = &ia, .pViewportState = &vps,
         .pRasterizationState = &rs, .pMultisampleState = &ms, .pDepthStencilState = &ds, .pColorBlendState = &cb, .pDynamicState = &dy, .layout = pl};
      CHECK(CreateGraphicsPipelines(dev, VK_NULL_HANDLE, 1, &gp, NULL, &pipe[j]));
   }
   VkCommandPoolCreateInfo cpi = {.sType = VK_STRUCTURE_TYPE_COMMAND_POOL_CREATE_INFO, .flags = VK_COMMAND_POOL_CREATE_RESET_COMMAND_BUFFER_BIT};
   VkCommandPool cp; CHECK(CreateCommandPool(dev, &cpi, NULL, &cp));
   VkCommandBuffer cmd;
   VkCommandBufferAllocateInfo cai = {.sType = VK_STRUCTURE_TYPE_COMMAND_BUFFER_ALLOCATE_INFO, .commandPool = cp, .commandBufferCount = 1};
   CHECK(AllocateCommandBuffers(dev, &cai, &cmd));
   VkFenceCreateInfo fi = {.sType = VK_STRUCTURE_TYPE_FENCE_CREATE_INFO}; VkFence fence; CHECK(CreateFence(dev, &fi, NULL, &fence));
   const VkPipelineStageFlags zs = VK_PIPELINE_STAGE_EARLY_FRAGMENT_TESTS_BIT | VK_PIPELINE_STAGE_LATE_FRAGMENT_TESTS_BIT, all = zs | VK_PIPELINE_STAGE_COLOR_ATTACHMENT_OUTPUT_BIT;
   const VkAccessFlags aw = VK_ACCESS_DEPTH_STENCIL_ATTACHMENT_WRITE_BIT | VK_ACCESS_COLOR_ATTACHMENT_WRITE_BIT;
   const VkImageLayout GEN = VK_IMAGE_LAYOUT_GENERAL;
   uint32_t *ref = malloc(2 * BYTES); int have = 0;
   if (!hog) { FILE *f = fopen(argv[5], "rb"); if (f) { have = fread(ref, 1, 2 * BYTES, f) == 2 * BYTES; fclose(f); } }
   struct timespec t0, t1; clock_gettime(CLOCK_MONOTONIC, &t0);
   int badframes = 0, rep; double sec = 0; uint64_t badpix = 0;
   for (rep = 0; hog ? sec < loops : rep < loops; rep++) {
      VkCommandBufferBeginInfo bi = {.sType = VK_STRUCTURE_TYPE_COMMAND_BUFFER_BEGIN_INFO, .flags = VK_COMMAND_BUFFER_USAGE_ONE_TIME_SUBMIT_BIT};
      CHECK(BeginCommandBuffer(cmd, &bi));
      VkImageMemoryBarrier ib[2];
      for (int j = 0; j < 2; j++) ib[j] = (VkImageMemoryBarrier){.sType = VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER, .dstAccessMask = aw, .newLayout = GEN, .image = img[j], .subresourceRange = {asp[j], 0, 1, 0, 1}};
      CmdPipelineBarrier(cmd, VK_PIPELINE_STAGE_TOP_OF_PIPE_BIT, all, 0, 0, NULL, 0, NULL, 2, ib);
      VkRenderingAttachmentInfo a[2];
      for (int j = 0; j < 2; j++) a[j] = (VkRenderingAttachmentInfo){.sType = VK_STRUCTURE_TYPE_RENDERING_ATTACHMENT_INFO, .imageView = view[j], .imageLayout = GEN, .loadOp = VK_ATTACHMENT_LOAD_OP_CLEAR, .storeOp = VK_ATTACHMENT_STORE_OP_STORE};
      a[0].clearValue.color.float32[1] = 1; a[1].clearValue.depthStencil.depth = 1;
      const VkRect2D full = {{0, 0}, {hog ? 64 : W, hog ? 64 : H}};
      const VkRenderingInfo ri = {.sType = VK_STRUCTURE_TYPE_RENDERING_INFO, .renderArea = full, .layerCount = 1, .colorAttachmentCount = 1, .pColorAttachments = &a[0], .pDepthAttachment = &a[1]};
      CmdBeginRendering(cmd, &ri);
      CmdPushConstants(cmd, pl, VK_SHADER_STAGE_FRAGMENT_BIT, 0, sizeof(pc), &pc);
      for (int n = 0; n < (hog ? 1 : STEPS); n++) {
         const float d = .9f - .05f * n; const VkViewport vp = {0, 0, W, H, d, d};
         const VkRect2D sc = hog ? full : (VkRect2D){{(n * 67) % 300, (n * 41) % 200}, {W - 300, H - 200}};
         CmdBindPipeline(cmd, VK_PIPELINE_BIND_POINT_GRAPHICS, pipe[n & 1]);
         CmdSetViewport(cmd, 0, 1, &vp); CmdSetScissor(cmd, 0, 1, &sc); CmdDraw(cmd, 3, 1, 0, 0);
         if (hog) break;
         const VkClearAttachment ca[2] = {{.aspectMask = VK_IMAGE_ASPECT_COLOR_BIT, .clearValue.color.float32 = {n / 16.f, 1 - n / 16.f, .5f, 1}},
            {.aspectMask = VK_IMAGE_ASPECT_DEPTH_BIT, .clearValue.depthStencil.depth = 1}};
         const VkClearRect cr = {{{(n * 128) % (W - 640), (n * 64) % (H - 320)}, {640, 320}}, 0, 1};
         CmdClearAttachments(cmd, 2, ca, 1, &cr);
      }
      CmdEndRendering(cmd);
      if (!hog) {
         VkMemoryBarrier mb = {.sType = VK_STRUCTURE_TYPE_MEMORY_BARRIER, .srcAccessMask = aw, .dstAccessMask = VK_ACCESS_TRANSFER_READ_BIT};
         CmdPipelineBarrier(cmd, all, VK_PIPELINE_STAGE_TRANSFER_BIT, 0, 1, &mb, 0, NULL, 0, NULL);
         for (int j = 0; j < 2; j++) {
            const VkBufferImageCopy copy = {.imageSubresource = {asp[j], 0, 0, 1}, .imageExtent = {W, H, 1}};
            CmdCopyImageToBuffer(cmd, img[j], GEN, buf[j], 1, &copy);
         }
         mb.srcAccessMask = VK_ACCESS_TRANSFER_WRITE_BIT; mb.dstAccessMask = VK_ACCESS_HOST_READ_BIT;
         CmdPipelineBarrier(cmd, VK_PIPELINE_STAGE_TRANSFER_BIT, VK_PIPELINE_STAGE_HOST_BIT, 0, 1, &mb, 0, NULL, 0, NULL);
      }
      CHECK(EndCommandBuffer(cmd));
      VkSubmitInfo si = {.sType = VK_STRUCTURE_TYPE_SUBMIT_INFO, .commandBufferCount = 1, .pCommandBuffers = &cmd};
      CHECK(QueueSubmit(q, 1, &si, fence)); CHECK(WaitForFences(dev, 1, &fence, VK_TRUE, 6000000000ull)); CHECK(ResetFences(dev, 1, &fence));
      clock_gettime(CLOCK_MONOTONIC, &t1); sec = t1.tv_sec - t0.tv_sec + (t1.tv_nsec - t0.tv_nsec) / 1e9;
      if (hog) { const struct timespec w = {0, 1500000}; nanosleep(&w, NULL); continue; }
      if (!have) { memcpy(ref, gpu[0], BYTES); memcpy((char *)ref + BYTES, gpu[1], BYTES); have = 1; FILE *f = fopen(argv[5], "wb"); if (!f || fwrite(ref, 1, 2 * BYTES, f) != 2 * BYTES) return 6; fclose(f); }
      if (memcmp(ref, gpu[0], BYTES) || memcmp((char *)ref + BYTES, gpu[1], BYTES)) {
         uint64_t n = 0; for (int j = 0; j < 2; j++) for (int k = 0; k < W * H; k++) n += gpu[j][k] != ref[j * W * H + k];
         if (badframes++ < 3) fprintf(stderr, "frame %d: %" PRIu64 " wrong values\n", rep, n);
         badpix += n;
      }
   }
   CHECK(DeviceWaitIdle(dev));
   printf("%s: %d frames in %.1f s, %d wrong frames, %" PRIu64 " wrong values\n", argv[2], rep, sec, badframes, badpix);
   return badframes ? 5 : 0;
}
