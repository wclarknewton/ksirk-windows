#include "invasion_dialog.hpp"
#include "map_renderer.hpp"
#include "new_game_dialog.hpp"

#include "ksirk_core/ai_controller.hpp"
#include "ksirk_core/game_engine.hpp"
#include "ksirk_core/serialization.hpp"
#include "ksirk_core/world_definition.hpp"

#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <windows.h>
#include <windowsx.h>
#include <commctrl.h>
#include <commdlg.h>

#include <algorithm>
#include <filesystem>
#include <sstream>
#include <string>
#include <vector>

namespace {

using namespace ksirk::core;
using namespace ksirk::win32;

// Menu & Control IDs
constexpr int IDM_FILE_NEW = 1001;
constexpr int IDM_FILE_OPEN = 1002;
constexpr int IDM_FILE_SAVE = 1003;
constexpr int IDM_FILE_EXIT = 1004;
constexpr int IDM_TURN_END = 1010;
constexpr int IDM_TURN_AUTOPLACE = 1011;
constexpr int IDM_TURN_GOAL = 1012;
constexpr int IDM_VIEW_NUMBERS = 1015;
constexpr int IDM_HELP_HOWTO = 1020;
constexpr int IDM_HELP_ABOUT = 1021;

constexpr int IDC_DICE_COMBO = 2001;
constexpr int IDC_FORTIFY_CHECK = 2002;
constexpr int IDC_MOVE_SLIDER = 2003;
constexpr int IDC_CONFIRM_MOVE = 2004;
constexpr int IDC_AUTOPLACE_BTN = 2005;
constexpr int IDC_GOAL_BTN = 2006;
constexpr int IDC_ENDTURN_BTN = 2007;
constexpr int IDC_FASTAI_CHECK = 2008;
constexpr int IDC_PLAYERS_LIST = 2009;
constexpr int IDC_LOG_LIST = 2010;
constexpr int IDC_STATUSBAR = 2011;
constexpr int IDC_AUTOATK_CHECK = 2012;

constexpr UINT_PTR TIMER_AI_STEP = 1;
constexpr UINT_PTR TIMER_CLEAR_BATTLE = 2;
constexpr UINT_PTR TIMER_AUTO_ATTACK = 3;
constexpr UINT_PTR TIMER_INVADE_PROMPT = 4;

constexpr int kSidebarDipWidth = 380;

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

std::filesystem::path getExeDir()
{
    wchar_t buf[MAX_PATH]{};
    GetModuleFileNameW(nullptr, buf, MAX_PATH);
    return std::filesystem::path(buf).parent_path();
}

std::filesystem::path findDefaultSkinDir()
{
    const auto exeDir = getExeDir();
    const std::vector<std::filesystem::path> candidates = {
        exeDir / "skins" / "default",
        exeDir / "data" / "ksirk" / "skins" / "default",
        exeDir.parent_path() / "ksirk" / "ksirk" / "skins" / "default",
        exeDir.parent_path() / "ksirk" / "skins" / "default",
        exeDir.parent_path().parent_path() / "ksirk" / "ksirk" / "skins" / "default",
        std::filesystem::current_path() / "skins" / "default",
        std::filesystem::current_path() / "ksirk" / "skins" / "default",
    };
    for (const auto& c : candidates) {
        std::error_code ec;
        if (std::filesystem::exists(c / "Data" / "world.desktop", ec)) {
            return c;
        }
    }
    return {};
}

std::wstring phaseDisplayName(GamePhase p)
{
    switch (p) {
    case GamePhase::Setup: return L"Setup";
    case GamePhase::ClaimCountries: return L"Draft Countries";
    case GamePhase::InitialDistribution: return L"Initial Deployment";
    case GamePhase::DistributeArmies: return L"Reinforcements";
    case GamePhase::SelectAttack: return L"Attack & Fortify";
    case GamePhase::Invade: return L"Invade Territory";
    case GamePhase::GameOver: return L"Game Over";
    }
    return L"";
}

std::wstring formatGoalText(const GameEngine& engine, int playerId)
{
    if (playerId < 0 || static_cast<std::size_t>(playerId) >= engine.players().size()) {
        return L"No player selected.";
    }
    const auto& p = engine.players()[static_cast<std::size_t>(playerId)];
    const auto& g = p.goal.definition;
    std::wostringstream ss;
    ss << utf8ToWide(p.name) << L" (" << utf8ToWide(p.nationality) << L")\n\nObjective:\n";
    switch (g.type) {
    case GoalType::WorldDomination:
        ss << L"Conquer the entire world (all " << engine.world().countries.size() << L" territories).";
        break;
    case GoalType::Countries:
        ss << L"Conquer at least " << g.nbCountries << L" territories";
        if (g.nbArmiesByCountry > 0) {
            ss << L" with at least " << g.nbArmiesByCountry << L" armies in each.";
        } else {
            ss << L".";
        }
        break;
    case GoalType::Continents: {
        ss << L"Conquer the following continents: ";
        for (std::size_t i = 0; i < g.continents.size(); ++i) {
            if (i > 0) ss << L", ";
            if (g.continents[i] == "*") {
                ss << L"any 1 additional continent of your choice";
            } else {
                ss << utf8ToWide(g.continents[i]);
            }
        }
        ss << L".";
        break;
    }
    case GoalType::EliminatePlayer: {
        const int tid = p.goal.targetPlayerId;
        if (tid >= 0 && static_cast<std::size_t>(tid) < engine.players().size()) {
            const auto& target = engine.players()[static_cast<std::size_t>(tid)];
            ss << L"Eliminate " << utf8ToWide(target.name) << L" (" << utf8ToWide(target.nationality) << L").\n"
               << L"Fallback if eliminated by someone else: conquer " << g.nbCountriesFallback << L" territories.";
        } else {
            ss << L"Conquer " << g.nbCountriesFallback << L" territories.";
        }
        break;
    }
    }
    return ss.str();
}

struct AppState {
    HINSTANCE hInstance = nullptr;
    HWND mainHwnd = nullptr;
    HWND mapHwnd = nullptr;
    HWND statusHwnd = nullptr;
    UINT dpi = 96;
    HFONT uiFont = nullptr;
    HFONT boldFont = nullptr;
    HFONT listFont = nullptr;

    // Sidebar controls
    HWND lblTurnHeader = nullptr;
    HWND lblPhaseInfo = nullptr;
    HWND lblCountryInfo = nullptr;
    HWND lblDice = nullptr;
    HWND diceCombo = nullptr;
    HWND autoAttackCheck = nullptr;
    HWND fortifyCheck = nullptr;
    HWND lblMove = nullptr;
    HWND moveSlider = nullptr;
    HWND btnConfirmMove = nullptr;
    HWND btnAutoPlace = nullptr;
    HWND btnGoal = nullptr;
    HWND btnEndTurn = nullptr;
    HWND fastAiCheck = nullptr;
    HWND lblPlayers = nullptr;
    HWND playersList = nullptr;
    HWND lblLog = nullptr;
    HWND logList = nullptr;

    std::filesystem::path skinDir;
    WorldDefinition loadedWorldDef;
    GameEngine engine;
    AiController ai;
    MapRenderer renderer;
    RenderViewState view;

    int pendingShiftFrom = -1;
    int pendingShiftTo = -1;
    bool autoAttackActive = false;
    int autoAttackFrom = -1;
    int autoAttackTo = -1;
    bool pendingInvadePrompt = false;
    int pendingInvadeFrom = -1;
    int pendingInvadeTo = -1;
    UINT nextAiDelayMs = 320;
    bool mouseTracking = false;
    bool gameOverAnnounced = false;
    std::wstring customStatusHint;

    int dip(int v) const { return MulDiv(v, static_cast<int>(dpi), 96); }
    float dpiScale() const { return static_cast<float>(dpi) / 96.0f; }

    void recreateFonts()
    {
        if (uiFont) DeleteObject(uiFont);
        if (boldFont) DeleteObject(boldFont);
        if (listFont) DeleteObject(listFont);

        uiFont = CreateFontW(-dip(16), 0, 0, 0, FW_NORMAL, FALSE, FALSE, FALSE,
            DEFAULT_CHARSET, OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS, CLEARTYPE_QUALITY,
            DEFAULT_PITCH | FF_DONTCARE, L"Segoe UI");
        boldFont = CreateFontW(-dip(18), 0, 0, 0, FW_BOLD, FALSE, FALSE, FALSE,
            DEFAULT_CHARSET, OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS, CLEARTYPE_QUALITY,
            DEFAULT_PITCH | FF_DONTCARE, L"Segoe UI");
        listFont = CreateFontW(-dip(14), 0, 0, 0, FW_NORMAL, FALSE, FALSE, FALSE,
            DEFAULT_CHARSET, OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS, CLEARTYPE_QUALITY,
            DEFAULT_PITCH | FF_DONTCARE, L"Segoe UI");

        auto apply = [](HWND ctrl, HFONT f) {
            if (ctrl && f) SendMessageW(ctrl, WM_SETFONT, reinterpret_cast<WPARAM>(f), TRUE);
        };
        apply(lblTurnHeader, boldFont);
        apply(lblPhaseInfo, uiFont);
        apply(lblCountryInfo, uiFont);
        apply(lblDice, uiFont);
        apply(diceCombo, uiFont);
        apply(autoAttackCheck, uiFont);
        apply(fortifyCheck, uiFont);
        apply(fastAiCheck, uiFont);
        apply(lblMove, uiFont);
        apply(btnConfirmMove, uiFont);
        apply(btnAutoPlace, uiFont);
        apply(btnGoal, uiFont);
        apply(btnEndTurn, uiFont);
        apply(lblPlayers, boldFont);
        apply(playersList, listFont);
        apply(lblLog, boldFont);
        apply(logList, listFont);
        apply(statusHwnd, listFont);

        renderer.setDpiScale(dpiScale());
    }

