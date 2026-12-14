// Fuzz target: ImGui::InputText / InputTextMultiline (InputTextEx + imstb_textedit.h) driven by keyboard,
// text and mouse events, with fuzzer-chosen flags (multiline, word-wrap, read-only, password, overwrite,
// callbacks) and initial text. Callbacks edit the buffer through the public
// ImGuiInputTextCallbackData::InsertChars/DeleteChars, and CallbackResize grows a heap buffer the way
// misc/cpp/imgui_stdlib.cpp does (mining b2c73596ae, 580c00c316).
#include "fuzz_common.h"
#include <algorithm>
#include <vector>

struct UserState
{
    std::vector<char>* buf;
    uint8_t action;
    std::string insert;
};

static int Callback(ImGuiInputTextCallbackData* d)
{
    UserState* st = (UserState*)d->UserData;
    if (d->EventFlag == ImGuiInputTextFlags_CallbackResize)
    {
        // Honor the requested BufSize (contract), like imgui_stdlib.cpp.
        st->buf->resize((size_t)d->BufSize);
        d->Buf = st->buf->data();
        return 0;
    }
    if (d->EventFlag == ImGuiInputTextFlags_CallbackCharFilter)
        return (d->EventChar == (ImWchar)st->action) ? 1 : 0;
    // Edit / Always / Completion / History: modify the text through the public helpers.
    switch (st->action % 4)
    {
    case 0:
        if (!st->insert.empty())
            d->InsertChars(d->CursorPos, st->insert.data(), st->insert.data() + st->insert.size());
        break;
    case 1:
        if (d->BufTextLen > 0)
        {
            int pos = st->action % (d->BufTextLen + 1);
            int count = ImMin((int)(st->action >> 4) + 1, d->BufTextLen - pos);
            if (count > 0)
                d->DeleteChars(pos, count);
        }
        break;
    case 2:
        d->SelectAll();
        break;
    default:
        break;
    }
    return 0;
}

extern "C" int LLVMFuzzerTestOneInput(const uint8_t* data, size_t size)
{
    FuzzedDataProvider fdp(data, size);
    ImGuiInputTextFlags flags = 0;
    static const ImGuiInputTextFlags optional[] = {
        ImGuiInputTextFlags_CharsDecimal, ImGuiInputTextFlags_CharsHexadecimal, ImGuiInputTextFlags_CharsScientific,
        ImGuiInputTextFlags_CharsUppercase, ImGuiInputTextFlags_CharsNoBlank, ImGuiInputTextFlags_AllowTabInput,
        ImGuiInputTextFlags_EnterReturnsTrue, ImGuiInputTextFlags_EscapeClearsAll, ImGuiInputTextFlags_CtrlEnterForNewLine,
        ImGuiInputTextFlags_ReadOnly, ImGuiInputTextFlags_Password, ImGuiInputTextFlags_AlwaysOverwrite,
        ImGuiInputTextFlags_AutoSelectAll, ImGuiInputTextFlags_NoHorizontalScroll, ImGuiInputTextFlags_NoUndoRedo,
        ImGuiInputTextFlags_ElideLeft, ImGuiInputTextFlags_CallbackCompletion, ImGuiInputTextFlags_CallbackHistory,
        ImGuiInputTextFlags_CallbackAlways, ImGuiInputTextFlags_CallbackCharFilter, ImGuiInputTextFlags_CallbackResize,
        ImGuiInputTextFlags_CallbackEdit, ImGuiInputTextFlags_WordWrap,
    };
    uint32_t bits = fdp.ConsumeIntegral<uint32_t>();
    for (int i = 0; i < IM_ARRAYSIZE(optional); i++)
        if (bits & (1u << i))
            flags |= optional[i];
    const bool multiline = fdp.ConsumeBool();
    // Drop the combinations InputTextEx() asserts against (API contract, see its IM_ASSERTs).
    if (multiline)
        flags &= ~(ImGuiInputTextFlags_CallbackHistory | ImGuiInputTextFlags_ElideLeft);
    else
        flags &= ~ImGuiInputTextFlags_WordWrap;
    if (flags & ImGuiInputTextFlags_AllowTabInput)
        flags &= ~ImGuiInputTextFlags_CallbackCompletion;
    if (flags & ImGuiInputTextFlags_Password)
        flags &= ~ImGuiInputTextFlags_WordWrap;

    UserState st;
    st.action = fdp.ConsumeIntegral<uint8_t>();
    st.insert = fdp.ConsumeRandomLengthString(32);
    st.insert.erase(std::remove(st.insert.begin(), st.insert.end(), '\0'), st.insert.end()); // text is a C string
    const size_t cap = fdp.ConsumeIntegralInRange<size_t>(1, 300);
    std::string initial = fdp.ConsumeRandomLengthString(256);
    std::vector<char> buf;
    if (flags & ImGuiInputTextFlags_CallbackResize)
        buf.resize(ImMax(initial.size() + 1, (size_t)1)); // buffer is grown on demand by the callback
    else
        buf.resize(cap); // fixed capacity: typing past it is truncated by InputText
    size_t n = ImMin(initial.size(), buf.size() - 1);
    memcpy(buf.data(), initial.data(), n);
    buf[n] = 0;
    st.buf = &buf;
    const float width = fdp.ConsumeFloatingPointInRange<float>(20.0f, 400.0f);

    FuzzImGuiContext ctx;
    ImGuiIO& io = ImGui::GetIO();
    io.ConfigInputTrickleEventQueue = fdp.ConsumeBool();
    const bool use_callback = (flags & (ImGuiInputTextFlags_CallbackCompletion | ImGuiInputTextFlags_CallbackHistory |
        ImGuiInputTextFlags_CallbackAlways | ImGuiInputTextFlags_CallbackCharFilter | ImGuiInputTextFlags_CallbackResize |
        ImGuiInputTextFlags_CallbackEdit)) != 0;
    for (int frame = 0; frame < 64; frame++)
    {
        FuzzBeginFrame();
        ImGui::SetNextWindowPos(ImVec2(0, 0));
        ImGui::SetNextWindowSize(ImVec2(500, 400));
        ImGui::Begin("Input");
        if (frame == 0)
            ImGui::SetKeyboardFocusHere();
        if (multiline)
            ImGui::InputTextMultiline("##text", buf.data(), buf.size(), ImVec2(width, width * 0.5f), flags, use_callback ? Callback : NULL, &st);
        else
        {
            ImGui::SetNextItemWidth(width);
            ImGui::InputText("##text", buf.data(), buf.size(), flags, use_callback ? Callback : NULL, &st);
        }
        ImGui::End();
        FuzzEndFrame();
        for (int e = 0; e < 4; e++)
            if (!FuzzQueueEvent(fdp, 500.0f, 400.0f))
                break;
        if (fdp.remaining_bytes() == 0 && frame > 2)
            break;
    }
    return 0;
}
