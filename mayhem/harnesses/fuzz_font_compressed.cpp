// Fuzz target: Dear ImGui's own compressed font encodings, as produced by
// misc/fonts/binary_to_compressed_c.cpp and loaded with
//   ImFontAtlas::AddFontFromMemoryCompressedTTF       (stb_decompress)
//   ImFontAtlas::AddFontFromMemoryCompressedBase85TTF (Decode85 + stb_decompress)
// then the decompressed TrueType data goes through stb_truetype and glyphs are baked by rendering text.
// First byte: 0 = binary compressed, 1 = base85 text. The rest is the encoded font.
#include "fuzz_common.h"

static unsigned int CompressedLength(const uint8_t* p)
{
    // Same header field stb_decompress_length() reads (big-endian u32 at offset 8).
    return ((unsigned int)p[8] << 24) | ((unsigned int)p[9] << 16) | ((unsigned int)p[10] << 8) | p[11];
}

extern "C" int LLVMFuzzerTestOneInput(const uint8_t* data, size_t size)
{
    if (size < 2 || size > (1u << 22))
        return -1;
    const bool base85 = (data[0] & 1) != 0;
    data++; size--;

    std::string payload((const char*)data, size); // NUL-terminated copy (base85 API takes a C string)
    std::string decoded;
    const uint8_t* compressed = (const uint8_t*)payload.data();
    size_t compressed_size = size;
    if (base85)
    {
        // Mirror the API's own size computation to know the decoded header; Decode85 is the library's.
        size_t len = strlen(payload.c_str());
        compressed_size = ((len + 4) / 5) * 4;
        if (compressed_size < 16)
            return -1;
        decoded.resize(compressed_size + 4);
        // Peek at the header with the same base-85 alphabet ImGui uses ('#'..), to apply the size contract.
        auto d85 = [](char c) -> unsigned int { return c >= '\\' ? c - 36 : c - 35; };
        const char* src = payload.c_str();
        for (size_t i = 0; i + 5 <= len && i < 15; i += 5)
        {
            unsigned int tmp = d85(src[i]) + 85 * (d85(src[i + 1]) + 85 * (d85(src[i + 2]) + 85 * (d85(src[i + 3]) + 85 * d85(src[i + 4]))));
            memcpy(&decoded[i / 5 * 4], &tmp, 4);
        }
        compressed = (const uint8_t*)decoded.data();
    }
    // stb_decompress_length() reads a fixed 16-byte header.
    if (compressed_size < 16)
        return -1;
    // AddFontFromMemoryTTF's contract: IM_ASSERT(font_data_size > 100); keep the decompression
    // buffer (which the API allocates up front from the header) within a sane memory budget.
    unsigned int out_len = CompressedLength(compressed);
    if (out_len <= 100 || out_len > (1u << 26))
        return -1;

    FuzzImGuiContext ctx;
    ImGuiIO& io = ImGui::GetIO();
    ImFont* font = base85
        ? io.Fonts->AddFontFromMemoryCompressedBase85TTF(payload.c_str(), 16.0f)
        : io.Fonts->AddFontFromMemoryCompressedTTF(payload.data(), (int)size, 16.0f);
    if (font != NULL)
    {
        FuzzBeginFrame();
        ImGui::Begin("Font");
        ImGui::PushFont(font, 16.0f);
        ImGui::TextUnformatted("The quick brown fox jumps over the lazy dog 0123456789 \xC3\xA9\xCE\xB1\xE6\xBC\xA2");
        ImGui::PopFont();
        ImGui::End();
        FuzzEndFrame();
    }
    return 0;
}
