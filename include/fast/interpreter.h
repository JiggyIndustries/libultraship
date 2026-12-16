#pragma once

#include <stdbool.h>
#include <stdint.h>
#include <unordered_map>
#include <map>
#include <list>
#include <cstddef>
#include <vector>
#include <stack>
#include <string>
#include <string_view>
#include <array>
#include <atomic>
#include <condition_variable>
#include <functional>
#include <memory>
#include <mutex>
#include <span>
#include <thread>

#include "fast/lus_gbi.h"
#include "fast/types.h"
#include "fast/ucodehandlers.h"
#include "backends/gfx_rendering_api.h"
#include "fast/debug/GfxDebugger.h"

#include "fast/resource/type/Texture.h"
#include "ship/resource/Resource.h"

// TODO figure out why changing these to 640x480 makes the game only render in a quarter of the window
#define SCREEN_WIDTH 320
#define SCREEN_HEIGHT 240

#include <stdint.h>
#include <stdbool.h>

#ifdef __cplusplus
#include <compare>
#endif

/*enum {
    CC_0,
    CC_TEXEL0,
    CC_TEXEL1,
    CC_PRIM,
    CC_SHADE,
    CC_ENV,
    CC_TEXEL0A,
    CC_LOD
};*/

enum {
    SHADER_0,
    SHADER_INPUT_1,
    SHADER_INPUT_2,
    SHADER_INPUT_3,
    SHADER_INPUT_4,
    SHADER_INPUT_5,
    SHADER_INPUT_6,
    SHADER_INPUT_7,
    SHADER_TEXEL0,
    SHADER_TEXEL0A,
    SHADER_TEXEL1,
    SHADER_TEXEL1A,
    SHADER_1,
    SHADER_COMBINED,
    SHADER_NOISE,
    SHADER_LOD_FRAC
};

#ifdef __cplusplus
enum class ShaderOpts {
    ALPHA,
    FOG,
    TEXTURE_EDGE,
    NOISE,
    _2CYC,
    ALPHA_THRESHOLD,
    INVISIBLE,
    GRAYSCALE,
    TEXEL0_CLAMP_S,
    TEXEL0_CLAMP_T,
    TEXEL1_CLAMP_S,
    TEXEL1_CLAMP_T,
    TEXEL0_MASK,
    TEXEL1_MASK,
    TEXEL0_BLEND,
    TEXEL1_BLEND,
    PRIM_DEPTH,
    MIP_LOD,        // TEXEL1 is TEXEL0's next mip level
    FB_INTENSITY,   // TEXEL0 is a framebuffer read through an 8-bit I or CI tile: its red is its alpha too
    TEXEL0_LAYERED, // the texture is a layer of an array
    TEXEL1_LAYERED,
    PRISM_SHADER, // 16-bit width
    MAX
};

#define SHADER_OPT(opt) ((uint64_t)(1 << static_cast<int>(ShaderOpts::opt)))
#endif

struct ColorCombinerKey {
    uint64_t combine_mode;
    uint64_t options;
    uint64_t shader_id;

#ifdef __cplusplus
    auto operator<=>(const ColorCombinerKey&) const = default;
#endif
};

#define SHADER_MAX_TEXTURES 6
#define SHADER_FIRST_TEXTURE 0
#define SHADER_FIRST_MASK_TEXTURE 2
#define SHADER_FIRST_REPLACEMENT_TEXTURE 4

struct CCFeatures {
    int c[2][2][4];
    bool opt_alpha;
    bool opt_fog;
    bool opt_texture_edge;
    bool opt_noise;
    bool opt_2cyc;
    bool opt_alpha_threshold;
    bool opt_invisible;
    bool opt_grayscale;
    bool opt_prim_depth;
    bool opt_mip_lod;
    bool opt_fb_intensity;
    bool usedTextures[2];
    bool used_masks[2];
    bool used_blend[2];
    bool clamp[2][2];
    bool layered[2];
    int numInputs;
    bool do_single[2][2];
    bool do_multiply[2][2];
    bool do_mix[2][2];
    bool color_alpha_same[2];
    int16_t shader_id;
};

void gfx_cc_get_features(uint64_t shader_id0, uint64_t shader_id1, struct CCFeatures* cc_features);

union Gfx;

