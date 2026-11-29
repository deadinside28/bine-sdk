// SPDX-FileCopyrightText: Copyright 2026 bine contributors
// SPDX-License-Identifier: 0BSD
// mdi_bench: Steam Deck / PC microbenchmark for the multi-draw decision (#37).
//
// One scene, three ways to submit the same N indexed draws with per-draw vertex
// data, 4 sampled textures out of 8 and a per-draw constant table:
//   A: per-draw vertex/index bind + descriptor set + vkCmdDrawIndexed (today)
//   B: vertex pulling from an SSBO + one vkCmdDrawIndexedIndirect (gl_DrawID)
//   C: like B but vertices go through the fixed-function vertex input
//
// The GPU workload is identical by construction: same triangles, same UVs, same
// four textures per draw, same fragment shader math.  What differs is the
// submission path and, for B, where the vertex fetch happens.
//
// Build: cmake -S tools/bench -B out/mdi-bench -G Ninja
//        ninja -C out/mdi-bench
// Run:   out/mdi-bench/mdi_bench --variant A --draws 12300 --tris 12
//
// No window, no surface, no swapchain.  CPU time is command-buffer recording
// only (resources are pre-created, the scene is static); for B/C the per-frame
// table/indirect-command upload is reported separately.

#include <vulkan/vulkan.h>

#include <algorithm>
#include <array>
#include <chrono>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <string>
#include <vector>

