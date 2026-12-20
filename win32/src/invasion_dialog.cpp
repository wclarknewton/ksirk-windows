#include "invasion_dialog.hpp"

#include <commctrl.h>

#include <algorithm>
#include <string>

namespace ksirk::win32 {

namespace {

constexpr int IDC_INV_SLIDER = 4001;
constexpr int IDC_INV_MIN = 4002;
constexpr int IDC_INV_HALF = 4003;
constexpr int IDC_INV_ALL = 4004;
constexpr int IDC_INV_OK = 4005;

UINT queryDpi(HWND hwnd)
{
    using GetDpiForWindowFn = UINT(WINAPI*)(HWND);
    static auto fn = reinterpret_cast<GetDpiForWindowFn>(
        GetProcAddress(GetModuleHandleW(L"user32.dll"), "GetDpiForWindow"));
    if (fn && hwnd) {
        UINT d = fn(hwnd);
        if (d >= 96) return d;
    }
    HDC hdc = GetDC(hwnd);
    UINT d = hdc ? static_cast<UINT>(GetDeviceCaps(hdc, LOGPIXELSX)) : 96u;
    if (hdc) ReleaseDC(hwnd, hdc);
    return std::max(96u, d);
}

std::wstring utf8ToWide(const std::string& utf8)
{
    if (utf8.empty()) return {};
    int n = MultiByteToWideChar(CP_UTF8, 0, utf8.c_str(), -1, nullptr, 0);
    if (n <= 1) return {};
    std::wstring out(static_cast<std::size_t>(n - 1), L'\0');
    MultiByteToWideChar(CP_UTF8, 0, utf8.c_str(), -1, out.data(), n);
    return out;
}

struct InvasionState {
    HFONT uiFont = nullptr;
    HFONT boldFont = nullptr;
    UINT dpi = 96;
    std::wstring fromName;
    std::wstring toName;
    std::uint32_t totalFromArmies = 0;
    std::uint32_t minMove = 1;
    std::uint32_t maxMove = 1;
    std::uint32_t chosenMove = 1;
    bool done = false;

    HWND lblSummary = nullptr;
    HWND slider = nullptr;

    int dip(int v) const { return MulDiv(v, static_cast<int>(dpi), 96); }