namespace Fast {

class GfxRenderingAPI;
class GfxWindowBackend;

constexpr size_t MAX_SEGMENT_POINTERS = 16;
constexpr int MAX_OPEN_BATCHES = 32;
constexpr size_t MAX_BATCH_VERTICES = 8192;
constexpr size_t MAX_BATCH_INDICES = 24576;
constexpr uint32_t NO_TEXTURE = UINT32_MAX;
constexpr uint32_t LAYERED_BINDING = 0x80000000;
constexpr uint32_t FRAMEBUFFER_BINDING = 0x40000000;
constexpr uint32_t NOT_SHADED = UINT32_MAX;
constexpr uint32_t NO_TRANSFORM = UINT32_MAX;
constexpr size_t SHADER_ID_SHIFT = static_cast<size_t>(ShaderOpts::PRISM_SHADER);
constexpr int16_t ShaderIdUnmask(uint64_t id) {
    return (id >> SHADER_ID_SHIFT) & 0xFFFF;
}

struct GfxExecStack {
    // This is a dlist stack used to handle dlist calls.
    std::stack<F3DGfx*> cmd_stack = {};
    // This is also a dlist stack but a std::vector is used to make it possible
    // to iterate on the elements.
    // The purpose of this is to identify an instruction at a poin in time
    // which would not be possible with just a F3DGfx* because a dlist can be called multiple times
    // what we do instead is store the call path that leads to the instruction (including branches)
    std::vector<const F3DGfx*> gfx_path = {};
    struct CodeDisp {
        const char* file;
        int line;
    };
    // stack for OpenDisp/CloseDisps
    std::vector<CodeDisp> disp_stack{};

    void start(F3DGfx* dlist);
    void stop();
    F3DGfx*& currCmd();
    void openDisp(const char* file, int line);
    void closeDisp();
    const std::vector<CodeDisp>& getDisp() const;
    void branch(F3DGfx* caller);
    void call(F3DGfx* caller, F3DGfx* callee);
    F3DGfx* ret();
};

struct XYWidthHeight {
    int16_t x, y;
    uint32_t width, height;

    bool operator==(const XYWidthHeight&) const noexcept = default;
};

struct GfxDimensions {
    float internal_mul;
    uint32_t width, height;
    float aspect_ratio;
};

struct TextureSampler {
    bool layered;
    bool linear_filter;
    uint8_t cms, cmt;

    bool operator==(const TextureSampler&) const noexcept = default;
};

struct TextureCacheKey {
    const uint8_t* texture_addr;
    const uint8_t* palette_addrs[2];
    uint8_t fmt, siz;
    uint8_t palette_index;
    uint32_t size_bytes;
    uint8_t mip_levels;
    TextureSampler sampler; // empty for a texture outside an array, whose sampler can change

    bool operator==(const TextureCacheKey&) const noexcept = default;

    struct Hasher {
        size_t operator()(const TextureCacheKey& key) const noexcept {
            uintptr_t addr = (uintptr_t)key.texture_addr;
            return (size_t)(addr ^ (addr >> 5));
        }
    };
};

typedef std::unordered_map<TextureCacheKey, struct TextureCacheValue, TextureCacheKey::Hasher> TextureCacheMap;
typedef std::pair<const TextureCacheKey, struct TextureCacheValue> TextureCacheNode;

struct TextureCacheValue {
    uint32_t texture_id;

    std::list<struct TextureCacheMapIter>::iterator lru_location;
};

struct TextureCacheMapIter {
    TextureCacheMap::iterator it;
};

struct RGBA {
    uint8_t r, g, b, a;
};

struct VertexSource {
    int16_t position[3];
    uint32_t transform; // in the pass's transforms, or NO_TRANSFORM for a rectangle's corner
};

struct LoadedVertex {
    VertexSource source;
    struct RGBA color;
    float u, v;
    uint32_t emitted; // the mEmitSerial that index is from
    uint16_t index;
    bool changes;         // moving, shaded or both
    uint32_t shaded;      // in the pass's shadedVertices, or NOT_SHADED
    const F3DVtx* moving; // where the position is, or null
    float corner[4];      // of a rectangle, in clip space
};

struct RawTexMetadata {
    uint16_t width, height;
    float h_byte_scale = 1, v_pixel_scale = 1;
    std::shared_ptr<Fast::Texture> resource;
    Fast::TextureType type;
};

#define MAX_LIGHTS 32
#define MAX_VERTICES 64
// F3DEX2 pushes into the task's 1 KB dram stack (SP_DRAM_STACK_SIZE8): 16 matrices, plus the current one
#define MAX_MATRIX_STACK_SIZE 17

struct RSP {
    float modelview_matrix_stack[MAX_MATRIX_STACK_SIZE][4][4];
    uint8_t modelview_matrix_stack_size;

    float MP_matrix[4][4];
    float P_matrix[4][4];

    F3DLight_t lookat[2];
    F3DLight current_lights[MAX_LIGHTS + 1];
    float current_lights_coeffs[MAX_LIGHTS][3];
    float current_lookat_coeffs[2][3]; // lookat_x, lookat_y
    uint8_t current_num_lights;        // includes ambient light
    bool lights_changed;

    uint32_t geometry_mode;
    int16_t fog_mul, fog_offset;

    uint32_t extra_geometry_mode;

    struct {
        // U0.16
        uint16_t s, t;
    } texture_scaling_factor;

    uint8_t texture_level; // gsSPTexture's highest mip level

