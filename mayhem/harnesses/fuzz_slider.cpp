// Fuzz target: scalar widgets — SliderScalar/VSliderScalar/DragScalar/InputScalar — with fuzzer-chosen
// data type, value, range (bounds kept within each widget's documented contract), flags and a safe
// format from a fixed list, driven by mouse drags, keyboard/nav tweaks and Ctrl+click typed text over
// several frames (SliderBehaviorT/DragBehaviorT/ScaleRatioFromValueT/RoundScalarWithFormatT/
// DataTypeApplyFromText, mining b7a7d673b9).
#include "fuzz_common.h"
#include <float.h>
#include <limits.h>
#include <stdint.h>

// Same bounds imgui_widgets.cpp uses for its half-range slider asserts.
static const ImS32 kS32Min = INT32_MIN, kS32Max = INT32_MAX;
static const ImU32 kU32Max = UINT32_MAX;
static const ImS64 kS64Min = INT64_MIN, kS64Max = INT64_MAX;
static const ImU64 kU64Max = UINT64_MAX;

union Scalar { ImS8 s8; ImU8 u8; ImS16 s16; ImU16 u16; ImS32 s32; ImU32 u32; ImS64 s64; ImU64 u64; float f; double d; };

static void ConsumeScalar(FuzzedDataProvider& fdp, ImGuiDataType t, Scalar* v)
{
    memset(v, 0, sizeof(*v));
    switch (t)
    {
    case ImGuiDataType_S8: v->s8 = fdp.ConsumeIntegral<ImS8>(); break;
    case ImGuiDataType_U8: v->u8 = fdp.ConsumeIntegral<ImU8>(); break;
    case ImGuiDataType_S16: v->s16 = fdp.ConsumeIntegral<ImS16>(); break;
    case ImGuiDataType_U16: v->u16 = fdp.ConsumeIntegral<ImU16>(); break;
    case ImGuiDataType_S32: v->s32 = fdp.ConsumeIntegral<ImS32>(); break;
    case ImGuiDataType_U32: v->u32 = fdp.ConsumeIntegral<ImU32>(); break;
    case ImGuiDataType_S64: v->s64 = fdp.ConsumeIntegral<ImS64>(); break;
    case ImGuiDataType_U64: v->u64 = fdp.ConsumeIntegral<ImU64>(); break;
    case ImGuiDataType_Float: v->f = fdp.ConsumeFloatingPoint<float>(); break;
    case ImGuiDataType_Double: v->d = fdp.ConsumeFloatingPoint<double>(); break;
    }
}

// SliderBehavior() contract: "for 32-bit and larger types, slider bounds are limited to half the
// natural type range" (comment + IM_ASSERTs in imgui_widgets.cpp). Both bounds are kept inside that
// range, since a reversed range (v_min > v_max) is supported.
static void ClampSliderBounds(ImGuiDataType t, Scalar* mn, Scalar* mx)
{
    switch (t)
    {
    case ImGuiDataType_S32: mn->s32 = ImClamp(mn->s32, kS32Min / 2, kS32Max / 2); mx->s32 = ImClamp(mx->s32, kS32Min / 2, kS32Max / 2); break;
    case ImGuiDataType_U32: mn->u32 = ImMin(mn->u32, kU32Max / 2); mx->u32 = ImMin(mx->u32, kU32Max / 2); break;
    case ImGuiDataType_S64: mn->s64 = ImClamp(mn->s64, kS64Min / 2, kS64Max / 2); mx->s64 = ImClamp(mx->s64, kS64Min / 2, kS64Max / 2); break;
    case ImGuiDataType_U64: mn->u64 = ImMin(mn->u64, kU64Max / 2); mx->u64 = ImMin(mx->u64, kU64Max / 2); break;
    case ImGuiDataType_Float: mn->f = ImClamp(mn->f, -FLT_MAX / 2.0f, FLT_MAX / 2.0f); mx->f = ImClamp(mx->f, -FLT_MAX / 2.0f, FLT_MAX / 2.0f); break;
    case ImGuiDataType_Double: mn->d = ImClamp(mn->d, -DBL_MAX / 2.0, DBL_MAX / 2.0); mx->d = ImClamp(mx->d, -DBL_MAX / 2.0, DBL_MAX / 2.0); break;
    default: break;
    }
}

