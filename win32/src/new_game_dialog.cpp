#include "new_game_dialog.hpp"

#include <commctrl.h>

#include <algorithm>
#include <array>
#include <string>

namespace ksirk::win32 {

namespace {

constexpr int IDC_COUNT_COMBO = 3001;
constexpr int IDC_GOALS_CHECK = 3002;
constexpr int IDC_CLAIM_CHECK = 3005;
constexpr int IDC_START_BTN = 3003;
constexpr int IDC_CANCEL_BTN = 3004;
constexpr int IDC_NAME_BASE = 3100;
constexpr int IDC_AI_BASE = 3200;
constexpr int IDC_NATION_BASE = 3300;

UINT queryWindowDpi(HWND hwnd)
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

std::string wideToUtf8(const std::wstring& w)
{
    if (w.empty()) return {};
    int n = WideCharToMultiByte(CP_UTF8, 0, w.c_str(), -1, nullptr, 0, nullptr, nullptr);
    if (n <= 1) return {};
    std::string out(static_cast<std::size_t>(n - 1), '\0');
    WideCharToMultiByte(CP_UTF8, 0, w.c_str(), -1, out.data(), n, nullptr, nullptr);
    return out;
}

struct DialogState {
    const ksirk::core::WorldDefinition* world = nullptr;
    HFONT font = nullptr;
    UINT dpi = 96;
    NewGameOptions* result = nullptr;
    bool accepted = false;
    bool done = false;

    HWND countCombo = nullptr;
    HWND goalsCheck = nullptr;
    HWND claimCheck = nullptr;
    std::array<HWND, 6> rowLabels{};
    std::array<HWND, 6> nationCombos{};
    std::array<HWND, 6> nameEdits{};
    std::array<HWND, 6> aiChecks{};
    std::array<int, 6> prevNationSel{0, 1, 2, 3, 4, 5};

    int dip(int v) const { return MulDiv(v, static_cast<int>(dpi), 96); }

    void updateRowEnabled()
    {
        int sel = static_cast<int>(SendMessageW(countCombo, CB_GETCURSEL, 0, 0));
        int count = std::clamp(sel + 2, 2, 6);
        for (int i = 0; i < 6; ++i) {
            BOOL en = (i < count) ? TRUE : FALSE;
            EnableWindow(rowLabels[static_cast<std::size_t>(i)], en);
            EnableWindow(nationCombos[static_cast<std::size_t>(i)], en);
            EnableWindow(nameEdits[static_cast<std::size_t>(i)], en);
            EnableWindow(aiChecks[static_cast<std::size_t>(i)], en);
        }
    }

    void handleNationChanged(int rowIdx)
    {
        if (rowIdx < 0 || rowIdx >= 6) return;
        const int newSel = static_cast<int>(SendMessageW(nationCombos[static_cast<std::size_t>(rowIdx)], CB_GETCURSEL, 0, 0));
        const int oldSel = prevNationSel[static_cast<std::size_t>(rowIdx)];
        if (newSel < 0 || newSel == oldSel) return;

        // Swap if another slot already has this nation so flags stay unique
        for (int j = 0; j < 6; ++j) {
            if (j == rowIdx) continue;
            const int otherSel = static_cast<int>(SendMessageW(nationCombos[static_cast<std::size_t>(j)], CB_GETCURSEL, 0, 0));
            if (otherSel == newSel) {
                SendMessageW(nationCombos[static_cast<std::size_t>(j)], CB_SETCURSEL, static_cast<WPARAM>(oldSel), 0);
                prevNationSel[static_cast<std::size_t>(j)] = oldSel;
                break;
            }
        }
        prevNationSel[static_cast<std::size_t>(rowIdx)] = newSel;
    }