    struct LoadedVertex loaded_vertices[MAX_VERTICES + 4];
};

struct RDP {
    const uint8_t* palettes[2];
    // Original DRAM source address of the most recent TLUT load per palette half.
    // Used in texture cache keys instead of palettes[] (which always points to staging).
    const uint8_t* palette_dram_addr[2];
    // CI4 palette staging buffer: N64 TMEM holds up to 16 CI4 palettes (16 entries x 2 bytes each = 32 bytes per
    // palette). palettes[0] covers indices 0-7 (256 bytes), palettes[1] covers 8-15 (256 bytes). GfxDpLoadTlut copies
    // TLUT data here at the correct offset so multi-palette CI4 models work.
    uint8_t palette_staging[2][256];
    struct {
        const uint8_t* addr;
        uint8_t siz;
        uint32_t width;
        uint32_t tex_flags;
        struct RawTexMetadata raw_tex_metadata;
    } texture_to_load;
    struct {
        const uint8_t* addr;
        uint32_t orig_size_bytes;
        uint32_t size_bytes;
        uint32_t full_image_line_size_bytes;
        uint32_t line_size_bytes;
        uint32_t tex_flags;
        struct RawTexMetadata raw_tex_metadata;
        bool masked;
        bool blended;
        // A tile loaded out of a registered framebuffer (mFbTextures): which one, and the tile's origin in it.
        bool fb_tile;
        int fb_id;
        uint32_t fb_x, fb_y;
    } loaded_texture[2];
    struct {
        uint8_t fmt;
        uint8_t siz;
        uint8_t cms, cmt;
        uint8_t masks, maskt; // mask exponents from SetTile; 2^mask is the WRAP/MIRROR period
        uint8_t shifts, shiftt;
        float uls, ult, lrs, lrt;
        uint16_t tmem; // 0-511, in 64-bit word units
        uint32_t line_size_bytes;
        uint8_t palette;
        uint8_t tmem_index; // 0 or 1 for offset 0 kB or offset 2 kB, respectively
    } texture_tile[8];
    bool textures_changed[2];

    static constexpr size_t TMEM_JOURNAL_SIZE = 32;
    struct TmemLoadEntry {
        uint16_t tmem_word;
        uint16_t size_words;
        const uint8_t* dram_addr;
        uint32_t data_bytes;
        bool linear;
        bool replaced;
    } tmem_loads[TMEM_JOURNAL_SIZE];
    uint8_t tmem_load_head;

    uint8_t first_tile_index;

    uint32_t other_mode_l, other_mode_h;
    uint64_t combine_mode;
    bool grayscale;

    uint8_t prim_lod_fraction;
    uint8_t prim_lod_min;
    uint16_t prim_depth;
    struct RGBA env_color, prim_color, fog_color, blend_color, fill_color, grayscale_color;

    // Chroma key parameters (G_SETKEYR / G_SETKEYGB)
    struct RGBA key_center;
    struct RGBA key_scale;
    int16_t convert_k[6]; // YUV convert coefficients (G_SETCONVERT) — K0-K5

    struct XYWidthHeight viewport, scissor;
    struct XYWidthHeight viewport_game, scissor_game; // the game's values, in screen coordinates
    void* z_buf_address;
    void* color_image_address;
};

typedef enum Attribute {
    MTX_PROJECTION,
    MTX_LOAD,
    MTX_PUSH,
    MTX_NOPUSH,
    CULL_FRONT,
    CULL_BACK,
    CULL_BOTH,
    MV_VIEWPORT,
    MV_LIGHT,
} Attribute;

extern GfxExecStack g_exec_stack;

struct GfxTextureCache {
    TextureCacheMap map;
    std::list<TextureCacheMapIter> lru;
    std::vector<uint32_t> free_texture_ids[2]; // [layered]
};

struct ColorCombiner {
    uint64_t shader_id0;
    uint64_t shader_id1;
    bool usedTextures[2];
    struct ShaderProgram* prg[64]; // bits 0 to 3 clamped axes, 4 and 5 layered textures
    uint8_t shader_input_mapping[2][7];
};

struct RenderingState {
    uint8_t depth_test_and_mask; // 1: depth test, 2: depth mask
    bool decal_mode;
    bool alpha_blend;
    struct XYWidthHeight viewport, scissor;
    struct ShaderProgram* mShaderProgram;
};

struct VertexAxis {
    float scale, offset;                    // coordinate * scale + offset
    float texels, origin, period, perTexel; // of a wrapping framebuffer tile. period is 0 without one
};

struct VertexUv {
    uint8_t at;
    VertexAxis u, v;
};

enum class ShadeSource : uint8_t { Vertex, Lod };

struct VertexShade {
    uint8_t at;
    ShadeSource source;
    uint32_t mask; // the bytes of the color that take the source's
};

// What UpdateDrawSetup works out for EmitTriangle. vertex has the floats every triangle shares, after the position.
struct DrawSetup {
    bool is_rect;
    bool hidden;       // both sides are culled
    bool keeps, turns; // triangles are drawn as they are, turned around, or both
    bool wraps;
    bool lod;
    uint8_t numFloats, numUvs, numShades;
    VertexUv uvs[2];
    VertexShade shades[16];
    float vertex[40];
};

struct BatchState {
    struct ShaderProgram* prg;
    uint32_t bindings[SHADER_MAX_TEXTURES]; // a texture's id, the array it is in, a framebuffer or NO_TEXTURE
    TextureSampler samplers[SHADER_MAX_TEXTURES];
    struct XYWidthHeight viewport, scissor;
    uint8_t depth_test_and_mask;
    bool decal_mode;
    bool alpha_blend;
    float primDepth, alphaThreshold; // negative when the shader reads neither
    float lodParams[4];
    float lodMax; // 0 without mipmaps

