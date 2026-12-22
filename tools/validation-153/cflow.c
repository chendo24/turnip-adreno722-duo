/* SPDX-License-Identifier: MIT
 * Uniform controlled loops and conditional assignments on Turnip / Adreno 722
 * (scalar predicates). Every case runs in the vertex, fragment and compute stage,
 * with the controls in a dynamic UBO and in push constants. The expected image
 * comes from a shader without uniforms, loops and branches that computes the
 * outcome of one set of control values (cflow_shaders.py).
 * usage: cflow driver.so [substring of the case name]
 */
#define VK_NO_PROTOTYPES
#include <vulkan/vulkan.h>
#include <hardware/hwvulkan.h>
#include <dlfcn.h>
#include <math.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define CHECK(call) do { VkResult r_ = (call); if (r_ != VK_SUCCESS) { \
   fprintf(stderr, "line %d: %s returned %d\n", __LINE__, #call, (int)r_); exit(1); } } while (0)
#define COUNT(a) (sizeof(a) / sizeof((a)[0]))

#define DEVICE_FUNCS(X) X(GetDeviceQueue) X(CreateBuffer) X(GetBufferMemoryRequirements) X(AllocateMemory) \
   X(BindBufferMemory) X(MapMemory) X(FlushMappedMemoryRanges) X(InvalidateMappedMemoryRanges) \
   X(CreateCommandPool) X(AllocateCommandBuffers) X(BeginCommandBuffer) X(EndCommandBuffer) \
   X(CreateImage) X(GetImageMemoryRequirements) X(BindImageMemory) X(CreateImageView) \
   X(CreateShaderModule) X(CreateDescriptorSetLayout) X(CreateDescriptorPool) \
   X(AllocateDescriptorSets) X(UpdateDescriptorSets) X(CreatePipelineLayout) X(CreateGraphicsPipelines) \
   X(CreateComputePipelines) X(CreateRenderPass) X(CreateFramebuffer) X(CreateFence) X(ResetFences) \
   X(WaitForFences) X(QueueSubmit) X(DeviceWaitIdle) X(CmdBeginRenderPass) X(CmdEndRenderPass) \
   X(CmdBindPipeline) X(CmdBindDescriptorSets) X(CmdPushConstants) X(CmdDraw) X(CmdDispatch) \
   X(CmdPipelineBarrier) X(CmdCopyImageToBuffer)
#define DECLARE(fn) static PFN_vk##fn fn;
DEVICE_FUNCS(DECLARE)

enum { DIM = 64, PIXELS = DIM * DIM, IMAGE_BYTES = PIXELS * 16, STRIDE = 256, VERTS = 16 * 16 * 6 };
#define TOLERANCE 2e-3f
#define CLEAR (-1.0f)
#define STAGES_ALL (VK_SHADER_STAGE_VERTEX_BIT | VK_SHADER_STAGE_FRAGMENT_BIT | VK_SHADER_STAGE_COMPUTE_BIT)

enum { S_VS, S_FS, S_CS, S_COUNT };
enum { SRC_UBO, SRC_PUSH, SRC_COUNT };
static const char *const stage_names[S_COUNT] = {"vs", "fs", "cs"};
static const char *const src_names[SRC_COUNT] = {"ubo", "push"};

/* the control block of the shaders */
typedef struct { float f[4]; int32_t i[4]; uint32_t u[4]; uint32_t b[4]; } Ctl;
typedef struct { const uint32_t *code; size_t size; } Spv;
/* one set of control values and the shaders that compute its outcome */
typedef struct { Ctl ctl; const char *text; int disc_x, disc_y; Spv ref[S_COUNT]; } Values;
typedef struct { const char *name; const Values *values; size_t count; Spv test[S_COUNT][SRC_COUNT]; } Case;
#define SPV(n) {n, sizeof(n)}
#define NOSPV {NULL, 0}
#include "cflow_gen.h"

static VkDevice dev;
static VkPhysicalDeviceMemoryProperties mp;
static VkQueue queue;

typedef struct { VkBuffer buf; VkDeviceMemory mem; void *map; } Buffer;

static Buffer ubo, back, storage;
static VkImage target;
static VkFramebuffer framebuffer;
static VkCommandBuffer cmd;
static VkFence fence;
static VkRenderPass render_pass;
static VkPipelineLayout layout;
static VkDescriptorSet set;

static uint32_t memory_type(uint32_t bits, VkMemoryPropertyFlags want, VkMemoryPropertyFlags prefer)
{
   for (int pass = 0; pass < 2; pass++) {
      const VkMemoryPropertyFlags f = pass ? want : want | prefer;
      for (uint32_t i = 0; i < mp.memoryTypeCount; i++)
         if ((bits >> i & 1) && (mp.memoryTypes[i].propertyFlags & f) == f) return i;
   }
   fprintf(stderr, "no memory type for 0x%x\n", bits); exit(1);
}

static Buffer make_buffer(VkDeviceSize size, VkBufferUsageFlags usage)
{
   Buffer b;
   const VkBufferCreateInfo bi = {.sType = VK_STRUCTURE_TYPE_BUFFER_CREATE_INFO, .size = size, .usage = usage};
   CHECK(CreateBuffer(dev, &bi, NULL, &b.buf));
   VkMemoryRequirements req; GetBufferMemoryRequirements(dev, b.buf, &req);
   const VkMemoryAllocateInfo ai = {.sType = VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_INFO, .allocationSize = req.size,
      .memoryTypeIndex = memory_type(req.memoryTypeBits, VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT, VK_MEMORY_PROPERTY_HOST_CACHED_BIT)};
   CHECK(AllocateMemory(dev, &ai, NULL, &b.mem));
   CHECK(BindBufferMemory(dev, b.buf, b.mem, 0));
   CHECK(MapMemory(dev, b.mem, 0, VK_WHOLE_SIZE, 0, &b.map));
   return b;
}

static void sync_mapped(const Buffer *b, int to_device)
{
   const VkMappedMemoryRange r = {.sType = VK_STRUCTURE_TYPE_MAPPED_MEMORY_RANGE, .memory = b->mem, .size = VK_WHOLE_SIZE};
   if (to_device) CHECK(FlushMappedMemoryRanges(dev, 1, &r));
   else CHECK(InvalidateMappedMemoryRanges(dev, 1, &r));
}

static void make_target(void)
{
   VkDeviceMemory mem;
   const VkImageCreateInfo ii = {.sType = VK_STRUCTURE_TYPE_IMAGE_CREATE_INFO, .imageType = VK_IMAGE_TYPE_2D,
      .format = VK_FORMAT_R32G32B32A32_SFLOAT, .extent = {DIM, DIM, 1}, .mipLevels = 1, .arrayLayers = 1,
      .samples = VK_SAMPLE_COUNT_1_BIT, .tiling = VK_IMAGE_TILING_OPTIMAL,
      .usage = VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT | VK_IMAGE_USAGE_TRANSFER_SRC_BIT};
   CHECK(CreateImage(dev, &ii, NULL, &target));
   VkMemoryRequirements req; GetImageMemoryRequirements(dev, target, &req);
   const VkMemoryAllocateInfo ai = {.sType = VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_INFO, .allocationSize = req.size,
      .memoryTypeIndex = memory_type(req.memoryTypeBits, 0, VK_MEMORY_PROPERTY_DEVICE_LOCAL_BIT)};
   CHECK(AllocateMemory(dev, &ai, NULL, &mem));
   CHECK(BindImageMemory(dev, target, mem, 0));
   VkImageView view;
   const VkImageViewCreateInfo vi = {.sType = VK_STRUCTURE_TYPE_IMAGE_VIEW_CREATE_INFO, .image = target,
      .viewType = VK_IMAGE_VIEW_TYPE_2D, .format = VK_FORMAT_R32G32B32A32_SFLOAT,
      .subresourceRange = {VK_IMAGE_ASPECT_COLOR_BIT, 0, 1, 0, 1}};
   CHECK(CreateImageView(dev, &vi, NULL, &view));
   const VkFramebufferCreateInfo fi = {.sType = VK_STRUCTURE_TYPE_FRAMEBUFFER_CREATE_INFO, .renderPass = render_pass,
      .attachmentCount = 1, .pAttachments = &view, .width = DIM, .height = DIM, .layers = 1};
   CHECK(CreateFramebuffer(dev, &fi, NULL, &framebuffer));
}

static VkShaderModule module_of(Spv s)
{
   VkShaderModule m;
   const VkShaderModuleCreateInfo i = {.sType = VK_STRUCTURE_TYPE_SHADER_MODULE_CREATE_INFO, .codeSize = s.size, .pCode = s.code};
   CHECK(CreateShaderModule(dev, &i, NULL, &m));
   return m;
}

/* code is the shader of the stage under test */
static VkPipeline make_pipeline(int stage, Spv code)
{
   VkPipeline p;
   if (stage == S_CS) {
      const VkComputePipelineCreateInfo ci = {.sType = VK_STRUCTURE_TYPE_COMPUTE_PIPELINE_CREATE_INFO,
         .stage = {.sType = VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO, .stage = VK_SHADER_STAGE_COMPUTE_BIT,
            .module = module_of(code), .pName = "main"}, .layout = layout};
      CHECK(CreateComputePipelines(dev, VK_NULL_HANDLE, 1, &ci, NULL, &p));
      return p;
   }
   const Spv vs = stage == S_VS ? code : spv_coords_vs, fs = stage == S_FS ? code : spv_pass_fs;
   const VkPipelineShaderStageCreateInfo st[2] = {
      {.sType = VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO, .stage = VK_SHADER_STAGE_VERTEX_BIT, .module = module_of(vs), .pName = "main"},
      {.sType = VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO, .stage = VK_SHADER_STAGE_FRAGMENT_BIT, .module = module_of(fs), .pName = "main"}};
   const VkPipelineVertexInputStateCreateInfo vi = {.sType = VK_STRUCTURE_TYPE_PIPELINE_VERTEX_INPUT_STATE_CREATE_INFO};
   const VkPipelineInputAssemblyStateCreateInfo ia = {.sType = VK_STRUCTURE_TYPE_PIPELINE_INPUT_ASSEMBLY_STATE_CREATE_INFO, .topology = VK_PRIMITIVE_TOPOLOGY_TRIANGLE_LIST};
   const VkViewport vp = {0, 0, DIM, DIM, 0, 1};
   const VkRect2D sc = {{0, 0}, {DIM, DIM}};
   const VkPipelineViewportStateCreateInfo vps = {.sType = VK_STRUCTURE_TYPE_PIPELINE_VIEWPORT_STATE_CREATE_INFO, .viewportCount = 1, .pViewports = &vp, .scissorCount = 1, .pScissors = &sc};
   const VkPipelineRasterizationStateCreateInfo rs = {.sType = VK_STRUCTURE_TYPE_PIPELINE_RASTERIZATION_STATE_CREATE_INFO, .lineWidth = 1};
   const VkPipelineMultisampleStateCreateInfo ms = {.sType = VK_STRUCTURE_TYPE_PIPELINE_MULTISAMPLE_STATE_CREATE_INFO, .rasterizationSamples = VK_SAMPLE_COUNT_1_BIT};
   const VkPipelineColorBlendAttachmentState ba = {.colorWriteMask = 15};
   const VkPipelineColorBlendStateCreateInfo cb = {.sType = VK_STRUCTURE_TYPE_PIPELINE_COLOR_BLEND_STATE_CREATE_INFO, .attachmentCount = 1, .pAttachments = &ba};
   const VkGraphicsPipelineCreateInfo gp = {.sType = VK_STRUCTURE_TYPE_GRAPHICS_PIPELINE_CREATE_INFO, .stageCount = 2, .pStages = st,
      .pVertexInputState = &vi, .pInputAssemblyState = &ia, .pViewportState = &vps, .pRasterizationState = &rs,
      .pMultisampleState = &ms, .pColorBlendState = &cb, .layout = layout, .renderPass = render_pass};
   CHECK(CreateGraphicsPipelines(dev, VK_NULL_HANDLE, 1, &gp, NULL, &p));
   return p;
}

/* draws or dispatches once and returns the result, 64x64 vec4 */
static const float *run(int stage, VkPipeline p, const Ctl *ctl, uint32_t offset)
{
   const VkPipelineBindPoint point = stage == S_CS ? VK_PIPELINE_BIND_POINT_COMPUTE : VK_PIPELINE_BIND_POINT_GRAPHICS;
   if (stage == S_CS) {
      for (int i = 0; i < PIXELS * 4; i++) ((float *)storage.map)[i] = CLEAR;
      sync_mapped(&storage, 1);
   }
   const VkCommandBufferBeginInfo bi = {.sType = VK_STRUCTURE_TYPE_COMMAND_BUFFER_BEGIN_INFO, .flags = VK_COMMAND_BUFFER_USAGE_ONE_TIME_SUBMIT_BIT};
   CHECK(BeginCommandBuffer(cmd, &bi));
   CmdBindPipeline(cmd, point, p);
   CmdBindDescriptorSets(cmd, point, layout, 0, 1, &set, 1, &offset);
   CmdPushConstants(cmd, layout, STAGES_ALL, 0, sizeof(Ctl), ctl);
   VkMemoryBarrier mb = {.sType = VK_STRUCTURE_TYPE_MEMORY_BARRIER, .dstAccessMask = VK_ACCESS_HOST_READ_BIT};
   if (stage == S_CS) {
      CmdDispatch(cmd, DIM / 8, DIM / 8, 1);
      mb.srcAccessMask = VK_ACCESS_SHADER_WRITE_BIT;
      CmdPipelineBarrier(cmd, VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT, VK_PIPELINE_STAGE_HOST_BIT, 0, 1, &mb, 0, NULL, 0, NULL);
   } else {
      const VkClearValue clear = {.color = {.float32 = {CLEAR, CLEAR, CLEAR, CLEAR}}};
      const VkRenderPassBeginInfo rb = {.sType = VK_STRUCTURE_TYPE_RENDER_PASS_BEGIN_INFO, .renderPass = render_pass,
         .framebuffer = framebuffer, .renderArea = {{0, 0}, {DIM, DIM}}, .clearValueCount = 1, .pClearValues = &clear};
      CmdBeginRenderPass(cmd, &rb, VK_SUBPASS_CONTENTS_INLINE);
      CmdDraw(cmd, VERTS, 1, 0, 0);
      CmdEndRenderPass(cmd);
      const VkBufferImageCopy copy = {.imageSubresource = {VK_IMAGE_ASPECT_COLOR_BIT, 0, 0, 1}, .imageExtent = {DIM, DIM, 1}};
      CmdCopyImageToBuffer(cmd, target, VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL, back.buf, 1, &copy);
      mb.srcAccessMask = VK_ACCESS_TRANSFER_WRITE_BIT;
      CmdPipelineBarrier(cmd, VK_PIPELINE_STAGE_TRANSFER_BIT, VK_PIPELINE_STAGE_HOST_BIT, 0, 1, &mb, 0, NULL, 0, NULL);
   }
   CHECK(EndCommandBuffer(cmd));
   const VkSubmitInfo si = {.sType = VK_STRUCTURE_TYPE_SUBMIT_INFO, .commandBufferCount = 1, .pCommandBuffers = &cmd};
   CHECK(QueueSubmit(queue, 1, &si, fence));
   CHECK(WaitForFences(dev, 1, &fence, VK_TRUE, 10000000000ull));
   CHECK(ResetFences(dev, 1, &fence));
   const Buffer *out = stage == S_CS ? &storage : &back;
   sync_mapped(out, 0);
   return out->map;
}

static int same(const float *a, const float *b)
{
   for (int k = 0; k < 4; k++)
      if (!(fabsf(a[k] - b[k]) <= TOLERANCE)) return 0;
   return 1;
}

/* one line per case, stage, source of the controls and set of values */
static int check(const char *name, int stage, int src, size_t n, const Values *v, const float *got, const float *want)
{
   int wrong = 0, first = -1;
   for (int i = 0; i < PIXELS; i++)
      if (!same(got + i * 4, want + i * 4)) {
         wrong++;
         if (first < 0) first = i;
      }
   printf("%s.%s %s v%zu: pixels %d wrong %d", name, src_names[src], stage_names[stage], n, PIXELS, wrong);
   if (wrong) {
      const float *g = got + first * 4, *w = want + first * 4;
      printf(" (%s; first at %d,%d got %g %g %g %g expected %g %g %g %g)", v->text, first % DIM, first / DIM,
             g[0], g[1], g[2], g[3], w[0], w[1], w[2], w[3]);
   }
   printf("\n");
   return wrong != 0;
}

static void run_case(const Case *c, int *total, int *failed)
{
   static float want[PIXELS * 4];
   for (int stage = 0; stage < S_COUNT; stage++) {
      if (!c->test[stage][0].code) continue;
      VkPipeline test[SRC_COUNT];
      for (int src = 0; src < SRC_COUNT; src++) test[src] = make_pipeline(stage, c->test[stage][src]);
      for (size_t n = 0; n < c->count; n++) {
         const Values *v = &c->values[n];
         const uint32_t offset = (uint32_t)n * STRIDE;
         memcpy((char *)ubo.map + offset, &v->ctl, sizeof(Ctl));
         sync_mapped(&ubo, 1);
         memcpy(want, run(stage, make_pipeline(stage, v->ref[stage]), &v->ctl, offset), IMAGE_BYTES);
         /* a reference that leaves pixels unwritten would hide failures */
         int missing = 0;
         for (int i = 0; i < PIXELS; i++) missing += want[i * 4] == CLEAR && want[i * 4 + 3] == CLEAR;
         if (missing) {
            printf("%s %s v%zu: reference leaves %d pixels unwritten\n", c->name, stage_names[stage], n, missing);
            (*failed)++;
            (*total)++;
            continue;
         }
         for (int y = 0; y < DIM; y++) /* what the test shader discards */
            for (int x = 0; x < DIM; x++)
               if (x >= v->disc_x || y >= v->disc_y)
                  for (int k = 0; k < 4; k++) want[(y * DIM + x) * 4 + k] = CLEAR;
         for (int src = 0; src < SRC_COUNT; src++) {
            *failed += check(c->name, stage, src, n, v, run(stage, test[src], &v->ctl, offset), want);
            (*total)++;
         }
      }
   }
}

static void make_render_pass(void)
{
   const VkAttachmentDescription at = {.format = VK_FORMAT_R32G32B32A32_SFLOAT, .samples = VK_SAMPLE_COUNT_1_BIT,
      .loadOp = VK_ATTACHMENT_LOAD_OP_CLEAR, .storeOp = VK_ATTACHMENT_STORE_OP_STORE, .stencilLoadOp = VK_ATTACHMENT_LOAD_OP_DONT_CARE,
      .stencilStoreOp = VK_ATTACHMENT_STORE_OP_DONT_CARE, .initialLayout = VK_IMAGE_LAYOUT_UNDEFINED, .finalLayout = VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL};
   const VkAttachmentReference ref = {0, VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL};
   const VkSubpassDescription sp = {.pipelineBindPoint = VK_PIPELINE_BIND_POINT_GRAPHICS, .colorAttachmentCount = 1, .pColorAttachments = &ref};
   const VkSubpassDependency dep[2] = {
      {VK_SUBPASS_EXTERNAL, 0, VK_PIPELINE_STAGE_TRANSFER_BIT, VK_PIPELINE_STAGE_COLOR_ATTACHMENT_OUTPUT_BIT,
       0, VK_ACCESS_COLOR_ATTACHMENT_WRITE_BIT, 0},
      {0, VK_SUBPASS_EXTERNAL, VK_PIPELINE_STAGE_COLOR_ATTACHMENT_OUTPUT_BIT, VK_PIPELINE_STAGE_TRANSFER_BIT,
       VK_ACCESS_COLOR_ATTACHMENT_WRITE_BIT, VK_ACCESS_TRANSFER_READ_BIT, 0}};
   const VkRenderPassCreateInfo ci = {.sType = VK_STRUCTURE_TYPE_RENDER_PASS_CREATE_INFO, .attachmentCount = 1, .pAttachments = &at,
      .subpassCount = 1, .pSubpasses = &sp, .dependencyCount = 2, .pDependencies = dep};
   CHECK(CreateRenderPass(dev, &ci, NULL, &render_pass));
}

/* binding 0: the controls (dynamic offset), binding 1: the output of compute */
static void make_descriptors(void)
{
   const VkDescriptorSetLayoutBinding bind[2] = {
      {0, VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER_DYNAMIC, 1, STAGES_ALL, NULL},
      {1, VK_DESCRIPTOR_TYPE_STORAGE_BUFFER, 1, VK_SHADER_STAGE_COMPUTE_BIT, NULL}};
   const VkDescriptorSetLayoutCreateInfo sli = {.sType = VK_STRUCTURE_TYPE_DESCRIPTOR_SET_LAYOUT_CREATE_INFO, .bindingCount = 2, .pBindings = bind};
   VkDescriptorSetLayout sl;
   CHECK(CreateDescriptorSetLayout(dev, &sli, NULL, &sl));
   const VkPushConstantRange range = {STAGES_ALL, 0, sizeof(Ctl)};
   const VkPipelineLayoutCreateInfo pli = {.sType = VK_STRUCTURE_TYPE_PIPELINE_LAYOUT_CREATE_INFO, .setLayoutCount = 1, .pSetLayouts = &sl,
      .pushConstantRangeCount = 1, .pPushConstantRanges = &range};
   CHECK(CreatePipelineLayout(dev, &pli, NULL, &layout));
   const VkDescriptorPoolSize sizes[2] = {{VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER_DYNAMIC, 1}, {VK_DESCRIPTOR_TYPE_STORAGE_BUFFER, 1}};
   const VkDescriptorPoolCreateInfo dpi = {.sType = VK_STRUCTURE_TYPE_DESCRIPTOR_POOL_CREATE_INFO, .maxSets = 1, .poolSizeCount = 2, .pPoolSizes = sizes};
   VkDescriptorPool pool;
   CHECK(CreateDescriptorPool(dev, &dpi, NULL, &pool));
   const VkDescriptorSetAllocateInfo ai = {.sType = VK_STRUCTURE_TYPE_DESCRIPTOR_SET_ALLOCATE_INFO, .descriptorPool = pool, .descriptorSetCount = 1, .pSetLayouts = &sl};
   CHECK(AllocateDescriptorSets(dev, &ai, &set));
   const VkDescriptorBufferInfo ui = {ubo.buf, 0, sizeof(Ctl)}, si = {storage.buf, 0, VK_WHOLE_SIZE};
   const VkWriteDescriptorSet wr[2] = {
      {.sType = VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET, .dstSet = set, .dstBinding = 0, .descriptorCount = 1, .descriptorType = VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER_DYNAMIC, .pBufferInfo = &ui},
      {.sType = VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET, .dstSet = set, .dstBinding = 1, .descriptorCount = 1, .descriptorType = VK_DESCRIPTOR_TYPE_STORAGE_BUFFER, .pBufferInfo = &si}};
   UpdateDescriptorSets(dev, 2, wr, 0, NULL);
}

int main(int argc, char **argv)
{
   if (argc < 2 || argc > 3) { fprintf(stderr, "usage: %s driver.so [case]\n", argv[0]); return 2; }
   const char *only = argc > 2 ? argv[2] : "";
   setvbuf(stdout, NULL, _IOLBF, 0);

   void *lib = dlopen(argv[1], RTLD_NOW | RTLD_LOCAL);
   if (!lib) { fprintf(stderr, "%s\n", dlerror()); return 1; }
   PFN_vkGetInstanceProcAddr get = NULL;
   hwvulkan_module_t *module = dlsym(lib, HAL_MODULE_INFO_SYM_AS_STR);
   if (module) {
      hw_device_t *hal = NULL;
      if (module->common.methods->open(&module->common, HWVULKAN_DEVICE_0, &hal) || !hal) {
         fprintf(stderr, "cannot open the driver\n"); return 1;
      }
      get = ((hwvulkan_device_t *)hal)->GetInstanceProcAddr;
   } else { /* a desktop ICD, for looking at the shaders on a host build */
      get = (PFN_vkGetInstanceProcAddr)dlsym(lib, "vk_icdGetInstanceProcAddr");
   }
   if (!get) { fprintf(stderr, "no entry point in the driver\n"); return 1; }
#define LOAD(var, fn, loader, parent) do { var = (PFN_vk##fn)loader(parent, "vk" #fn); \
   if (!var) { fprintf(stderr, "Missing vk%s\n", #fn); return 1; } } while (0)
#define LOCAL(fn, loader, parent) PFN_vk##fn fn; LOAD(fn, fn, loader, parent)
   LOCAL(CreateInstance, get, VK_NULL_HANDLE);
   const VkApplicationInfo app = {.sType = VK_STRUCTURE_TYPE_APPLICATION_INFO, .pApplicationName = "cflow", .pEngineName = "cflow", .apiVersion = VK_API_VERSION_1_1};
   const VkInstanceCreateInfo ici = {.sType = VK_STRUCTURE_TYPE_INSTANCE_CREATE_INFO, .pApplicationInfo = &app};
   VkInstance instance; CHECK(CreateInstance(&ici, NULL, &instance));
   LOCAL(EnumeratePhysicalDevices, get, instance); LOCAL(GetPhysicalDeviceMemoryProperties, get, instance);
   LOCAL(GetPhysicalDeviceProperties, get, instance); LOCAL(CreateDevice, get, instance); LOCAL(GetDeviceProcAddr, get, instance);
   VkPhysicalDevice phys;
   uint32_t count = 1;
   const VkResult found = EnumeratePhysicalDevices(instance, &count, &phys);
   if ((found != VK_SUCCESS && found != VK_INCOMPLETE) || !count) { fprintf(stderr, "no device\n"); return 1; }
   VkPhysicalDeviceProperties props; GetPhysicalDeviceProperties(phys, &props);
   if (props.limits.minUniformBufferOffsetAlignment > STRIDE || props.limits.maxPushConstantsSize < sizeof(Ctl)) {
      fprintf(stderr, "unsupported limits\n"); return 1;
   }
   const float prio = 1;
   const VkDeviceQueueCreateInfo qi = {.sType = VK_STRUCTURE_TYPE_DEVICE_QUEUE_CREATE_INFO, .queueCount = 1, .pQueuePriorities = &prio};
   const VkDeviceCreateInfo di = {.sType = VK_STRUCTURE_TYPE_DEVICE_CREATE_INFO, .queueCreateInfoCount = 1, .pQueueCreateInfos = &qi};
   CHECK(CreateDevice(phys, &di, NULL, &dev));
#define DEVICE_LOAD(fn) LOAD(fn, fn, GetDeviceProcAddr, dev);
   DEVICE_FUNCS(DEVICE_LOAD)
   GetDeviceQueue(dev, 0, 0, &queue);
   GetPhysicalDeviceMemoryProperties(phys, &mp);

   const VkCommandPoolCreateInfo cpi = {.sType = VK_STRUCTURE_TYPE_COMMAND_POOL_CREATE_INFO, .flags = VK_COMMAND_POOL_CREATE_RESET_COMMAND_BUFFER_BIT};
   VkCommandPool pool; CHECK(CreateCommandPool(dev, &cpi, NULL, &pool));
   const VkCommandBufferAllocateInfo cai = {.sType = VK_STRUCTURE_TYPE_COMMAND_BUFFER_ALLOCATE_INFO, .commandPool = pool, .commandBufferCount = 1};
   CHECK(AllocateCommandBuffers(dev, &cai, &cmd));
   const VkFenceCreateInfo fci = {.sType = VK_STRUCTURE_TYPE_FENCE_CREATE_INFO}; CHECK(CreateFence(dev, &fci, NULL, &fence));
   make_render_pass();
   make_target();
   size_t sets = 0;
   for (size_t c = 0; c < COUNT(cases); c++)
      if (cases[c].count > sets) sets = cases[c].count;
   ubo = make_buffer((VkDeviceSize)sets * STRIDE, VK_BUFFER_USAGE_UNIFORM_BUFFER_BIT);
   back = make_buffer(IMAGE_BYTES, VK_BUFFER_USAGE_TRANSFER_DST_BIT);
   storage = make_buffer(IMAGE_BYTES, VK_BUFFER_USAGE_STORAGE_BUFFER_BIT);
   make_descriptors();

   int total = 0, failed = 0;
   for (size_t c = 0; c < COUNT(cases); c++)
      if (strstr(cases[c].name, only)) run_case(&cases[c], &total, &failed);
   CHECK(DeviceWaitIdle(dev));
   printf("cases %d failed %d\n", total, failed);
   if (!total) { fprintf(stderr, "no case matches %s\n", only); return 2; }
   return failed != 0; /* the process exit releases the device */
}
