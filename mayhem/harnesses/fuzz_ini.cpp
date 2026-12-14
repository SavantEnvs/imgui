// Fuzz target: the .ini settings parser (ImGui::LoadIniSettingsFromMemory) and the settings handlers it
// dispatches to — [Window][name] (imgui.cpp), [Table][0xID,cols] (imgui_tables.cpp TableLoadSettings),
// [Docking]/user handlers where present — then applies the settings to live windows and a table over
// a few frames and writes them back (SaveIniSettingsToMemory).
#include "fuzz_common.h"

static void Frame(int frame)
{
    FuzzBeginFrame();
    static const char* names[] = { "Window", "Table", "Hello, world!", "##hidden" };
    for (int w = 0; w < IM_ARRAYSIZE(names); w++)
    {
        ImGui::Begin(names[w]);
        ImGui::Text("frame %d", frame);
        if (w == 2)
        {
            const ImGuiTableFlags flags = ImGuiTableFlags_Resizable | ImGuiTableFlags_Reorderable |
                ImGuiTableFlags_Hideable | ImGuiTableFlags_Sortable | ImGuiTableFlags_SortMulti;
            for (int t = 0; t < 2; t++)
            {
                ImGui::PushID(t);
                if (ImGui::BeginTable("table", t == 0 ? 3 : 5, flags))
                {
                    for (int c = 0; c < (t == 0 ? 3 : 5); c++)
                        ImGui::TableSetupColumn(c == 0 ? "A" : c == 1 ? "B" : "C", c == 1 ? ImGuiTableColumnFlags_WidthStretch : 0);
                    ImGui::TableHeadersRow();
                    if (ImGuiTableSortSpecs* specs = ImGui::TableGetSortSpecs())
                        specs->SpecsDirty = false;
                    for (int r = 0; r < 3; r++)
                    {
                        ImGui::TableNextRow();
                        for (int c = 0; c < (t == 0 ? 3 : 5); c++)
                        {
                            ImGui::TableSetColumnIndex(c);
                            ImGui::Text("%d,%d", r, c);
                        }
                    }
                    ImGui::EndTable();
                }
                ImGui::PopID();
            }
        }
        ImGui::End();
    }
    FuzzEndFrame();
}

extern "C" int LLVMFuzzerTestOneInput(const uint8_t* data, size_t size)
{
    FuzzImGuiContext ctx;
    // Must be called after CreateContext and before the first NewFrame. ini_size == 0 means
    // "NUL-terminated, use strlen" in the API, so always hand it a NUL-terminated copy.
    std::string ini((const char*)data, size);
    ImGui::LoadIniSettingsFromMemory(ini.c_str(), ini.size());
    for (int frame = 0; frame < 3; frame++)
        Frame(frame);
    size_t out_size = 0;
    const char* out = ImGui::SaveIniSettingsToMemory(&out_size);
    // Round-trip: what we wrote must parse again.
    std::string saved(out, out_size);
    ImGui::LoadIniSettingsFromMemory(saved.c_str(), saved.size());
    Frame(3);
    return 0;
}