    void appendLog(const std::wstring& line)
    {
        if (!logList) return;
        SendMessageW(logList, LB_INSERTSTRING, 0, reinterpret_cast<LPARAM>(line.c_str()));
        const LRESULT count = SendMessageW(logList, LB_GETCOUNT, 0, 0);
        if (count > 120) {
            SendMessageW(logList, LB_DELETESTRING, static_cast<WPARAM>(count - 1), 0);
        }
    }

    int continentOf(int countryIdx) const
    {
        const auto& conts = engine.world().continents;
        for (std::size_t i = 0; i < conts.size(); ++i) {
            const auto& members = conts[i].countryIndices;
            if (std::find(members.begin(), members.end(), countryIdx) != members.end()) {
                return static_cast<int>(i);
            }
        }
        return -1;
    }

    bool isCurrentPlayerHuman() const
    {
        const int pid = engine.currentPlayerId();
        if (pid < 0 || static_cast<std::size_t>(pid) >= engine.players().size()) {
            return false;
        }
        return !engine.players()[static_cast<std::size_t>(pid)].isAI;
    }

    void stopAutoAttack()
    {
        autoAttackActive = false;
        autoAttackFrom = -1;
        autoAttackTo = -1;
        KillTimer(mainHwnd, TIMER_AUTO_ATTACK);
        view.battleBanner.autoAttackRunning = false;
    }

    void clearBattleVisuals()
    {
        KillTimer(mainHwnd, TIMER_CLEAR_BATTLE);
        view.battleFromCountry = -1;
        view.battleToCountry = -1;
        view.battleBanner.active = false;
        view.battleBanner.autoAttackRunning = false;
    }

    void showBattleVisuals(int attackerPlayerId, int defenderPlayerId, const AttackOutcome& out, bool isAutoRunning, UINT clearAfterMs)
    {
        view.battleFromCountry = out.fromCountryIndex;
        view.battleToCountry = out.toCountryIndex;

        view.battleBanner.active = true;
        view.battleBanner.attackerPlayerId = attackerPlayerId;
        view.battleBanner.defenderPlayerId = defenderPlayerId;
        view.battleBanner.fromCountryIndex = out.fromCountryIndex;
        view.battleBanner.toCountryIndex = out.toCountryIndex;
        view.battleBanner.attackerDice = out.combat.attackerDice;
        view.battleBanner.defenderDice = out.combat.defenderDice;
        view.battleBanner.attackerLosses = out.combat.attackerLosses;
        view.battleBanner.defenderLosses = out.combat.defenderLosses;
        view.battleBanner.conquered = out.combat.defenderConquered;
        view.battleBanner.autoAttackRunning = isAutoRunning;

        KillTimer(mainHwnd, TIMER_CLEAR_BATTLE);
        if (clearAfterMs > 0) {
            SetTimer(mainHwnd, TIMER_CLEAR_BATTLE, clearAfterMs, nullptr);
        }
    }

    void scheduleAiIfNeeded()
    {
        KillTimer(mainHwnd, TIMER_AI_STEP);
        if (engine.phase() == GamePhase::Setup || engine.phase() == GamePhase::GameOver) {
            return;
        }
        if (!isCurrentPlayerHuman()) {
            const bool fast = (SendMessageW(fastAiCheck, BM_GETCHECK, 0, 0) == BST_CHECKED);
            SetTimer(mainHwnd, TIMER_AI_STEP, fast ? 20u : nextAiDelayMs, nullptr);
        }
    }

    void triggerBattleArrow(int fromIdx, int toIdx)
    {
        view.battleFromCountry = fromIdx;
        view.battleToCountry = toIdx;
        KillTimer(mainHwnd, TIMER_CLEAR_BATTLE);
        SetTimer(mainHwnd, TIMER_CLEAR_BATTLE, 2000, nullptr);
    }

    void configureMoveSlider(bool active, int minVal, int maxVal, int initialVal, const std::wstring& caption)
    {
        SetWindowTextW(lblMove, caption.c_str());
        EnableWindow(moveSlider, active ? TRUE : FALSE);
        EnableWindow(btnConfirmMove, active ? TRUE : FALSE);
        if (active && maxVal >= minVal) {
            SendMessageW(moveSlider, TBM_SETRANGEMIN, FALSE, minVal);
            SendMessageW(moveSlider, TBM_SETRANGEMAX, TRUE, maxVal);
            SendMessageW(moveSlider, TBM_SETPOS, TRUE, std::clamp(initialVal, minVal, maxVal));
            updateMoveLabel();
        }
    }

    void updateMoveLabel()
    {
        const int pos = static_cast<int>(SendMessageW(moveSlider, TBM_GETPOS, 0, 0));
        if (engine.phase() == GamePhase::Invade) {
            std::wstring text = L"Invasion Move: " + std::to_wstring(pos)
                + L" armies (min " + std::to_wstring(engine.minInvasionArmies())
                + L", max " + std::to_wstring(engine.maxInvasionArmies()) + L")";
            SetWindowTextW(lblMove, text.c_str());
        } else if (pendingShiftFrom >= 0 && pendingShiftTo >= 0) {
            const auto& w = engine.world().countries;
            std::wstring text = L"Shift " + std::to_wstring(pos) + L": "
                + utf8ToWide(w[static_cast<std::size_t>(pendingShiftFrom)].name) + L" -> "
                + utf8ToWide(w[static_cast<std::size_t>(pendingShiftTo)].name);
            SetWindowTextW(lblMove, text.c_str());
        }
    }

