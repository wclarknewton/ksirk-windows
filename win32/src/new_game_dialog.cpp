#include "new_game_dialog.hpp"

#include <commctrl.h>

#include <algorithm>
#include <array>
#include <string>

namespace ksirk::win32 {

namespace {

constexpr int IDC_COUNT_COMBO = 3001;
constexpr int IDC_GOALS_CHECK = 3002;
constexpr int IDC_START_BTN = 3003;
constexpr int IDC_CANCEL_BTN = 3004;
constexpr int IDC_NAME_BASE = 3100;
constexpr int IDC_AI_BASE = 3200;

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
    NewGameOptions* result = nullptr;
    bool accepted = false;
    bool done = false;

    HWND countCombo = nullptr;
    HWND goalsCheck = nullptr;
    std::array<HWND, 6> nameEdits{};
    std::array<HWND, 6> aiChecks{};
    std::array<HWND, 6> rowLabels{};

    void updateRowEnabled()
    {
        int sel = static_cast<int>(SendMessageW(countCombo, CB_GETCURSEL, 0, 0));
        int count = std::clamp(sel + 2, 2, 6);
        for (int i = 0; i < 6; ++i) {
            BOOL en = (i < count) ? TRUE : FALSE;
            EnableWindow(rowLabels[static_cast<std::size_t>(i)], en);
            EnableWindow(nameEdits[static_cast<std::size_t>(i)], en);
            EnableWindow(aiChecks[static_cast<std::size_t>(i)], en);
        }
    }

    void collectResult()
    {
        int sel = static_cast<int>(SendMessageW(countCombo, CB_GETCURSEL, 0, 0));
        int count = std::clamp(sel + 2, 2, 6);
        result->useGoals = (SendMessageW(goalsCheck, BM_GETCHECK, 0, 0) == BST_CHECKED);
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
                cfg.nationality = world->nationalities[static_cast<std::size_t>(i) % world->nationalities.size()].name;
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

        auto setFont = [&](HWND ctrl) {
            if (st->font && ctrl) {
                SendMessageW(ctrl, WM_SETFONT, reinterpret_cast<WPARAM>(st->font), TRUE);
            }
        };

        HWND lblCount = CreateWindowExW(0, L"STATIC", L"Number of Players:",
            WS_CHILD | WS_VISIBLE, 18, 18, 130, 22, hwnd, nullptr, cs->hInstance, nullptr);
        setFont(lblCount);

        st->countCombo = CreateWindowExW(0, L"COMBOBOX", nullptr,
            WS_CHILD | WS_VISIBLE | CBS_DROPDOWNLIST | WS_TABSTOP,
            155, 14, 90, 160, hwnd, reinterpret_cast<HMENU>(static_cast<INT_PTR>(IDC_COUNT_COMBO)), cs->hInstance, nullptr);
        setFont(st->countCombo);
        for (int n = 2; n <= 6; ++n) {
            std::wstring label = std::to_wstring(n) + L" Players";
            SendMessageW(st->countCombo, CB_ADDSTRING, 0, reinterpret_cast<LPARAM>(label.c_str()));
        }
        SendMessageW(st->countCombo, CB_SETCURSEL, 2, 0); // Default: 4 players

        const std::array<const wchar_t*, 6> defaultNames = {
            L"Commander (You)", L"Napoleon", L"Wellington", L"Bismarck", L"Tokugawa", L"Garibaldi"
        };

        int y = 54;
        for (int i = 0; i < 6; ++i) {
            std::wstring lbl = L"Player " + std::to_wstring(i + 1) + L":";
            if (st->world && static_cast<std::size_t>(i) < st->world->nationalities.size()) {
                lbl += L" (" + utf8ToWide(st->world->nationalities[static_cast<std::size_t>(i)].name) + L")";
            }
            st->rowLabels[static_cast<std::size_t>(i)] = CreateWindowExW(0, L"STATIC", lbl.c_str(),
                WS_CHILD | WS_VISIBLE, 18, y + 3, 145, 22, hwnd, nullptr, cs->hInstance, nullptr);
            setFont(st->rowLabels[static_cast<std::size_t>(i)]);

            st->nameEdits[static_cast<std::size_t>(i)] = CreateWindowExW(WS_EX_CLIENTEDGE, L"EDIT", defaultNames[static_cast<std::size_t>(i)],
                WS_CHILD | WS_VISIBLE | ES_AUTOHSCROLL | WS_TABSTOP,
                168, y, 165, 24, hwnd, reinterpret_cast<HMENU>(static_cast<INT_PTR>(IDC_NAME_BASE + i)), cs->hInstance, nullptr);
            setFont(st->nameEdits[static_cast<std::size_t>(i)]);

            st->aiChecks[static_cast<std::size_t>(i)] = CreateWindowExW(0, L"BUTTON", L"AI",
                WS_CHILD | WS_VISIBLE | BS_AUTOCHECKBOX | WS_TABSTOP,
                345, y + 2, 55, 22, hwnd, reinterpret_cast<HMENU>(static_cast<INT_PTR>(IDC_AI_BASE + i)), cs->hInstance, nullptr);
            setFont(st->aiChecks[static_cast<std::size_t>(i)]);
            SendMessageW(st->aiChecks[static_cast<std::size_t>(i)], BM_SETCHECK, (i == 0) ? BST_UNCHECKED : BST_CHECKED, 0);

            y += 32;
        }

        st->goalsCheck = CreateWindowExW(0, L"BUTTON", L"Enable Secret Victory Goals (uncheck for World Domination)",
            WS_CHILD | WS_VISIBLE | BS_AUTOCHECKBOX | WS_TABSTOP,
            18, y + 6, 380, 24, hwnd, reinterpret_cast<HMENU>(static_cast<INT_PTR>(IDC_GOALS_CHECK)), cs->hInstance, nullptr);
        setFont(st->goalsCheck);
        SendMessageW(st->goalsCheck, BM_SETCHECK, BST_CHECKED, 0);

        HWND btnStart = CreateWindowExW(0, L"BUTTON", L"Start Game",
            WS_CHILD | WS_VISIBLE | BS_DEFPUSHBUTTON | WS_TABSTOP,
            195, y + 42, 100, 30, hwnd, reinterpret_cast<HMENU>(static_cast<INT_PTR>(IDC_START_BTN)), cs->hInstance, nullptr);
        setFont(btnStart);

        HWND btnCancel = CreateWindowExW(0, L"BUTTON", L"Cancel",
            WS_CHILD | WS_VISIBLE | BS_PUSHBUTTON | WS_TABSTOP,
            305, y + 42, 95, 30, hwnd, reinterpret_cast<HMENU>(static_cast<INT_PTR>(IDC_CANCEL_BTN)), cs->hInstance, nullptr);
        setFont(btnCancel);

        st->updateRowEnabled();
        return 0;
    }

    case WM_COMMAND: {
        const int id = LOWORD(wParam);
        const int code = HIWORD(wParam);
        if (id == IDC_COUNT_COMBO && code == CBN_SELCHANGE && st) {
            st->updateRowEnabled();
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
    state.result = &outOptions;

    RECT ownerRc{};
    GetWindowRect(owner, &ownerRc);
    const int dlgW = 432;
    const int dlgH = 370;
    const int x = ownerRc.left + std::max<int>(0, ((ownerRc.right - ownerRc.left) - dlgW) / 2);
    const int y = ownerRc.top + std::max<int>(0, ((ownerRc.bottom - ownerRc.top) - dlgH) / 2);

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
