// Known-answer functional checks for Dear ImGui, run headless on the null backend.
// Upstream's test suite lives in a separate repository (imgui_test_engine), so this small suite is the
// functional oracle for mayhem/test.sh: each check prints "PASS <name>" or "FAIL <name>: <detail>".
// Usage: imgui_selftest <path to a .ttf font>
#include <stdio.h>
#include <string.h>
#include <string>
#include "imgui.h"
#include "imgui_internal.h"
#include "imgui_impl_null.h"

static int g_failed = 0;
static void Check(const char* name, bool ok, const std::string& detail = "")
{
    if (ok) printf("PASS %s\n", name);
    else { printf("FAIL %s: %s\n", name, detail.c_str()); g_failed++; }
}

static void NewFrame() { ImGui_ImplNull_NewFrame(); ImGui::NewFrame(); }
static void EndFrame() { ImGui::Render(); ImGui_ImplNullRender_RenderDrawData(ImGui::GetDrawData()); }

int main(int argc, char** argv)
{
    // --- Pure helpers ---
    {
        unsigned int c = 0;
        int n = ImTextCharFromUtf8(&c, "\xE2\x82\xAC", NULL);
        Check("utf8_decode_euro", n == 3 && c == 0x20AC, "n=" + std::to_string(n) + " c=" + std::to_string(c));
        Check("utf8_count", ImTextCountCharsFromUtf8("h\xC3\xA9llo \xE6\xBC\xA2", NULL) == 7);
        ImWchar w[16];
        int wn = ImTextStrFromUtf8(w, 16, "A\xC3\xA9\xF0\x9F\x98\x80", NULL);
        Check("utf8_to_wide", wn >= 3 && w[0] == 'A' && w[1] == 0xE9, "wn=" + std::to_string(wn));
        char buf[32];
        ImFormatString(buf, sizeof(buf), "%d-%s-%.2f", 42, "x", 1.5);
        Check("format_string", strcmp(buf, "42-x-1.50") == 0, buf);
        ImFormatString(buf, 6, "%s", "truncated");
        Check("format_string_truncate", strcmp(buf, "trunc") == 0, buf);
    }

    ImGui::CreateContext();
    ImGuiIO& io = ImGui::GetIO();
    io.IniFilename = NULL;
    ImGui_ImplNull_Init();

    // --- Text filter ---
    {
        ImGuiTextFilter f("foo,-bar");
        Check("filter_include", f.PassFilter("xfooy"));
        Check("filter_exclude", !f.PassFilter("foobar"));
        Check("filter_nomatch", !f.PassFilter("xyz"));
    }

    // --- .ini load applies to windows; save writes it back ---
    {
        const char* ini = "[Window][Foo]\nPos=123,45\nSize=210,110\nCollapsed=0\n";
        ImGui::LoadIniSettingsFromMemory(ini);
        NewFrame();
        ImGui::Begin("Foo");
        ImVec2 p = ImGui::GetWindowPos(), s = ImGui::GetWindowSize();
        ImGuiID a = ImGui::GetID("label one###same");
        ImGuiID b = ImGui::GetID("label two###same");
        ImGuiID c = ImGui::GetID("label one##other");
        ImGui::End();
        EndFrame();
        Check("ini_window_pos", p.x == 123 && p.y == 45, std::to_string(p.x) + "," + std::to_string(p.y));
        Check("ini_window_size", s.x == 210 && s.y == 110, std::to_string(s.x) + "," + std::to_string(s.y));
        Check("id_triple_hash", a == b && a != c);
        size_t sz = 0;
        std::string out = ImGui::SaveIniSettingsToMemory(&sz);
        Check("ini_save", out.find("[Window][Foo]\nPos=123,45\nSize=210,110") != std::string::npos, out);
    }

    // --- Text layout ---
    {
        NewFrame();
        ImGui::Begin("Text");
        ImVec2 ab = ImGui::CalcTextSize("AB"), abcd = ImGui::CalcTextSize("ABCD"), two = ImGui::CalcTextSize("A\nB");
        float lh = ImGui::GetTextLineHeight();
        ImGui::End();
        EndFrame();
        Check("text_width_additive", ab.x > 0 && abcd.x == 2 * ab.x, std::to_string(ab.x) + " " + std::to_string(abcd.x));
        Check("text_two_lines", two.y == 2 * lh, std::to_string(two.y) + " vs " + std::to_string(lh));
    }

    // --- Draw list geometry ---
    {
        NewFrame();
        ImGui::Begin("Draw");
        ImDrawList* dl = ImGui::GetWindowDrawList();
        int v0 = dl->VtxBuffer.Size, i0 = dl->IdxBuffer.Size;
        dl->AddRectFilled(ImVec2(10, 10), ImVec2(50, 50), IM_COL32(255, 0, 0, 255));
        int dv = dl->VtxBuffer.Size - v0, di = dl->IdxBuffer.Size - i0;
        ImVec2 corner = dl->VtxBuffer[v0].pos;
        ImGui::End();
        EndFrame();
        Check("drawlist_rect_filled", dv == 4 && di == 6 && corner.x == 10 && corner.y == 10,
              "dv=" + std::to_string(dv) + " di=" + std::to_string(di));
    }

    // --- InputText typing and editing ---
    {
        char text[64] = "";
        for (int frame = 0; frame < 12; frame++)
        {
            if (frame == 2) io.AddInputCharactersUTF8("hello");
            if (frame == 6) { io.AddKeyEvent(ImGuiKey_Backspace, true); io.AddKeyEvent(ImGuiKey_Backspace, false); }
            NewFrame();
            ImGui::Begin("Input");
            if (frame == 0) ImGui::SetKeyboardFocusHere();
            ImGui::InputText("##t", text, sizeof(text));
            ImGui::End();
            EndFrame();
        }
        Check("inputtext_type_backspace", strcmp(text, "hell") == 0, text);
    }

    // --- TrueType font load + glyph bake ---
    {
        bool ok = false;
        std::string detail = "no font path";
        if (argc > 1)
        {
            ImFont* font = io.Fonts->AddFontFromFileTTF(argv[1], 20.0f);
            if (font)
            {
                NewFrame();
                ImGui::Begin("Font");
                ImGui::PushFont(font, 20.0f);
                ImGui::TextUnformatted("AW");
                ImFontBaked* baked = ImGui::GetFontBaked();
                ImFontGlyph* ga = baked->FindGlyph('A');
                ImFontGlyph* gi = baked->FindGlyph('i');
                ok = ga && gi && ga->AdvanceX > gi->AdvanceX && gi->AdvanceX > 0;
                detail = ga && gi ? std::to_string(ga->AdvanceX) + " " + std::to_string(gi->AdvanceX) : "missing glyph";
                ImGui::PopFont();
                ImGui::End();
                EndFrame();
            }
            else
                detail = "AddFontFromFileTTF failed";
        }
        Check("font_ttf_glyph_advance", ok, detail);
    }

    ImGui_ImplNull_Shutdown();
    ImGui::DestroyContext();
    return g_failed ? 1 : 0;
}