    void refreshUi()
    {
        const int pid = engine.currentPlayerId();
        const GamePhase phase = engine.phase();

        if (pid >= 0 && static_cast<std::size_t>(pid) < engine.players().size()) {
            const auto& p = engine.players()[static_cast<std::size_t>(pid)];
            std::wostringstream hdr;
            hdr << L"Turn " << engine.turnNumber() << L"  |  " << utf8ToWide(p.name)
                << L" (" << utf8ToWide(p.nationality) << L")";
            SetWindowTextW(lblTurnHeader, hdr.str().c_str());

            std::wostringstream pinfo;
            pinfo << L"Phase: " << phaseDisplayName(phase);
            if (phase == GamePhase::ClaimCountries) {
                pinfo << L" — " << engine.countUnclaimedCountries() << L" unclaimed";
            } else if (phase == GamePhase::InitialDistribution || phase == GamePhase::DistributeArmies) {
                pinfo << L" — " << p.availableArmies << L" armies to deploy";
            } else if (phase == GamePhase::GameOver && engine.winnerPlayerId() >= 0) {
                pinfo << L" — Winner: "
                      << utf8ToWide(engine.players()[static_cast<std::size_t>(engine.winnerPlayerId())].name);
            }
            SetWindowTextW(lblPhaseInfo, pinfo.str().c_str());
        }

        const int inspectIdx = (view.hoveredCountry >= 0) ? view.hoveredCountry : view.selectedCountry;
        if (inspectIdx >= 0 && static_cast<std::size_t>(inspectIdx) < engine.countries().size()) {
            const auto& cDef = engine.world().countries[static_cast<std::size_t>(inspectIdx)];
            const auto& cSt = engine.countries()[static_cast<std::size_t>(inspectIdx)];
            const int contIdx = continentOf(inspectIdx);
            std::wostringstream ci;
            ci << L" " << utf8ToWide(cDef.name);
            if (contIdx >= 0) {
                const auto& cont = engine.world().continents[static_cast<std::size_t>(contIdx)];
                ci << L"  [" << utf8ToWide(cont.name) << L" +" << cont.bonus << L"]";
            }
            if (cSt.ownerPlayerId >= 0) {
                const auto& owner = engine.players()[static_cast<std::size_t>(cSt.ownerPlayerId)];
                ci << L"\r\n Owner: " << utf8ToWide(owner.name) << L" (" << utf8ToWide(owner.nationality) << L")"
                   << L"  |  Armies: " << cSt.armies;
            } else {
                ci << L"\r\n Owner: Unclaimed  (click to claim!)";
            }
            SetWindowTextW(lblCountryInfo, ci.str().c_str());
        } else {
            SetWindowTextW(lblCountryInfo, L" Hover or click any territory on the map.\r\n ");
        }

        const bool human = isCurrentPlayerHuman();
        const bool isClaim = (phase == GamePhase::ClaimCountries);
        const bool isPlacement = (phase == GamePhase::InitialDistribution || phase == GamePhase::DistributeArmies);
        const bool isAttack = (phase == GamePhase::SelectAttack);
        const bool isInvade = (phase == GamePhase::Invade);

        SetWindowTextW(btnAutoPlace, isClaim ? L"Auto-Claim" : L"Auto-Place");
        EnableWindow(btnAutoPlace, (human && (isClaim || isPlacement)) ? TRUE : FALSE);
        EnableWindow(diceCombo, (human && isAttack && !autoAttackActive) ? TRUE : FALSE);
        EnableWindow(autoAttackCheck, (human && isAttack) ? TRUE : FALSE);
        EnableWindow(fortifyCheck, (human && isAttack && !autoAttackActive && !engine.shiftedThisTurn()) ? TRUE : FALSE);
        SetWindowTextW(btnEndTurn, autoAttackActive ? L"Stop Attack" : L"End Turn");
        EnableWindow(btnEndTurn, (human && isAttack) ? TRUE : FALSE);
        EnableWindow(btnGoal, (pid >= 0) ? TRUE : FALSE);

        if (!isAttack) {
            SendMessageW(fortifyCheck, BM_SETCHECK, BST_UNCHECKED, 0);
            view.showShiftTargets = false;
            pendingShiftFrom = -1;
            pendingShiftTo = -1;
        }

        if (isInvade && human) {
            const int minM = static_cast<int>(engine.minInvasionArmies());
            const int maxM = static_cast<int>(engine.maxInvasionArmies());
            configureMoveSlider(true, minM, maxM, maxM, L"Invasion Move:");
        } else if (pendingShiftFrom >= 0 && pendingShiftTo >= 0 && human && isAttack) {
            const int maxM = static_cast<int>(engine.countries()[static_cast<std::size_t>(pendingShiftFrom)].armies - 1);
            configureMoveSlider(true, 1, std::max(1, maxM), std::max(1, maxM), L"Fortify Shift:");
        } else {
            configureMoveSlider(false, 1, 1, 1, L"Move Armies (Invasion / Fortify):");
        }

        SendMessageW(playersList, LB_RESETCONTENT, 0, 0);
        for (const auto& p : engine.players()) {
            std::uint32_t totalArmies = 0;
            for (const auto& c : engine.countries()) {
                if (c.ownerPlayerId == p.id) totalArmies += c.armies;
            }
            std::wostringstream row;
            row << (p.id == pid ? L"▶ " : L"   ")
                << utf8ToWide(p.name)
                << L" (" << utf8ToWide(p.nationality) << L")"
                << L" — " << engine.countOwnedCountries(p.id) << L" terr, "
                << totalArmies << L" armies";
            if (!p.alive) row << L" [OUT]";
            SendMessageW(playersList, LB_ADDSTRING, 0, reinterpret_cast<LPARAM>(row.str().c_str()));
        }

        std::wstring sbLeft = L"Ready";
        if (view.hoveredCountry >= 0 && static_cast<std::size_t>(view.hoveredCountry) < engine.countries().size()) {
            const auto& cDef = engine.world().countries[static_cast<std::size_t>(view.hoveredCountry)];
            const auto& cSt = engine.countries()[static_cast<std::size_t>(view.hoveredCountry)];
            if (cSt.ownerPlayerId >= 0) {
                sbLeft = utf8ToWide(cDef.name) + L" — "
                    + utf8ToWide(engine.players()[static_cast<std::size_t>(cSt.ownerPlayerId)].name)
                    + L" (" + std::to_wstring(cSt.armies) + L" armies)";
            } else {
                sbLeft = utf8ToWide(cDef.name) + L" — Unclaimed";
            }
        }
        std::wstring sbRight;
        if (!customStatusHint.empty()) {
            sbRight = customStatusHint;
        } else if (!human && phase != GamePhase::GameOver) {
            sbRight = L"AI is taking its turn...";
        } else if (isClaim) {
            sbRight = L"Draft Phase: Click any unclaimed (?) territory to choose it as yours!";
        } else if (isPlacement) {
            sbRight = L"Left-click YOUR golden-ringed territory (+1 army), Right-click (+5), or click Auto-Place.";
        } else if (isInvade) {
            sbRight = L"Choose invasion armies and click Move.";
        } else if (isAttack && view.showShiftTargets) {
            sbRight = L"Fortify Mode: Drag or click from your territory to a cyan neighbor.";
        } else if (isAttack) {
            sbRight = L"Drag from your territory to a red neighbor (or click source -> target) to attack, or End Turn.";
        } else if (phase == GamePhase::GameOver) {
            sbRight = L"Game Over! Choose Game -> New Game to play again.";
        }
        SendMessageW(statusHwnd, SB_SETTEXTW, 0, reinterpret_cast<LPARAM>(sbLeft.c_str()));
        SendMessageW(statusHwnd, SB_SETTEXTW, 1, reinterpret_cast<LPARAM>(sbRight.c_str()));

        renderer.markOverlayDirty();
        InvalidateRect(mapHwnd, nullptr, FALSE);
        InvalidateRect(mainHwnd, nullptr, FALSE);

        if (phase == GamePhase::GameOver && !gameOverAnnounced && engine.winnerPlayerId() >= 0) {
            gameOverAnnounced = true;
            KillTimer(mainHwnd, TIMER_AI_STEP);
            const auto& w = engine.players()[static_cast<std::size_t>(engine.winnerPlayerId())];
            std::wstring msg = utf8ToWide(w.name) + L" (" + utf8ToWide(w.nationality)
                + L") has won the game on Turn " + std::to_wstring(engine.turnNumber()) + L"!\n\n"
                + formatGoalText(engine, w.id);
            appendLog(L"*** VICTORY: " + utf8ToWide(w.name) + L" wins the game! ***");
            MessageBoxW(mainHwnd, msg.c_str(), L"KsirK — Victory!", MB_OK | MB_ICONINFORMATION);
        } else {
            scheduleAiIfNeeded();
        }
    }

    void logCombat(int attackerPlayerId, const AttackOutcome& out)
    {
        const auto& countries = engine.world().countries;
        std::wostringstream ss;
        ss << utf8ToWide(engine.players()[static_cast<std::size_t>(attackerPlayerId)].name) << L": "
           << utf8ToWide(countries[static_cast<std::size_t>(out.fromCountryIndex)].name) << L" -> "
           << utf8ToWide(countries[static_cast<std::size_t>(out.toCountryIndex)].name) << L" [";
        for (int i = 0; i < 3 && out.combat.attackerDice[static_cast<std::size_t>(i)] > 0; ++i) {
            if (i > 0) ss << L",";
            ss << out.combat.attackerDice[static_cast<std::size_t>(i)];
        }
        ss << L" vs ";
        for (int i = 0; i < 2 && out.combat.defenderDice[static_cast<std::size_t>(i)] > 0; ++i) {
            if (i > 0) ss << L",";
            ss << out.combat.defenderDice[static_cast<std::size_t>(i)];
        }
        ss << L"] Atk-" << out.combat.attackerLosses << L" Def-" << out.combat.defenderLosses;
        if (out.combat.defenderConquered) {
            ss << L" CONQUERED!";
        }
        appendLog(ss.str());
        if (out.eliminatedPlayerId >= 0) {
            appendLog(L"*** " + utf8ToWide(engine.players()[static_cast<std::size_t>(out.eliminatedPlayerId)].name) + L" eliminated! ***");
        }
    }

    void startNewGameWithOptions(const NewGameOptions& opts)
    {
        stopAutoAttack();
        KillTimer(mainHwnd, TIMER_INVADE_PROMPT);
        pendingInvadePrompt = false;
        const bool keepNumbers = view.showArmyNumbers;
        view = RenderViewState{};
        view.showArmyNumbers = keepNumbers;
        pendingShiftFrom = -1;
        pendingShiftTo = -1;
        gameOverAnnounced = false;
        nextAiDelayMs = 320;
        customStatusHint.clear();

        if (!engine.startNewGame(loadedWorldDef, opts.players, opts.useGoals, std::nullopt, opts.claimCountriesManually)) {
            MessageBoxW(mainHwnd, L"Failed to start new game.", L"KsirK Error", MB_OK | MB_ICONERROR);
            return;
        }
        SendMessageW(logList, LB_RESETCONTENT, 0, 0);
        appendLog(renderer.isUsingVectorSvg()
            ? L"Renderer: GPU Direct2D Vector SVG (pool.svg)"
            : L"Renderer: Raster fallback (map.png)");
        if (opts.claimCountriesManually) {
            appendLog(L"New game (" + std::to_wstring(opts.players.size())
                + L" players): Draft mode! Click any unclaimed (?) territory to claim it.");
        } else {
            appendLog(L"New game (" + std::to_wstring(opts.players.size())
                + L" players): Deploy your " + std::to_wstring(engine.players()[0].availableArmies)
                + L" armies onto your golden-ringed territories!");
        }
        refreshUi();
    }

    void promptPendingInvasion()
    {
        KillTimer(mainHwnd, TIMER_INVADE_PROMPT);
        if (!pendingInvadePrompt || engine.phase() != GamePhase::Invade) {
            pendingInvadePrompt = false;
            return;
        }
        pendingInvadePrompt = false;
        const int fromIdx = pendingInvadeFrom;
        const int toIdx = pendingInvadeTo;
        const std::uint32_t minM = engine.minInvasionArmies();
        const std::uint32_t maxM = engine.maxInvasionArmies();
        std::uint32_t chosen = maxM;
        if (maxM > minM) {
            chosen = showInvasionDialog(
                mainHwnd,
                hInstance,
                uiFont,
                boldFont,
                engine.world().countries[static_cast<std::size_t>(fromIdx)].name,
                engine.world().countries[static_cast<std::size_t>(toIdx)].name,
                engine.countries()[static_cast<std::size_t>(fromIdx)].armies,
                minM,
                maxM);
        }
        if (engine.invade(chosen)) {
            appendLog(L"Invaded " + utf8ToWide(engine.world().countries[static_cast<std::size_t>(toIdx)].name)
                + L" with " + std::to_wstring(chosen) + L" armies.");
            view.selectedCountry = (engine.countries()[static_cast<std::size_t>(toIdx)].armies >= 2) ? toIdx : -1;
        }
        clearBattleVisuals();
        refreshUi();
    }

