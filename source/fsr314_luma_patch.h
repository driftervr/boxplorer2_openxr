#pragma once
// Local compatibility workaround for the AMD FidelityFX SDK 1.1.4 signed Vulkan runtime.
// Matches two audited SPIR-V modules (FSR3 luma instability, set 0 binding 7).
// Never modifies the DLL, other shaders, descriptor bindings, or resource allocation.
#include <cstddef>
#include <cstdint>
namespace FSR314LumaPatch {
struct Signature { size_t words; uint64_t hash; size_t formatWord; };
inline constexpr Signature signatures[] = {
    {1838, UINT64_C(0x58fad9aa9e2ee807), 667},
    {1846, UINT64_C(0x5f2a2e3fe47034c8), 675}
};
inline uint64_t wordHash(const uint32_t* words, size_t count) noexcept {
    uint64_t h=UINT64_C(14695981039346656037);
    for(size_t i=0;i<count;++i) h=(h^words[i])*UINT64_C(1099511628211);
    return h;
}
// Returns index of the sole format operand to replace, or 0 for an unknown module.
inline size_t locate(const uint32_t* words, size_t count) noexcept {
    if(!words||count<5||words[0]!=0x07230203u) return 0;
    for(const auto& s:signatures){
        if(count!=s.words||wordHash(words,count)!=s.hash) continue;
        const size_t i=s.formatWord;
        // OpTypeImage, 9 words, ID 183; float32 2D storage image; Rgba8 (4).
        if(words[i-8]==((9u<<16)|25u)&&words[i-7]==183u&&
           words[i-6]==6u&&words[i-5]==1u&&words[i-4]==0u&&
           words[i-3]==0u&&words[i-2]==0u&&words[i-1]==2u&&words[i]==4u) return i;
    }
    return 0;
}
inline constexpr uint32_t rgba16f=2u; // SpvImageFormatRgba16f
}
