#include "Gambling.h"
#include "../../D2Ptrs.h"
#include "../../BH.h"
#include "../../Constants.h"

using namespace std;

// C->S 0x38 action 2 with this params dword asks Resurgence to re-roll the
// open gamble stock in place. Retail and Slash send 0 and ignore the value.
static const DWORD GAMBLE_REFRESH_PARAM = 0x5246;

void Gambling::LoadConfig() {
    BH::config->ReadKey("Gambling Refresh", "None", refreshKey);
}

void Gambling::OnLoad() {
    LoadConfig();
    lastRefreshTime = 0;
    pendingRefresh = false;
    inGamblingScreen = false;

    Toggles["Enabled"].toggle = 0;
    Toggles["Enabled"].state = true;
}

void Gambling::OnUnload() {
}

// ------------------------------------------------------------
// Key handler — FLAGS ONLY (NO GAME CALLS)
// ------------------------------------------------------------
void Gambling::OnKey(bool up, BYTE key, LPARAM lParam, bool* block) {
    // Only process key up events
    if (!up)
        return;

    // Only process the refresh key (skip if no key set)
    if (refreshKey == 0 || key != (BYTE)refreshKey)
        return;

    // Only allow when gambling UI is open
    if (!IsGambling())
        return;

    pendingRefresh = true;
    *block = true;
}

// ------------------------------------------------------------
// Safe UI execution point (game thread)
// ------------------------------------------------------------
void Gambling::OnLoop() {
    DWORD now = GetTickCount();

    // Shop open, trade closed: this is the gambling screen, including one the
    // player opened by clicking Gamble themselves.
    DWORD checkMenuState = D2CLIENT_GetUIState(UI_NPCMENU);
    DWORD checkShopState = D2CLIENT_GetUIState(UI_NPCSHOP);
    DWORD checkTradeState = D2CLIENT_GetUIState(UI_TRADE);
    if (checkMenuState != 0 && checkShopState != 0 && checkTradeState == 0) {
        inGamblingScreen = true;
    } else if (checkShopState == 0 || checkTradeState != 0) {
        inGamblingScreen = false;
    }

    if (!pendingRefresh)
        return;

    if (now - lastRefreshTime < REFRESH_COOLDOWN)
        return;

    DWORD npcMenuState = D2CLIENT_GetUIState(UI_NPCMENU);
    DWORD npcShopState = D2CLIENT_GetUIState(UI_NPCSHOP);
    DWORD tradeState = D2CLIENT_GetUIState(UI_TRADE);

    if (tradeState != 0 || !npcMenuState || !npcShopState || !inGamblingScreen) {
        inGamblingScreen = false;
        pendingRefresh = false;
        return;
    }

    UnitAny* pNPC = D2CLIENT_GetCurrentInteractingNPC();
    if (!pNPC) {
        pendingRefresh = false;
        return;
    }

    // 13 bytes: opcode, menu 2 (gamble), NPC guid, params 0x5246.
    // Do not close the shop. A close is what the old refresh did, and it also
    // throws away the stock this packet is supposed to replace in place.
    BYTE packet[13] = {};
    packet[0] = 0x38;
    *(DWORD*)(packet + 1) = 2;
    *(DWORD*)(packet + 5) = pNPC->dwUnitId;
    *(DWORD*)(packet + 9) = GAMBLE_REFRESH_PARAM;
    D2NET_SendPacket(13, 1, packet);

    lastRefreshTime = now;
    pendingRefresh = false;
}

// ------------------------------------------------------------
// Helpers
// ------------------------------------------------------------
bool Gambling::IsGambling() {
    DWORD npcMenuState = D2CLIENT_GetUIState(UI_NPCMENU);
    DWORD npcShopState = D2CLIENT_GetUIState(UI_NPCSHOP);
    DWORD tradeState = D2CLIENT_GetUIState(UI_TRADE);

    if (tradeState != 0)
        return false;

    if (npcMenuState == 0 || npcShopState == 0) {
        inGamblingScreen = false;
        return false;
    }

    return inGamblingScreen;
}