    void runSingleHumanAttackRoll(int fromIdx, int toIdx)
    {
        if (!isCurrentPlayerHuman() || !engine.canAttack(fromIdx, toIdx)) {
            stopAutoAttack();
            refreshUi();
            return;
        }

        const int attackerId = engine.currentPlayerId();
        const int defenderId = engine.countries()[static_cast<std::size_t>(toIdx)].ownerPlayerId;
        const bool autoAtk = (SendMessageW(autoAttackCheck, BM_GETCHECK, 0, 0) == BST_CHECKED);
        const int diceSel = static_cast<int>(SendMessageW(diceCombo, CB_GETCURSEL, 0, 0));

        const auto fromArmies = engine.countries()[static_cast<std::size_t>(fromIdx)].armies;
        const auto toArmies = engine.countries()[static_cast<std::size_t>(toIdx)].armies;
        unsigned int atkDice = std::min(3u, fromArmies - 1);
        if (diceSel == 1) atkDice = std::min(3u, fromArmies - 1);
        else if (diceSel == 2) atkDice = std::min(2u, fromArmies - 1);
        else if (diceSel == 3) atkDice = 1u;

        const unsigned int defDice = AiController::chooseDefenseDice(toArmies);
        auto outcome = engine.attack(fromIdx, toIdx, atkDice, defDice);
        if (!outcome.valid) {
            stopAutoAttack();
            refreshUi();
            return;
        }

        logCombat(attackerId, outcome);

        if (engine.phase() == GamePhase::Invade) {
            stopAutoAttack();
            view.selectedCountry = toIdx;
            showBattleVisuals(attackerId, defenderId, outcome, false, 0);
            // Brief pause so the player sees the winning dice & CONQUERED banner before Invasion popup
            pendingInvadePrompt = true;
            pendingInvadeFrom = fromIdx;
            pendingInvadeTo = toIdx;
            SetTimer(mainHwnd, TIMER_INVADE_PROMPT, 850, nullptr);
            refreshUi();
            return;
        }

        if (engine.phase() == GamePhase::GameOver) {
            stopAutoAttack();
            showBattleVisuals(attackerId, defenderId, outcome, false, 0);
            refreshUi();
            return;
        }

        if (autoAtk && engine.phase() == GamePhase::SelectAttack && engine.canAttack(fromIdx, toIdx)) {
            autoAttackActive = true;
            autoAttackFrom = fromIdx;
            autoAttackTo = toIdx;
            showBattleVisuals(attackerId, defenderId, outcome, true, 0);
            // Paced delay between auto-attack rolls so the player can read every die & outcome
            SetTimer(mainHwnd, TIMER_AUTO_ATTACK, 950, nullptr);
        } else {
            stopAutoAttack();
            showBattleVisuals(attackerId, defenderId, outcome, false, 2200);
            if (engine.countries()[static_cast<std::size_t>(fromIdx)].armies < 2) {
                view.selectedCountry = -1;
            }
        }
        refreshUi();
    }

    void executeHumanAttack(int fromIdx, int toIdx)
    {
        stopAutoAttack();
        runSingleHumanAttackRoll(fromIdx, toIdx);
    }

    void handleMapClick(int countryIdx, bool rightClick)
    {
        customStatusHint.clear();
        if (pendingInvadePrompt) {
            return;
        }
        if (autoAttackActive) {
            stopAutoAttack();
            customStatusHint = L"Auto-Attack halted.";
            refreshUi();
            return;
        }
        if (!isCurrentPlayerHuman()) {
            return;
        }
        const GamePhase phase = engine.phase();
        const int pid = engine.currentPlayerId();

        if (countryIdx < 0) {
            view.selectedCountry = -1;
            pendingShiftFrom = -1;
            pendingShiftTo = -1;
            refreshUi();
            return;
        }

        if (phase == GamePhase::ClaimCountries) {
            if (rightClick) return;
            const auto& cSt = engine.countries()[static_cast<std::size_t>(countryIdx)];
            if (cSt.ownerPlayerId >= 0) {
                const auto& cName = engine.world().countries[static_cast<std::size_t>(countryIdx)].name;
                const auto& oName = engine.players()[static_cast<std::size_t>(cSt.ownerPlayerId)].name;
                customStatusHint = utf8ToWide(cName) + L" is already claimed by " + utf8ToWide(oName)
                    + L" — click an unclaimed (?) territory!";
                refreshUi();
                return;
            }
            if (engine.claimCountry(pid, countryIdx)) {
                appendLog(utf8ToWide(engine.players()[static_cast<std::size_t>(pid)].name)
                    + L" claimed " + utf8ToWide(engine.world().countries[static_cast<std::size_t>(countryIdx)].name));
                refreshUi();
            }
            return;
        }

        if (phase == GamePhase::InitialDistribution || phase == GamePhase::DistributeArmies) {
            const auto& cSt = engine.countries()[static_cast<std::size_t>(countryIdx)];
            if (cSt.ownerPlayerId != pid) {
                const auto& cName = engine.world().countries[static_cast<std::size_t>(countryIdx)].name;
                const auto& oName = engine.players()[static_cast<std::size_t>(cSt.ownerPlayerId)].name;
                const auto& myNation = engine.players()[static_cast<std::size_t>(pid)].nationality;
                customStatusHint = utf8ToWide(cName) + L" belongs to " + utf8ToWide(oName)
                    + L" — click one of YOUR golden-ringed (" + utf8ToWide(myNation) + L") territories!";
                refreshUi();
                return;
            }
            const std::uint32_t avail = engine.players()[static_cast<std::size_t>(pid)].availableArmies;
            const std::uint32_t toPlace = rightClick ? std::min<std::uint32_t>(5u, avail) : 1u;
            if (engine.placeArmies(pid, countryIdx, toPlace)) {
                view.selectedCountry = countryIdx;
                appendLog(utf8ToWide(engine.players()[static_cast<std::size_t>(pid)].name)
                    + L" deployed +" + std::to_wstring(toPlace) + L" on "
                    + utf8ToWide(engine.world().countries[static_cast<std::size_t>(countryIdx)].name));
                refreshUi();
            }
            return;
        }

        if (rightClick) {
            view.selectedCountry = -1;
            pendingShiftFrom = -1;
            pendingShiftTo = -1;
            refreshUi();
            return;
        }

        if (phase == GamePhase::SelectAttack) {
            if (view.showShiftTargets) {
                if (view.selectedCountry >= 0 && engine.canShift(view.selectedCountry, countryIdx)) {
                    pendingShiftFrom = view.selectedCountry;
                    pendingShiftTo = countryIdx;
                    refreshUi();
                    return;
                }
                if (engine.countries()[static_cast<std::size_t>(countryIdx)].ownerPlayerId == pid
                    && engine.countries()[static_cast<std::size_t>(countryIdx)].armies >= 2) {
                    view.selectedCountry = countryIdx;
                    pendingShiftFrom = -1;
                    pendingShiftTo = -1;
                    refreshUi();
                }
                return;
            }

            // 1. If a source is selected and user clicked a valid enemy neighbor -> attack!
            if (view.selectedCountry >= 0 && engine.canAttack(view.selectedCountry, countryIdx)) {
                executeHumanAttack(view.selectedCountry, countryIdx);
                return;
            }

            // 2. If user clicked their own territory -> select it (and highlight valid targets with dashed lines)
            if (engine.countries()[static_cast<std::size_t>(countryIdx)].ownerPlayerId == pid) {
                view.selectedCountry = countryIdx;
                if (engine.countries()[static_cast<std::size_t>(countryIdx)].armies < 2) {
                    customStatusHint = L"Need at least 2 armies to attack from "
                        + utf8ToWide(engine.world().countries[static_cast<std::size_t>(countryIdx)].name) + L".";
                }
                refreshUi();
                return;
            }

            // 3. Smart direct enemy click: if user clicked an enemy directly, check our adjacent attackers!
            std::vector<int> candidates;
            for (int nb : engine.world().countries[static_cast<std::size_t>(countryIdx)].neighbourIndices) {
                if (engine.canAttack(nb, countryIdx)) {
                    candidates.push_back(nb);
                }
            }
            if (candidates.size() == 1) {
                view.selectedCountry = candidates[0];
                executeHumanAttack(candidates[0], countryIdx);
                return;
            } else if (candidates.size() > 1) {
                int strongest = candidates[0];
                for (int c : candidates) {
                    if (engine.countries()[static_cast<std::size_t>(c)].armies
                        > engine.countries()[static_cast<std::size_t>(strongest)].armies) {
                        strongest = c;
                    }
                }
                view.selectedCountry = strongest;
                customStatusHint = L"Selected strongest neighbor ("
                    + utf8ToWide(engine.world().countries[static_cast<std::size_t>(strongest)].name)
                    + L") — click " + utf8ToWide(engine.world().countries[static_cast<std::size_t>(countryIdx)].name)
                    + L" again to attack (or drag from any neighbor)!";
                refreshUi();
                return;
            }

            customStatusHint = L"No adjacent territory with 2+ armies can reach "
                + utf8ToWide(engine.world().countries[static_cast<std::size_t>(countryIdx)].name) + L".";
            view.selectedCountry = -1;
            refreshUi();
        }
    }

    void handleConfirmMove()
    {
        if (!isCurrentPlayerHuman()) return;
        const auto count = static_cast<std::uint32_t>(SendMessageW(moveSlider, TBM_GETPOS, 0, 0));
        if (engine.phase() == GamePhase::Invade) {
            const int toIdx = engine.pendingInvasionTo();
            if (engine.invade(count)) {
                appendLog(L"Invaded " + utf8ToWide(engine.world().countries[static_cast<std::size_t>(toIdx)].name)
                    + L" with " + std::to_wstring(count) + L" armies.");
                view.selectedCountry = toIdx;
                refreshUi();
            }
        } else if (pendingShiftFrom >= 0 && pendingShiftTo >= 0) {
            if (engine.shift(pendingShiftFrom, pendingShiftTo, count)) {
                appendLog(L"Fortified " + utf8ToWide(engine.world().countries[static_cast<std::size_t>(pendingShiftTo)].name)
                    + L" with +" + std::to_wstring(count) + L" armies.");
                pendingShiftFrom = -1;
                pendingShiftTo = -1;
                view.selectedCountry = -1;
                view.showShiftTargets = false;
                SendMessageW(fortifyCheck, BM_SETCHECK, BST_UNCHECKED, 0);
                refreshUi();
            }
        }
    }

