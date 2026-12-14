// Fuzz target: ImDrawList geometry primitives (imgui_draw.cpp) with fuzzer-chosen coordinates,
// thicknesses (huge finite values included), bounded radii/roundings, ImDrawFlags and draw-list flags:
// AddLine/AddRect/AddRectFilled/AddPolyline/AddConvexPolyFilled/AddConcavePolyFilled/AddCircle/AddNgon/
// AddEllipse/AddBezier*/AddTriangle/AddQuad/Path*/AddText, then Render().
#include "fuzz_common.h"
#include <math.h>
#include <vector>

static float Coord(FuzzedDataProvider& fdp)
{
    // Screen coordinates. Far off-screen is allowed, but positions stay finite and within int range:
    // the renderer pixel-snaps positions with float->int truncation (ImFont::RenderText, IM_TRUNC).
    if (fdp.ConsumeIntegralInRange<int>(0, 7) == 0)
        return fdp.ConsumeFloatingPointInRange<float>(-1.0e6f, 1.0e6f);
    return fdp.ConsumeFloatingPointInRange<float>(-2000.0f, 4000.0f);
}

static float Radius(FuzzedDataProvider& fdp)
{
    // Radius / corner rounding, in pixels: finite and bounded. A huge, inf or NaN radius only ever
    // reaches one float->int cast in _CalcCircleAutoSegmentCount, which then halts every input before
    // the arc/tessellation code; no caller passes such a radius. The rare wide branch stays far below
    // INT_MAX and the precision limit of IM_DRAWLIST_CIRCLE_AUTO_SEGMENT_CALC.
    if (fdp.ConsumeIntegralInRange<int>(0, 7) == 0)
        return fdp.ConsumeFloatingPointInRange<float>(0.0f, 1.0e5f);
    return fdp.ConsumeFloatingPointInRange<float>(0.0f, 512.0f);
}

static float Thickness(FuzzedDataProvider& fdp)
{
    // Stroke thickness: usually small, sometimes huge but finite, on a log scale up to ~1e30
    // (mining 640e931284: thickness 1e20f).
    if (fdp.ConsumeIntegralInRange<int>(0, 3) == 0)
        return ldexpf(fdp.ConsumeFloatingPointInRange<float>(1.0f, 2.0f), fdp.ConsumeIntegralInRange<int>(0, 100));
    return fdp.ConsumeFloatingPointInRange<float>(0.0f, 128.0f);
}

static ImVec2 Pt(FuzzedDataProvider& fdp) { float x = Coord(fdp); return ImVec2(x, Coord(fdp)); }

static ImDrawFlags CornerFlags(FuzzedDataProvider& fdp)
{
    // Valid ImDrawFlags only: the low nibble other than Closed is a legacy value AddRect asserts on.
    ImDrawFlags f = (ImDrawFlags)(fdp.ConsumeIntegralInRange<int>(0, 15) << 4);
    if (fdp.ConsumeIntegralInRange<int>(0, 7) == 0)
        f = ImDrawFlags_RoundCornersNone;
    return f;
}