extern "C" int LLVMFuzzerTestOneInput(const uint8_t* data, size_t size)
{
    FuzzedDataProvider fdp(data, size);
    static const ImGuiDataType types[] = {
        ImGuiDataType_S8, ImGuiDataType_U8, ImGuiDataType_S16, ImGuiDataType_U16, ImGuiDataType_S32,
        ImGuiDataType_U32, ImGuiDataType_S64, ImGuiDataType_U64, ImGuiDataType_Float, ImGuiDataType_Double };
    const ImGuiDataType type = types[fdp.ConsumeIntegralInRange<int>(0, IM_ARRAYSIZE(types) - 1)];
    Scalar v, drag_v, input_v, mn, mx, slider_mn, slider_mx;
    ConsumeScalar(fdp, type, &v);
    ConsumeScalar(fdp, type, &mn);
    ConsumeScalar(fdp, type, &mx);
    slider_mn = mn; slider_mx = mx;
    ClampSliderBounds(type, &slider_mn, &slider_mx);
    drag_v = input_v = v;
    const bool is_float = (type == ImGuiDataType_Float || type == ImGuiDataType_Double);
    static const char* float_formats[] = { NULL, "%.3f", "%.0f", "%g", "%e", "%.10f", "value=%.2f units" };
    const char* format = is_float ? float_formats[fdp.ConsumeIntegralInRange<int>(0, IM_ARRAYSIZE(float_formats) - 1)] : NULL;
    ImGuiSliderFlags sflags = 0;
    if (fdp.ConsumeBool()) sflags |= ImGuiSliderFlags_Logarithmic;
    if (fdp.ConsumeBool()) sflags |= ImGuiSliderFlags_NoRoundToFormat;
    if (fdp.ConsumeBool()) sflags |= ImGuiSliderFlags_AlwaysClamp;
    if (fdp.ConsumeBool()) sflags |= ImGuiSliderFlags_NoInput;
    ImGuiSliderFlags dflags = sflags;
    if (fdp.ConsumeBool()) dflags |= ImGuiSliderFlags_WrapAround; // DragXXX() only
    const float speed = fdp.ConsumeFloatingPointInRange<float>(0.0f, 1000.0f);
    const int focus = fdp.ConsumeIntegralInRange<int>(-1, 3);

    FuzzImGuiContext ctx;
    ImGuiIO& io = ImGui::GetIO();
    io.ConfigFlags |= ImGuiConfigFlags_NavEnableKeyboard;
    io.ConfigInputTrickleEventQueue = fdp.ConsumeBool();
    for (int frame = 0; frame < 64; frame++)
    {
        FuzzBeginFrame();
        ImGui::SetNextWindowPos(ImVec2(0, 0));
        ImGui::SetNextWindowSize(ImVec2(400, 400));
        ImGui::Begin("Scalars");
        if (frame == 0 && focus == 0) ImGui::SetKeyboardFocusHere();
        ImGui::SliderScalar("slider", type, &v, &slider_mn, &slider_mx, format, sflags);
        if (frame == 0 && focus == 1) ImGui::SetKeyboardFocusHere();
        ImGui::DragScalar("drag", type, &drag_v, speed, &mn, &mx, format, dflags);
        if (frame == 0 && focus == 2) ImGui::SetKeyboardFocusHere();
        ImGui::InputScalar("input", type, &input_v, &mn, &mx, format);
        if (frame == 0 && focus == 3) ImGui::SetKeyboardFocusHere();
        ImGui::VSliderScalar("##v", ImVec2(30, 200), type, &v, &slider_mn, &slider_mx, format, sflags);
        ImGui::End();
        FuzzEndFrame();
        for (int e = 0; e < 4; e++)
            if (!FuzzQueueEvent(fdp, 400.0f, 400.0f))
                break;
        if (fdp.remaining_bytes() == 0 && frame > 2)
            break;
    }
    return 0;
}