    void handleAiTick()
    {
        if (engine.phase() == GamePhase::GameOver || isCurrentPlayerHuman()) {
            KillTimer(mainHwnd, TIMER_AI_STEP);
            return;
        }
        const bool fast = (SendMessageW(fastAiCheck, BM_GETCHECK, 0, 0) == BST_CHECKED);
        nextAiDelayMs = 320;
        auto step = ai.step(engine);
        if (step.action == AiActionType::ClaimedCountry) {
            appendLog(utf8ToWide(engine.players()[static_cast<std::size_t>(step.playerId)].name)
                + L" [AI] claimed "
                + utf8ToWide(engine.world().countries[static_cast<std::size_t>(step.toCountryIndex)].name));
            nextAiDelayMs = 180;
        } else if (step.action == AiActionType::PlacedArmies) {
            appendLog(utf8ToWide(engine.players()[static_cast<std::size_t>(step.playerId)].name)
                + L" [AI] reinforced "
                + utf8ToWide(engine.world().countries[static_cast<std::size_t>(step.toCountryIndex)].name)
                + L" (+" + std::to_wstring(step.armyCount) + L")");
            nextAiDelayMs = 260;
        } else if (step.action == AiActionType::Attacked && step.attackOutcome.valid) {
            const int defOwner = (step.toCountryIndex >= 0)
                ? engine.countries()[static_cast<std::size_t>(step.toCountryIndex)].ownerPlayerId : -1;
            showBattleVisuals(step.playerId, defOwner, step.attackOutcome, false, fast ? 300 : 1800);
            logCombat(step.playerId, step.attackOutcome);
            // Deliberate pause after AI battles so player can read the dice and outcome
            nextAiDelayMs = 1150;
        } else if (step.action == AiActionType::Invaded) {
            appendLog(utf8ToWide(engine.players()[static_cast<std::size_t>(step.playerId)].name)
                + L" [AI] moved " + std::to_wstring(step.armyCount) + L" into "
                + utf8ToWide(engine.world().countries[static_cast<std::size_t>(step.toCountryIndex)].name));
            nextAiDelayMs = 450;
        } else if (step.action == AiActionType::Shifted) {
            appendLog(utf8ToWide(engine.players()[static_cast<std::size_t>(step.playerId)].name)
                + L" [AI] fortified "
                + utf8ToWide(engine.world().countries[static_cast<std::size_t>(step.toCountryIndex)].name)
                + L" (+" + std::to_wstring(step.armyCount) + L")");
            nextAiDelayMs = 380;
        } else if (step.action == AiActionType::EndedTurn) {
            appendLog(utf8ToWide(engine.players()[static_cast<std::size_t>(step.playerId)].name) + L" [AI] ended turn.");
            clearBattleVisuals();
            nextAiDelayMs = 350;
        }
        refreshUi();
    }

    void handleSaveFile()
    {
        wchar_t filePath[MAX_PATH] = L"ksirk-save.ksirk";
        OPENFILENAMEW ofn{};
        ofn.lStructSize = sizeof(ofn);
        ofn.hwndOwner = mainHwnd;
        ofn.lpstrFilter = L"KsirK Save Files (*.ksirk)\0*.ksirk\0All Files (*.*)\0*.*\0";
        ofn.lpstrFile = filePath;
        ofn.nMaxFile = MAX_PATH;
        ofn.lpstrDefExt = L"ksirk";
        ofn.Flags = OFN_OVERWRITEPROMPT | OFN_PATHMUSTEXIST;
        if (GetSaveFileNameW(&ofn)) {
            auto res = saveGameToFile(engine, std::filesystem::path(filePath));
            if (res.ok) {
                appendLog(L"Game saved to " + std::wstring(filePath));
            } else {
                MessageBoxW(mainHwnd, utf8ToWide(res.error).c_str(), L"Save Failed", MB_OK | MB_ICONERROR);
            }
        }
    }

    void handleOpenFile()
    {
        wchar_t filePath[MAX_PATH]{};
        OPENFILENAMEW ofn{};
        ofn.lStructSize = sizeof(ofn);
        ofn.hwndOwner = mainHwnd;
        ofn.lpstrFilter = L"KsirK Save Files (*.ksirk)\0*.ksirk\0All Files (*.*)\0*.*\0";
        ofn.lpstrFile = filePath;
        ofn.nMaxFile = MAX_PATH;
        ofn.Flags = OFN_FILEMUSTEXIST | OFN_PATHMUSTEXIST;
        if (GetOpenFileNameW(&ofn)) {
            auto res = loadGameFromFile(engine, loadedWorldDef, std::filesystem::path(filePath));
            if (res.ok) {
                view = RenderViewState{};
                pendingShiftFrom = -1;
                pendingShiftTo = -1;
                customStatusHint.clear();
                gameOverAnnounced = (engine.phase() == GamePhase::GameOver);
                appendLog(L"Loaded save: " + std::wstring(filePath));
                refreshUi();
            } else {
                MessageBoxW(mainHwnd, utf8ToWide(res.error).c_str(), L"Load Failed", MB_OK | MB_ICONERROR);
            }
        }
    }