    bool operator==(const BatchState&) const noexcept = default;
};

struct TriangleBatch {
    BatchState state;
    uint32_t textures[SHADER_MAX_TEXTURES]; // one for each binding that is a texture or an array
    GfxClipParameters clip;
    size_t numFloats; // after a vertex's position
    size_t numVertices, numIndices;
    size_t vertexRoom, indexRoom;
    std::vector<VertexSource> sources;
    std::vector<float> floats;
    std::vector<uint16_t> indices;
    std::vector<std::array<float, 4>> corners; // the positions of rectangles, by VertexSource::position[0]

    bool inView; // set for each Draw by WriteVertices, with the two below
    std::vector<float> vertices;
    std::vector<uint16_t> nearIndices; // what is left of indices when some of it is beyond the far plane
};

struct Transform {
    float m[4][4];
};

// A matrix command of the list, for Draw to run again with replacements
struct MatrixStep {
    enum class Kind : uint8_t { Load, Pop, Transform, Shade } kind;
    bool projection, load, push; // Load
    uint32_t count;              // Pop
    float fitX;                  // Transform
    const int32_t* addr;         // Load
    float matrix[4][4];          // Load, when nothing replaces it
};

// Vertices with lighting or fog, whose colors and texture coordinates depend on the matrices
struct ShadedLoad {
    const F3DVtx* moving;
    uint32_t first, count;
    uint32_t geometry_mode;
    int16_t fog_mul, fog_offset;
    uint16_t scaleS, scaleT;
    uint8_t numLights;
    F3DLight_t lookat[2];
    F3DLight lights[MAX_LIGHTS + 1];
};

struct ShadedEmit {
    uint32_t shaded, setup;
    TriangleBatch* batch;
    uint16_t vertex;
};

struct MovingEmit {
    const F3DVtx* from;
    TriangleBatch* batch;
    uint16_t vertex;
};

// A texture rectangle's corners for one Draw, in its command's units
struct MovedRectangle {
    const void* cmd;
    int32_t ulx, uly, lrx, lry;
};

struct DrawnRectangle {
    MovedRectangle command; // its cmd is null unless it is a texture rectangle
    int16_t uls, ult, dsdx, dtdy;
    bool flip;
    uint32_t setup; // in the pass's setups
    int32_t ulx, uly, lrx, lry;
    uint32_t halfWidth, halfHeight;
    bool fitted;
    float gameAspectRatio, aspectRatio;
    TriangleBatch* batch;
    uint16_t corners[4]; // in the batch: upper left, lower left, lower right, upper right
};

struct FramebufferStep {
    size_t batch; // the one it comes before
    std::function<void()> run;
};

struct RecordedPass {
    std::vector<std::span<const std::byte>> movingVertices; // set before Record: positions that change between Draws

    std::vector<std::unique_ptr<TriangleBatch>> batches;
    size_t numBatches = 0;
    std::vector<FramebufferStep> framebufferSteps;
    std::vector<Transform> transforms; // model to clip space
    std::vector<MatrixStep> matrixSteps;
    std::vector<ShadedLoad> shadedLoads;
    std::vector<F3DVtx> shadedSources;
    std::vector<LoadedVertex> shadedVertices;
    std::vector<ShadedEmit> shadedEmits;
    std::vector<MovingEmit> movingEmits;
    std::vector<DrawnRectangle> rectangles;
    std::vector<DrawSetup> setups;  // of shaded vertices and rectangles
    uint32_t shaderCacheClears = 0; // the mShaderCacheClears when its programs were looked up
};

struct FBInfo {
    uint32_t orig_width, orig_height;       // Original shape
    uint32_t applied_width, applied_height; // Up-scaled for the viewport
    uint32_t native_width, native_height;   // Max "native" size of the screen, used for up-scaling
    bool resize;                            // Scale to match the viewport
    bool forceFixedAspect;                  // Preserve aspect ratio even if resize is true
    bool gameDepth;                         // Shares the game's depth buffer, size and fit. orig is the whole screen
    int resolvedFb;                         // A gameDepth framebuffer's resolved copy, read while it is multisampled
};

struct MaskedTextureEntry {
    uint8_t* mask;
    uint8_t* replacementData;
};

class Interpreter {
  public:
    Interpreter();
    ~Interpreter();

