/* SPDX-License-Identifier: MIT
 * Many small occlusion queries in each render pass, as a game does for its
 * visibility boxes: passes of a shaded opaque part followed by query boxes that
 * are partly hidden behind an occluder. Checks every sample count twice (host
 * read and vkCmdCopyQueryPoolResults in the same command buffer) and the final
 * depth image, and reports the GPU time between two timestamps.
 * usage: oqmany driver.so loops engine passes queries_per_pass shader_loops mode
 * mode: p primary, s secondary command buffers, r suspended and resumed passes,
 *       c clears of color and depth inside and right after every query,
 *       x passes suspended in one primary command buffer and resumed in the next
 * Mode x also changes the color and depth after the resume and checks both images.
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
enum { MAXP = 64, W = 1600, H = 900, BYTES = W * H * 4, MAXQ = 8192, BOXES = 2 };

static VkShaderModule shader(PFN_vkCreateShaderModule create, VkDevice dev, const char *path)
{
   FILE *f = fopen(path, "rb"); static uint32_t code[16384];
   if (!f) return VK_NULL_HANDLE;
   size_t n = fread(code, 1, sizeof(code), f); fclose(f);
   VkShaderModule m; VkShaderModuleCreateInfo i = {.sType = VK_STRUCTURE_TYPE_SHADER_MODULE_CREATE_INFO, .codeSize = n, .pCode = code};
   return n >= 20 && create(dev, &i, NULL, &m) == VK_SUCCESS ? m : VK_NULL_HANDLE;
}
static int cmpd(const void *a, const void *b) { double x = *(double *)a, y = *(double *)b; return (x > y) - (x < y); }

int main(int argc, char **argv)
{
   if (argc != 8) return 2;
   const int loops = atoi(argv[2]), NP = atoi(argv[4]), QP = atoi(argv[5]), SL = atoi(argv[6]);
   const char mode = argv[7][0];
   const int NQ = NP * QP;
   if (loops < 1 || NQ < 1 || NQ > MAXQ || (mode == 'x' && (NP > MAXP || SL))) return 2;
   const int split = mode == 'x', NC = split ? NP + 1 : 1;
   void *lib = dlopen(argv[1], RTLD_NOW | RTLD_LOCAL);
   if (!lib) { fprintf(stderr, "%s\n", dlerror()); return 1; }
   hwvulkan_module_t *module = dlsym(lib, HAL_MODULE_INFO_SYM_AS_STR);
   hw_device_t *hal = NULL;
   if (!module || module->common.methods->open(&module->common, HWVULKAN_DEVICE_0, &hal) || !hal) return 1;
   PFN_vkGetInstanceProcAddr get = ((hwvulkan_device_t *)hal)->GetInstanceProcAddr;
   LOAD(CreateInstance, get, VK_NULL_HANDLE);
   const VkApplicationInfo app = {.sType = VK_STRUCTURE_TYPE_APPLICATION_INFO, .pApplicationName = argv[3], .pEngineName = argv[3], .apiVersion = VK_API_VERSION_1_3};
   const VkInstanceCreateInfo ci = {.sType = VK_STRUCTURE_TYPE_INSTANCE_CREATE_INFO, .pApplicationInfo = &app};
   VkInstance instance; CHECK(CreateInstance(&ci, NULL, &instance));
   LOAD(EnumeratePhysicalDevices, get, instance); LOAD(GetPhysicalDeviceMemoryProperties, get, instance);
   LOAD(GetPhysicalDeviceProperties, get, instance); LOAD(CreateDevice, get, instance); LOAD(GetDeviceProcAddr, get, instance);
   uint32_t count = 1; VkPhysicalDevice phys; CHECK(EnumeratePhysicalDevices(instance, &count, &phys));
   VkPhysicalDeviceProperties props; GetPhysicalDeviceProperties(phys, &props);
   const float prio = 1; const VkDeviceQueueCreateInfo qi = {.sType = VK_STRUCTURE_TYPE_DEVICE_QUEUE_CREATE_INFO, .queueCount = 1, .pQueuePriorities = &prio};
   VkPhysicalDeviceVulkan13Features f13 = {.sType = VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_VULKAN_1_3_FEATURES, .dynamicRendering = VK_TRUE, .synchronization2 = VK_TRUE};
   VkPhysicalDeviceFeatures en = {.occlusionQueryPrecise = VK_TRUE};
   const VkDeviceCreateInfo di = {.sType = VK_STRUCTURE_TYPE_DEVICE_CREATE_INFO, .pNext = &f13, .pEnabledFeatures = &en, .queueCreateInfoCount = 1, .pQueueCreateInfos = &qi};
   VkDevice dev; CHECK(CreateDevice(phys, &di, NULL, &dev));
#define D(fn) LOAD(fn, GetDeviceProcAddr, dev)
   D(GetDeviceQueue); D(CreateBuffer); D(GetBufferMemoryRequirements); D(AllocateMemory); D(BindBufferMemory); D(MapMemory);
   D(CreateCommandPool); D(AllocateCommandBuffers); D(BeginCommandBuffer); D(EndCommandBuffer); D(CmdExecuteCommands);
   D(CreateImage); D(GetImageMemoryRequirements); D(BindImageMemory); D(CreateImageView); D(CreateShaderModule);
   D(CreatePipelineLayout); D(CreateGraphicsPipelines); D(CmdBeginRendering); D(CmdEndRendering); D(CmdDraw); D(CreateQueryPool);
   D(CmdResetQueryPool); D(CmdBeginQuery); D(CmdEndQuery); D(CmdWriteTimestamp); D(CmdCopyQueryPoolResults); D(GetQueryPoolResults);
   D(CreateFence); D(ResetFences); D(WaitForFences); D(QueueSubmit); D(CmdPipelineBarrier); D(CmdCopyImageToBuffer);
   D(CmdSetScissor); D(CmdSetViewport); D(CmdPushConstants); D(CmdBindPipeline); D(CmdClearAttachments); D(DeviceWaitIdle);
   VkQueue q; GetDeviceQueue(dev, 0, 0, &q);
   VkPhysicalDeviceMemoryProperties mp; GetPhysicalDeviceMemoryProperties(phys, &mp);
   VkImage img[2]; VkImageView view[2]; VkBuffer buf[2]; uint32_t *gpu = NULL; uint64_t *copied = NULL;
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
         VkBufferCreateInfo bi = {.sType = VK_STRUCTURE_TYPE_BUFFER_CREATE_INFO, .size = j == 2 ? 2 * BYTES : MAXQ * 16, .usage = VK_BUFFER_USAGE_TRANSFER_DST_BIT};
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
         CHECK(MapMemory(dev, mem, 0, VK_WHOLE_SIZE, 0, j == 2 ? (void **)&gpu : (void **)&copied));
      }
   }
   VkQueryPool qp, tp;
   VkQueryPoolCreateInfo qc = {.sType = VK_STRUCTURE_TYPE_QUERY_POOL_CREATE_INFO, .queryType = VK_QUERY_TYPE_OCCLUSION, .queryCount = NQ};
   CHECK(CreateQueryPool(dev, &qc, NULL, &qp)); qc.queryType = VK_QUERY_TYPE_TIMESTAMP; qc.queryCount = 2; CHECK(CreateQueryPool(dev, &qc, NULL, &tp));
   VkShaderModule vs = shader(CreateShaderModule, dev, "tile.vert.spv"), fs = shader(CreateShaderModule, dev, "heavy.frag.spv");
   if (!vs || !fs) return 4;
   struct { float c[4]; int loops; } pc = {{.1f, .2f, .3f, .4f}, SL};
   if (split) { pc.c[0] = .2f; pc.c[2] = .4f; pc.c[3] = .6f; } /* exact in 8 bits */
   VkPushConstantRange pr = {VK_SHADER_STAGE_FRAGMENT_BIT, 0, sizeof(pc)};
   VkPipelineLayoutCreateInfo pli = {.sType = VK_STRUCTURE_TYPE_PIPELINE_LAYOUT_CREATE_INFO, .pushConstantRangeCount = 1, .pPushConstantRanges = &pr};
   VkPipelineLayout pl; CHECK(CreatePipelineLayout(dev, &pli, NULL, &pl));
   VkPipeline pipe[2];
   for (int j = 0; j < 2; j++) { /* 0: shaded and writes depth, 1: query box, tests depth only */
      const VkPipelineShaderStageCreateInfo st[2] = {
         {.sType = VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO, .stage = VK_SHADER_STAGE_VERTEX_BIT, .module = vs, .pName = "main"},
         {.sType = VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO, .stage = VK_SHADER_STAGE_FRAGMENT_BIT, .module = fs, .pName = "main"}};
      const VkPipelineRenderingCreateInfo ri = {.sType = VK_STRUCTURE_TYPE_PIPELINE_RENDERING_CREATE_INFO, .colorAttachmentCount = 1, .pColorAttachmentFormats = fmt, .depthAttachmentFormat = fmt[1]};
      const VkPipelineVertexInputStateCreateInfo vi = {.sType = VK_STRUCTURE_TYPE_PIPELINE_VERTEX_INPUT_STATE_CREATE_INFO};
      const VkPipelineInputAssemblyStateCreateInfo ia = {.sType = VK_STRUCTURE_TYPE_PIPELINE_INPUT_ASSEMBLY_STATE_CREATE_INFO, .topology = VK_PRIMITIVE_TOPOLOGY_TRIANGLE_LIST};
      const VkPipelineViewportStateCreateInfo vps = {.sType = VK_STRUCTURE_TYPE_PIPELINE_VIEWPORT_STATE_CREATE_INFO, .viewportCount = 1, .scissorCount = 1};
      const VkPipelineRasterizationStateCreateInfo rs = {.sType = VK_STRUCTURE_TYPE_PIPELINE_RASTERIZATION_STATE_CREATE_INFO, .lineWidth = 1};
      const VkPipelineMultisampleStateCreateInfo ms = {.sType = VK_STRUCTURE_TYPE_PIPELINE_MULTISAMPLE_STATE_CREATE_INFO, .rasterizationSamples = 1};
      const VkPipelineDepthStencilStateCreateInfo ds = {.sType = VK_STRUCTURE_TYPE_PIPELINE_DEPTH_STENCIL_STATE_CREATE_INFO, .depthTestEnable = VK_TRUE, .depthWriteEnable = j == 0, .depthCompareOp = VK_COMPARE_OP_LESS_OR_EQUAL};
      const VkPipelineColorBlendAttachmentState ba = {.colorWriteMask = j ? 0 : 15};
      const VkPipelineColorBlendStateCreateInfo cb = {.sType = VK_STRUCTURE_TYPE_PIPELINE_COLOR_BLEND_STATE_CREATE_INFO, .attachmentCount = 1, .pAttachments = &ba};
      const VkDynamicState dyn[2] = {VK_DYNAMIC_STATE_SCISSOR, VK_DYNAMIC_STATE_VIEWPORT};
      const VkPipelineDynamicStateCreateInfo dy = {.sType = VK_STRUCTURE_TYPE_PIPELINE_DYNAMIC_STATE_CREATE_INFO, .dynamicStateCount = 2, .pDynamicStates = dyn};
      const VkGraphicsPipelineCreateInfo gp = {.sType = VK_STRUCTURE_TYPE_GRAPHICS_PIPELINE_CREATE_INFO, .pNext = &ri, .stageCount = j ? 1 : 2, .pStages = st, .pVertexInputState = &vi, .pInputAssemblyState = &ia, .pViewportState = &vps,
         .pRasterizationState = &rs, .pMultisampleState = &ms, .pDepthStencilState = &ds, .pColorBlendState = &cb, .pDynamicState = &dy, .layout = pl};
      CHECK(CreateGraphicsPipelines(dev, VK_NULL_HANDLE, 1, &gp, NULL, &pipe[j]));
   }
   VkCommandPoolCreateInfo cpi = {.sType = VK_STRUCTURE_TYPE_COMMAND_POOL_CREATE_INFO, .flags = VK_COMMAND_POOL_CREATE_RESET_COMMAND_BUFFER_BIT};
   VkCommandPool cp; CHECK(CreateCommandPool(dev, &cpi, NULL, &cp));
   VkCommandBuffer prim[MAXP + 1], cmd, *sec = calloc(NP, sizeof(*sec));
   VkCommandBufferAllocateInfo cai = {.sType = VK_STRUCTURE_TYPE_COMMAND_BUFFER_ALLOCATE_INFO, .commandPool = cp, .commandBufferCount = NC};
   CHECK(AllocateCommandBuffers(dev, &cai, prim));
   cai.level = VK_COMMAND_BUFFER_LEVEL_SECONDARY; cai.commandBufferCount = NP; CHECK(AllocateCommandBuffers(dev, &cai, sec));
   VkFenceCreateInfo fi = {.sType = VK_STRUCTURE_TYPE_FENCE_CREATE_INFO}; VkFence fence; CHECK(CreateFence(dev, &fi, NULL, &fence));
   uint64_t *want = calloc(NQ, 8), *got = calloc(NQ, 16); double *ms = calloc(loops, sizeof(double));
   uint64_t qb = 0, cbad = 0, bad = 0, colbad = 0;
   uint8_t *over = malloc(W * H); /* which pixels were drawn after the last resume */
   const VkPipelineStageFlags zs = VK_PIPELINE_STAGE_EARLY_FRAGMENT_TESTS_BIT | VK_PIPELINE_STAGE_LATE_FRAGMENT_TESTS_BIT, all = zs | VK_PIPELINE_STAGE_COLOR_ATTACHMENT_OUTPUT_BIT;
   const VkAccessFlags aw = VK_ACCESS_DEPTH_STENCIL_ATTACHMENT_WRITE_BIT | VK_ACCESS_COLOR_ATTACHMENT_WRITE_BIT;
   const VkImageLayout GEN = VK_IMAGE_LAYOUT_GENERAL;
   for (int rep = 0; rep < loops; rep++) {
      VkCommandBufferBeginInfo bi = {.sType = VK_STRUCTURE_TYPE_COMMAND_BUFFER_BEGIN_INFO, .flags = VK_COMMAND_BUFFER_USAGE_ONE_TIME_SUBMIT_BIT};
      cmd = prim[0];
      CHECK(BeginCommandBuffer(cmd, &bi));
      CmdResetQueryPool(cmd, qp, 0, NQ); CmdResetQueryPool(cmd, tp, 0, 2);
      VkImageMemoryBarrier ib[2];
      for (int j = 0; j < 2; j++) ib[j] = (VkImageMemoryBarrier){.sType = VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER, .dstAccessMask = aw, .newLayout = GEN, .image = img[j], .subresourceRange = {asp[j], 0, 1, 0, 1}};
      CmdPipelineBarrier(cmd, VK_PIPELINE_STAGE_TOP_OF_PIPE_BIT, all, 0, 0, NULL, 0, NULL, 2, ib);
      CmdWriteTimestamp(cmd, VK_PIPELINE_STAGE_BOTTOM_OF_PIPE_BIT, tp, 0);
      int k = 0;
      for (int pass = 0; pass < NP; pass++) {
         VkRenderingAttachmentInfo a[2];
         for (int j = 0; j < 2; j++) a[j] = (VkRenderingAttachmentInfo){.sType = VK_STRUCTURE_TYPE_RENDERING_ATTACHMENT_INFO, .imageView = view[j], .imageLayout = GEN, .loadOp = VK_ATTACHMENT_LOAD_OP_CLEAR, .storeOp = VK_ATTACHMENT_STORE_OP_STORE};
         a[1].clearValue.depthStencil.depth = 1;
         const VkRect2D full = {{0, 0}, {W, H}};
         const int parts = mode == 'r' || split ? 2 : 1;
         memset(over, 0, W * H);
         const int ox = 200 + (37 * rep + 71 * pass) % 900; /* the occluder covers x < ox at depth .25 */
         for (int part = 0; part < parts; part++) {
            VkRenderingInfo ri = {.sType = VK_STRUCTURE_TYPE_RENDERING_INFO, .renderArea = full, .layerCount = 1, .colorAttachmentCount = 1, .pColorAttachments = &a[0], .pDepthAttachment = &a[1],
               .flags = mode == 's' ? VK_RENDERING_CONTENTS_SECONDARY_COMMAND_BUFFERS_BIT : parts == 2 ? (part ? VK_RENDERING_RESUMING_BIT : VK_RENDERING_SUSPENDING_BIT) : 0};
            if (split && part) { cmd = prim[pass + 1]; CHECK(BeginCommandBuffer(cmd, &bi)); }
            CmdBeginRendering(cmd, &ri);
            VkCommandBuffer c = cmd;
            if (mode == 's') {
               c = sec[pass];
               const VkCommandBufferInheritanceRenderingInfo ir = {.sType = VK_STRUCTURE_TYPE_COMMAND_BUFFER_INHERITANCE_RENDERING_INFO, .colorAttachmentCount = 1, .pColorAttachmentFormats = fmt, .depthAttachmentFormat = fmt[1], .rasterizationSamples = 1};
               const VkCommandBufferInheritanceInfo ii = {.sType = VK_STRUCTURE_TYPE_COMMAND_BUFFER_INHERITANCE_INFO, .pNext = &ir};
               const VkCommandBufferBeginInfo sb = {.sType = VK_STRUCTURE_TYPE_COMMAND_BUFFER_BEGIN_INFO, .flags = bi.flags | VK_COMMAND_BUFFER_USAGE_RENDER_PASS_CONTINUE_BIT, .pInheritanceInfo = &ii};
               CHECK(BeginCommandBuffer(c, &sb));
            }
            pc.c[1] = split && part ? .8f : .2f;
            CmdPushConstants(c, pl, VK_SHADER_STAGE_FRAGMENT_BIT, 0, sizeof(pc), &pc);
            if (part == 0) {
               VkViewport vp = {0, 0, W, H, .25f, .25f}; VkRect2D sc = {{0, 0}, {ox, H}};
               CmdBindPipeline(c, VK_PIPELINE_BIND_POINT_GRAPHICS, pipe[0]);
               CmdSetViewport(c, 0, 1, &vp); CmdSetScissor(c, 0, 1, &sc); CmdDraw(c, 3, 1, 0, 0);
            }
            const int first = QP * part / parts, last = QP * (part + 1) / parts;
            for (int n = first; n < last; n++, k++) {
               VkViewport vp = {0, 0, W, H, .5f, .5f};
               CmdBindPipeline(c, VK_PIPELINE_BIND_POINT_GRAPHICS, pipe[1]); CmdSetViewport(c, 0, 1, &vp);
               CmdBeginQuery(c, qp, k, VK_QUERY_CONTROL_PRECISE_BIT);
               want[k] = 0;
               for (int b = 0; b < BOXES; b++) {
                  const int w = 8 + (n * 11 + pass * 5 + b * 3) % 90, h = 8 + (n * 7 + rep) % 60;
                  const int x = (37 * rep + 39 * n + 71 * pass + 400 * b) % (W - w + 1), y = (19 * rep + 53 * n + 83 * pass) % (H - h + 1);
                  const VkRect2D sc = {{x, y}, {w, h}};
                  CmdSetScissor(c, 0, 1, &sc); CmdDraw(c, 3, 1, 0, 0);
                  const int hidden = ox <= x ? 0 : ox >= x + w ? w : ox - x;
                  want[k] += (uint64_t)(w - hidden) * h;
               }
               /* Clears are not counted. They write the depth of the occluder, inside it. */
               const VkClearAttachment ca[2] = {{.aspectMask = asp[0]}, {.aspectMask = asp[1], .clearValue.depthStencil.depth = .25f}};
               const VkClearRect cr = {{{(n * 31) % (ox - 100), (n * 61) % (H - 50)}, {100, 50}}, 0, 1};
               if (mode == 'c') CmdClearAttachments(c, 2, ca, 1, &cr);
               CmdEndQuery(c, qp, k);
               if (mode == 'c') CmdClearAttachments(c, 2, ca, 1, &cr);
               /* A shaded draw between the queries, in front of the boxes, so it changes no later count. */
               const VkRect2D sc = {{ox - 180, (n * 97) % (H - 160)}, {180, 160}};
               vp.minDepth = vp.maxDepth = split && part ? .125f : .25f;
               if (split && part) for (int y = 0; y < 160; y++) memset(over + (sc.offset.y + y) * W + sc.offset.x, 1, 180);
               CmdBindPipeline(c, VK_PIPELINE_BIND_POINT_GRAPHICS, pipe[0]); CmdSetViewport(c, 0, 1, &vp); CmdSetScissor(c, 0, 1, &sc); CmdDraw(c, 3, 1, 0, 0);
            }
            if (mode == 's') { CHECK(EndCommandBuffer(c)); CmdExecuteCommands(cmd, 1, &c); }
            CmdEndRendering(cmd);
            if (split && !part) CHECK(EndCommandBuffer(cmd));
         }
         VkMemoryBarrier mb = {.sType = VK_STRUCTURE_TYPE_MEMORY_BARRIER, .srcAccessMask = aw, .dstAccessMask = aw | VK_ACCESS_DEPTH_STENCIL_ATTACHMENT_READ_BIT};
         CmdPipelineBarrier(cmd, all, all, 0, 1, &mb, 0, NULL, 0, NULL);
      }
      CmdWriteTimestamp(cmd, VK_PIPELINE_STAGE_BOTTOM_OF_PIPE_BIT, tp, 1);
      CmdCopyQueryPoolResults(cmd, qp, 0, NQ, buf[1], 0, 8, VK_QUERY_RESULT_64_BIT | VK_QUERY_RESULT_WAIT_BIT);
      VkMemoryBarrier mb = {.sType = VK_STRUCTURE_TYPE_MEMORY_BARRIER, .srcAccessMask = aw, .dstAccessMask = VK_ACCESS_TRANSFER_READ_BIT};
      CmdPipelineBarrier(cmd, all, VK_PIPELINE_STAGE_TRANSFER_BIT, 0, 1, &mb, 0, NULL, 0, NULL);
      for (int j = 0; j < 2; j++) { /* depth, then color */
         const VkBufferImageCopy copy = {.bufferOffset = j * BYTES, .imageSubresource = {asp[1 - j], 0, 0, 1}, .imageExtent = {W, H, 1}};
         CmdCopyImageToBuffer(cmd, img[1 - j], GEN, buf[0], 1, &copy);
      }
      mb.srcAccessMask = VK_ACCESS_TRANSFER_WRITE_BIT; mb.dstAccessMask = VK_ACCESS_HOST_READ_BIT;
      CmdPipelineBarrier(cmd, VK_PIPELINE_STAGE_TRANSFER_BIT, VK_PIPELINE_STAGE_HOST_BIT, 0, 1, &mb, 0, NULL, 0, NULL);
      CHECK(EndCommandBuffer(cmd));
      VkSubmitInfo si = {.sType = VK_STRUCTURE_TYPE_SUBMIT_INFO, .commandBufferCount = NC, .pCommandBuffers = prim};
      memset(copied, 0xee, NQ * 8);
      CHECK(QueueSubmit(q, 1, &si, fence)); CHECK(WaitForFences(dev, 1, &fence, VK_TRUE, 6000000000ull)); CHECK(ResetFences(dev, 1, &fence));
      uint64_t ts[2];
      CHECK(GetQueryPoolResults(dev, tp, 0, 2, 16, ts, 8, VK_QUERY_RESULT_64_BIT | VK_QUERY_RESULT_WAIT_BIT));
      ms[rep] = (ts[1] - ts[0]) * (double)props.limits.timestampPeriod / 1e6;
      CHECK(GetQueryPoolResults(dev, qp, 0, NQ, NQ * 16, got, 16, VK_QUERY_RESULT_64_BIT | VK_QUERY_RESULT_WITH_AVAILABILITY_BIT));
      for (int j = 0; j < NQ; j++) {
         if (got[2 * j] != want[j] || !got[2 * j + 1]) { if (qb++ < 4) fprintf(stderr, "query rep %d no %d got %" PRIu64 " want %" PRIu64 " available %" PRIu64 "\n", rep, j, got[2 * j], want[j], got[2 * j + 1]); }
         if (copied[j] != want[j]) { if (cbad++ < 4) fprintf(stderr, "copied rep %d no %d got %" PRIu64 " want %" PRIu64 "\n", rep, j, copied[j], want[j]); }
      }
      if (rep % 8 == 0 || rep == loops - 1) {
         const int ox = 200 + (37 * rep + 71 * (NP - 1)) % 900;
         for (int y = 0; y < H; y++) for (int x = 0; x < W; x++) { 
            const uint32_t w = over[y * W + x] ? 0x3e000000u : x < ox ? 0x3e800000u : 0x3f800000u;
            if (gpu[y * W + x] != w && bad++ < 4) fprintf(stderr, "depth %d %d,%d %08x\n", rep, x, y, gpu[y * W + x]);
            const uint32_t c = gpu[W * H + y * W + x], cw = over[y * W + x] ? 0x9966cc33u : x < ox ? 0x99663333u : 0;
            if (split && c != cw && colbad++ < 4) fprintf(stderr, "color %d %d,%d %08x want %08x\n", rep, x, y, c, cw);
         }
      }
   }
   CHECK(DeviceWaitIdle(dev));
   qsort(ms, loops, sizeof(double), cmpd);
   printf("mode=%c passes=%d queries=%d loops=%d queries_bad=%" PRIu64 " copied_bad=%" PRIu64 " depth_bad=%" PRIu64 " color_bad=%" PRIu64 " gpu_ms median=%.3f p10=%.3f p90=%.3f\n", mode, NP, NQ, loops, qb, cbad, bad, colbad, ms[loops / 2], ms[loops / 10], ms[loops * 9 / 10]);
   return qb || cbad || bad || colbad ? 5 : 0;
}