#define VK_CHECK(expr)                                                            \
    do {                                                                          \
        VkResult vk_check_result_ = (expr);                                       \
        if (vk_check_result_ != VK_SUCCESS) {                                     \
            std::fprintf(stderr, "Vulkan error %d at %s:%d: %s\n",                \
                         static_cast<int>(vk_check_result_), __FILE__, __LINE__,  \
                         #expr);                                                  \
            std::exit(1);                                                         \
        }                                                                         \
    } while (0)

namespace {

constexpr uint32_t kVertexFloats = 12;   // pos.xyz normal.xyz uv.xy tangent.xyzw
constexpr uint32_t kVertexStride = kVertexFloats * sizeof(float);
constexpr uint32_t kCellPixels = 16;
constexpr uint32_t kTextureSize = 256;
constexpr uint32_t kTextureCount = 8;
constexpr uint32_t kDrawConstantStride = 256;  // dynamic UBO alignment
constexpr uint32_t kMaxFrames = 64;

struct Options {
    int draws = 4500;
    int tris = 12;
    int width = 960;
    int height = 540;
    int cpu_iters = 7;
    int gpu_frames = 5;
    int warmup = 50;
    int gpu_index = -1;
    std::string variants = "ABC";
    std::string shader_dir;
    std::string json_path;
    bool limits_only = false;
};

double now_us() {
    using clock = std::chrono::steady_clock;
    return std::chrono::duration<double, std::micro>(clock::now().time_since_epoch()).count();
}

double median(std::vector<double> v) {
    if (v.empty()) return 0.0;
    std::sort(v.begin(), v.end());
    return v[v.size() / 2];
}

struct Buffer {
    VkBuffer buffer = VK_NULL_HANDLE;
    VkDeviceMemory memory = VK_NULL_HANDLE;
    VkDeviceSize size = 0;
    void* mapped = nullptr;
    bool coherent = false;
};

struct Image {
    VkImage image = VK_NULL_HANDLE;
    VkDeviceMemory memory = VK_NULL_HANDLE;
    VkImageView view = VK_NULL_HANDLE;
};

struct Ctx {
    VkInstance instance = VK_NULL_HANDLE;
    VkPhysicalDevice physical = VK_NULL_HANDLE;
    VkDevice device = VK_NULL_HANDLE;
    VkQueue queue = VK_NULL_HANDLE;
    uint32_t queue_family = 0;
    uint32_t timestamp_valid_bits = 0;
    float timestamp_period = 0.0f;
    VkPhysicalDeviceProperties props{};
    VkPhysicalDeviceVulkan12Properties props12{};
    VkPhysicalDeviceFeatures features{};
    VkPhysicalDeviceVulkan11Features features11{};
    VkPhysicalDeviceVulkan12Features features12{};
    VkPhysicalDeviceMemoryProperties memory_props{};
    bool robustness2_supported = false;
    bool robust_buffer_access2 = false;
    VkCommandPool command_pool = VK_NULL_HANDLE;
    VkFence fence = VK_NULL_HANDLE;
    uint32_t api_version = 0;
    std::string device_name;
    std::string driver_name;
    std::string driver_info;
};

struct Scene {
    int draws = 0;
    int tris = 0;
    int width = 0;
    int height = 0;
    uint32_t verts_per_draw = 0;

    Buffer vertex;
    Buffer index;
    Image textures[kTextureCount];
    VkSampler sampler = VK_NULL_HANDLE;

    VkImage color_image = VK_NULL_HANDLE;
    VkDeviceMemory color_memory = VK_NULL_HANDLE;
    VkImageView color_view = VK_NULL_HANDLE;
    VkImage depth_image = VK_NULL_HANDLE;
    VkDeviceMemory depth_memory = VK_NULL_HANDLE;
    VkImageView depth_view = VK_NULL_HANDLE;

    VkRenderPass render_pass = VK_NULL_HANDLE;
    VkFramebuffer framebuffer = VK_NULL_HANDLE;

    VkQueryPool query_pool = VK_NULL_HANDLE;
    VkCommandBuffer cpu_cmd = VK_NULL_HANDLE;
    VkCommandBuffer gpu_cmd = VK_NULL_HANDLE;

    std::vector<VkDrawIndexedIndirectCommand> indirect;
};

struct VariantRes {
    char name = 'A';
    bool indirect_draw = false;
    bool vertex_input = false;

    VkDescriptorSetLayout set_layout = VK_NULL_HANDLE;
    VkPipelineLayout pipeline_layout = VK_NULL_HANDLE;
    VkPipeline pipeline = VK_NULL_HANDLE;

    VkDescriptorPool pool = VK_NULL_HANDLE;
    std::vector<VkDescriptorSet> sets;  // A
    VkDescriptorSet set = VK_NULL_HANDLE;  // B/C

    Buffer ubo;       // A
    Buffer table;     // B/C, host-visible: CPU writes what the VS reads
    Buffer indirect;  // B/C
    std::vector<uint8_t> table_source;
    std::vector<uint8_t> indirect_source;
};

struct DeviceChoice {
    uint32_t index = 0;
    VkPhysicalDeviceType type = VK_PHYSICAL_DEVICE_TYPE_OTHER;
    std::string name;
};

uint32_t find_memory_type(const Ctx& ctx, uint32_t bits, VkMemoryPropertyFlags flags) {
    for (uint32_t i = 0; i < ctx.memory_props.memoryTypeCount; ++i) {
        if ((bits & (1u << i)) &&
            (ctx.memory_props.memoryTypes[i].propertyFlags & flags) == flags) {
            return i;
        }
    }
    std::fprintf(stderr, "no memory type for bits=0x%x flags=0x%x\n", bits, flags);
    std::exit(1);
}

Buffer create_buffer(Ctx& ctx, VkDeviceSize size, VkBufferUsageFlags usage,
                     VkMemoryPropertyFlags properties, bool map_it) {
    Buffer out;
    out.size = size;
    VkBufferCreateInfo info{VK_STRUCTURE_TYPE_BUFFER_CREATE_INFO};
    info.size = size;
    info.usage = usage;
    info.sharingMode = VK_SHARING_MODE_EXCLUSIVE;
    VK_CHECK(vkCreateBuffer(ctx.device, &info, nullptr, &out.buffer));

    VkMemoryRequirements req{};
    vkGetBufferMemoryRequirements(ctx.device, out.buffer, &req);
    VkMemoryAllocateInfo alloc{VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_INFO};
    alloc.allocationSize = req.size;
    alloc.memoryTypeIndex = find_memory_type(ctx, req.memoryTypeBits, properties);
    VK_CHECK(vkAllocateMemory(ctx.device, &alloc, nullptr, &out.memory));
    VK_CHECK(vkBindBufferMemory(ctx.device, out.buffer, out.memory, 0));

    out.coherent = (properties & VK_MEMORY_PROPERTY_HOST_COHERENT_BIT) != 0;
    if (map_it) {
        VK_CHECK(vkMapMemory(ctx.device, out.memory, 0, VK_WHOLE_SIZE, 0, &out.mapped));
    }
    return out;
}

void destroy_buffer(Ctx& ctx, Buffer& b) {
    if (b.mapped) {
        vkUnmapMemory(ctx.device, b.memory);
        b.mapped = nullptr;
    }
    if (b.buffer) vkDestroyBuffer(ctx.device, b.buffer, nullptr);
    if (b.memory) vkFreeMemory(ctx.device, b.memory, nullptr);
    b = Buffer{};
}

VkCommandBuffer begin_once(Ctx& ctx) {
    VkCommandBufferAllocateInfo ai{VK_STRUCTURE_TYPE_COMMAND_BUFFER_ALLOCATE_INFO};
    ai.commandPool = ctx.command_pool;
    ai.level = VK_COMMAND_BUFFER_LEVEL_PRIMARY;
    ai.commandBufferCount = 1;
    VkCommandBuffer cmd = VK_NULL_HANDLE;
    VK_CHECK(vkAllocateCommandBuffers(ctx.device, &ai, &cmd));
    VkCommandBufferBeginInfo bi{VK_STRUCTURE_TYPE_COMMAND_BUFFER_BEGIN_INFO};
    bi.flags = VK_COMMAND_BUFFER_USAGE_ONE_TIME_SUBMIT_BIT;
    VK_CHECK(vkBeginCommandBuffer(cmd, &bi));
    return cmd;
}

void end_once(Ctx& ctx, VkCommandBuffer cmd) {
    VK_CHECK(vkEndCommandBuffer(cmd));
    VkSubmitInfo si{VK_STRUCTURE_TYPE_SUBMIT_INFO};
    si.commandBufferCount = 1;
    si.pCommandBuffers = &cmd;
    VK_CHECK(vkResetFences(ctx.device, 1, &ctx.fence));
    VK_CHECK(vkQueueSubmit(ctx.queue, 1, &si, ctx.fence));
    VK_CHECK(vkWaitForFences(ctx.device, 1, &ctx.fence, VK_TRUE, UINT64_MAX));
    vkFreeCommandBuffers(ctx.device, ctx.command_pool, 1, &cmd);
}

void upload_buffer(Ctx& ctx, Buffer& dst, const void* src, VkDeviceSize size) {
    if (size == 0) return;
    Buffer staging = create_buffer(ctx, size, VK_BUFFER_USAGE_TRANSFER_SRC_BIT,
                                   VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT |
                                       VK_MEMORY_PROPERTY_HOST_COHERENT_BIT,
                                   true);
    std::memcpy(staging.mapped, src, static_cast<size_t>(size));
    vkUnmapMemory(ctx.device, staging.memory);
    staging.mapped = nullptr;

    VkCommandBuffer cmd = begin_once(ctx);
    VkBufferCopy copy{0, 0, size};
    vkCmdCopyBuffer(cmd, staging.buffer, dst.buffer, 1, &copy);
    VkBufferMemoryBarrier barrier{VK_STRUCTURE_TYPE_BUFFER_MEMORY_BARRIER};
    barrier.srcAccessMask = VK_ACCESS_TRANSFER_WRITE_BIT;
    barrier.dstAccessMask = VK_ACCESS_VERTEX_ATTRIBUTE_READ_BIT |
                            VK_ACCESS_INDEX_READ_BIT |
                            VK_ACCESS_SHADER_READ_BIT |
                            VK_ACCESS_UNIFORM_READ_BIT |
                            VK_ACCESS_INDIRECT_COMMAND_READ_BIT;
    barrier.srcQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
    barrier.dstQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
    barrier.buffer = dst.buffer;
    barrier.offset = 0;
    barrier.size = VK_WHOLE_SIZE;
    vkCmdPipelineBarrier(cmd, VK_PIPELINE_STAGE_TRANSFER_BIT,
                         VK_PIPELINE_STAGE_VERTEX_INPUT_BIT |
                             VK_PIPELINE_STAGE_VERTEX_SHADER_BIT |
                             VK_PIPELINE_STAGE_FRAGMENT_SHADER_BIT |
                             VK_PIPELINE_STAGE_DRAW_INDIRECT_BIT,
                         0, 0, nullptr, 1, &barrier, 0, nullptr);
    end_once(ctx, cmd);
    destroy_buffer(ctx, staging);
}

void flush_mapped(Ctx& ctx, Buffer& b, VkDeviceSize size) {
    if (!b.mapped || b.coherent) return;
    VkMappedMemoryRange range{VK_STRUCTURE_TYPE_MAPPED_MEMORY_RANGE};
    range.memory = b.memory;
    range.offset = 0;
    range.size = size;
    VK_CHECK(vkFlushMappedMemoryRanges(ctx.device, 1, &range));
}

Image create_image_2d(Ctx& ctx, VkFormat format, uint32_t width, uint32_t height,
                      VkImageUsageFlags usage) {
    Image out;
    VkImageCreateInfo info{VK_STRUCTURE_TYPE_IMAGE_CREATE_INFO};
    info.imageType = VK_IMAGE_TYPE_2D;
    info.format = format;
    info.extent = {width, height, 1};
    info.mipLevels = 1;
    info.arrayLayers = 1;
    info.samples = VK_SAMPLE_COUNT_1_BIT;
    info.tiling = VK_IMAGE_TILING_OPTIMAL;
    info.usage = usage;
    info.sharingMode = VK_SHARING_MODE_EXCLUSIVE;
    info.initialLayout = VK_IMAGE_LAYOUT_UNDEFINED;
    VK_CHECK(vkCreateImage(ctx.device, &info, nullptr, &out.image));

    VkMemoryRequirements req{};
    vkGetImageMemoryRequirements(ctx.device, out.image, &req);
    VkMemoryAllocateInfo alloc{VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_INFO};
    alloc.allocationSize = req.size;
    alloc.memoryTypeIndex = find_memory_type(ctx, req.memoryTypeBits,
                                             VK_MEMORY_PROPERTY_DEVICE_LOCAL_BIT);
    VK_CHECK(vkAllocateMemory(ctx.device, &alloc, nullptr, &out.memory));
    VK_CHECK(vkBindImageMemory(ctx.device, out.image, out.memory, 0));

    VkImageViewCreateInfo view{VK_STRUCTURE_TYPE_IMAGE_VIEW_CREATE_INFO};
    view.image = out.image;
    view.viewType = VK_IMAGE_VIEW_TYPE_2D;
    view.format = format;
    view.subresourceRange = {VK_IMAGE_ASPECT_COLOR_BIT, 0, 1, 0, 1};
    if (format == VK_FORMAT_D32_SFLOAT) {
        view.subresourceRange.aspectMask = VK_IMAGE_ASPECT_DEPTH_BIT;
    }
    VK_CHECK(vkCreateImageView(ctx.device, &view, nullptr, &out.view));
    return out;
}

void destroy_image(Ctx& ctx, Image& img) {
    if (img.view) vkDestroyImageView(ctx.device, img.view, nullptr);
    if (img.image) vkDestroyImage(ctx.device, img.image, nullptr);
    if (img.memory) vkFreeMemory(ctx.device, img.memory, nullptr);
    img = Image{};
}

void create_textures(Ctx& ctx, Scene& scene) {
    const VkDeviceSize image_bytes = VkDeviceSize(kTextureSize) * kTextureSize * 4;
    std::vector<uint8_t> pixels(static_cast<size_t>(image_bytes) * kTextureCount);
    for (uint32_t t = 0; t < kTextureCount; ++t) {
        for (uint32_t y = 0; y < kTextureSize; ++y) {
            for (uint32_t x = 0; x < kTextureSize; ++x) {
                size_t o = (size_t(t) * kTextureSize * kTextureSize + y * kTextureSize + x) * 4;
                pixels[o + 0] = static_cast<uint8_t>((x * 3 + y * 5 + t * 37) & 0xff);
                pixels[o + 1] = static_cast<uint8_t>((x * 7 + y * 2 + t * 61) & 0xff);
                pixels[o + 2] = static_cast<uint8_t>((x * 11 + y * 13 + t * 17) & 0xff);
                pixels[o + 3] = 0xff;
            }
        }
    }

    for (uint32_t t = 0; t < kTextureCount; ++t) {
        scene.textures[t] = create_image_2d(
            ctx, VK_FORMAT_R8G8B8A8_UNORM, kTextureSize, kTextureSize,
            VK_IMAGE_USAGE_SAMPLED_BIT | VK_IMAGE_USAGE_TRANSFER_DST_BIT);
    }

    Buffer staging = create_buffer(ctx, image_bytes * kTextureCount,
                                   VK_BUFFER_USAGE_TRANSFER_SRC_BIT,
                                   VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT |
                                       VK_MEMORY_PROPERTY_HOST_COHERENT_BIT,
                                   true);
    std::memcpy(staging.mapped, pixels.data(), static_cast<size_t>(image_bytes * kTextureCount));
    vkUnmapMemory(ctx.device, staging.memory);
    staging.mapped = nullptr;

    VkCommandBuffer cmd = begin_once(ctx);
    for (uint32_t t = 0; t < kTextureCount; ++t) {
        VkImageMemoryBarrier to_transfer{VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER};
        to_transfer.srcAccessMask = 0;
        to_transfer.dstAccessMask = VK_ACCESS_TRANSFER_WRITE_BIT;
        to_transfer.oldLayout = VK_IMAGE_LAYOUT_UNDEFINED;
        to_transfer.newLayout = VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL;
        to_transfer.srcQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
        to_transfer.dstQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
        to_transfer.image = scene.textures[t].image;
        to_transfer.subresourceRange = {VK_IMAGE_ASPECT_COLOR_BIT, 0, 1, 0, 1};
        vkCmdPipelineBarrier(cmd, VK_PIPELINE_STAGE_TOP_OF_PIPE_BIT,
                             VK_PIPELINE_STAGE_TRANSFER_BIT, 0, 0, nullptr, 0, nullptr,
                             1, &to_transfer);

        VkBufferImageCopy region{};
        region.bufferOffset = image_bytes * t;
        region.imageSubresource = {VK_IMAGE_ASPECT_COLOR_BIT, 0, 0, 1};
        region.imageExtent = {kTextureSize, kTextureSize, 1};
        vkCmdCopyBufferToImage(cmd, staging.buffer, scene.textures[t].image,
                               VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, 1, &region);

        VkImageMemoryBarrier to_read{VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER};
        to_read.srcAccessMask = VK_ACCESS_TRANSFER_WRITE_BIT;
        to_read.dstAccessMask = VK_ACCESS_SHADER_READ_BIT;
        to_read.oldLayout = VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL;
        to_read.newLayout = VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL;
        to_read.srcQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
        to_read.dstQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
        to_read.image = scene.textures[t].image;
        to_read.subresourceRange = {VK_IMAGE_ASPECT_COLOR_BIT, 0, 1, 0, 1};
        vkCmdPipelineBarrier(cmd, VK_PIPELINE_STAGE_TRANSFER_BIT,
                             VK_PIPELINE_STAGE_FRAGMENT_SHADER_BIT, 0, 0, nullptr, 0, nullptr,
                             1, &to_read);
    }
    end_once(ctx, cmd);
    destroy_buffer(ctx, staging);

    VkSamplerCreateInfo sampler{VK_STRUCTURE_TYPE_SAMPLER_CREATE_INFO};
    sampler.magFilter = VK_FILTER_LINEAR;
    sampler.minFilter = VK_FILTER_LINEAR;
    sampler.mipmapMode = VK_SAMPLER_MIPMAP_MODE_NEAREST;
    sampler.addressModeU = VK_SAMPLER_ADDRESS_MODE_REPEAT;
    sampler.addressModeV = VK_SAMPLER_ADDRESS_MODE_REPEAT;
    sampler.addressModeW = VK_SAMPLER_ADDRESS_MODE_REPEAT;
    sampler.minLod = 0.0f;
    sampler.maxLod = 0.0f;
    VK_CHECK(vkCreateSampler(ctx.device, &sampler, nullptr, &scene.sampler));
}

void generate_scene_data(const Options& opt, Scene& scene,
                         std::vector<float>& vertices,
                         std::vector<uint32_t>& indices,
                         std::vector<uint8_t>& constants) {
    const int N = opt.draws;
    const int K = opt.tris;
    const uint32_t V = static_cast<uint32_t>(K) * 3;
    scene.verts_per_draw = V;
    vertices.assign(size_t(N) * V * kVertexFloats, 0.0f);
    indices.assign(size_t(N) * K * 3, 0);
    constants.assign(size_t(N) * kDrawConstantStride, 0);

    const int cols = std::max(1, opt.width / static_cast<int>(kCellPixels));
    const int rows = std::max(1, opt.height / static_cast<int>(kCellPixels));
    const int cells = cols * rows;
    const int tri_cols = static_cast<int>(std::ceil(std::sqrt(static_cast<double>(K))));
    const int tri_rows = (K + tri_cols - 1) / tri_cols;
    const float cell_w = static_cast<float>(kCellPixels) / tri_cols;
    const float cell_h = static_cast<float>(kCellPixels) / tri_rows;

    for (int d = 0; d < N; ++d) {
        const int cell = d % cells;
        const int cell_x = (cell % cols) * kCellPixels;
        const int cell_y = (cell / cols) * kCellPixels;

        float* vbase = vertices.data() + size_t(d) * V * kVertexFloats;
        for (int t = 0; t < K; ++t) {
            const int tx = t % tri_cols;
            const int ty = t / tri_cols;
            const float x0 = cell_x + tx * cell_w + cell_w * 0.15f;
            const float y0 = cell_y + ty * cell_h + cell_h * 0.15f;
            const float x1 = cell_x + tx * cell_w + cell_w * 0.85f;
            const float y1 = cell_y + ty * cell_h + cell_h * 0.15f;
            const float x2 = cell_x + tx * cell_w + cell_w * 0.50f;
            const float y2 = cell_y + ty * cell_h + cell_h * 0.85f;
            const float px[3] = {x0, x1, x2};
            const float py[3] = {y0, y1, y2};
            const float uu[3] = {0.0f, 1.0f, 0.5f};
            const float vv[3] = {0.0f, 0.0f, 1.0f};
            for (int v = 0; v < 3; ++v) {
                float* out = vbase + (size_t(t) * 3 + v) * kVertexFloats;
                out[0] = 2.0f * px[v] / static_cast<float>(opt.width) - 1.0f;
                out[1] = 2.0f * py[v] / static_cast<float>(opt.height) - 1.0f;
                out[2] = 0.5f;
                out[3] = 0.0f;
                out[4] = 0.0f;
                out[5] = 1.0f;
                out[6] = uu[v] + 0.01f * static_cast<float>(d % 11);
                out[7] = vv[v] + 0.013f * static_cast<float>(d % 13);
                out[8] = 1.0f;
                out[9] = 0.0f;
                out[10] = 0.0f;
                out[11] = 1.0f;
            }
        }

        uint32_t* ibase = indices.data() + size_t(d) * K * 3;
        for (int t = 0; t < K; ++t) {
            const int tt = (t + d) % K;  // different index stream per draw, same triangles
            ibase[t * 3 + 0] = static_cast<uint32_t>(tt * 3 + 0);
            ibase[t * 3 + 1] = static_cast<uint32_t>(tt * 3 + 1);
            ibase[t * 3 + 2] = static_cast<uint32_t>(tt * 3 + 2);
        }

        uint8_t* cbase = constants.data() + size_t(d) * kDrawConstantStride;
        float* cf = reinterpret_cast<float*>(cbase);
        cf[0] = 0.6f + 0.4f * std::sin(d * 0.17f);
        cf[1] = 0.6f + 0.4f * std::sin(d * 0.11f + 1.0f);
        cf[2] = 0.6f + 0.4f * std::sin(d * 0.07f + 2.0f);
        cf[3] = 1.0f;
        cf[4] = 1.0f + 0.10f * static_cast<float>(d % 3);
        cf[5] = 1.0f + 0.07f * static_cast<float>(d % 5);
        cf[6] = 0.010f * static_cast<float>(d % 11);
        cf[7] = 0.013f * static_cast<float>(d % 13);
        // A does not use texInfo: its descriptor set rotates the 8 views.
    }
}

VkShaderModule load_shader(Ctx& ctx, const std::filesystem::path& path) {
    std::ifstream file(path, std::ios::binary | std::ios::ate);
    if (!file) {
        std::fprintf(stderr, "cannot open shader %s\n", path.c_str());
        std::exit(1);
    }
    std::streamsize size = file.tellg();
    file.seekg(0, std::ios::beg);
    std::vector<char> data(static_cast<size_t>(size));
    if (!file.read(data.data(), size)) {
        std::fprintf(stderr, "cannot read shader %s\n", path.c_str());
        std::exit(1);
    }
    VkShaderModuleCreateInfo info{VK_STRUCTURE_TYPE_SHADER_MODULE_CREATE_INFO};
    info.codeSize = data.size();
    info.pCode = reinterpret_cast<const uint32_t*>(data.data());
    VkShaderModule module = VK_NULL_HANDLE;
    VK_CHECK(vkCreateShaderModule(ctx.device, &info, nullptr, &module));
    return module;
}

VkPipeline make_pipeline(Ctx& ctx, Scene& scene, VariantRes& res,
                         const std::filesystem::path& vs,
                         const std::filesystem::path& fs, bool vertex_input) {
    VkShaderModule vsm = load_shader(ctx, vs);
    VkShaderModule fsm = load_shader(ctx, fs);
    VkPipelineShaderStageCreateInfo stages[2]{};
    stages[0].sType = VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO;
    stages[0].stage = VK_SHADER_STAGE_VERTEX_BIT;
    stages[0].module = vsm;
    stages[0].pName = "main";
    stages[1].sType = VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO;
    stages[1].stage = VK_SHADER_STAGE_FRAGMENT_BIT;
    stages[1].module = fsm;
    stages[1].pName = "main";

    VkVertexInputBindingDescription binding{0, kVertexStride, VK_VERTEX_INPUT_RATE_VERTEX};
    VkVertexInputAttributeDescription attrs[4] = {
        {0, 0, VK_FORMAT_R32G32B32_SFLOAT, 0},
        {1, 0, VK_FORMAT_R32G32B32_SFLOAT, 12},
        {2, 0, VK_FORMAT_R32G32_SFLOAT, 24},
        {3, 0, VK_FORMAT_R32G32B32A32_SFLOAT, 32},
    };
    VkPipelineVertexInputStateCreateInfo vi{VK_STRUCTURE_TYPE_PIPELINE_VERTEX_INPUT_STATE_CREATE_INFO};
    if (vertex_input) {
        vi.vertexBindingDescriptionCount = 1;
        vi.pVertexBindingDescriptions = &binding;
        vi.vertexAttributeDescriptionCount = 4;
        vi.pVertexAttributeDescriptions = attrs;
    }

    VkPipelineInputAssemblyStateCreateInfo ia{VK_STRUCTURE_TYPE_PIPELINE_INPUT_ASSEMBLY_STATE_CREATE_INFO};
    ia.topology = VK_PRIMITIVE_TOPOLOGY_TRIANGLE_LIST;

    VkViewport viewport{0.0f, 0.0f, static_cast<float>(scene.width),
                        static_cast<float>(scene.height), 0.0f, 1.0f};
    VkRect2D scissor{{0, 0}, {static_cast<uint32_t>(scene.width),
                             static_cast<uint32_t>(scene.height)}};
    VkPipelineViewportStateCreateInfo vp{VK_STRUCTURE_TYPE_PIPELINE_VIEWPORT_STATE_CREATE_INFO};
    vp.viewportCount = 1;
    vp.pViewports = &viewport;
    vp.scissorCount = 1;
    vp.pScissors = &scissor;

    VkPipelineRasterizationStateCreateInfo rs{VK_STRUCTURE_TYPE_PIPELINE_RASTERIZATION_STATE_CREATE_INFO};
    rs.polygonMode = VK_POLYGON_MODE_FILL;
    rs.cullMode = VK_CULL_MODE_NONE;
    rs.frontFace = VK_FRONT_FACE_COUNTER_CLOCKWISE;
    rs.lineWidth = 1.0f;

    VkPipelineMultisampleStateCreateInfo ms{VK_STRUCTURE_TYPE_PIPELINE_MULTISAMPLE_STATE_CREATE_INFO};
    ms.rasterizationSamples = VK_SAMPLE_COUNT_1_BIT;

    VkPipelineDepthStencilStateCreateInfo ds{VK_STRUCTURE_TYPE_PIPELINE_DEPTH_STENCIL_STATE_CREATE_INFO};
    ds.depthTestEnable = VK_TRUE;
    ds.depthWriteEnable = VK_TRUE;
    ds.depthCompareOp = VK_COMPARE_OP_LESS_OR_EQUAL;

    VkPipelineColorBlendAttachmentState blend{};
    blend.colorWriteMask = VK_COLOR_COMPONENT_R_BIT | VK_COLOR_COMPONENT_G_BIT |
                           VK_COLOR_COMPONENT_B_BIT | VK_COLOR_COMPONENT_A_BIT;
    VkPipelineColorBlendStateCreateInfo cb{VK_STRUCTURE_TYPE_PIPELINE_COLOR_BLEND_STATE_CREATE_INFO};
    cb.attachmentCount = 1;
    cb.pAttachments = &blend;

    VkGraphicsPipelineCreateInfo info{VK_STRUCTURE_TYPE_GRAPHICS_PIPELINE_CREATE_INFO};
    info.stageCount = 2;
    info.pStages = stages;
    info.pVertexInputState = &vi;
    info.pInputAssemblyState = &ia;
    info.pViewportState = &vp;
    info.pRasterizationState = &rs;
    info.pMultisampleState = &ms;
    info.pDepthStencilState = &ds;
    info.pColorBlendState = &cb;
    info.layout = res.pipeline_layout;
    info.renderPass = scene.render_pass;
    info.subpass = 0;

    VkPipeline pipeline = VK_NULL_HANDLE;
    VK_CHECK(vkCreateGraphicsPipelines(ctx.device, VK_NULL_HANDLE, 1, &info, nullptr, &pipeline));
    vkDestroyShaderModule(ctx.device, vsm, nullptr);
    vkDestroyShaderModule(ctx.device, fsm, nullptr);
    return pipeline;
}

void create_render_target_impl(Ctx& ctx, Scene& scene) {
    Image color = create_image_2d(ctx, VK_FORMAT_B8G8R8A8_UNORM, scene.width, scene.height,
                                  VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT);
    Image depth = create_image_2d(ctx, VK_FORMAT_D32_SFLOAT, scene.width, scene.height,
                                  VK_IMAGE_USAGE_DEPTH_STENCIL_ATTACHMENT_BIT);
    scene.color_image = color.image;
    scene.color_memory = color.memory;
    scene.color_view = color.view;
    scene.depth_image = depth.image;
    scene.depth_memory = depth.memory;
    scene.depth_view = depth.view;

    VkAttachmentDescription attachments[2]{};
    attachments[0].format = VK_FORMAT_B8G8R8A8_UNORM;
    attachments[0].samples = VK_SAMPLE_COUNT_1_BIT;
    attachments[0].loadOp = VK_ATTACHMENT_LOAD_OP_CLEAR;
    attachments[0].storeOp = VK_ATTACHMENT_STORE_OP_STORE;
    attachments[0].stencilLoadOp = VK_ATTACHMENT_LOAD_OP_DONT_CARE;
    attachments[0].stencilStoreOp = VK_ATTACHMENT_STORE_OP_DONT_CARE;
    attachments[0].initialLayout = VK_IMAGE_LAYOUT_UNDEFINED;
    attachments[0].finalLayout = VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL;
    attachments[1].format = VK_FORMAT_D32_SFLOAT;
    attachments[1].samples = VK_SAMPLE_COUNT_1_BIT;
    attachments[1].loadOp = VK_ATTACHMENT_LOAD_OP_CLEAR;
    attachments[1].storeOp = VK_ATTACHMENT_STORE_OP_DONT_CARE;
    attachments[1].stencilLoadOp = VK_ATTACHMENT_LOAD_OP_DONT_CARE;
    attachments[1].stencilStoreOp = VK_ATTACHMENT_STORE_OP_DONT_CARE;
    attachments[1].initialLayout = VK_IMAGE_LAYOUT_UNDEFINED;
    attachments[1].finalLayout = VK_IMAGE_LAYOUT_DEPTH_STENCIL_ATTACHMENT_OPTIMAL;

    VkAttachmentReference color_ref{0, VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL};
    VkAttachmentReference depth_ref{1, VK_IMAGE_LAYOUT_DEPTH_STENCIL_ATTACHMENT_OPTIMAL};
    VkSubpassDescription subpass{};
    subpass.pipelineBindPoint = VK_PIPELINE_BIND_POINT_GRAPHICS;
    subpass.colorAttachmentCount = 1;
    subpass.pColorAttachments = &color_ref;
    subpass.pDepthStencilAttachment = &depth_ref;

    VkSubpassDependency dep{};
    dep.srcSubpass = VK_SUBPASS_EXTERNAL;
    dep.dstSubpass = 0;
    dep.srcStageMask = VK_PIPELINE_STAGE_COLOR_ATTACHMENT_OUTPUT_BIT |
                       VK_PIPELINE_STAGE_EARLY_FRAGMENT_TESTS_BIT;
    dep.srcAccessMask = 0;
    dep.dstStageMask = VK_PIPELINE_STAGE_COLOR_ATTACHMENT_OUTPUT_BIT |
                       VK_PIPELINE_STAGE_EARLY_FRAGMENT_TESTS_BIT |
                       VK_PIPELINE_STAGE_LATE_FRAGMENT_TESTS_BIT;
    dep.dstAccessMask = VK_ACCESS_COLOR_ATTACHMENT_WRITE_BIT |
                        VK_ACCESS_DEPTH_STENCIL_ATTACHMENT_WRITE_BIT;

    VkRenderPassCreateInfo rp{VK_STRUCTURE_TYPE_RENDER_PASS_CREATE_INFO};
    rp.attachmentCount = 2;
    rp.pAttachments = attachments;
    rp.subpassCount = 1;
    rp.pSubpasses = &subpass;
    rp.dependencyCount = 1;
    rp.pDependencies = &dep;
    VK_CHECK(vkCreateRenderPass(ctx.device, &rp, nullptr, &scene.render_pass));

    VkImageView views[2] = {scene.color_view, scene.depth_view};
    VkFramebufferCreateInfo fb{VK_STRUCTURE_TYPE_FRAMEBUFFER_CREATE_INFO};
    fb.renderPass = scene.render_pass;
    fb.attachmentCount = 2;
    fb.pAttachments = views;
    fb.width = static_cast<uint32_t>(scene.width);
    fb.height = static_cast<uint32_t>(scene.height);
    fb.layers = 1;
    VK_CHECK(vkCreateFramebuffer(ctx.device, &fb, nullptr, &scene.framebuffer));
}

void begin_render_pass(VkCommandBuffer cmd, Scene& scene) {
    VkClearValue clears[2]{};
    clears[0].color = {{0.05f, 0.05f, 0.08f, 1.0f}};
    clears[1].depthStencil = {1.0f, 0};
    VkRenderPassBeginInfo info{VK_STRUCTURE_TYPE_RENDER_PASS_BEGIN_INFO};
    info.renderPass = scene.render_pass;
    info.framebuffer = scene.framebuffer;
    info.renderArea = {{0, 0}, {static_cast<uint32_t>(scene.width),
                                static_cast<uint32_t>(scene.height)}};
    info.clearValueCount = 2;
    info.pClearValues = clears;
    vkCmdBeginRenderPass(cmd, &info, VK_SUBPASS_CONTENTS_INLINE);
}

void record_frame(Ctx& ctx, Scene& scene, VariantRes& res, VkCommandBuffer cmd) {
    vkCmdResetQueryPool(cmd, scene.query_pool, 0, 2);
    vkCmdWriteTimestamp(cmd, VK_PIPELINE_STAGE_TOP_OF_PIPE_BIT, scene.query_pool, 0);
    begin_render_pass(cmd, scene);
    vkCmdBindPipeline(cmd, VK_PIPELINE_BIND_POINT_GRAPHICS, res.pipeline);

    if (!res.indirect_draw) {
        for (int d = 0; d < scene.draws; ++d) {
            VkDeviceSize vb_offset =
                static_cast<VkDeviceSize>(d) * scene.verts_per_draw * kVertexStride;
            VkDeviceSize ib_offset =
                static_cast<VkDeviceSize>(d) * scene.tris * 3 * sizeof(uint32_t);
            uint32_t dynamic_offset = static_cast<uint32_t>(d) * kDrawConstantStride;
            vkCmdBindVertexBuffers(cmd, 0, 1, &scene.vertex.buffer, &vb_offset);
            vkCmdBindIndexBuffer(cmd, scene.index.buffer, ib_offset, VK_INDEX_TYPE_UINT32);
            vkCmdBindDescriptorSets(cmd, VK_PIPELINE_BIND_POINT_GRAPHICS, res.pipeline_layout,
                                    0, 1, &res.sets[d], 1, &dynamic_offset);
            vkCmdDrawIndexed(cmd, static_cast<uint32_t>(scene.tris * 3), 1, 0, 0, 0);
        }
    } else {
        VkDeviceSize zero = 0;
        if (res.vertex_input) {
            vkCmdBindVertexBuffers(cmd, 0, 1, &scene.vertex.buffer, &zero);
        }
        vkCmdBindIndexBuffer(cmd, scene.index.buffer, 0, VK_INDEX_TYPE_UINT32);
        vkCmdBindDescriptorSets(cmd, VK_PIPELINE_BIND_POINT_GRAPHICS, res.pipeline_layout,
                                0, 1, &res.set, 0, nullptr);
        vkCmdDrawIndexedIndirect(cmd, res.indirect.buffer, 0,
                                 static_cast<uint32_t>(scene.draws),
                                 sizeof(VkDrawIndexedIndirectCommand));
    }

    vkCmdEndRenderPass(cmd);
    vkCmdWriteTimestamp(cmd, VK_PIPELINE_STAGE_BOTTOM_OF_PIPE_BIT, scene.query_pool, 1);
}

void submit_and_wait(Ctx& ctx, VkCommandBuffer cmd) {
    VkSubmitInfo si{VK_STRUCTURE_TYPE_SUBMIT_INFO};
    si.commandBufferCount = 1;
    si.pCommandBuffers = &cmd;
    VK_CHECK(vkResetFences(ctx.device, 1, &ctx.fence));
    VK_CHECK(vkQueueSubmit(ctx.queue, 1, &si, ctx.fence));
    VK_CHECK(vkWaitForFences(ctx.device, 1, &ctx.fence, VK_TRUE, UINT64_MAX));
}

double read_gpu_ms(Ctx& ctx, Scene& scene) {
    uint64_t ts[2] = {0, 0};
    VK_CHECK(vkGetQueryPoolResults(ctx.device, scene.query_pool, 0, 2, sizeof(ts), ts,
                                   sizeof(uint64_t),
                                   VK_QUERY_RESULT_64_BIT | VK_QUERY_RESULT_WAIT_BIT));
    if (ts[1] <= ts[0]) return 0.0;
    return static_cast<double>(ts[1] - ts[0]) * ctx.timestamp_period / 1.0e6;
}

void create_descriptor_layouts(Ctx& ctx, VariantRes& res) {
    if (res.name == 'A') {
        std::array<VkDescriptorSetLayoutBinding, 9> bindings{};
        for (uint32_t i = 0; i < kTextureCount; ++i) {
            bindings[i].binding = i;
            bindings[i].descriptorType = VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER;
            bindings[i].descriptorCount = 1;
            bindings[i].stageFlags = VK_SHADER_STAGE_FRAGMENT_BIT;
        }
        bindings[8].binding = 8;
        bindings[8].descriptorType = VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER_DYNAMIC;
        bindings[8].descriptorCount = 1;
        bindings[8].stageFlags = VK_SHADER_STAGE_VERTEX_BIT | VK_SHADER_STAGE_FRAGMENT_BIT;
        VkDescriptorSetLayoutCreateInfo info{VK_STRUCTURE_TYPE_DESCRIPTOR_SET_LAYOUT_CREATE_INFO};
        info.bindingCount = static_cast<uint32_t>(bindings.size());
        info.pBindings = bindings.data();
        VK_CHECK(vkCreateDescriptorSetLayout(ctx.device, &info, nullptr, &res.set_layout));
    } else {
        VkDescriptorSetLayoutBinding bindings[3]{};
        bindings[0].binding = 0;
        bindings[0].descriptorType = VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER;
        bindings[0].descriptorCount = kTextureCount;
        bindings[0].stageFlags = VK_SHADER_STAGE_FRAGMENT_BIT;
        bindings[1].binding = 1;
        bindings[1].descriptorType = VK_DESCRIPTOR_TYPE_STORAGE_BUFFER;
        bindings[1].descriptorCount = 1;
        bindings[1].stageFlags = VK_SHADER_STAGE_VERTEX_BIT;
        bindings[2].binding = 2;
        bindings[2].descriptorType = VK_DESCRIPTOR_TYPE_STORAGE_BUFFER;
        bindings[2].descriptorCount = 1;
        bindings[2].stageFlags = VK_SHADER_STAGE_VERTEX_BIT;
        VkDescriptorSetLayoutCreateInfo info{VK_STRUCTURE_TYPE_DESCRIPTOR_SET_LAYOUT_CREATE_INFO};
        info.bindingCount = 3;
        info.pBindings = bindings;
        VK_CHECK(vkCreateDescriptorSetLayout(ctx.device, &info, nullptr, &res.set_layout));
    }

    VkPipelineLayoutCreateInfo pi{VK_STRUCTURE_TYPE_PIPELINE_LAYOUT_CREATE_INFO};
    pi.setLayoutCount = 1;
    pi.pSetLayouts = &res.set_layout;
    VK_CHECK(vkCreatePipelineLayout(ctx.device, &pi, nullptr, &res.pipeline_layout));
}

void create_variant_a(Ctx& ctx, Scene& scene, VariantRes& res, const Options& opt,
                      const std::vector<uint8_t>& constants) {
    res.name = 'A';
    res.indirect_draw = false;
    res.vertex_input = true;
    create_descriptor_layouts(ctx, res);
    const std::filesystem::path dir = opt.shader_dir;
    res.pipeline = make_pipeline(ctx, scene, res, dir / "a.vert.spv", dir / "a.frag.spv", true);

    res.ubo = create_buffer(ctx, VkDeviceSize(scene.draws) * kDrawConstantStride,
                            VK_BUFFER_USAGE_UNIFORM_BUFFER_BIT,
                            VK_MEMORY_PROPERTY_DEVICE_LOCAL_BIT, false);
    upload_buffer(ctx, res.ubo, constants.data(), res.ubo.size);

    VkDescriptorPoolSize sizes[2] = {
        {VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER, kTextureCount * uint32_t(scene.draws)},
        {VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER_DYNAMIC, uint32_t(scene.draws)},
    };
    VkDescriptorPoolCreateInfo pool{VK_STRUCTURE_TYPE_DESCRIPTOR_POOL_CREATE_INFO};
    pool.maxSets = static_cast<uint32_t>(scene.draws);
    pool.poolSizeCount = 2;
    pool.pPoolSizes = sizes;
    VK_CHECK(vkCreateDescriptorPool(ctx.device, &pool, nullptr, &res.pool));

    res.sets.resize(scene.draws);
    std::vector<VkDescriptorSetLayout> layouts(scene.draws, res.set_layout);
    VkDescriptorSetAllocateInfo alloc{VK_STRUCTURE_TYPE_DESCRIPTOR_SET_ALLOCATE_INFO};
    alloc.descriptorPool = res.pool;
    alloc.descriptorSetCount = static_cast<uint32_t>(scene.draws);
    alloc.pSetLayouts = layouts.data();
    VK_CHECK(vkAllocateDescriptorSets(ctx.device, &alloc, res.sets.data()));

    std::vector<std::array<VkDescriptorImageInfo, kTextureCount>> images(scene.draws);
    std::vector<VkDescriptorBufferInfo> buffers(scene.draws);
    std::vector<VkWriteDescriptorSet> writes(size_t(scene.draws) * 9);
    for (int d = 0; d < scene.draws; ++d) {
        for (uint32_t j = 0; j < kTextureCount; ++j) {
            images[d][j].sampler = scene.sampler;
            images[d][j].imageView = scene.textures[(d + j) % kTextureCount].view;
            images[d][j].imageLayout = VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL;
        }
        buffers[d].buffer = res.ubo.buffer;
        buffers[d].offset = 0;
        buffers[d].range = 32;
        for (uint32_t j = 0; j < kTextureCount; ++j) {
            VkWriteDescriptorSet& w = writes[size_t(d) * 9 + j];
            w.sType = VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET;
            w.dstSet = res.sets[d];
            w.dstBinding = j;
            w.descriptorCount = 1;
            w.descriptorType = VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER;
            w.pImageInfo = &images[d][j];
        }
        VkWriteDescriptorSet& w = writes[size_t(d) * 9 + 8];
        w.sType = VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET;
        w.dstSet = res.sets[d];
        w.dstBinding = 8;
        w.descriptorCount = 1;
        w.descriptorType = VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER_DYNAMIC;
        w.pBufferInfo = &buffers[d];
    }
    vkUpdateDescriptorSets(ctx.device, static_cast<uint32_t>(writes.size()), writes.data(), 0,
                           nullptr);
}

void create_variant_bc(Ctx& ctx, Scene& scene, VariantRes& res, const Options& opt,
                       bool vertex_input, const std::vector<uint8_t>& constants) {
    res.name = vertex_input ? 'C' : 'B';
    res.indirect_draw = true;
    res.vertex_input = vertex_input;
    if (static_cast<uint32_t>(scene.draws) > ctx.props.limits.maxDrawIndirectCount) {
        std::fprintf(stderr, "N=%d exceeds maxDrawIndirectCount=%u\n", scene.draws,
                     ctx.props.limits.maxDrawIndirectCount);
        std::exit(1);
    }
    create_descriptor_layouts(ctx, res);
    const std::filesystem::path dir = opt.shader_dir;
    if (vertex_input) {
        res.pipeline =
            make_pipeline(ctx, scene, res, dir / "c.vert.spv", dir / "bc.frag.spv", true);
    } else {
        res.pipeline =
            make_pipeline(ctx, scene, res, dir / "b.vert.spv", dir / "bc.frag.spv", false);
    }

    res.indirect = create_buffer(
        ctx, VkDeviceSize(scene.draws) * sizeof(VkDrawIndexedIndirectCommand),
        VK_BUFFER_USAGE_INDIRECT_BUFFER_BIT,
        VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT | VK_MEMORY_PROPERTY_HOST_COHERENT_BIT, true);

    res.table_source.assign(size_t(scene.draws) * 48, 0);
    for (int d = 0; d < scene.draws; ++d) {
        uint8_t* dst = res.table_source.data() + size_t(d) * 48;
        std::memcpy(dst, constants.data() + size_t(d) * kDrawConstantStride, 32);
        float* tex = reinterpret_cast<float*>(dst + 32);
        tex[0] = static_cast<float>(d % kTextureCount);
        tex[1] = 0.0f;
        tex[2] = 0.0f;
        tex[3] = 0.0f;
    }
    std::vector<VkDrawIndexedIndirectCommand> cmds(scene.draws);
    for (int d = 0; d < scene.draws; ++d) {
        cmds[d].indexCount = static_cast<uint32_t>(scene.tris * 3);
        cmds[d].instanceCount = 1;
        cmds[d].firstIndex = static_cast<uint32_t>(d * scene.tris * 3);
        cmds[d].vertexOffset = static_cast<int32_t>(d * scene.verts_per_draw);
        cmds[d].firstInstance = 0;
    }
    res.indirect_source.assign(reinterpret_cast<const uint8_t*>(cmds.data()),
                               reinterpret_cast<const uint8_t*>(cmds.data()) +
                                   cmds.size() * sizeof(VkDrawIndexedIndirectCommand));
    res.table = create_buffer(
        ctx, VkDeviceSize(res.table_source.size()), VK_BUFFER_USAGE_STORAGE_BUFFER_BIT,
        VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT | VK_MEMORY_PROPERTY_HOST_COHERENT_BIT, true);
    std::memcpy(res.table.mapped, res.table_source.data(), res.table_source.size());
    std::memcpy(res.indirect.mapped, res.indirect_source.data(), res.indirect_source.size());
    flush_mapped(ctx, res.table, res.table.size);
    flush_mapped(ctx, res.indirect, res.indirect.size);

    VkDescriptorPoolSize sizes[2] = {
        {VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER, kTextureCount},
        {VK_DESCRIPTOR_TYPE_STORAGE_BUFFER, 2},
    };
    VkDescriptorPoolCreateInfo pool{VK_STRUCTURE_TYPE_DESCRIPTOR_POOL_CREATE_INFO};
    pool.maxSets = 1;
    pool.poolSizeCount = 2;
    pool.pPoolSizes = sizes;
    VK_CHECK(vkCreateDescriptorPool(ctx.device, &pool, nullptr, &res.pool));

    VkDescriptorSetAllocateInfo alloc{VK_STRUCTURE_TYPE_DESCRIPTOR_SET_ALLOCATE_INFO};
    alloc.descriptorPool = res.pool;
    alloc.descriptorSetCount = 1;
    alloc.pSetLayouts = &res.set_layout;
    VK_CHECK(vkAllocateDescriptorSets(ctx.device, &alloc, &res.set));

    std::array<VkDescriptorImageInfo, kTextureCount> image_infos{};
    for (uint32_t j = 0; j < kTextureCount; ++j) {
        image_infos[j].sampler = scene.sampler;
        image_infos[j].imageView = scene.textures[j].view;
        image_infos[j].imageLayout = VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL;
    }
    VkDescriptorBufferInfo table_info{res.table.buffer, 0, VK_WHOLE_SIZE};
    VkDescriptorBufferInfo vertex_info{scene.vertex.buffer, 0, VK_WHOLE_SIZE};
    VkWriteDescriptorSet writes[3]{};
    writes[0].sType = VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET;
    writes[0].dstSet = res.set;
    writes[0].dstBinding = 0;
    writes[0].descriptorCount = kTextureCount;
    writes[0].descriptorType = VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER;
    writes[0].pImageInfo = image_infos.data();
    writes[1].sType = VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET;
    writes[1].dstSet = res.set;
    writes[1].dstBinding = 1;
    writes[1].descriptorCount = 1;
    writes[1].descriptorType = VK_DESCRIPTOR_TYPE_STORAGE_BUFFER;
    writes[1].pBufferInfo = &table_info;
    writes[2].sType = VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET;
    writes[2].dstSet = res.set;
    writes[2].dstBinding = 2;
    writes[2].descriptorCount = 1;
    writes[2].descriptorType = VK_DESCRIPTOR_TYPE_STORAGE_BUFFER;
    writes[2].pBufferInfo = &vertex_info;
    vkUpdateDescriptorSets(ctx.device, 3, writes, 0, nullptr);
}

void destroy_variant(Ctx& ctx, VariantRes& res) {
    vkDeviceWaitIdle(ctx.device);
    if (res.pipeline) vkDestroyPipeline(ctx.device, res.pipeline, nullptr);
    if (res.pipeline_layout) vkDestroyPipelineLayout(ctx.device, res.pipeline_layout, nullptr);
    if (res.set_layout) vkDestroyDescriptorSetLayout(ctx.device, res.set_layout, nullptr);
    if (res.pool) vkDestroyDescriptorPool(ctx.device, res.pool, nullptr);
    destroy_buffer(ctx, res.ubo);
    destroy_buffer(ctx, res.table);
    destroy_buffer(ctx, res.indirect);
    res = VariantRes{};
}

void list_devices(Ctx& ctx, const Options& opt, DeviceChoice& chosen) {
    uint32_t count = 0;
    VK_CHECK(vkEnumeratePhysicalDevices(ctx.instance, &count, nullptr));
    std::vector<VkPhysicalDevice> devices(count);
    VK_CHECK(vkEnumeratePhysicalDevices(ctx.instance, &count, devices.data()));
    std::printf("DEVICES %u\n", count);
    if (count == 0) {
        std::fprintf(stderr, "no Vulkan physical devices\n");
        std::exit(1);
    }
    for (uint32_t i = 0; i < count; ++i) {
        VkPhysicalDeviceProperties p{};
        vkGetPhysicalDeviceProperties(devices[i], &p);
        std::printf("DEVICE %u type=%d api=%u.%u.%u name=%s\n", i, static_cast<int>(p.deviceType),
                    VK_VERSION_MAJOR(p.apiVersion), VK_VERSION_MINOR(p.apiVersion),
                    VK_VERSION_PATCH(p.apiVersion), p.deviceName);
    }
    int pick = opt.gpu_index;
    if (pick < 0) {
        pick = 0;
        for (uint32_t i = 0; i < count; ++i) {
            VkPhysicalDeviceProperties p{};
            vkGetPhysicalDeviceProperties(devices[i], &p);
            if (p.deviceType == VK_PHYSICAL_DEVICE_TYPE_DISCRETE_GPU) {
                pick = static_cast<int>(i);
                break;
            }
        }
    }
    if (pick < 0 || static_cast<uint32_t>(pick) >= count) {
        std::fprintf(stderr, "GPU index %d out of range (%u devices)\n", pick, count);
        std::exit(1);
    }
    ctx.physical = devices[pick];
    vkGetPhysicalDeviceProperties(ctx.physical, &ctx.props);
    vkGetPhysicalDeviceFeatures(ctx.physical, &ctx.features);
    vkGetPhysicalDeviceMemoryProperties(ctx.physical, &ctx.memory_props);
    ctx.device_name = ctx.props.deviceName;
    chosen.index = static_cast<uint32_t>(pick);
    chosen.type = ctx.props.deviceType;
    chosen.name = ctx.props.deviceName;
}

void print_limits(const Ctx& ctx) {
    const VkPhysicalDeviceLimits& l = ctx.props.limits;
    std::printf("LIMIT device=%s\n", ctx.device_name.c_str());
    std::printf("LIMIT driver=%s %s\n", ctx.driver_name.c_str(), ctx.driver_info.c_str());
    std::printf("LIMIT api=%u.%u.%u driverVersion=%u\n", VK_VERSION_MAJOR(ctx.api_version),
                VK_VERSION_MINOR(ctx.api_version), VK_VERSION_PATCH(ctx.api_version),
                ctx.props.driverVersion);
    std::printf("LIMIT maxPerStageDescriptorUpdateAfterBindSampledImages=%u\n",
                ctx.props12.maxPerStageDescriptorUpdateAfterBindSampledImages);
    std::printf("LIMIT maxDescriptorSetUpdateAfterBindSampledImages=%u\n",
                ctx.props12.maxDescriptorSetUpdateAfterBindSampledImages);
    std::printf("LIMIT maxPerStageDescriptorSampledImages=%u\n",
                l.maxPerStageDescriptorSampledImages);
    std::printf("LIMIT maxDescriptorSetSampledImages=%u\n", l.maxDescriptorSetSampledImages);
    std::printf("LIMIT maxPerStageDescriptorUpdateAfterBindStorageBuffers=%u\n",
                ctx.props12.maxPerStageDescriptorUpdateAfterBindStorageBuffers);
    std::printf("LIMIT maxPerStageDescriptorStorageBuffers=%u\n",
                l.maxPerStageDescriptorStorageBuffers);
    std::printf("LIMIT maxDrawIndirectCount=%u\n", l.maxDrawIndirectCount);
    std::printf("LIMIT timestampPeriod=%f timestampValidBits=%u\n", ctx.timestamp_period,
                ctx.timestamp_valid_bits);
    std::printf("FEATURE multiDrawIndirect=%u drawIndirectFirstInstance=%u\n",
                ctx.features.multiDrawIndirect, ctx.features.drawIndirectFirstInstance);
    std::printf("FEATURE drawIndirectCount=%u shaderDrawParameters=%u\n",
                ctx.features12.drawIndirectCount, ctx.features11.shaderDrawParameters);
    std::printf("FEATURE runtimeDescriptorArray=%u shaderSampledImageArrayNonUniformIndexing=%u\n",
                ctx.features12.runtimeDescriptorArray,
                ctx.features12.shaderSampledImageArrayNonUniformIndexing);
    std::printf("FEATURE descriptorBindingSampledImageUpdateAfterBind=%u\n",
                ctx.features12.descriptorBindingSampledImageUpdateAfterBind);
    std::printf("FEATURE robustBufferAccess=%u robustness2=%u robustBufferAccess2=%u\n",
                ctx.features.robustBufferAccess, ctx.robustness2_supported,
                ctx.robust_buffer_access2);
    std::printf("LIMIT bufferImageGranularity=%llu minUniformBufferOffsetAlignment=%llu\n",
                static_cast<unsigned long long>(l.bufferImageGranularity),
                static_cast<unsigned long long>(l.minUniformBufferOffsetAlignment));
}

bool has_device_extension(VkPhysicalDevice physical, const char* name) {
    uint32_t count = 0;
    if (vkEnumerateDeviceExtensionProperties(physical, nullptr, &count, nullptr) != VK_SUCCESS) {
        return false;
    }
    std::vector<VkExtensionProperties> exts(count);
    if (vkEnumerateDeviceExtensionProperties(physical, nullptr, &count, exts.data()) != VK_SUCCESS) {
        return false;
    }
    for (const auto& e : exts) {
        if (std::strcmp(e.extensionName, name) == 0) return true;
    }
    return false;
}

void check_device_extensions(Ctx& ctx) {
    auto has = [&](const char* name) { return has_device_extension(ctx.physical, name); };
    std::printf("EXT KHR_shader_draw_parameters=%d EXT_descriptor_indexing=%d "
                "KHR_draw_indirect_count=%d\n",
                has(VK_KHR_SHADER_DRAW_PARAMETERS_EXTENSION_NAME),
                has(VK_EXT_DESCRIPTOR_INDEXING_EXTENSION_NAME),
                has(VK_KHR_DRAW_INDIRECT_COUNT_EXTENSION_NAME));
}

void create_device(Ctx& ctx, const Options& opt) {
    DeviceChoice chosen;
    list_devices(ctx, opt, chosen);
    if (VK_VERSION_MAJOR(ctx.props.apiVersion) < 1 ||
        (VK_VERSION_MAJOR(ctx.props.apiVersion) == 1 &&
         VK_VERSION_MINOR(ctx.props.apiVersion) < 2)) {
        std::fprintf(stderr, "Vulkan 1.2 required (device reports %u.%u)\n",
                     VK_VERSION_MAJOR(ctx.props.apiVersion),
                     VK_VERSION_MINOR(ctx.props.apiVersion));
        std::exit(1);
    }

    VkPhysicalDeviceDriverProperties driver{VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_DRIVER_PROPERTIES};
    VkPhysicalDeviceProperties2 p2{VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_PROPERTIES_2};
    ctx.props12 = VkPhysicalDeviceVulkan12Properties{VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_VULKAN_1_2_PROPERTIES};
    p2.pNext = &ctx.props12;
    ctx.props12.pNext = &driver;
    vkGetPhysicalDeviceProperties2(ctx.physical, &p2);
    ctx.props12.pNext = nullptr;
    ctx.api_version = ctx.props.apiVersion;
    ctx.timestamp_period = ctx.props.limits.timestampPeriod;
    ctx.driver_name = driver.driverName;
    ctx.driver_info = driver.driverInfo;

    const bool has_robustness2 =
        has_device_extension(ctx.physical, VK_EXT_ROBUSTNESS_2_EXTENSION_NAME);
    VkPhysicalDeviceRobustness2FeaturesEXT robustness2{
        VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_ROBUSTNESS_2_FEATURES_EXT};
    VkPhysicalDeviceFeatures2 f2{VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_FEATURES_2};
    ctx.features11 = VkPhysicalDeviceVulkan11Features{VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_VULKAN_1_1_FEATURES};
    ctx.features12 = VkPhysicalDeviceVulkan12Features{VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_VULKAN_1_2_FEATURES};
    f2.pNext = &ctx.features11;
    ctx.features11.pNext = &ctx.features12;
    ctx.features12.pNext = has_robustness2 ? &robustness2 : nullptr;
    vkGetPhysicalDeviceFeatures2(ctx.physical, &f2);
    ctx.features12.pNext = nullptr;
    ctx.features = f2.features;
    ctx.robustness2_supported = has_robustness2;
    ctx.robust_buffer_access2 =
        has_robustness2 && robustness2.robustBufferAccess2 == VK_TRUE;

    if (!ctx.features11.shaderDrawParameters) {
        std::fprintf(stderr, "shaderDrawParameters is not supported\n");
        std::exit(1);
    }
    if (!ctx.features12.shaderSampledImageArrayNonUniformIndexing) {
        std::fprintf(stderr, "shaderSampledImageArrayNonUniformIndexing is not supported\n");
        std::exit(1);
    }
    if (!ctx.features.multiDrawIndirect || !ctx.features.drawIndirectFirstInstance) {
        std::fprintf(stderr, "multiDrawIndirect/drawIndirectFirstInstance is not supported\n");
        std::exit(1);
    }

    uint32_t qcount = 0;
    vkGetPhysicalDeviceQueueFamilyProperties(ctx.physical, &qcount, nullptr);
    std::vector<VkQueueFamilyProperties> queues(qcount);
    vkGetPhysicalDeviceQueueFamilyProperties(ctx.physical, &qcount, queues.data());
    int qpick = -1;
    for (uint32_t i = 0; i < qcount; ++i) {
        if (queues[i].queueFlags & VK_QUEUE_GRAPHICS_BIT) {
            if (qpick < 0) qpick = static_cast<int>(i);
            if (queues[i].timestampValidBits > 0) {
                qpick = static_cast<int>(i);
                break;
            }
        }
    }
    if (qpick < 0) {
        std::fprintf(stderr, "no graphics queue\n");
        std::exit(1);
    }
    ctx.queue_family = static_cast<uint32_t>(qpick);
    ctx.timestamp_valid_bits = queues[ctx.queue_family].timestampValidBits;

    // Enable only what the comparison needs.  drawIndirectCount is queried and
    // printed but not used: plain indirect is the requested B path.
    VkPhysicalDeviceFeatures2 enabled2{VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_FEATURES_2};
    enabled2.features = {};
    // bine enables robustness by default (BB_ROBUSTNESS=0 is the experiment);
    // match it so the SSBO path is measured with the same bounds checks.
    enabled2.features.robustBufferAccess = ctx.features.robustBufferAccess;
    enabled2.features.multiDrawIndirect = VK_TRUE;
    enabled2.features.drawIndirectFirstInstance = VK_TRUE;
    VkPhysicalDeviceVulkan11Features enabled11{
        VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_VULKAN_1_1_FEATURES};
    VkPhysicalDeviceVulkan12Features enabled12{
        VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_VULKAN_1_2_FEATURES};
    enabled11.shaderDrawParameters = VK_TRUE;
    enabled12.shaderSampledImageArrayNonUniformIndexing = VK_TRUE;
    VkPhysicalDeviceRobustness2FeaturesEXT enabled_robustness2{
        VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_ROBUSTNESS_2_FEATURES_EXT};
    enabled_robustness2.robustBufferAccess2 =
        ctx.robust_buffer_access2 ? VK_TRUE : VK_FALSE;
    enabled2.pNext = &enabled11;
    enabled11.pNext = &enabled12;
    if (ctx.robustness2_supported) {
        enabled12.pNext = &enabled_robustness2;
    }

    VkDeviceCreateInfo dci{VK_STRUCTURE_TYPE_DEVICE_CREATE_INFO};
    dci.pNext = &enabled2;
    dci.queueCreateInfoCount = 1;
    VkDeviceQueueCreateInfo qci{VK_STRUCTURE_TYPE_DEVICE_QUEUE_CREATE_INFO};
    qci.queueFamilyIndex = ctx.queue_family;
    qci.queueCount = 1;
    float priority = 1.0f;
    qci.pQueuePriorities = &priority;
    dci.pQueueCreateInfos = &qci;
    const char* device_extensions[] = {VK_EXT_ROBUSTNESS_2_EXTENSION_NAME};
    if (ctx.robustness2_supported) {
        dci.enabledExtensionCount = 1;
        dci.ppEnabledExtensionNames = device_extensions;
    }
    VK_CHECK(vkCreateDevice(ctx.physical, &dci, nullptr, &ctx.device));
    vkGetDeviceQueue(ctx.device, ctx.queue_family, 0, &ctx.queue);

    VkCommandPoolCreateInfo cp{VK_STRUCTURE_TYPE_COMMAND_POOL_CREATE_INFO};
    cp.flags = VK_COMMAND_POOL_CREATE_RESET_COMMAND_BUFFER_BIT;
    cp.queueFamilyIndex = ctx.queue_family;
    VK_CHECK(vkCreateCommandPool(ctx.device, &cp, nullptr, &ctx.command_pool));

    VkFenceCreateInfo fi{VK_STRUCTURE_TYPE_FENCE_CREATE_INFO};
    VK_CHECK(vkCreateFence(ctx.device, &fi, nullptr, &ctx.fence));
}

void create_scene(Ctx& ctx, const Options& opt, Scene& scene,
                  const std::vector<float>& vertices,
                  const std::vector<uint32_t>& indices) {
    scene.draws = opt.draws;
    scene.tris = opt.tris;
    scene.width = opt.width;
    scene.height = opt.height;

    scene.vertex = create_buffer(
        ctx, VkDeviceSize(vertices.size()) * sizeof(float),
        VK_BUFFER_USAGE_VERTEX_BUFFER_BIT | VK_BUFFER_USAGE_STORAGE_BUFFER_BIT,
        VK_MEMORY_PROPERTY_DEVICE_LOCAL_BIT, false);
    upload_buffer(ctx, scene.vertex, vertices.data(), scene.vertex.size);

    scene.index = create_buffer(ctx, VkDeviceSize(indices.size()) * sizeof(uint32_t),
                                VK_BUFFER_USAGE_INDEX_BUFFER_BIT,
                                VK_MEMORY_PROPERTY_DEVICE_LOCAL_BIT, false);
    upload_buffer(ctx, scene.index, indices.data(), scene.index.size);

    create_textures(ctx, scene);
    create_render_target_impl(ctx, scene);

    VkQueryPoolCreateInfo qp{VK_STRUCTURE_TYPE_QUERY_POOL_CREATE_INFO};
    qp.queryType = VK_QUERY_TYPE_TIMESTAMP;
    qp.queryCount = 2;
    VK_CHECK(vkCreateQueryPool(ctx.device, &qp, nullptr, &scene.query_pool));

    VkCommandBufferAllocateInfo ai{VK_STRUCTURE_TYPE_COMMAND_BUFFER_ALLOCATE_INFO};
    ai.commandPool = ctx.command_pool;
    ai.level = VK_COMMAND_BUFFER_LEVEL_PRIMARY;
    ai.commandBufferCount = 2;
    VkCommandBuffer cmds[2]{};
    VK_CHECK(vkAllocateCommandBuffers(ctx.device, &ai, cmds));
    scene.cpu_cmd = cmds[0];
    scene.gpu_cmd = cmds[1];
}

void destroy_scene(Ctx& ctx, Scene& scene) {
    vkDeviceWaitIdle(ctx.device);
    if (scene.query_pool) vkDestroyQueryPool(ctx.device, scene.query_pool, nullptr);
    if (scene.framebuffer) vkDestroyFramebuffer(ctx.device, scene.framebuffer, nullptr);
    if (scene.render_pass) vkDestroyRenderPass(ctx.device, scene.render_pass, nullptr);
    if (scene.color_view) vkDestroyImageView(ctx.device, scene.color_view, nullptr);
    if (scene.color_image) vkDestroyImage(ctx.device, scene.color_image, nullptr);
    if (scene.color_memory) vkFreeMemory(ctx.device, scene.color_memory, nullptr);
    if (scene.depth_view) vkDestroyImageView(ctx.device, scene.depth_view, nullptr);
    if (scene.depth_image) vkDestroyImage(ctx.device, scene.depth_image, nullptr);
    if (scene.depth_memory) vkFreeMemory(ctx.device, scene.depth_memory, nullptr);
    for (auto& t : scene.textures) destroy_image(ctx, t);
    if (scene.sampler) vkDestroySampler(ctx.device, scene.sampler, nullptr);
    destroy_buffer(ctx, scene.vertex);
    destroy_buffer(ctx, scene.index);
    scene = Scene{};
}

void measure(Ctx& ctx, Scene& scene, VariantRes& res, const Options& opt) {
    // Command-buffer recording cost, no submission.
    std::vector<double> record_us;
    for (int i = 0; i < opt.cpu_iters; ++i) {
        VK_CHECK(vkResetCommandBuffer(scene.cpu_cmd, 0));
        VkCommandBufferBeginInfo bi{VK_STRUCTURE_TYPE_COMMAND_BUFFER_BEGIN_INFO};
        double t0 = now_us();
        VK_CHECK(vkBeginCommandBuffer(scene.cpu_cmd, &bi));
        record_frame(ctx, scene, res, scene.cpu_cmd);
        VK_CHECK(vkEndCommandBuffer(scene.cpu_cmd));
        double t1 = now_us();
        record_us.push_back(t1 - t0);
    }

    // B/C: per-frame upload of the per-draw table and indirect commands.
    std::vector<double> table_us;
    if (res.indirect_draw) {
        for (int i = 0; i < opt.cpu_iters; ++i) {
            double t0 = now_us();
            std::memcpy(res.table.mapped, res.table_source.data(), res.table_source.size());
            std::memcpy(res.indirect.mapped, res.indirect_source.data(),
                        res.indirect_source.size());
            flush_mapped(ctx, res.table, res.table.size);
            flush_mapped(ctx, res.indirect, res.indirect.size);
            double t1 = now_us();
            table_us.push_back(t1 - t0);
        }
    }

    // GPU timestamps: record once, then submit warmup + measured frames.
    VK_CHECK(vkResetCommandBuffer(scene.gpu_cmd, 0));
    VkCommandBufferBeginInfo bi{VK_STRUCTURE_TYPE_COMMAND_BUFFER_BEGIN_INFO};
    VK_CHECK(vkBeginCommandBuffer(scene.gpu_cmd, &bi));
    record_frame(ctx, scene, res, scene.gpu_cmd);
    VK_CHECK(vkEndCommandBuffer(scene.gpu_cmd));

    std::vector<double> gpu_ms;
    if (ctx.timestamp_valid_bits > 0 && ctx.timestamp_period > 0.0f) {
        for (int i = 0; i < opt.warmup; ++i) submit_and_wait(ctx, scene.gpu_cmd);
        for (int i = 0; i < opt.gpu_frames; ++i) {
            submit_and_wait(ctx, scene.gpu_cmd);
            gpu_ms.push_back(read_gpu_ms(ctx, scene));
        }
    }

    // The first recording/upload walks fresh pages and grows the command
    // buffer; it is a warm-up, not the steady-state cost.
    if (record_us.size() > 1) record_us.erase(record_us.begin());
    if (table_us.size() > 1) table_us.erase(table_us.begin());

    auto per_draw = [&](const std::vector<double>& v) {
        std::vector<double> out;
        out.reserve(v.size());
        for (double x : v) out.push_back(x / scene.draws);
        return out;
    };
    std::vector<double> rec = per_draw(record_us);
    std::vector<double> tab = per_draw(table_us);
    double rec_med = median(rec);
    double tab_med = median(tab);
    double gpu_med = median(gpu_ms);
    double cpu_total = rec_med + (res.indirect_draw ? tab_med : 0.0);

    const char* vname = res.name == 'A' ? "A" : (res.name == 'B' ? "B" : "C");
    std::printf("RESULT variant=%s draws=%d tris=%d width=%d height=%d "
                "record_us_per_draw=%.4f record_min=%.4f record_max=%.4f "
                "table_us_per_draw=%.4f table_min=%.4f table_max=%.4f "
                "cpu_total_us_per_draw=%.4f gpu_ms=%.4f gpu_min=%.4f gpu_max=%.4f "
                "gpu_frames=%zu device=\"%s\"\n",
                vname, scene.draws, scene.tris, scene.width, scene.height, rec_med,
                *std::min_element(rec.begin(), rec.end()),
                *std::max_element(rec.begin(), rec.end()), tab_med,
                tab.empty() ? 0.0 : *std::min_element(tab.begin(), tab.end()),
                tab.empty() ? 0.0 : *std::max_element(tab.begin(), tab.end()), cpu_total,
                gpu_med, gpu_ms.empty() ? 0.0 : *std::min_element(gpu_ms.begin(), gpu_ms.end()),
                gpu_ms.empty() ? 0.0 : *std::max_element(gpu_ms.begin(), gpu_ms.end()),
                gpu_ms.size(), ctx.device_name.c_str());

    if (!opt.json_path.empty()) {
        std::ofstream out(opt.json_path, std::ios::app);
        out << "{\"variant\":\"" << vname << "\",\"draws\":" << scene.draws
            << ",\"tris\":" << scene.tris << ",\"width\":" << scene.width
            << ",\"height\":" << scene.height
            << ",\"record_us_per_draw\":" << rec_med
            << ",\"table_us_per_draw\":" << tab_med
            << ",\"cpu_total_us_per_draw\":" << cpu_total
            << ",\"gpu_ms\":" << gpu_med
            << ",\"gpu_min_ms\":" << (gpu_ms.empty() ? 0.0 : *std::min_element(gpu_ms.begin(), gpu_ms.end()))
            << ",\"gpu_max_ms\":" << (gpu_ms.empty() ? 0.0 : *std::max_element(gpu_ms.begin(), gpu_ms.end()))
            << ",\"device\":\"" << ctx.device_name << "\"}\n";
    }
}

Options parse_options(int argc, char** argv) {
    Options opt;
    for (int i = 1; i < argc; ++i) {
        std::string arg = argv[i];
        auto next = [&](const char* name) -> std::string {
            if (i + 1 >= argc) {
                std::fprintf(stderr, "%s needs a value\n", name);
                std::exit(1);
            }
            return argv[++i];
        };
        if (arg == "--variant") opt.variants = next("--variant");
        else if (arg == "--draws") opt.draws = std::atoi(next("--draws").c_str());
        else if (arg == "--tris") opt.tris = std::atoi(next("--tris").c_str());
        else if (arg == "--width") opt.width = std::atoi(next("--width").c_str());
        else if (arg == "--height") opt.height = std::atoi(next("--height").c_str());
        else if (arg == "--cpu-iters") opt.cpu_iters = std::atoi(next("--cpu-iters").c_str());
        else if (arg == "--gpu-frames") opt.gpu_frames = std::atoi(next("--gpu-frames").c_str());
        else if (arg == "--warmup") opt.warmup = std::atoi(next("--warmup").c_str());
        else if (arg == "--gpu-index") opt.gpu_index = std::atoi(next("--gpu-index").c_str());
        else if (arg == "--shader-dir") opt.shader_dir = next("--shader-dir");
        else if (arg == "--json") opt.json_path = next("--json");
        else if (arg == "--limits-only") opt.limits_only = true;
        else if (arg == "--help" || arg == "-h") {
            std::printf("usage: %s [--variant ABC] [--draws N] [--tris K] [--width W] "
                        "[--height H] [--cpu-iters N] [--gpu-frames N] [--warmup N] "
                        "[--gpu-index N] [--shader-dir DIR] [--json FILE] [--limits-only]\n",
                        argv[0]);
            std::exit(0);
        } else {
            std::fprintf(stderr, "unknown option %s\n", arg.c_str());
            std::exit(1);
        }
    }
    if (opt.shader_dir.empty()) {
        std::filesystem::path exe = std::filesystem::absolute(argv[0]);
        opt.shader_dir = (exe.parent_path() / "shaders").string();
    }
    return opt;
}

}  // namespace

int main(int argc, char** argv) {
    Options opt = parse_options(argc, argv);
    if (opt.draws <= 0 || opt.tris <= 0 || opt.width <= 0 || opt.height <= 0) {
        std::fprintf(stderr, "bad scene size\n");
        return 1;
    }

    Ctx ctx;
    VkApplicationInfo app{VK_STRUCTURE_TYPE_APPLICATION_INFO};
    app.pApplicationName = "mdi_bench";
    app.applicationVersion = 1;
    app.pEngineName = "bine";
    app.engineVersion = 1;
    app.apiVersion = VK_API_VERSION_1_2;
    VkInstanceCreateInfo ici{VK_STRUCTURE_TYPE_INSTANCE_CREATE_INFO};
    ici.pApplicationInfo = &app;
    VK_CHECK(vkCreateInstance(&ici, nullptr, &ctx.instance));

    create_device(ctx, opt);
    check_device_extensions(ctx);
    print_limits(ctx);
    if (opt.limits_only) {
        vkDestroyDevice(ctx.device, nullptr);
        vkDestroyInstance(ctx.instance, nullptr);
        return 0;
    }

    Scene scene;
    std::vector<float> vertices;
    std::vector<uint32_t> indices;
    std::vector<uint8_t> constants;
    generate_scene_data(opt, scene, vertices, indices, constants);
    create_scene(ctx, opt, scene, vertices, indices);

    for (char v : opt.variants) {
        if (v == 'a') v = 'A';
        if (v == 'b') v = 'B';
        if (v == 'c') v = 'C';
        if (v != 'A' && v != 'B' && v != 'C') {
            std::fprintf(stderr, "unknown variant %c\n", v);
            return 1;
        }
        VariantRes res;
        if (v == 'A') {
            create_variant_a(ctx, scene, res, opt, constants);
        } else {
            create_variant_bc(ctx, scene, res, opt, v == 'C', constants);
        }
        measure(ctx, scene, res, opt);
        destroy_variant(ctx, res);
    }

    destroy_scene(ctx, scene);
    vkDestroyFence(ctx.device, ctx.fence, nullptr);
    vkDestroyCommandPool(ctx.device, ctx.command_pool, nullptr);
    vkDestroyDevice(ctx.device, nullptr);
    vkDestroyInstance(ctx.instance, nullptr);
    return 0;
}
