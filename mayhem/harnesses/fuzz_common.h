// Shared helpers for the Dear ImGui fuzz harnesses: a headless context on the null backend
// (backends/imgui_impl_null.*, as examples/example_null/main.cpp does) and an input-event decoder.
// Every input gets its own fresh ImGuiContext, so nothing carries over between inputs.
#pragma once
#include <stddef.h>
#include <stdint.h>
#include <string.h>
#include <string>
#include <fuzzer/FuzzedDataProvider.h>
#include "imgui.h"
#include "imgui_internal.h" // ImMin/ImMax/ImClamp, IM_S32_MIN.., ImTextCharFromUtf8 helpers
#include "imgui_impl_null.h"

struct FuzzImGuiContext
{
    explicit FuzzImGuiContext(ImFontAtlas* atlas = NULL)
    {
        ImGui::CreateContext(atlas);
        ImGuiIO& io = ImGui::GetIO();
        io.IniFilename = NULL;   // never touch the filesystem
        io.LogFilename = NULL;
        // Recoverable user errors (IM_ASSERT_USER_ERROR, e.g. "FontData is incorrect" for a bad font)
        // log and return failure instead of asserting: the library's documented switch for this.
        io.ConfigErrorRecoveryEnableAssert = false;
        io.ConfigErrorRecoveryEnableTooltip = false;
        ImGui_ImplNullPlatform_Init();
        ImGui_ImplNullRender_Init();
    }
    ~FuzzImGuiContext()
    {
        ImGui_ImplNullRender_Shutdown();
        ImGui_ImplNullPlatform_Shutdown();
        ImGui::DestroyContext();
    }
};

static inline void FuzzBeginFrame()
{
    ImGui_ImplNullPlatform_NewFrame();
    ImGui_ImplNullRender_NewFrame();
    ImGui::NewFrame();
}

static inline void FuzzEndFrame()
{
    ImGui::Render();
    ImGui_ImplNullRender_RenderDrawData(ImGui::GetDrawData());
}

// Keys a user can press on a text field / slider.
static const ImGuiKey kFuzzKeys[] = {
    ImGuiKey_LeftArrow, ImGuiKey_RightArrow, ImGuiKey_UpArrow, ImGuiKey_DownArrow,
    ImGuiKey_Home, ImGuiKey_End, ImGuiKey_PageUp, ImGuiKey_PageDown,
    ImGuiKey_Backspace, ImGuiKey_Delete, ImGuiKey_Enter, ImGuiKey_KeypadEnter,
    ImGuiKey_Escape, ImGuiKey_Tab, ImGuiKey_Space, ImGuiKey_Insert,
    ImGuiKey_A, ImGuiKey_C, ImGuiKey_V, ImGuiKey_X, ImGuiKey_Y, ImGuiKey_Z,
};

// Decodes one input event from the fuzzer data and queues it into io.
// Returns false when the data is exhausted.
static inline bool FuzzQueueEvent(FuzzedDataProvider& fdp, float max_x, float max_y)
{
    if (fdp.remaining_bytes() == 0)
        return false;
    ImGuiIO& io = ImGui::GetIO();
    switch (fdp.ConsumeIntegralInRange<int>(0, 7))
    {
    case 0: case 1: // press+release a key
    {
        ImGuiKey key = kFuzzKeys[fdp.ConsumeIntegralInRange<size_t>(0, IM_ARRAYSIZE(kFuzzKeys) - 1)];
        io.AddKeyEvent(key, true);
        io.AddKeyEvent(key, false);
        break;
    }
    case 2: // modifier down/up
    {
        static const ImGuiKey mods[] = { ImGuiMod_Ctrl, ImGuiMod_Shift, ImGuiMod_Alt, ImGuiMod_Super };
        io.AddKeyEvent(mods[fdp.ConsumeIntegralInRange<int>(0, 3)], fdp.ConsumeBool());
        break;
    }
    case 3: // typed text (UTF-8)
    {
        std::string s = fdp.ConsumeRandomLengthString(16);
        io.AddInputCharactersUTF8(s.c_str());
        break;
    }
    case 4: // single codepoint
        io.AddInputCharacter(fdp.ConsumeIntegral<uint32_t>());
        break;
    case 5: // mouse move
        io.AddMousePosEvent(fdp.ConsumeFloatingPointInRange<float>(-10.0f, max_x),
                            fdp.ConsumeFloatingPointInRange<float>(-10.0f, max_y));
        break;
    case 6: // mouse button
        io.AddMouseButtonEvent(fdp.ConsumeIntegralInRange<int>(0, 2), fdp.ConsumeBool());
        break;
    case 7: // wheel
        io.AddMouseWheelEvent(fdp.ConsumeFloatingPointInRange<float>(-5.0f, 5.0f),
                              fdp.ConsumeFloatingPointInRange<float>(-5.0f, 5.0f));
        break;
    }
    return true;
}
