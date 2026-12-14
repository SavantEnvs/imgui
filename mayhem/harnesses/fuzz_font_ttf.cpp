// Fuzz target: TrueType/OpenType font files loaded through the public atlas API
// (ImFontAtlas::AddFontFromMemoryTTF -> stb_truetype parsing), then glyphs baked by rendering text
// (glyph loading/rasterizing in imstb_truetype.h, rect packing, atlas build in imgui_draw.cpp).
#include "fuzz_common.h"

static void RenderWithFont(ImFont* font)
{
    for (int frame = 0; frame < 2; frame++)
    {
        FuzzBeginFrame();
        ImGui::Begin("Font");
        ImGui::PushFont(font, frame == 0 ? 16.0f : 31.5f);
        ImGui::TextUnformatted("The quick brown fox jumps over the lazy dog 0123456789 !@#$%^&*()");
        ImGui::TextUnformatted("\xC3\xA9\xC3\xA8\xC3\xBC \xCE\xB1\xCE\xB2\xCE\xB3 \xD0\x96\xD0\xAF \xE3\x81\x82\xE6\xBC\xA2 \xEF\xBF\xBD");
        ImGui::TextWrapped("Wrapped text with kerning: AV To Wa Yo fi fl ffi");
        ImGui::PopFont();
        ImGui::End();
        FuzzEndFrame();
    }
}

extern "C" int LLVMFuzzerTestOneInput(const uint8_t* data, size_t size)
{
    // AddFontFromMemoryTTF's contract: IM_ASSERT(font_data_size > 100 && "Incorrect value for font_data_size!").
    if (size <= 100 || size > (1u << 24))
        return -1;
    FuzzImGuiContext ctx;
    ImGuiIO& io = ImGui::GetIO();
    // The atlas takes ownership of the buffer (FontDataOwnedByAtlas defaults to true) and IM_FREEs it.
    void* buf = IM_ALLOC(size);
    memcpy(buf, data, size);
    ImFont* font = io.Fonts->AddFontFromMemoryTTF(buf, (int)size, 16.0f);
    if (font != NULL)
        RenderWithFont(font);
    return 0;
}