    void updateSummary()
    {
        const auto pos = static_cast<std::uint32_t>(SendMessageW(slider, TBM_GETPOS, 0, 0));
        chosenMove = std::clamp(pos, minMove, maxMove);
        const std::uint32_t staying = (totalFromArmies > chosenMove) ? (totalFromArmies - chosenMove) : 1u;
        std::wstring text = L"Move " + std::to_wstring(chosenMove) + L" into " + toName
            + L"   (leave " + std::to_wstring(staying) + L" in " + fromName + L")";
        SetWindowTextW(lblSummary, text.c_str());
    }
};

LRESULT CALLBACK invasionDlgProc(HWND hwnd, UINT msg, WPARAM wParam, LPARAM lParam)
{
    auto* st = reinterpret_cast<InvasionState*>(GetWindowLongPtrW(hwnd, GWLP_USERDATA));
    switch (msg) {
    case WM_CREATE: {
        auto* cs = reinterpret_cast<CREATESTRUCTW*>(lParam);
        st = reinterpret_cast<InvasionState*>(cs->lpCreateParams);
        SetWindowLongPtrW(hwnd, GWLP_USERDATA, reinterpret_cast<LONG_PTR>(st));

        auto S = [&](int v) { return st->dip(v); };
        auto setFont = [&](HWND ctrl, bool bold = false) {
            HFONT f = bold ? st->boldFont : st->uiFont;
            if (ctrl && f) SendMessageW(ctrl, WM_SETFONT, reinterpret_cast<WPARAM>(f), TRUE);
        };

        std::wstring title = L"Conquered " + st->toName + L" from " + st->fromName + L"!";
        HWND lblHdr = CreateWindowExW(0, L"STATIC", title.c_str(),
            WS_CHILD | WS_VISIBLE, S(18), S(16), S(384), S(26), hwnd, nullptr, cs->hInstance, nullptr);
        setFont(lblHdr, true);

        st->lblSummary = CreateWindowExW(0, L"STATIC", L"",
            WS_CHILD | WS_VISIBLE, S(18), S(48), S(384), S(24), hwnd, nullptr, cs->hInstance, nullptr);
        setFont(st->lblSummary);

        st->slider = CreateWindowExW(0, TRACKBAR_CLASSW, nullptr,
            WS_CHILD | WS_VISIBLE | TBS_AUTOTICKS | WS_TABSTOP,
            S(16), S(78), S(388), S(36), hwnd, reinterpret_cast<HMENU>(static_cast<INT_PTR>(IDC_INV_SLIDER)), cs->hInstance, nullptr);
        SendMessageW(st->slider, TBM_SETRANGEMIN, FALSE, static_cast<LPARAM>(st->minMove));
        SendMessageW(st->slider, TBM_SETRANGEMAX, TRUE, static_cast<LPARAM>(st->maxMove));
        SendMessageW(st->slider, TBM_SETPOS, TRUE, static_cast<LPARAM>(st->maxMove));

        HWND btnMin = CreateWindowExW(0, L"BUTTON", L"Keep Min",
            WS_CHILD | WS_VISIBLE | BS_PUSHBUTTON | WS_TABSTOP,
            S(18), S(124), S(88), S(32), hwnd, reinterpret_cast<HMENU>(static_cast<INT_PTR>(IDC_INV_MIN)), cs->hInstance, nullptr);
        setFont(btnMin);

        HWND btnHalf = CreateWindowExW(0, L"BUTTON", L"Split 50/50",
            WS_CHILD | WS_VISIBLE | BS_PUSHBUTTON | WS_TABSTOP,
            S(112), S(124), S(96), S(32), hwnd, reinterpret_cast<HMENU>(static_cast<INT_PTR>(IDC_INV_HALF)), cs->hInstance, nullptr);
        setFont(btnHalf);

        HWND btnAll = CreateWindowExW(0, L"BUTTON", L"Move All",
            WS_CHILD | WS_VISIBLE | BS_PUSHBUTTON | WS_TABSTOP,
            S(214), S(124), S(86), S(32), hwnd, reinterpret_cast<HMENU>(static_cast<INT_PTR>(IDC_INV_ALL)), cs->hInstance, nullptr);
        setFont(btnAll);

        HWND btnOk = CreateWindowExW(0, L"BUTTON", L"Move",
            WS_CHILD | WS_VISIBLE | BS_DEFPUSHBUTTON | WS_TABSTOP,
            S(310), S(124), S(92), S(32), hwnd, reinterpret_cast<HMENU>(static_cast<INT_PTR>(IDC_INV_OK)), cs->hInstance, nullptr);
        setFont(btnOk, true);

        st->updateSummary();
        SetFocus(btnOk);
        return 0;
    }

    case WM_HSCROLL:
        if (st && reinterpret_cast<HWND>(lParam) == st->slider) {
            st->updateSummary();
        }
        return 0;

    case WM_COMMAND:
        if (!st) return 0;
        switch (LOWORD(wParam)) {
        case IDC_INV_MIN:
            st->chosenMove = st->minMove;
            st->done = true;
            DestroyWindow(hwnd);
            return 0;
        case IDC_INV_HALF: {
            const std::uint32_t half = std::clamp(st->totalFromArmies / 2u, st->minMove, st->maxMove);
            st->chosenMove = half;
            st->done = true;
            DestroyWindow(hwnd);
            return 0;
        }
        case IDC_INV_ALL:
            st->chosenMove = st->maxMove;
            st->done = true;
            DestroyWindow(hwnd);
            return 0;
        case IDC_INV_OK:
        case IDOK:
            st->updateSummary();
            st->done = true;
            DestroyWindow(hwnd);
            return 0;
        }
        return 0;

    case WM_CLOSE:
        if (st) {
            st->updateSummary();
            st->done = true;
        }
        DestroyWindow(hwnd);
        return 0;
    }
    return DefWindowProcW(hwnd, msg, wParam, lParam);
}

} // namespace

std::uint32_t showInvasionDialog(
    HWND owner,
    HINSTANCE hInstance,
    HFONT uiFont,
    HFONT boldFont,
    const std::string& fromCountryName,
    const std::string& toCountryName,
    std::uint32_t totalFromArmies,
    std::uint32_t minMove,
    std::uint32_t maxMove)
{
    if (minMove >= maxMove) {
        return maxMove;
    }

    static bool registered = false;
    const wchar_t* kClassName = L"KsirKInvasionDialogClass";
    if (!registered) {
        WNDCLASSEXW wc{};
        wc.cbSize = sizeof(wc);
        wc.lpfnWndProc = invasionDlgProc;
        wc.hInstance = hInstance;
        wc.hCursor = LoadCursorW(nullptr, IDC_ARROW);
        wc.hbrBackground = reinterpret_cast<HBRUSH>(COLOR_BTNFACE + 1);
        wc.lpszClassName = kClassName;
        RegisterClassExW(&wc);
        registered = true;
    }

    InvasionState state;
    state.uiFont = uiFont;
    state.boldFont = boldFont;
    state.dpi = queryDpi(owner);
    state.fromName = utf8ToWide(fromCountryName);
    state.toName = utf8ToWide(toCountryName);
    state.totalFromArmies = totalFromArmies;
    state.minMove = minMove;
    state.maxMove = maxMove;
    state.chosenMove = maxMove;

    RECT ownerRc{};
    GetWindowRect(owner, &ownerRc);
    const int dlgW = state.dip(436);
    const int dlgH = state.dip(205);
    const int x = ownerRc.left + std::max<int>(0, ((ownerRc.right - ownerRc.left) - dlgW) / 2);
    const int y = ownerRc.top + std::max<int>(0, ((ownerRc.bottom - ownerRc.top) - dlgH) / 2);

    EnableWindow(owner, FALSE);
    HWND dlg = CreateWindowExW(
        WS_EX_DLGMODALFRAME,
        kClassName,
        L"Invade Territory",
        WS_POPUP | WS_CAPTION | WS_VISIBLE,
        x, y, dlgW, dlgH,
        owner,
        nullptr,
        hInstance,
        &state);

    MSG msg{};
    while (!state.done && GetMessageW(&msg, nullptr, 0, 0) > 0) {
        if (!IsDialogMessageW(dlg, &msg)) {
            TranslateMessage(&msg);
            DispatchMessageW(&msg);
        }
    }

    EnableWindow(owner, TRUE);
    SetForegroundWindow(owner);
    return state.chosenMove;
}

} // namespace ksirk::win32