    void Init(GfxWindowBackend* wapi, class GfxRenderingAPI* rapi, const char* game_name, bool start_in_fullscreen,
              uint32_t width, uint32_t height, uint32_t posX, uint32_t posY);
    void Destroy();
    void SetGfxDebugger(std::shared_ptr<GfxDebugger> debugger);
    std::shared_ptr<GfxDebugger> GetGfxDebugger() const;
    void GetDimensions(uint32_t* width, uint32_t* height, int32_t* posX, int32_t* posY);
    GfxRenderingAPI* GetCurrentRenderingAPI();
    void StartFrame();
    void RunGuiOnly();
    void Run(Gfx* commands, const std::unordered_map<Mtx*, MtxF>& mtx_replacements);
    void Record(Gfx* commands, const std::unordered_map<Mtx*, MtxF>& mtx_replacements, RecordedPass& pass);
    bool Draw(RecordedPass& pass, const std::unordered_map<Mtx*, MtxF>& mtx_replacements,
              std::span<const MovedRectangle> rectangles);
    void SetDrawThread(std::function<void(const std::function<void()>&)> run);
    void EndFrame();
    void HandleWindowEvents();
    bool IsFrameReady();
    bool ViewportMatchesRendererResolution();
    int GetTargetFps();
    void SetTargetFps(int fps);
    void SetMaxFrameLatency(int latency);
    int CreateFrameBuffer(uint32_t width, uint32_t height, uint32_t native_width, uint32_t native_height,
                          uint8_t resize, bool forceFixedAspect = false, bool gameDepth = false);
    void SetFrameBuffer(int fb, float noiseScale);
    void EndGameDepthFrameBuffer();
    int FrameBufferToSample(int fb);
    void CopyFrameBuffer(int fb_dst_id, int fb_src_id, bool copyOnce, bool* hasCopiedPtr);
    void ResetFrameBuffer();
    void AdjustPixelDepthCoordinates(float& x, float& y);
    void GetPixelDepthPrepare(float x, float y);
    uint16_t GetPixelDepth(float x, float y);
    void RegisterBlendedTexture(const char* name, uint8_t* mask, uint8_t* replacement);
    void UnregisterBlendedTexture(const char* name);

    // Register a CPU address as a mirror of a GPU framebuffer texture.
    // When ImportTexture encounters this address, it uses SelectTextureFb instead
    // of reading from CPU memory — giving full GPU resolution with no readback.
    void RegisterFbTexture(const void* cpuAddr, int fbId);
    void UnregisterFbTexture(const void* cpuAddr);

    void SetNativeDimensions(float width, float height);
    void SetResolutionMultiplier(float multiplier);
    void SetMsaaLevel(uint32_t level);
    void GetCurDimensions(uint32_t* width, uint32_t* height);

    // private: TODO make these private
    void Flush();
    void OnDrawThread(const std::function<void()>& call);
    ShaderProgram* LookupOrCreateShaderProgram(uint64_t id0, uint64_t id1);
    ColorCombiner* LookupOrCreateColorCombiner(const ColorCombinerKey& key);
    void ShaderCacheClear();
    void TextureCacheClear();
    void ClearTextures();
    void RetireTexture(uint32_t id, bool layered);
    std::shared_ptr<Ship::IResource> ResolveResourceCached(const char* path);
    bool TextureCacheLookup(int i, const TextureCacheKey& key);
    void TextureCacheAdd(int i, const TextureCacheKey& key);
    void TextureCacheDelete(const uint8_t* origAddr);
    void ImportTextureRgba16(int tile, bool importReplacement);
    void ImportTextureRgba32(int tile, bool importReplacement);
    void ImportTextureIA4(int tile, bool importReplacement);
    void ImportTextureIA8(int tile, bool importReplacement);
    void ImportTextureIA16(int tile, bool importReplacement);
    void ImportTextureI4(int tile, bool importReplacement);
    void ImportTextureI8(int tile, bool importReplacement);
    void ImportTextureCi4(int tile, bool importReplacement);
    void ImportTextureCi8(int tile, bool importReplacement);
    void ImportTextureRaw(int tile, bool importReplacement);
    void ImportTextureImg(int tile, bool importReplacement);
    const RDP::TmemLoadEntry* FindTmemLoad(uint16_t tmemWord) const;
    uint8_t DetectMipChain(uint32_t baseTile) const;
    void UploadBaseTexture(const uint8_t* rgba32Buf, uint32_t width, uint32_t height);
    void UploadMipChain(uint32_t baseTile, uint32_t baseWidth, uint32_t baseHeight);
    void ImportTexture(int i, int tile, bool importReplacement);
    void DecodeTexture(int tile, uint32_t tmemIndex, uint32_t texFlags, bool importReplacement);
    void ImportTextureMask(int i, int tile);
    void UploadTextureMask(int tile, const uint8_t* mask);
    static void CalculateNormalDir(const RSP& rsp, const F3DLight_t*, float coeffs[3]);
    // Opt-in memoization of OTR texture-path resolution, keyed by display-list
    // pointer and dropped with the texture cache. Safe for ports whose display
    // lists carry stable path pointers; off by default.
    void SetResolvedResourceCacheEnabled(bool enabled);
    void SetMipmapsEnabled(bool enabled);