    void collectResult()
    {
        int sel = static_cast<int>(SendMessageW(countCombo, CB_GETCURSEL, 0, 0));
        int count = std::clamp(sel + 2, 2, 6);
        result->useGoals = (SendMessageW(goalsCheck, BM_GETCHECK, 0, 0) == BST_CHECKED);
        result->claimCountriesManually = (SendMessageW(claimCheck, BM_GETCHECK, 0, 0) == BST_CHECKED);
        result->players.clear();
        for (int i = 0; i < count; ++i) {
            wchar_t buf[128]{};
            GetWindowTextW(nameEdits[static_cast<std::size_t>(i)], buf, 128);
            std::string name = wideToUtf8(buf);
            if (name.empty()) {
                name = "Player " + std::to_string(i + 1);
            }
            ksirk::core::PlayerConfig cfg;
            cfg.name = std::move(name);
            cfg.isAI = (SendMessageW(aiChecks[static_cast<std::size_t>(i)], BM_GETCHECK, 0, 0) == BST_CHECKED);
            if (world && !world->nationalities.empty()) {
                int nSel = static_cast<int>(SendMessageW(nationCombos[static_cast<std::size_t>(i)], CB_GETCURSEL, 0, 0));
                if (nSel < 0 || static_cast<std::size_t>(nSel) >= world->nationalities.size()) {
                    nSel = i % static_cast<int>(world->nationalities.size());
                }
                cfg.nationality = world->nationalities[static_cast<std::size_t>(nSel)].name;
            }
            result->players.push_back(std::move(cfg));
        }
    }
};

LRESULT CALLBACK newGameDlgProc(HWND hwnd, UINT msg, WPARAM wParam, LPARAM lParam)
{
    auto* st = reinterpret_cast<DialogState*>(GetWindowLongPtrW(hwnd, GWLP_USERDATA));
    switch (msg) {
    case WM_CREATE: {
        auto* cs = reinterpret_cast<CREATESTRUCTW*>(lParam);
        st = reinterpret_cast<DialogState*>(cs->lpCreateParams);
        SetWindowLongPtrW(hwnd, GWLP_USERDATA, reinterpret_cast<LONG_PTR>(st));

        auto S = [&](int v) { return st->dip(v); };
        auto setFont = [&](HWND ctrl) {
            if (st->font && ctrl) {
                SendMessageW(ctrl, WM_SETFONT, reinterpret_cast<WPARAM>(st->font), TRUE);
            }
        };

        HWND lblCount = CreateWindowExW(0, L"STATIC", L"Number of Players:",
            WS_CHILD | WS_VISIBLE, S(18), S(20), S(150), S(24), hwnd, nullptr, cs->hInstance, nullptr);
        setFont(lblCount);

        st->countCombo = CreateWindowExW(0, L"COMBOBOX", nullptr,
            WS_CHILD | WS_VISIBLE | CBS_DROPDOWNLIST | WS_TABSTOP,
            S(172), S(16), S(120), S(180), hwnd, reinterpret_cast<HMENU>(static_cast<INT_PTR>(IDC_COUNT_COMBO)), cs->hInstance, nullptr);
        setFont(st->countCombo);
        for (int n = 2; n <= 6; ++n) {
            std::wstring label = std::to_wstring(n) + L" Players";
            SendMessageW(st->countCombo, CB_ADDSTRING, 0, reinterpret_cast<LPARAM>(label.c_str()));
        }
        SendMessageW(st->countCombo, CB_SETCURSEL, 2, 0); // Default: 4 players

        // Column headers
        HWND hdrPos = CreateWindowExW(0, L"STATIC", L"Pos", WS_CHILD | WS_VISIBLE, S(18), S(54), S(34), S(20), hwnd, nullptr, cs->hInstance, nullptr);
        HWND hdrNat = CreateWindowExW(0, L"STATIC", L"Country / Flag", WS_CHILD | WS_VISIBLE, S(56), S(54), S(150), S(20), hwnd, nullptr, cs->hInstance, nullptr);
        HWND hdrName = CreateWindowExW(0, L"STATIC", L"Player Name", WS_CHILD | WS_VISIBLE, S(214), S(54), S(175), S(20), hwnd, nullptr, cs->hInstance, nullptr);
        HWND hdrAi = CreateWindowExW(0, L"STATIC", L"AI", WS_CHILD | WS_VISIBLE, S(398), S(54), S(40), S(20), hwnd, nullptr, cs->hInstance, nullptr);
        setFont(hdrPos); setFont(hdrNat); setFont(hdrName); setFont(hdrAi);

        const std::array<const wchar_t*, 6> defaultNames = {
            L"Commander (You)", L"Napoleon", L"Wellington", L"Bismarck", L"Tokugawa", L"Garibaldi"
        };

        int y = 78;
        const int nationCount = (st->world && !st->world->nationalities.empty())
            ? static_cast<int>(st->world->nationalities.size()) : 0;

        for (int i = 0; i < 6; ++i) {
            std::wstring lbl = L"P" + std::to_wstring(i + 1) + L":";
            st->rowLabels[static_cast<std::size_t>(i)] = CreateWindowExW(0, L"STATIC", lbl.c_str(),
                WS_CHILD | WS_VISIBLE, S(18), S(y + 4), S(34), S(24), hwnd, nullptr, cs->hInstance, nullptr);
            setFont(st->rowLabels[static_cast<std::size_t>(i)]);

            st->nationCombos[static_cast<std::size_t>(i)] = CreateWindowExW(0, L"COMBOBOX", nullptr,
                WS_CHILD | WS_VISIBLE | CBS_DROPDOWNLIST | WS_TABSTOP,
                S(56), S(y), S(150), S(200), hwnd, reinterpret_cast<HMENU>(static_cast<INT_PTR>(IDC_NATION_BASE + i)), cs->hInstance, nullptr);
            setFont(st->nationCombos[static_cast<std::size_t>(i)]);
            if (nationCount > 0) {
                for (const auto& nat : st->world->nationalities) {
                    std::wstring nw = utf8ToWide(nat.name);
                    SendMessageW(st->nationCombos[static_cast<std::size_t>(i)], CB_ADDSTRING, 0, reinterpret_cast<LPARAM>(nw.c_str()));
                }
                const int defSel = i % nationCount;
                SendMessageW(st->nationCombos[static_cast<std::size_t>(i)], CB_SETCURSEL, static_cast<WPARAM>(defSel), 0);
                st->prevNationSel[static_cast<std::size_t>(i)] = defSel;
            }

            st->nameEdits[static_cast<std::size_t>(i)] = CreateWindowExW(WS_EX_CLIENTEDGE, L"EDIT", defaultNames[static_cast<std::size_t>(i)],
                WS_CHILD | WS_VISIBLE | ES_AUTOHSCROLL | WS_TABSTOP,
                S(214), S(y), S(176), S(28), hwnd, reinterpret_cast<HMENU>(static_cast<INT_PTR>(IDC_NAME_BASE + i)), cs->hInstance, nullptr);
            setFont(st->nameEdits[static_cast<std::size_t>(i)]);

            st->aiChecks[static_cast<std::size_t>(i)] = CreateWindowExW(0, L"BUTTON", L"AI",
                WS_CHILD | WS_VISIBLE | BS_AUTOCHECKBOX | WS_TABSTOP,
                S(398), S(y + 2), S(56), S(24), hwnd, reinterpret_cast<HMENU>(static_cast<INT_PTR>(IDC_AI_BASE + i)), cs->hInstance, nullptr);
            setFont(st->aiChecks[static_cast<std::size_t>(i)]);
            SendMessageW(st->aiChecks[static_cast<std::size_t>(i)], BM_SETCHECK, (i == 0) ? BST_UNCHECKED : BST_CHECKED, 0);

            y += 36;
        }

        // Game-mode checkboxes: both OFF by default
        st->goalsCheck = CreateWindowExW(0, L"BUTTON", L"Enable Secret Victory Goals (unchecked = World Domination)",
            WS_CHILD | WS_VISIBLE | BS_AUTOCHECKBOX | WS_TABSTOP,
            S(18), S(y + 8), S(440), S(26), hwnd, reinterpret_cast<HMENU>(static_cast<INT_PTR>(IDC_GOALS_CHECK)), cs->hInstance, nullptr);
        setFont(st->goalsCheck);
        SendMessageW(st->goalsCheck, BM_SETCHECK, BST_UNCHECKED, 0);

        st->claimCheck = CreateWindowExW(0, L"BUTTON", L"Draft starting territories turn-by-turn (unchecked = random map)",
            WS_CHILD | WS_VISIBLE | BS_AUTOCHECKBOX | WS_TABSTOP,
            S(18), S(y + 38), S(440), S(26), hwnd, reinterpret_cast<HMENU>(static_cast<INT_PTR>(IDC_CLAIM_CHECK)), cs->hInstance, nullptr);
        setFont(st->claimCheck);
        SendMessageW(st->claimCheck, BM_SETCHECK, BST_UNCHECKED, 0);

        HWND btnStart = CreateWindowExW(0, L"BUTTON", L"Start Game",
            WS_CHILD | WS_VISIBLE | BS_DEFPUSHBUTTON | WS_TABSTOP,
            S(240), S(y + 76), S(108), S(34), hwnd, reinterpret_cast<HMENU>(static_cast<INT_PTR>(IDC_START_BTN)), cs->hInstance, nullptr);
        setFont(btnStart);

        HWND btnCancel = CreateWindowExW(0, L"BUTTON", L"Cancel",
            WS_CHILD | WS_VISIBLE | BS_PUSHBUTTON | WS_TABSTOP,
            S(356), S(y + 76), S(100), S(34), hwnd, reinterpret_cast<HMENU>(static_cast<INT_PTR>(IDC_CANCEL_BTN)), cs->hInstance, nullptr);
        setFont(btnCancel);

        st->updateRowEnabled();
        return 0;
    }

    case WM_COMMAND: {
        const int id = LOWORD(wParam);
        const int code = HIWORD(wParam);
        if (id == IDC_COUNT_COMBO && code == CBN_SELCHANGE && st) {
            st->updateRowEnabled();
        } else if (id >= IDC_NATION_BASE && id < IDC_NATION_BASE + 6 && code == CBN_SELCHANGE && st) {
            st->handleNationChanged(id - IDC_NATION_BASE);
        } else if (id == IDC_START_BTN && st) {
            st->collectResult();
            st->accepted = true;
            st->done = true;
            DestroyWindow(hwnd);
        } else if (id == IDC_CANCEL_BTN && st) {
            st->accepted = false;
            st->done = true;
            DestroyWindow(hwnd);
        }
        return 0;
    }

    case WM_CLOSE:
        if (st) {
            st->accepted = false;
            st->done = true;
        }
        DestroyWindow(hwnd);
        return 0;
    }
    return DefWindowProcW(hwnd, msg, wParam, lParam);
}

} // namespace

bool showNewGameDialog(
    HWND owner,
    HINSTANCE hInstance,
    HFONT uiFont,
    const ksirk::core::WorldDefinition& world,
    NewGameOptions& outOptions)
{
    static bool registered = false;
    const wchar_t* kClassName = L"KsirKNewGameDialogClass";
    if (!registered) {
        WNDCLASSEXW wc{};
        wc.cbSize = sizeof(wc);
        wc.lpfnWndProc = newGameDlgProc;
        wc.hInstance = hInstance;
        wc.hCursor = LoadCursorW(nullptr, IDC_ARROW);
        wc.hbrBackground = reinterpret_cast<HBRUSH>(COLOR_BTNFACE + 1);
        wc.lpszClassName = kClassName;
        RegisterClassExW(&wc);
        registered = true;
    }

    DialogState state;
    state.world = &world;
    state.font = uiFont;
    state.dpi = queryWindowDpi(owner);
    state.result = &outOptions;

    MONITORINFO mi{};
    mi.cbSize = sizeof(mi);
    HMONITOR hMon = MonitorFromWindow(owner, MONITOR_DEFAULTTONEAREST);
    RECT workArea{};
    if (GetMonitorInfoW(hMon, &mi)) {
        workArea = mi.rcWork;
    } else {
        SystemParametersInfoW(SPI_GETWORKAREA, 0, &workArea, 0);
    }

    const int dlgW = state.dip(488);
    const int dlgH = state.dip(466);

    RECT anchorRc = workArea;
    if (owner && !IsIconic(owner)) {
        RECT ownerRc{};
        if (GetWindowRect(owner, &ownerRc)
            && ownerRc.right > ownerRc.left
            && ownerRc.bottom > ownerRc.top
            && ownerRc.left > -10000 && ownerRc.top > -10000) {
            anchorRc = ownerRc;
        }
    }

    int x = anchorRc.left + ((anchorRc.right - anchorRc.left) - dlgW) / 2;
    int y = anchorRc.top + ((anchorRc.bottom - anchorRc.top) - dlgH) / 2;
    x = std::clamp(x, static_cast<int>(workArea.left), std::max<int>(workArea.left, workArea.right - dlgW));
    y = std::clamp(y, static_cast<int>(workArea.top), std::max<int>(workArea.top, workArea.bottom - dlgH));

    EnableWindow(owner, FALSE);
    HWND dlg = CreateWindowExW(
        WS_EX_DLGMODALFRAME,
        kClassName,
        L"New KsirK Game",
        WS_POPUP | WS_CAPTION | WS_SYSMENU | WS_VISIBLE,
        x, y, dlgW, dlgH,
        owner,
        nullptr,
        hInstance,
        &state);
    BringWindowToTop(dlg);
    SetForegroundWindow(dlg);

    MSG msg{};
    while (!state.done && GetMessageW(&msg, nullptr, 0, 0) > 0) {
        if (!IsDialogMessageW(dlg, &msg)) {
            TranslateMessage(&msg);
            DispatchMessageW(&msg);
        }
    }

    EnableWindow(owner, TRUE);
    SetForegroundWindow(owner);
    return state.accepted;
}

} // namespace ksirk::win32
