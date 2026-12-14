// Fuzz target: text layout and UTF-8 handling on arbitrary strings through the public API:
// TextUnformatted/TextWrapped/CalcTextSize/ImFont::CalcWordWrapPosition/CalcTextSizeA, ImTextStrFromUtf8,
// ImGuiTextFilter (Build/PassFilter), labels with ##/### (ID hashing) on Button/TreeNode/Selectable,
// DebugTextEncoding, and dynamic glyph baking for whatever codepoints the text uses.
#include "fuzz_common.h"
#include <vector>

extern "C" int LLVMFuzzerTestOneInput(const uint8_t* data, size_t size)
{
    FuzzedDataProvider fdp(data, size);
    const float wrap = fdp.ConsumeFloatingPointInRange<float>(-1.0f, 600.0f);
    const float font_size = fdp.ConsumeFloatingPointInRange<float>(1.0f, 64.0f);
    std::string a = fdp.ConsumeRandomLengthString(512);
    std::string b = fdp.ConsumeRemainingBytesAsString();

    FuzzImGuiContext ctx;
    for (int frame = 0; frame < 2; frame++)
    {
        FuzzBeginFrame();
        ImGui::SetNextWindowSize(ImVec2(400, 300));
        ImGui::Begin("Text");
        // (text, text_end) variants take non-NUL-terminated ranges.
        ImGui::TextUnformatted(b.data(), b.data() + b.size());
        ImGui::PushTextWrapPos(wrap <= 0.0f ? 0.0f : ImGui::GetCursorPosX() + wrap);
        ImGui::TextUnformatted(a.data(), a.data() + a.size());
        ImGui::PopTextWrapPos();
        ImGui::TextWrapped("%s", a.c_str());
        ImGui::BulletText("%s", b.c_str());
        ImGui::LabelText(a.c_str(), "%s", b.c_str());
        ImVec2 sz = ImGui::CalcTextSize(a.data(), a.data() + a.size(), false, wrap);
        (void)sz;

        ImFont* font = ImGui::GetFont();
        ImGui::PushFont(font, font_size);
        ImFontBaked* baked = ImGui::GetFontBaked();
        (void)baked;
        const char* remaining = NULL;
        font->CalcTextSizeA(font_size, FLT_MAX, wrap < 0.0f ? 0.0f : wrap, b.data(), b.data() + b.size(), &remaining);
        if (wrap > 0.0f)
            font->CalcWordWrapPosition(font_size, b.data(), b.data() + b.size(), wrap);
        ImGui::TextUnformatted(b.data(), b.data() + b.size());
        ImGui::PopFont();

        // UTF-8 conversions.
        std::vector<ImWchar> wbuf(b.size() + 1);
        const char* rem = NULL;
        ImTextStrFromUtf8(wbuf.data(), (int)wbuf.size(), b.data(), b.data() + b.size(), &rem);
        unsigned int c = 0;
        if (!b.empty())
            ImTextCharFromUtf8(&c, b.data(), b.data() + b.size());

        // Filter built from one string, tested on the other.
        ImGuiTextFilter filter(a.c_str());
        filter.PassFilter(b.data(), b.data() + b.size());
        filter.PassFilter(b.c_str());

        // Labels: ID hashing of "##"/"###", label rendering and clipping. Scoped under an ID so an
        // empty label is not an empty ID at the window root (ItemAdd asserts on that misuse).
        ImGui::PushID("labels");
        ImGui::Button(a.c_str());
        ImGui::Selectable(b.c_str());
        if (ImGui::TreeNode(a.c_str()))
            ImGui::TreePop();
        ImGui::PopID();
        ImGui::DebugTextEncoding(b.c_str());
        ImGui::End();
        FuzzEndFrame();
    }
    return 0;
}