    void GfxSpMatrix(uint8_t params, const int32_t* addr);
    static void LoadMatrix(RSP& rsp, const MatrixStep& step, const float matrix[4][4]);
    void GfxSpPopMatrix(uint32_t count);
    static void PopMatrix(RSP& rsp, uint32_t count);
    uint32_t CurrentTransform();
    static void AddTransform(const RSP& rsp, float fitX, std::vector<Transform>& transforms);
    void GfxSpVertex(size_t numVertices, size_t destIndex, const F3DVtx* vertices);
    bool AreMoving(const F3DVtx* vertices) const;
    void KeepShadedLoad(size_t numVertices, const F3DVtx* vertices, bool moving);
    static void ShadeVertices(RSP& rsp, size_t numVertices, LoadedVertex* to, const F3DVtx* vertices);
    void GetClipPosition(const LoadedVertex& vertex, float clip[4]) const;
    void GfxSpModifyVertex(uint16_t vtxIdx, uint8_t where, uint32_t val);
    void GfxSpTri1(uint8_t vtx1Idx, uint8_t vtx2Idx, uint8_t vtx3Idx, bool isRect);
    void UpdateDrawSetup(bool isRect);
    void EmitTriangle(LoadedVertex* const vertices[3]);
    uint16_t EmitVertex(TriangleBatch& batch, const LoadedVertex& vertex);
    void EmitAlteredTriangle(TriangleBatch& batch, LoadedVertex* const vertices[3]);
    void SelectBatch(const BatchState& state, const uint32_t textures[SHADER_MAX_TEXTURES], bool anyOrder);
    void ChangeFramebuffer(std::function<void()> change);
    void SetTarget(int fb, float noiseScale);
    void MovePass(RecordedPass& pass, const std::unordered_map<Mtx*, MtxF>& mtx_replacements,
                  std::span<const MovedRectangle> rectangles);
    void DrawPass(RecordedPass& pass, const std::function<void()>& move);
    void DrawBatches(RecordedPass& pass, size_t first, bool start, const std::function<void()>& move);
    bool DrawRunSoFar();
    void WritePasses();
    static void WriteVertices(const RecordedPass& pass, TriangleBatch& batch);
    void DrawBatch(const TriangleBatch& batch);
    void StartDrawToFramebuffer(int fb, float noiseScale);
    void StartPass();
    void EndPass();
    bool CanLayerTexture(int slot, uint32_t tile) const;
    void GfxSpGeometryMode(uint32_t clear, uint32_t set);
    void GfxSpExtraGeometryMode(uint32_t clear, uint32_t set);
    void GfxSpMovememF3dex2(uint8_t index, uint8_t offset, const void* data);
    void GfxSpMovememF3d(uint8_t index, uint8_t offset, const void* data);
    void GfxSpMovewordF3dex2(uint8_t index, uint16_t offset, uintptr_t data);
    void GfxSpMovewordF3d(uint8_t index, uint16_t offset, uintptr_t data);
    void GfxSpTexture(uint16_t sc, uint16_t tc, uint8_t level, uint8_t tile, uint8_t on);
    void GfxDpSetScissor(uint32_t mode, uint32_t ulx, uint32_t uly, uint32_t lrx, uint32_t lry);
    void GfxDpSetTextureImage(uint32_t format, uint32_t size, uint32_t width, const char* texPath, uint32_t texFlags,
                              RawTexMetadata rawTexMetdata, const void* addr);
    void GfxDpSetTile(uint8_t fmt, uint32_t siz, uint32_t line, uint32_t tmem, uint8_t tile, uint32_t palette,
                      uint32_t cmt, uint32_t maskt, uint32_t shiftt, uint32_t cms, uint32_t masks, uint32_t shifts);
    void GfxDpSetTileSize(uint8_t tile, uint16_t uls, uint16_t ult, uint16_t lrs, uint16_t lrt);
    void GfxDpLoadTlut(uint8_t tile, uint32_t high_index);
    void GfxDpLoadBlock(uint8_t tile, uint32_t uls, uint32_t ult, uint32_t lrs, uint32_t dxt);
    void GfxDpLoadTile(uint8_t tile, uint32_t uls, uint32_t ult, uint32_t lrs, uint32_t lrt);
    void GfxDpSetCombineMode(uint32_t rgb, uint32_t alpha, uint32_t rgb_cyc2, uint32_t alpha_cyc2);
    void GfxDpSetGrayscaleColor(uint8_t r, uint8_t g, uint8_t b, uint8_t a);
    void GfxDpSetEnvColor(uint8_t r, uint8_t g, uint8_t b, uint8_t a);
    void GfxDpSetPrimColor(uint8_t m, uint8_t r, uint8_t l, uint8_t g, uint8_t b, uint8_t a);
    void GfxDpSetFogColor(uint8_t r, uint8_t g, uint8_t b, uint8_t a);
    void GfxDpSetBlendColor(uint8_t r, uint8_t g, uint8_t b, uint8_t a);
    void GfxDpSetFillColor(uint32_t pickedColor);
    void GfxDrawRectangle(int32_t ulx, int32_t uly, int32_t lrx, int32_t lry);
    static void PlaceRectangle(const DrawnRectangle& rect, float corners[4][2]);
    uint32_t KeepSetup();
    void GfxDpTextureRectangle(int32_t ulx, int32_t uly, int32_t lrx, int32_t lry, uint8_t tile, int16_t uls,
                               int16_t ult, int16_t dsdx, int16_t dtdy, bool flip);
    void GfxDpImageRectangle(int32_t tile, int32_t w, int32_t h, int32_t ulx, int32_t uly, int16_t uls, int16_t ult,
                             int32_t lrx, int32_t lry, int16_t lrs, int16_t lrt);
    void GfxDpFillRectangle(int32_t ulx, int32_t uly, int32_t lrx, int32_t lry);
    void GfxDpSetZImage(void* zBufAddr);
    void GfxDpSetColorImage(uint32_t format, uint32_t size, uint32_t width, void* address);
    void GfxSpSetOtherMode(uint32_t shift, uint32_t num_bits, uint64_t mode);
    void GfxDpSetOtherMode(uint32_t h, uint32_t l);