extern "C" int LLVMFuzzerTestOneInput(const uint8_t* data, size_t size)
{
    FuzzedDataProvider fdp(data, size);
    FuzzImGuiContext ctx;
    ImGuiStyle& style = ImGui::GetStyle();
    style.AntiAliasedLines = fdp.ConsumeBool();
    style.AntiAliasedLinesUseTex = fdp.ConsumeBool();
    style.AntiAliasedFill = fdp.ConsumeBool();
    style.CurveTessellationTol = fdp.ConsumeFloatingPointInRange<float>(0.1f, 10.0f);
    style.CircleTessellationMaxError = fdp.ConsumeFloatingPointInRange<float>(0.1f, 5.0f);

    FuzzBeginFrame();
    ImGui::Begin("DrawList");
    ImDrawList* dl = ImGui::GetWindowDrawList();
    std::vector<ImVec2> pts;
    for (int op = 0; op < 64 && fdp.remaining_bytes() > 0; op++)
    {
        ImU32 col = fdp.ConsumeIntegral<uint32_t>() | IM_COL32_A_MASK;
        switch (fdp.ConsumeIntegralInRange<int>(0, 20))
        {
        case 0: { ImVec2 a = Pt(fdp), b = Pt(fdp); dl->AddLine(a, b, col, Thickness(fdp)); break; }
        case 1: { ImVec2 a = Pt(fdp), b = Pt(fdp); float r = Radius(fdp); ImDrawFlags f = CornerFlags(fdp); dl->AddRect(a, b, col, r, f, Thickness(fdp)); break; }
        case 2: { ImVec2 a = Pt(fdp), b = Pt(fdp); float r = Radius(fdp); dl->AddRectFilled(a, b, col, r, CornerFlags(fdp)); break; }
        case 3: { ImVec2 a = Pt(fdp), b = Pt(fdp); dl->AddRectFilledMultiColor(a, b, col, ~col | IM_COL32_A_MASK, col ^ 0x00FF00, col ^ 0xFF0000); break; }
        case 4: case 5: case 6:
        {
            pts.clear();
            int n = fdp.ConsumeIntegralInRange<int>(0, 48);
            for (int i = 0; i < n; i++)
                pts.push_back(Pt(fdp));
            int which = fdp.ConsumeIntegralInRange<int>(0, 2);
            if (which == 0)
                dl->AddPolyline(pts.data(), (int)pts.size(), col, fdp.ConsumeBool() ? ImDrawFlags_Closed : ImDrawFlags_None, Thickness(fdp));
            else if (which == 1)
                dl->AddConvexPolyFilled(pts.data(), (int)pts.size(), col);
            else
                dl->AddConcavePolyFilled(pts.data(), (int)pts.size(), col);
            break;
        }
        case 7: { ImVec2 c = Pt(fdp); float r = Radius(fdp); int seg = fdp.ConsumeIntegralInRange<int>(0, 512); dl->AddCircle(c, r, col, seg, Thickness(fdp)); break; }
        case 8: { ImVec2 c = Pt(fdp); float r = Radius(fdp); dl->AddCircleFilled(c, r, col, fdp.ConsumeIntegralInRange<int>(0, 512)); break; }
        case 9: { ImVec2 c = Pt(fdp); float r = Radius(fdp); int seg = fdp.ConsumeIntegralInRange<int>(3, 512); dl->AddNgon(c, r, col, seg, Thickness(fdp)); break; }
        case 10: { ImVec2 c = Pt(fdp); float r = Radius(fdp); dl->AddNgonFilled(c, r, col, fdp.ConsumeIntegralInRange<int>(3, 512)); break; }
        case 11: { ImVec2 c = Pt(fdp); float rx = Radius(fdp); ImVec2 r(rx, Radius(fdp)); float rot = Coord(fdp); int seg = fdp.ConsumeIntegralInRange<int>(0, 512); dl->AddEllipse(c, r, col, rot, seg, Thickness(fdp)); break; }
        case 12: { ImVec2 a = Pt(fdp), b = Pt(fdp), c = Pt(fdp), d = Pt(fdp); float t = Thickness(fdp); dl->AddBezierCubic(a, b, c, d, col, t, fdp.ConsumeIntegralInRange<int>(0, 256)); break; }
        case 13: { ImVec2 a = Pt(fdp), b = Pt(fdp), c = Pt(fdp); float t = Thickness(fdp); dl->AddBezierQuadratic(a, b, c, col, t, fdp.ConsumeIntegralInRange<int>(0, 256)); break; }
        case 14: { ImVec2 a = Pt(fdp), b = Pt(fdp), c = Pt(fdp); if (fdp.ConsumeBool()) dl->AddTriangle(a, b, c, col, Thickness(fdp)); else dl->AddTriangleFilled(a, b, c, col); break; }
        case 15: { ImVec2 a = Pt(fdp), b = Pt(fdp), c = Pt(fdp), d = Pt(fdp); if (fdp.ConsumeBool()) dl->AddQuad(a, b, c, d, col, Thickness(fdp)); else dl->AddQuadFilled(a, b, c, d, col); break; }
        case 16:
        {
            // Path API: arcs and curves, then stroke or fill.
            dl->PathClear();
            int n = fdp.ConsumeIntegralInRange<int>(1, 8);
            for (int i = 0; i < n; i++)
            {
                switch (fdp.ConsumeIntegralInRange<int>(0, 4))
                {
                case 0: dl->PathLineTo(Pt(fdp)); break;
                case 1: { ImVec2 c = Pt(fdp); float r = Radius(fdp); float a0 = fdp.ConsumeFloatingPointInRange<float>(-20.0f, 20.0f); float a1 = fdp.ConsumeFloatingPointInRange<float>(-20.0f, 20.0f); dl->PathArcTo(c, r, a0, a1, fdp.ConsumeIntegralInRange<int>(0, 128)); break; }
                case 2: { ImVec2 c = Pt(fdp); float r = Radius(fdp); dl->PathArcToFast(c, r, fdp.ConsumeIntegralInRange<int>(0, 48), fdp.ConsumeIntegralInRange<int>(0, 48)); break; }
                case 3: { if (dl->_Path.Size == 0) dl->PathLineTo(Pt(fdp)); /* curves continue the current path */ ImVec2 b = Pt(fdp), c = Pt(fdp), d = Pt(fdp); dl->PathBezierCubicCurveTo(b, c, d, fdp.ConsumeIntegralInRange<int>(0, 64)); break; }
                case 4: { ImVec2 a = Pt(fdp), b = Pt(fdp); float r = Radius(fdp); dl->PathRect(a, b, r, CornerFlags(fdp)); break; }
                }
            }
            if (fdp.ConsumeBool())
                dl->PathStroke(col, fdp.ConsumeBool() ? ImDrawFlags_Closed : ImDrawFlags_None, Thickness(fdp));
            else if (fdp.ConsumeBool())
                dl->PathFillConvex(col);
            else
                dl->PathFillConcave(col);
            break;
        }
        case 17: { ImVec2 p = Pt(fdp); std::string s = fdp.ConsumeRandomLengthString(64); dl->AddText(p, col, s.data(), s.data() + s.size()); break; }
        case 18:
        {
            ImVec2 p = Pt(fdp);
            float sz = fdp.ConsumeFloatingPointInRange<float>(1.0f, 200.0f);
            float wrap = fdp.ConsumeFloatingPointInRange<float>(0.0f, 500.0f);
            std::string s = fdp.ConsumeRandomLengthString(64);
            ImVec4 clip(0, 0, 800, 600);
            dl->AddText(ImGui::GetFont(), sz, p, col, s.data(), s.data() + s.size(), wrap, fdp.ConsumeBool() ? &clip : NULL);
            break;
        }
        case 19: { ImVec2 a = Pt(fdp), b = Pt(fdp); dl->PushClipRect(a, b, fdp.ConsumeBool()); dl->AddRectFilled(a, b, col); dl->PopClipRect(); break; }
        case 20: { ImVec2 a = Pt(fdp), b = Pt(fdp); dl->AddImageRounded(ImGui::GetIO().Fonts->TexRef, a, b, ImVec2(0, 0), ImVec2(1, 1), col, Radius(fdp), CornerFlags(fdp)); break; }
        }
    }
    ImGui::End();
    FuzzEndFrame();
    return 0;
}