    void layoutChildren(int clientW, int clientH)
    {
        SendMessageW(statusHwnd, WM_SIZE, 0, 0);
        RECT sbRc{};
        GetWindowRect(statusHwnd, &sbRc);
        const int sbH = std::max(dip(24), static_cast<int>(sbRc.bottom - sbRc.top));

        const int sidebarW = dip(kSidebarDipWidth);
        const int parts[2] = {std::max(dip(300), clientW - sidebarW), -1};
        SendMessageW(statusHwnd, SB_SETPARTS, 2, reinterpret_cast<LPARAM>(parts));

        const int usableH = std::max(dip(160), clientH - sbH);
        const int mapW = std::max(dip(280), clientW - sidebarW);
        MoveWindow(mapHwnd, 0, 0, mapW, usableH, TRUE);
        renderer.resize(static_cast<UINT>(mapW), static_cast<UINT>(usableH));

        const int pad = dip(14);
        const int sx = mapW + pad;
        const int sw = std::max(dip(180), sidebarW - pad * 2);
        int y = dip(12);

        MoveWindow(lblTurnHeader, sx + dip(26), y, sw - dip(26), dip(26), TRUE); y += dip(28);
        MoveWindow(lblPhaseInfo, sx, y, sw, dip(24), TRUE); y += dip(30);
        MoveWindow(lblCountryInfo, sx, y, sw, dip(48), TRUE); y += dip(56);

        MoveWindow(lblDice, sx, y + dip(4), dip(96), dip(24), TRUE);
        MoveWindow(diceCombo, sx + dip(102), y, sw - dip(102), dip(180), TRUE); y += dip(34);

        const int thirdW = sw / 3;
        MoveWindow(autoAttackCheck, sx, y, thirdW + dip(8), dip(26), TRUE);
        MoveWindow(fortifyCheck, sx + thirdW + dip(10), y, thirdW + dip(6), dip(26), TRUE);
        MoveWindow(fastAiCheck, sx + (thirdW + dip(8)) * 2, y, sw - (thirdW + dip(8)) * 2, dip(26), TRUE); y += dip(34);

        MoveWindow(lblMove, sx, y, sw, dip(22), TRUE); y += dip(24);
        const int confirmW = dip(118);
        MoveWindow(moveSlider, sx, y, sw - confirmW - dip(8), dip(34), TRUE);
        MoveWindow(btnConfirmMove, sx + sw - confirmW, y, confirmW, dip(34), TRUE); y += dip(44);

        const int gap = dip(8);
        const int btnW = (sw - gap * 2) / 3;
        const int btnH = dip(34);
        MoveWindow(btnAutoPlace, sx, y, btnW, btnH, TRUE);
        MoveWindow(btnGoal, sx + btnW + gap, y, btnW, btnH, TRUE);
        MoveWindow(btnEndTurn, sx + (btnW + gap) * 2, y, sw - (btnW + gap) * 2, btnH, TRUE); y += btnH + dip(14);

        MoveWindow(lblPlayers, sx, y, sw, dip(22), TRUE); y += dip(24);
        const int playersH = dip(145);
        MoveWindow(playersList, sx, y, sw, playersH, TRUE); y += playersH + dip(12);

        MoveWindow(lblLog, sx, y, sw, dip(22), TRUE); y += dip(24);
        const int logH = std::max(dip(90), usableH - y - dip(10));
        MoveWindow(logList, sx, y, sw, logH, TRUE);
    }
};

LRESULT CALLBACK mapCanvasProc(HWND hwnd, UINT msg, WPARAM wParam, LPARAM lParam)
{
    auto* app = reinterpret_cast<AppState*>(GetWindowLongPtrW(hwnd, GWLP_USERDATA));
    switch (msg) {
    case WM_PAINT: {
        PAINTSTRUCT ps{};
        BeginPaint(hwnd, &ps);
        if (app) {
            app->renderer.render(app->engine, app->view);
        }
        EndPaint(hwnd, &ps);
        return 0;
    }

    case WM_ERASEBKGND:
        return 1;

    case WM_MOUSEMOVE: {
        if (!app) return 0;
        if (!app->mouseTracking) {
            TRACKMOUSEEVENT tme{};
            tme.cbSize = sizeof(tme);
            tme.dwFlags = TME_LEAVE;
            tme.hwndTrack = hwnd;
            TrackMouseEvent(&tme);
            app->mouseTracking = true;
        }
        const float x = static_cast<float>(GET_X_LPARAM(lParam));
        const float y = static_cast<float>(GET_Y_LPARAM(lParam));
        auto hit = app->renderer.hitTestClient(x, y);
        const int newHover = hit.value_or(-1);
        bool needsRedraw = false;
        if (app->view.isDragging) {
            app->view.dragCursorX = x;
            app->view.dragCursorY = y;
            needsRedraw = true;
        }
        if (newHover != app->view.hoveredCountry) {
            app->view.hoveredCountry = newHover;
            app->refreshUi();
            return 0;
        }
        if (needsRedraw) {
            InvalidateRect(hwnd, nullptr, FALSE);
        }
        return 0;
    }

    case WM_MOUSELEAVE:
        if (app) {
            app->mouseTracking = false;
            if (!app->view.isDragging && app->view.hoveredCountry != -1) {
                app->view.hoveredCountry = -1;
                app->refreshUi();
            }
        }
        return 0;

    case WM_LBUTTONDOWN: {
        if (!app) return 0;
        SetFocus(app->mainHwnd);
        const float x = static_cast<float>(GET_X_LPARAM(lParam));
        const float y = static_cast<float>(GET_Y_LPARAM(lParam));
        auto hit = app->renderer.hitTestClient(x, y);
        const int idx = hit.value_or(-1);

        // Start drag-to-attack / drag-to-fortify when pressing down on your own territory with 2+ armies
        if (app->isCurrentPlayerHuman()
            && app->engine.phase() == GamePhase::SelectAttack
            && idx >= 0
            && app->engine.countries()[static_cast<std::size_t>(idx)].ownerPlayerId == app->engine.currentPlayerId()
            && app->engine.countries()[static_cast<std::size_t>(idx)].armies >= 2) {
            app->view.isDragging = true;
            app->view.dragFromCountry = idx;
            app->view.dragCursorX = x;
            app->view.dragCursorY = y;
            app->view.selectedCountry = idx;
            SetCapture(hwnd);
            app->refreshUi();
            return 0;
        }

        app->handleMapClick(idx, false);
        return 0;
    }

    case WM_LBUTTONUP: {
        if (!app) return 0;
        if (app->view.isDragging) {
            const int fromIdx = app->view.dragFromCountry;
            app->view.isDragging = false;
            app->view.dragFromCountry = -1;
            ReleaseCapture();

            const float x = static_cast<float>(GET_X_LPARAM(lParam));
            const float y = static_cast<float>(GET_Y_LPARAM(lParam));
            auto hit = app->renderer.hitTestClient(x, y);
            const int toIdx = hit.value_or(-1);

            if (toIdx >= 0 && toIdx != fromIdx) {
                if (app->view.showShiftTargets && app->engine.canShift(fromIdx, toIdx)) {
                    app->view.selectedCountry = fromIdx;
                    app->pendingShiftFrom = fromIdx;
                    app->pendingShiftTo = toIdx;
                    app->refreshUi();
                    return 0;
                }
                if (!app->view.showShiftTargets && app->engine.canAttack(fromIdx, toIdx)) {
                    app->view.selectedCountry = fromIdx;
                    app->executeHumanAttack(fromIdx, toIdx);
                    return 0;
                }
            }
            app->refreshUi();
            return 0;
        }
        return 0;
    }

    case WM_RBUTTONDOWN: {
        if (!app) return 0;
        SetFocus(app->mainHwnd);
        const float x = static_cast<float>(GET_X_LPARAM(lParam));
        const float y = static_cast<float>(GET_Y_LPARAM(lParam));
        auto hit = app->renderer.hitTestClient(x, y);
        app->handleMapClick(hit.value_or(-1), true);
        return 0;
    }
    }
    return DefWindowProcW(hwnd, msg, wParam, lParam);
}

HMENU buildMainMenu()
{
    HMENU bar = CreateMenu();

    HMENU fileMenu = CreatePopupMenu();
    AppendMenuW(fileMenu, MF_STRING, IDM_FILE_NEW, L"&New Game...\tCtrl+N");
    AppendMenuW(fileMenu, MF_STRING, IDM_FILE_OPEN, L"&Open Save...\tCtrl+O");
    AppendMenuW(fileMenu, MF_STRING, IDM_FILE_SAVE, L"&Save Game...\tCtrl+S");
    AppendMenuW(fileMenu, MF_SEPARATOR, 0, nullptr);
    AppendMenuW(fileMenu, MF_STRING, IDM_FILE_EXIT, L"E&xit\tAlt+F4");
    AppendMenuW(bar, MF_POPUP, reinterpret_cast<UINT_PTR>(fileMenu), L"&Game");

    HMENU turnMenu = CreatePopupMenu();
    AppendMenuW(turnMenu, MF_STRING, IDM_TURN_AUTOPLACE, L"&Auto-Place Armies");
    AppendMenuW(turnMenu, MF_STRING, IDM_TURN_GOAL, L"Show Secret &Goal\tCtrl+G");
    AppendMenuW(turnMenu, MF_SEPARATOR, 0, nullptr);
    AppendMenuW(turnMenu, MF_STRING, IDM_TURN_END, L"&End Turn\tCtrl+E");
    AppendMenuW(bar, MF_POPUP, reinterpret_cast<UINT_PTR>(turnMenu), L"&Turn");

    HMENU viewMenu = CreatePopupMenu();
    AppendMenuW(viewMenu, MF_STRING | MF_UNCHECKED, IDM_VIEW_NUMBERS, L"Show Army &Numbers");
    AppendMenuW(bar, MF_POPUP, reinterpret_cast<UINT_PTR>(viewMenu), L"&View");

    HMENU helpMenu = CreatePopupMenu();
    AppendMenuW(helpMenu, MF_STRING, IDM_HELP_HOWTO, L"&How to Play");
    AppendMenuW(helpMenu, MF_STRING, IDM_HELP_ABOUT, L"&About KsirK Win32");
    AppendMenuW(bar, MF_POPUP, reinterpret_cast<UINT_PTR>(helpMenu), L"&Help");

    return bar;
}

LRESULT CALLBACK mainWndProc(HWND hwnd, UINT msg, WPARAM wParam, LPARAM lParam)
{
    auto* app = reinterpret_cast<AppState*>(GetWindowLongPtrW(hwnd, GWLP_USERDATA));
    switch (msg) {
    case WM_CREATE: {
        auto* cs = reinterpret_cast<CREATESTRUCTW*>(lParam);
        app = reinterpret_cast<AppState*>(cs->lpCreateParams);
        app->mainHwnd = hwnd;
        app->dpi = queryWindowDpi(hwnd);
        SetWindowLongPtrW(hwnd, GWLP_USERDATA, reinterpret_cast<LONG_PTR>(app));

        app->mapHwnd = CreateWindowExW(0, L"KsirKMapCanvasClass", nullptr,
            WS_CHILD | WS_VISIBLE, 0, 0, 800, 600, hwnd, nullptr, app->hInstance, nullptr);
        SetWindowLongPtrW(app->mapHwnd, GWLP_USERDATA, reinterpret_cast<LONG_PTR>(app));

        app->statusHwnd = CreateWindowExW(0, STATUSCLASSNAMEW, nullptr,
            WS_CHILD | WS_VISIBLE | SBARS_SIZEGRIP, 0, 0, 0, 0,
            hwnd, reinterpret_cast<HMENU>(static_cast<INT_PTR>(IDC_STATUSBAR)), app->hInstance, nullptr);

        app->lblTurnHeader = CreateWindowExW(0, L"STATIC", L"KsirK",
            WS_CHILD | WS_VISIBLE, 0, 0, 100, 20, hwnd, nullptr, app->hInstance, nullptr);
        app->lblPhaseInfo = CreateWindowExW(0, L"STATIC", L"Phase:",
            WS_CHILD | WS_VISIBLE, 0, 0, 100, 20, hwnd, nullptr, app->hInstance, nullptr);
        app->lblCountryInfo = CreateWindowExW(WS_EX_STATICEDGE, L"STATIC", L"",
            WS_CHILD | WS_VISIBLE, 0, 0, 100, 36, hwnd, nullptr, app->hInstance, nullptr);
        app->lblDice = CreateWindowExW(0, L"STATIC", L"Attack Dice:",
            WS_CHILD | WS_VISIBLE, 0, 0, 80, 20, hwnd, nullptr, app->hInstance, nullptr);

        app->diceCombo = CreateWindowExW(0, L"COMBOBOX", nullptr,
            WS_CHILD | WS_VISIBLE | CBS_DROPDOWNLIST | WS_TABSTOP,
            0, 0, 100, 140, hwnd, reinterpret_cast<HMENU>(static_cast<INT_PTR>(IDC_DICE_COMBO)), app->hInstance, nullptr);
        SendMessageW(app->diceCombo, CB_ADDSTRING, 0, reinterpret_cast<LPARAM>(L"Auto (Max Legal)"));
        SendMessageW(app->diceCombo, CB_ADDSTRING, 0, reinterpret_cast<LPARAM>(L"3 Dice"));
        SendMessageW(app->diceCombo, CB_ADDSTRING, 0, reinterpret_cast<LPARAM>(L"2 Dice"));
        SendMessageW(app->diceCombo, CB_ADDSTRING, 0, reinterpret_cast<LPARAM>(L"1 Die"));
        SendMessageW(app->diceCombo, CB_SETCURSEL, 0, 0);

        app->autoAttackCheck = CreateWindowExW(0, L"BUTTON", L"Auto-Attack",
            WS_CHILD | WS_VISIBLE | BS_AUTOCHECKBOX | WS_TABSTOP,
            0, 0, 110, 22, hwnd, reinterpret_cast<HMENU>(static_cast<INT_PTR>(IDC_AUTOATK_CHECK)), app->hInstance, nullptr);
        app->fortifyCheck = CreateWindowExW(0, L"BUTTON", L"Fortify Mode",
            WS_CHILD | WS_VISIBLE | BS_AUTOCHECKBOX | WS_TABSTOP,
            0, 0, 120, 22, hwnd, reinterpret_cast<HMENU>(static_cast<INT_PTR>(IDC_FORTIFY_CHECK)), app->hInstance, nullptr);
        app->fastAiCheck = CreateWindowExW(0, L"BUTTON", L"Fast AI",
            WS_CHILD | WS_VISIBLE | BS_AUTOCHECKBOX | WS_TABSTOP,
            0, 0, 100, 22, hwnd, reinterpret_cast<HMENU>(static_cast<INT_PTR>(IDC_FASTAI_CHECK)), app->hInstance, nullptr);
        app->lblMove = CreateWindowExW(0, L"STATIC", L"Move Armies:",
            WS_CHILD | WS_VISIBLE, 0, 0, 200, 18, hwnd, nullptr, app->hInstance, nullptr);
        app->moveSlider = CreateWindowExW(0, TRACKBAR_CLASSW, nullptr,
            WS_CHILD | WS_VISIBLE | TBS_AUTOTICKS | WS_TABSTOP,
            0, 0, 180, 28, hwnd, reinterpret_cast<HMENU>(static_cast<INT_PTR>(IDC_MOVE_SLIDER)), app->hInstance, nullptr);
        app->btnConfirmMove = CreateWindowExW(0, L"BUTTON", L"Confirm Move",
            WS_CHILD | WS_VISIBLE | BS_PUSHBUTTON | WS_TABSTOP,
            0, 0, 100, 28, hwnd, reinterpret_cast<HMENU>(static_cast<INT_PTR>(IDC_CONFIRM_MOVE)), app->hInstance, nullptr);
        app->btnAutoPlace = CreateWindowExW(0, L"BUTTON", L"Auto-Place",
            WS_CHILD | WS_VISIBLE | BS_PUSHBUTTON | WS_TABSTOP,
            0, 0, 90, 30, hwnd, reinterpret_cast<HMENU>(static_cast<INT_PTR>(IDC_AUTOPLACE_BTN)), app->hInstance, nullptr);
        app->btnGoal = CreateWindowExW(0, L"BUTTON", L"Show Goal",
            WS_CHILD | WS_VISIBLE | BS_PUSHBUTTON | WS_TABSTOP,
            0, 0, 90, 30, hwnd, reinterpret_cast<HMENU>(static_cast<INT_PTR>(IDC_GOAL_BTN)), app->hInstance, nullptr);
        app->btnEndTurn = CreateWindowExW(0, L"BUTTON", L"End Turn",
            WS_CHILD | WS_VISIBLE | BS_PUSHBUTTON | WS_TABSTOP,
            0, 0, 90, 30, hwnd, reinterpret_cast<HMENU>(static_cast<INT_PTR>(IDC_ENDTURN_BTN)), app->hInstance, nullptr);
        app->lblPlayers = CreateWindowExW(0, L"STATIC", L"Players:",
            WS_CHILD | WS_VISIBLE, 0, 0, 100, 18, hwnd, nullptr, app->hInstance, nullptr);
        app->playersList = CreateWindowExW(WS_EX_CLIENTEDGE, L"LISTBOX", nullptr,
            WS_CHILD | WS_VISIBLE | WS_VSCROLL | LBS_NOINTEGRALHEIGHT,
            0, 0, 200, 120, hwnd, reinterpret_cast<HMENU>(static_cast<INT_PTR>(IDC_PLAYERS_LIST)), app->hInstance, nullptr);
        app->lblLog = CreateWindowExW(0, L"STATIC", L"Battle & Event Log:",
            WS_CHILD | WS_VISIBLE, 0, 0, 160, 18, hwnd, nullptr, app->hInstance, nullptr);
        app->logList = CreateWindowExW(WS_EX_CLIENTEDGE, L"LISTBOX", nullptr,
            WS_CHILD | WS_VISIBLE | WS_VSCROLL | WS_HSCROLL | LBS_NOINTEGRALHEIGHT,
            0, 0, 200, 200, hwnd, reinterpret_cast<HMENU>(static_cast<INT_PTR>(IDC_LOG_LIST)), app->hInstance, nullptr);

        app->renderer.initialize(app->mapHwnd);
        app->recreateFonts();
        return 0;
    }

    case WM_DPICHANGED:
        if (app) {
            app->dpi = HIWORD(wParam);
            app->recreateFonts();
            const auto* suggested = reinterpret_cast<const RECT*>(lParam);
            if (suggested) {
                SetWindowPos(hwnd, nullptr, suggested->left, suggested->top,
                    suggested->right - suggested->left, suggested->bottom - suggested->top,
                    SWP_NOZORDER | SWP_NOACTIVATE);
            }
            RECT rc{};
            GetClientRect(hwnd, &rc);
            app->layoutChildren(rc.right - rc.left, rc.bottom - rc.top);
            InvalidateRect(app->mapHwnd, nullptr, FALSE);
        }
        return 0;

    case WM_SIZE:
        if (app && wParam != SIZE_MINIMIZED) {
            app->layoutChildren(LOWORD(lParam), HIWORD(lParam));
        }
        return 0;

    case WM_PAINT: {
        PAINTSTRUCT ps{};
        HDC hdc = BeginPaint(hwnd, &ps);
        if (app && app->engine.currentPlayerId() >= 0) {
            RECT rc{};
            GetClientRect(hwnd, &rc);
            const int sidebarW = app->dip(kSidebarDipWidth);
            const int mapW = std::max(app->dip(280), static_cast<int>(rc.right - rc.left) - sidebarW);
            const PlayerColor pc = getPlayerColor(app->engine.currentPlayerId());
            HBRUSH swatchBrush = CreateSolidBrush(RGB(pc.r, pc.g, pc.b));
            const int sx = mapW + app->dip(14);
            const int sy = app->dip(14);
            RECT swatchRc = {sx, sy, sx + app->dip(18), sy + app->dip(20)};
            FillRect(hdc, &swatchRc, swatchBrush);
            FrameRect(hdc, &swatchRc, reinterpret_cast<HBRUSH>(GetStockObject(BLACK_BRUSH)));
            DeleteObject(swatchBrush);
        }
        EndPaint(hwnd, &ps);
        return 0;
    }

    case WM_HSCROLL:
        if (app && reinterpret_cast<HWND>(lParam) == app->moveSlider) {
            app->updateMoveLabel();
        }
        return 0;

    case WM_TIMER:
        if (!app) return 0;
        if (wParam == TIMER_AI_STEP) {
            app->handleAiTick();
        } else if (wParam == TIMER_CLEAR_BATTLE) {
            app->clearBattleVisuals();
            InvalidateRect(app->mapHwnd, nullptr, FALSE);
        } else if (wParam == TIMER_AUTO_ATTACK) {
            KillTimer(hwnd, TIMER_AUTO_ATTACK);
            if (app->autoAttackActive) {
                app->runSingleHumanAttackRoll(app->autoAttackFrom, app->autoAttackTo);
            }
        } else if (wParam == TIMER_INVADE_PROMPT) {
            app->promptPendingInvasion();
        }
        return 0;

    case WM_COMMAND: {
        if (!app) return 0;
        const int id = LOWORD(wParam);
        switch (id) {
        case IDM_FILE_NEW: {
            NewGameOptions opts;
            if (showNewGameDialog(hwnd, app->hInstance, app->uiFont, app->loadedWorldDef, opts)) {
                app->startNewGameWithOptions(opts);
            }
            return 0;
        }
        case IDM_FILE_OPEN:
            app->handleOpenFile();
            return 0;
        case IDM_FILE_SAVE:
            app->handleSaveFile();
            return 0;
        case IDM_FILE_EXIT:
            PostMessageW(hwnd, WM_CLOSE, 0, 0);
            return 0;
        case IDM_VIEW_NUMBERS: {
            app->view.showArmyNumbers = !app->view.showArmyNumbers;
            HMENU bar = GetMenu(hwnd);
            CheckMenuItem(bar, IDM_VIEW_NUMBERS, MF_BYCOMMAND | (app->view.showArmyNumbers ? MF_CHECKED : MF_UNCHECKED));
            InvalidateRect(app->mapHwnd, nullptr, FALSE);
            return 0;
        }
        case IDC_AUTOATK_CHECK:
            if (SendMessageW(app->autoAttackCheck, BM_GETCHECK, 0, 0) != BST_CHECKED && app->autoAttackActive) {
                app->stopAutoAttack();
                app->refreshUi();
            }
            return 0;
        case IDC_FORTIFY_CHECK:
            app->view.showShiftTargets = (SendMessageW(app->fortifyCheck, BM_GETCHECK, 0, 0) == BST_CHECKED);
            app->pendingShiftFrom = -1;
            app->pendingShiftTo = -1;
            app->refreshUi();
            return 0;
        case IDC_FASTAI_CHECK:
            app->scheduleAiIfNeeded();
            return 0;
        case IDC_CONFIRM_MOVE:
            app->handleConfirmMove();
            return 0;
        case IDC_AUTOPLACE_BTN:
        case IDM_TURN_AUTOPLACE:
            if (app->isCurrentPlayerHuman() && app->engine.phase() == GamePhase::ClaimCountries) {
                auto step = app->ai.step(app->engine);
                if (step.action == AiActionType::ClaimedCountry) {
                    app->appendLog(L"Auto-claimed "
                        + utf8ToWide(app->engine.world().countries[static_cast<std::size_t>(step.toCountryIndex)].name));
                }
                app->refreshUi();
            } else if (app->isCurrentPlayerHuman()
                && (app->engine.phase() == GamePhase::InitialDistribution
                    || app->engine.phase() == GamePhase::DistributeArmies)) {
                const int pid = app->engine.currentPlayerId();
                while (app->engine.currentPlayerId() == pid
                    && (app->engine.phase() == GamePhase::InitialDistribution
                        || app->engine.phase() == GamePhase::DistributeArmies)) {
                    auto step = app->ai.step(app->engine);
                    if (step.action != AiActionType::PlacedArmies) break;
                    app->appendLog(L"Auto-placed +" + std::to_wstring(step.armyCount)
                        + L" on " + utf8ToWide(app->engine.world().countries[static_cast<std::size_t>(step.toCountryIndex)].name));
                }
                app->refreshUi();
            }
            return 0;
        case IDC_GOAL_BTN:
        case IDM_TURN_GOAL: {
            const int pid = app->engine.currentPlayerId();
            if (pid >= 0) {
                const std::wstring text = formatGoalText(app->engine, pid);
                MessageBoxW(hwnd, text.c_str(), L"Secret Victory Goal", MB_OK | MB_ICONINFORMATION);
            }
            return 0;
        }
        case IDC_ENDTURN_BTN:
        case IDM_TURN_END:
            if (app->autoAttackActive) {
                app->stopAutoAttack();
                app->customStatusHint = L"Auto-Attack stopped.";
                app->refreshUi();
                return 0;
            }
            if (app->isCurrentPlayerHuman() && app->engine.phase() == GamePhase::SelectAttack) {
                app->clearBattleVisuals();
                app->view.selectedCountry = -1;
                app->pendingShiftFrom = -1;
                app->pendingShiftTo = -1;
                app->customStatusHint.clear();
                app->engine.endTurn();
                app->appendLog(L"Ended turn.");
                app->refreshUi();
            }
            return 0;
        case IDM_HELP_HOWTO:
            MessageBoxW(
                hwnd,
                L"KsirK — Native Windows Controls Guide:\n\n"
                L"1. Deployment / Reinforcements:\n"
                L"   • Your territories are highlighted with golden rings.\n"
                L"   • Left-click any of your territories to deploy +1 army (Right-click for +5).\n"
                L"   • Or click Auto-Place to deploy remaining armies automatically.\n\n"
                L"2. Attacking:\n"
                L"   • Click one of your territories with 2+ armies (highlights gold).\n"
                L"   • Valid enemy targets glow red — click any red territory to attack!\n"
                L"   • If you conquer it, choose invasion armies on the slider and click Confirm Move.\n\n"
                L"3. Fortifying (1 per turn):\n"
                L"   • Check 'Fortify Mode', click your source territory, then click a cyan neighbor.\n\n"
                L"4. Finish Turn:\n"
                L"   • Click 'End Turn' (Ctrl+E) to pass play to the next commander.",
                L"How to Play KsirK",
                MB_OK | MB_ICONINFORMATION);
            return 0;
        case IDM_HELP_ABOUT:
            MessageBoxW(
                hwnd,
                L"KsirK — Native Windows Edition (Win32 + Direct2D)\n\n"
                L"Powered by the zero-dependency C++20 ksirk_core engine.\n"
                L"Uses native Windows controls, Direct2D, DirectWrite, and WIC.\n\n"
                L"Based on KDE KsirK (GPL v2 or later).",
                L"About KsirK Win32",
                MB_OK | MB_ICONINFORMATION);
            return 0;
        }
        return 0;
    }

    case WM_DESTROY:
        if (app) {
            KillTimer(hwnd, TIMER_AI_STEP);
            KillTimer(hwnd, TIMER_CLEAR_BATTLE);
            KillTimer(hwnd, TIMER_AUTO_ATTACK);
            KillTimer(hwnd, TIMER_INVADE_PROMPT);
            if (app->uiFont) DeleteObject(app->uiFont);
            if (app->boldFont) DeleteObject(app->boldFont);
            if (app->listFont) DeleteObject(app->listFont);
        }
        PostQuitMessage(0);
        return 0;
    }
    return DefWindowProcW(hwnd, msg, wParam, lParam);
}

} // namespace