    void Gfxs2dexBgCopy(F3DuObjBg* bg);
    void Gfxs2dexBg1cyc(F3DuObjBg* bg);
    void Gfxs2dexRecyCopy(F3DuObjSprite* spr);

    void AdjustWidthHeightForScale(uint32_t& width, uint32_t& height, uint32_t nativeWidth,
                                   uint32_t nativeHeight) const;
    bool FitsAspectRatio() const;
    float AdjXForAspectRatio(float x) const;
    void AdjustVIewportOrScissor(XYWidthHeight* area);
    void CalcAndSetViewport(const F3DVp_t* viewport);

    void SpReset();
    static void ResetRsp(RSP& rsp);
    void* SegAddr(uintptr_t w1);

    static const char* CCMUXtoStr(uint32_t ccmux);
    static const char* ACMUXtoStr(uint32_t acmux);
    static void GenerateCC(ColorCombiner* comb, const ColorCombinerKey& key);
    static std::string_view GetBaseTexturePath(std::string_view path);
    static void NormalizeVector(float v[3]);
    static void TransposedMatrixMul(float res[3], const float a[3], const float b[4][4]);
    static void MatrixMul(float res[4][4], const float a[4][4], const float b[4][4]);

    RSP* mRsp;
    RSP* mDrawRsp; // MovePass's
    RDP* mRdp;
    RenderingState mRenderingState{}; // what mRapi was last given
    TextureCacheNode* mTextures[SHADER_MAX_TEXTURES]{};

    GfxTextureCache mTextureCache{};
    std::unordered_map<const void*, std::shared_ptr<Ship::IResource>> mResolvedResourceCache;
    bool mResolvedResourceCacheEnabled = false;
    std::map<ColorCombinerKey, ColorCombiner> mColorCombinerPool; // color_combiner_pool;
    std::map<ColorCombinerKey, ColorCombiner>::iterator mPrevCombiner = mColorCombinerPool.end();
    uint8_t* mTexUploadBuffer = nullptr;

    bool mMipmapsEnabled = true;
    uint8_t mCurrentMipExtraLevels{};
    bool mTextureFbSelected = false; // Slot 0 holds a framebuffer's texture (gDPSetTextureImageFB), not mTextures[0]'s
    DrawSetup mDraw{};
    bool mDrawSetupDirty = true;
    int mTextureFb = -1; // the framebuffer slot 0 samples, selected either way
    TextureSampler mImportSampler{};
    uint32_t mImportTile = 0;
    std::vector<uint8_t> mMipDecodeBuffer;
    std::vector<uint8_t> mMipLevelBuffer;
    float mLodParams[4]{};
    float mLodMax{};
    float mAlphaThreshold = 8.0f / 256.0f; // mirrors GfxRenderingAPI::mCurrentAlphaThreshold
    uint32_t mTileState{};
    struct {
        uint32_t tileState = UINT32_MAX;
        uint32_t modeH;
        uint8_t baseTile, level, levels;
    } mMipChain;

    GfxDimensions mGfxCurrentWindowDimensions{}; // gfx_current_window_dimensions;
    int32_t mCurWindowPosX{};
    int32_t mCurWindowPosY{};
    GfxDimensions mCurDimensions{};        // gfx_current_dimensions;
    GfxDimensions mPrvDimensions{};        // gfx_prev_dimensions;
    XYWidthHeight mGameWindowViewport{};   // gfx_current_game_window_viewport;
    XYWidthHeight mNativeDimensions{};     // gfx_native_dimensions;
    XYWidthHeight mPrevNativeDimensions{}; // gfx_prev_native_dimensions;
    float mGameAspectRatio = 4.0f / 3.0f;  // what the game composes its picture for
    uintptr_t mGfxFrameBuffer{};

    unsigned int mMsaaLevel = 1;
    bool mDroppedFrame{};
    RecordedPass mRunPass;
    size_t mRunDrawn{}; // how many of its batches DrawRunSoFar has drawn
    bool mRunStarted{};
    RecordedPass* mPass{};   // the one being recorded
    size_t mFirstOpen{};     // its batches from here on can take more triangles
    TriangleBatch* mBatch{}; // the open one that triangles go to
    bool mBatchesAnyOrder{};
    uint32_t mEmitSerial{};
    uint32_t mSetupSerial{}; // the mEmitSerial that the last of its setups is from
    bool mTransformDirty = true;
    float mTransformFitX{};
    GfxClipParameters mClip{}; // of what is being drawn to

    std::thread mWriterThread;
    std::mutex mWriterMutex; // the five below
    std::condition_variable mWriterCv;
    RecordedPass* mWriterPass{};
    const std::function<void()>* mWriterMove{};
    size_t mWriterFirst{};
    size_t mBatchesWritten{};
    bool mWriterStop{};

    std::function<void(const std::function<void()>&)> mDrawThread;
    std::atomic<bool> mClearTextures{}, mClearShaders{}, mMipmapsWanted{ true };
    std::atomic<uint32_t> mShaderCacheClears{};
    uint32_t mRecordSerial{};
    struct RetiredTexture {
        uint32_t id;
        bool layered;
        uint32_t record; // the mRecordSerial that can still draw it
    };
    std::vector<RetiredTexture> mRetiredTextures;

    std::vector<TextureSampler> mTextureSamplers; // [texture id], for those outside an array
    GfxWindowBackend* mWapi = nullptr;
    GfxRenderingAPI* mRapi = nullptr;
    std::shared_ptr<GfxDebugger> mGfxDebugger;

    uintptr_t mSegmentPointers[MAX_SEGMENT_POINTERS]{};

    bool mFbActive{};
    bool mRendersToFb{}; // game_renders_to_framebuffer;
    std::map<int, FBInfo>::iterator mActiveFrameBuffer;
    std::map<int, FBInfo> mFrameBuffers;
    bool mHasGameDepthFb{}; // A framebuffer shares the game's depth buffer, so the game always draws offscreen
    int mGameDepthFb = -1;  // The gameDepth framebuffer being drawn, if any

    int mGameFb{};             // game_framebuffer;
    int mGameFbMsaaResolved{}; // game_framebuffer_msaa_resolved;

    std::set<std::pair<float, float>> mGetPixelDepthPending; // get_pixel_depth_pending;
    std::unordered_map<std::pair<float, float>, uint16_t, hash_pair_ff> mGetPixelDepthCached; // get_pixel_depth_cached;
    std::map<std::string, MaskedTextureEntry, std::less<>> mMaskedTextures;
    std::unordered_map<uintptr_t, int> mFbTextures; // CPU addr -> GPU FB id

    const std::unordered_map<Mtx*, MtxF>* mCurMtxReplacements;
    bool mMarkerOn; // This was originally a debug feature. Now it seems to control s2dex?
    std::unordered_map<size_t, const char*> mShaders;

    typedef size_t ShaderId;
    std::stack<ShaderId> mShaderStack;
    size_t mShadersIndex;
    int mInterpolationIndex;
    int mInterpolationIndexTarget;
    // Interpolation factor for the current rendered frame within a game tick:
    // 0 = previous tick, 1 = current tick. Set by the port before each
    // DrawAndRunGraphicsCommands call, like mInterpolationIndex.
    float mInterpolationT = 1.0f;
};

void gfx_set_target_ucode(UcodeHandlers ucode);
void gfx_push_current_dir(char* path);
int32_t gfx_check_image_signature(const char* imgData);
const char* gfx_get_shader(int16_t id);
const char* GfxGetOpcodeName(int8_t opcode);

} // namespace Fast

extern "C" void gfx_texture_cache_clear();
extern "C" void gfx_shader_cache_clear();
extern "C" int gfx_create_framebuffer(uint32_t width, uint32_t height, uint32_t native_width, uint32_t native_height,
                                      uint8_t resize, bool forceFixedAspect = false, bool gameDepth = false);