int WINAPI wWinMain(HINSTANCE hInstance, HINSTANCE, PWSTR, int nCmdShow)
{
    CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED);

    INITCOMMONCONTROLSEX icc{};
    icc.dwSize = sizeof(icc);
    icc.dwICC = ICC_STANDARD_CLASSES | ICC_BAR_CLASSES;
    InitCommonControlsEx(&icc);

    AppState app;
    app.hInstance = hInstance;
    app.skinDir = findDefaultSkinDir();
    if (app.skinDir.empty()) {
        MessageBoxW(
            nullptr,
            L"Could not locate KsirK skin directory (skins/default/Data/world.desktop).\n"
            L"Place the 'skins' folder next to ksirk-win32.exe.",
            L"KsirK — Missing Skin Assets",
            MB_OK | MB_ICONERROR);
        CoUninitialize();
        return 1;
    }

    auto worldRes = loadWorldDefinition(app.skinDir / "Data" / "world.desktop");
    if (!worldRes.ok) {
        MessageBoxW(nullptr, utf8ToWide(worldRes.error).c_str(), L"KsirK — Map Load Error", MB_OK | MB_ICONERROR);
        CoUninitialize();
        return 1;
    }
    app.loadedWorldDef = std::move(worldRes.world);

    WNDCLASSEXW mapWc{};
    mapWc.cbSize = sizeof(mapWc);
    mapWc.style = CS_HREDRAW | CS_VREDRAW;
    mapWc.lpfnWndProc = mapCanvasProc;
    mapWc.hInstance = hInstance;
    mapWc.hCursor = LoadCursorW(nullptr, IDC_HAND);
    mapWc.lpszClassName = L"KsirKMapCanvasClass";
    RegisterClassExW(&mapWc);

    WNDCLASSEXW mainWc{};
    mainWc.cbSize = sizeof(mainWc);
    mainWc.style = CS_HREDRAW | CS_VREDRAW;
    mainWc.lpfnWndProc = mainWndProc;
    mainWc.hInstance = hInstance;
    mainWc.hIcon = LoadIconW(hInstance, MAKEINTRESOURCEW(101));
    mainWc.hCursor = LoadCursorW(nullptr, IDC_ARROW);
    mainWc.hbrBackground = reinterpret_cast<HBRUSH>(COLOR_BTNFACE + 1);
    mainWc.lpszClassName = L"KsirKWin32MainClass";
    RegisterClassExW(&mainWc);

    // Compute DPI-scaled initial window size centered on primary monitor work area
    const UINT initialDpi = queryWindowDpi(nullptr);
    RECT workArea{};
    SystemParametersInfoW(SPI_GETWORKAREA, 0, &workArea, 0);
    const int maxW = workArea.right - workArea.left;
    const int maxH = workArea.bottom - workArea.top;
    const int winW = std::min(maxW - 40, MulDiv(1360, static_cast<int>(initialDpi), 96));
    const int winH = std::min(maxH - 40, MulDiv(840, static_cast<int>(initialDpi), 96));
    const int winX = workArea.left + (maxW - winW) / 2;
    const int winY = workArea.top + (maxH - winH) / 2;

    HWND hwnd = CreateWindowExW(
        0,
        L"KsirKWin32MainClass",
        L"KsirK — Native Windows Edition",
        WS_OVERLAPPEDWINDOW,
        winX, winY, winW, winH,
        nullptr,
        buildMainMenu(),
        hInstance,
        &app);
    if (!hwnd) {
        CoUninitialize();
        return 1;
    }

    const auto mapImgPath = app.skinDir / "Images" / "map.png";
    const auto maskImgPath = app.skinDir / app.loadedWorldDef.mapMaskRelativePath;
    if (!app.renderer.loadSkinBitmaps(app.skinDir, mapImgPath, maskImgPath, static_cast<int>(app.loadedWorldDef.countries.size()))) {
        MessageBoxW(hwnd, L"Failed to load map.png or map-mask.png via WIC/Direct2D.", L"KsirK Error", MB_OK | MB_ICONERROR);
        DestroyWindow(hwnd);
        CoUninitialize();
        return 1;
    }

    NewGameOptions defaultOpts;
    defaultOpts.useGoals = true;
    defaultOpts.claimCountriesManually = true;
    defaultOpts.players = {
        {"Commander (You)", "France", false},
        {"Napoleon", "United Kingdom", true},
        {"Wellington", "United States", true},
        {"Bismarck", "Belgium", true},
    };
    app.startNewGameWithOptions(defaultOpts);

    ShowWindow(hwnd, nCmdShow);
    UpdateWindow(hwnd);

    ACCEL accels[] = {
        {FVIRTKEY | FCONTROL, 'N', IDM_FILE_NEW},
        {FVIRTKEY | FCONTROL, 'O', IDM_FILE_OPEN},
        {FVIRTKEY | FCONTROL, 'S', IDM_FILE_SAVE},
        {FVIRTKEY | FCONTROL, 'E', IDM_TURN_END},
        {FVIRTKEY | FCONTROL, 'G', IDM_TURN_GOAL},
    };
    HACCEL hAccel = CreateAcceleratorTableW(accels, static_cast<int>(std::size(accels)));

    MSG msg{};
    while (GetMessageW(&msg, nullptr, 0, 0) > 0) {
        if (!TranslateAcceleratorW(hwnd, hAccel, &msg)) {
            TranslateMessage(&msg);
            DispatchMessageW(&msg);
        }
    }

    DestroyAcceleratorTable(hAccel);
    CoUninitialize();
    return static_cast<int>(msg.wParam);
}
