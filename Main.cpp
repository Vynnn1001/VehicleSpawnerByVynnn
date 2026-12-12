/*
 * Vehicle Spawner By Vynnn
 * Created by Vynnn with AI assistance.
 */

#include <windows.h>
#include <vector>
#include <string>
#include <algorithm>
#include <cctype>
#include <cstdio>
#include <cstring>

#include "plugin.h"
#include "CModelInfo.h"
#include "CVehicleModelInfo.h"
#include "CStreaming.h"
#include "CWorld.h"
#include "CText.h"
#include "CFont.h"
#include "CSprite2d.h"
#include "CPad.h"
#include "CPools.h"
#include "CTimer.h"
#include "CCutsceneMgr.h"
#include "CMenuManager.h"
#include "CAutomobile.h"
#include "CBike.h"
#include "CBmx.h"
#include "CHeli.h"
#include "CPlane.h"
#include "CBoat.h"
#include "CMonsterTruck.h"
#include "CQuadBike.h"
#include "CTrailer.h"

using namespace plugin;

namespace {

enum class MenuScreen {
    Main,
    CategorySelect,
    VehicleList,
    ManualInput
};

enum class VehicleSource {
    Original,
    Addon
};

enum class VehicleCategory : int {
    Cars = 0,
    Bikes,
    Helis,
    Planes,
    Boats,
    Other,
    All,
    Count
};

struct VehicleEntry {
    int modelId;
    std::string displayName;
    VehicleCategory category;
};

bool g_MenuOpen = false;
bool g_ControlsLockedByMod = false;
unsigned short g_SavedPadDisableFlags = 0;
MenuScreen g_Screen = MenuScreen::Main;

VehicleSource g_SelectedSource = VehicleSource::Original;
VehicleCategory g_SelectedCategory = VehicleCategory::Cars;

int g_MainIndex = 0;
int g_CategoryIndex = 0;
int g_ListIndex = 0;
constexpr int kItemsPerPage = 8;
constexpr size_t kMaxManualDigits = 5;

constexpr int kOriginalIdMin = 400;
constexpr int kOriginalIdMax = 611;
constexpr int kAddonIdMin = 20000;
constexpr int kAddonIdMax = 21000;

constexpr unsigned char kSpawnColorId = 1; // black
constexpr unsigned char kSpawnCreatedBy = static_cast<unsigned char>(MISSION_VEHICLE);

std::vector<VehicleEntry> g_OriginalVehicles;
std::vector<VehicleEntry> g_AddonVehicles;
std::vector<VehicleEntry> g_FilteredVehicles;
std::string g_ManualIdBuffer;
std::string g_StatusMessage = "Ready.";

int g_LastSpawnedHandle = -1;
bool g_PrevKeyState[256] = { false };

bool IsKeyJustPressed(int vk) {
    bool isDown = (GetAsyncKeyState(vk) & 0x8000) != 0;
    bool justPressed = isDown && !g_PrevKeyState[vk];
    g_PrevKeyState[vk] = isDown;
    return justPressed;
}

void UpdateKeyStates() {
    for (int vk = 0; vk < 256; ++vk) {
        g_PrevKeyState[vk] = (GetAsyncKeyState(vk) & 0x8000) != 0;
    }
}

const char* GetCategoryLabel(VehicleCategory cat) {
    switch (cat) {
        case VehicleCategory::Cars:   return "1. Cars";
        case VehicleCategory::Bikes:  return "2. Bikes";
        case VehicleCategory::Helis:  return "3. Helicopters";
        case VehicleCategory::Planes: return "4. Planes";
        case VehicleCategory::Boats:  return "5. Boats";
        case VehicleCategory::Other:  return "6. Other";
        case VehicleCategory::All:    return "7. All Vehicles";
        default:                      return "Unknown";
    }
}

const char* GetCategoryShortName(VehicleCategory cat) {
    switch (cat) {
        case VehicleCategory::Cars:   return "CARS";
        case VehicleCategory::Bikes:  return "BIKES";
        case VehicleCategory::Helis:  return "HELIS";
        case VehicleCategory::Planes: return "PLANES";
        case VehicleCategory::Boats:  return "BOATS";
        case VehicleCategory::Other:  return "OTHER";
        case VehicleCategory::All:    return "ALL";
        default:                      return "LIST";
    }
}

CBaseModelInfo* SafeGetModelInfo(int modelId) {
    if (modelId < 0 || modelId >= CModelInfo::ms_modelInfoCount) return nullptr;

    CBaseModelInfo* info = nullptr;
    __try {
        info = CModelInfo::ms_modelInfoPtrs[modelId];
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        info = nullptr;
    }
    return info;
}

bool IsValidVehicleModel(int modelId, CVehicleModelInfo** outVehInfo = nullptr) {
    CBaseModelInfo* baseInfo = SafeGetModelInfo(modelId);
    if (!baseInfo) return false;

    bool valid = false;
    __try {
        if (baseInfo->GetModelType() == MODEL_INFO_VEHICLE) {
            valid = true;
            if (outVehInfo) {
                *outVehInfo = reinterpret_cast<CVehicleModelInfo*>(baseInfo);
            }
        }
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        valid = false;
    }
    return valid;
}

bool IsSpawnableVehicleType(eVehicleType type) {
    return type != VEHICLE_TRAIN && type != VEHICLE_INVALID;
}

VehicleCategory ClassifyVehicle(const CVehicleModelInfo* vehInfo) {
    if (!vehInfo) return VehicleCategory::Other;

    switch (vehInfo->m_nVehicleType) {
        case VEHICLE_AUTOMOBILE:
        case VEHICLE_MTRUCK:
        case VEHICLE_QUAD:
            return VehicleCategory::Cars;

        case VEHICLE_BIKE:
        case VEHICLE_BMX:
            return VehicleCategory::Bikes;

        case VEHICLE_HELI:
        case VEHICLE_FHELI:
            return VehicleCategory::Helis;

        case VEHICLE_PLANE:
        case VEHICLE_FPLANE:
            return VehicleCategory::Planes;

        case VEHICLE_BOAT:
            return VehicleCategory::Boats;

        case VEHICLE_TRAILER:
        default:
            return VehicleCategory::Other;
    }
}

std::string ResolveVehicleName(int modelId, CVehicleModelInfo* vehInfo) {
    if (!vehInfo) return "Unknown";

    char gxtKey[16] = { 0 };
    memcpy(gxtKey, vehInfo->m_szGameName, 8);
    gxtKey[8] = '\0';

    const char* localized = nullptr;
    if (gxtKey[0] != '\0') {
        localized = TheText.Get(gxtKey);
    }

    if (localized && localized[0] != '\0' && strcmp(localized, "DUMMY") != 0) {
        return std::string(localized);
    }
    if (gxtKey[0] != '\0') {
        return std::string(gxtKey);
    }
    return "Vehicle_" + std::to_string(modelId);
}

void BuildVehicleLists() {
    g_OriginalVehicles.clear();
    g_AddonVehicles.clear();

    auto sortAlpha = [](const VehicleEntry& a, const VehicleEntry& b) {
        size_t len = (std::min)(a.displayName.size(), b.displayName.size());
        for (size_t i = 0; i < len; ++i) {
            unsigned char ca = static_cast<unsigned char>(std::tolower(static_cast<unsigned char>(a.displayName[i])));
            unsigned char cb = static_cast<unsigned char>(std::tolower(static_cast<unsigned char>(b.displayName[i])));
            if (ca != cb) return ca < cb;
        }
        if (a.displayName.size() != b.displayName.size()) {
            return a.displayName.size() < b.displayName.size();
        }
        return a.modelId < b.modelId;
    };

    for (int id = kOriginalIdMin; id <= kOriginalIdMax; ++id) {
        CVehicleModelInfo* vehInfo = nullptr;
        if (IsValidVehicleModel(id, &vehInfo) && IsSpawnableVehicleType(vehInfo->m_nVehicleType)) {
            g_OriginalVehicles.push_back({
                id,
                ResolveVehicleName(id, vehInfo),
                ClassifyVehicle(vehInfo)
            });
        }
    }
    std::sort(g_OriginalVehicles.begin(), g_OriginalVehicles.end(), sortAlpha);

    for (int id = kAddonIdMin; id <= kAddonIdMax; ++id) {
        CVehicleModelInfo* vehInfo = nullptr;
        if (IsValidVehicleModel(id, &vehInfo) && IsSpawnableVehicleType(vehInfo->m_nVehicleType)) {
            g_AddonVehicles.push_back({
                id,
                ResolveVehicleName(id, vehInfo),
                ClassifyVehicle(vehInfo)
            });
        }
    }
    std::sort(g_AddonVehicles.begin(), g_AddonVehicles.end(), sortAlpha);
}

const std::vector<VehicleEntry>& GetSourcePool(VehicleSource src) {
    return (src == VehicleSource::Original) ? g_OriginalVehicles : g_AddonVehicles;
}

int GetCategoryCount(VehicleSource src, VehicleCategory cat) {
    const auto& pool = GetSourcePool(src);
    if (cat == VehicleCategory::All) {
        return static_cast<int>(pool.size());
    }
    int count = 0;
    for (const auto& entry : pool) {
        if (entry.category == cat) {
            ++count;
        }
    }
    return count;
}

void ApplyCategoryFilter(VehicleSource src, VehicleCategory cat) {
    g_SelectedSource = src;
    g_SelectedCategory = cat;
    g_FilteredVehicles.clear();

    const auto& pool = GetSourcePool(src);
    for (const auto& entry : pool) {
        if (cat == VehicleCategory::All || entry.category == cat) {
            g_FilteredVehicles.push_back(entry);
        }
    }
}

bool IsSafeToDelete(CVehicle* veh, CVehicle* playerVeh, bool allowMission) {
    if (!veh || veh == playerVeh) return false;
    if (veh->m_pDriver != nullptr || veh->m_nNumPassengers > 0) return false;
    if (veh->m_pTrailer != nullptr || veh->m_pTractor != nullptr) return false;
    if (!allowMission &&
        (veh->m_nCreatedBy == MISSION_VEHICLE || veh->m_nCreatedBy == PERMANENT_VEHICLE)) {
        return false;
    }
    return true;
}

void DeleteVehicleCleanly(CVehicle* veh, bool allowMission) {
    if (!veh || !CPools::ms_pVehiclePool) return;
    if (!CPools::ms_pVehiclePool->IsObjectValid(veh)) return;

    CPed* player = FindPlayerPed(-1);
    CVehicle* playerVeh = player ? player->m_pVehicle : nullptr;
    if (!IsSafeToDelete(veh, playerVeh, allowMission)) return;

    CWorld::Remove(veh);
    delete veh;
}

void ClearSpawnAreaAndPrevious(const CVector& spawnPos, float clearRadius) {
    if (!CPools::ms_pVehiclePool) return;

    if (g_LastSpawnedHandle != -1) {
        CVehicle* prev = CPools::GetVehicle(g_LastSpawnedHandle);
        g_LastSpawnedHandle = -1;
        if (prev) {
            DeleteVehicleCleanly(prev, true);
        }
    }

    CPed* player = FindPlayerPed(-1);
    CVehicle* playerVeh = player ? player->m_pVehicle : nullptr;

    std::vector<CVehicle*> toRemove;
    for (int i = 0; i < CPools::ms_pVehiclePool->m_nSize; ++i) {
        CVehicle* veh = CPools::ms_pVehiclePool->GetAt(i);
        if (!IsSafeToDelete(veh, playerVeh, false)) continue;

        CVector diff = veh->GetPosition() - spawnPos;
        if (diff.Magnitude() <= clearRadius) {
            toRemove.push_back(veh);
        }
    }

    for (CVehicle* veh : toRemove) {
        DeleteVehicleCleanly(veh, false);
    }
}

void SpawnVehicleInFront(int modelId) {
    CPed* player = FindPlayerPed(-1);
    if (!player) {
        g_StatusMessage = "Failed: Player not found.";
        return;
    }
    if (!CPools::ms_pVehiclePool) {
        g_StatusMessage = "Failed: Vehicle pool not ready.";
        return;
    }

    CVehicleModelInfo* vehInfo = nullptr;
    if (!IsValidVehicleModel(modelId, &vehInfo)) {
        g_StatusMessage = "Error: ID " + std::to_string(modelId) + " is not a vehicle.";
        return;
    }
    if (!IsSpawnableVehicleType(vehInfo->m_nVehicleType)) {
        g_StatusMessage = "Error: Train type not supported.";
        return;
    }

    CStreaming::RequestModel(modelId, 0);
    CStreaming::LoadAllRequestedModels(false);

    if (!CStreaming::HasModelLoaded(modelId)) {
        g_StatusMessage = "Error: Failed to load ID " + std::to_string(modelId) + ".";
        return;
    }

    CEntity* refEntity = (player->bInVehicle && player->m_pVehicle)
        ? static_cast<CEntity*>(player->m_pVehicle)
        : static_cast<CEntity*>(player);

    CVector forward = refEntity->GetForward();
    forward.z = 0.0f;
    if (forward.Magnitude() > 0.001f) {
        forward.Normalize();
    } else {
        forward = CVector(0.0f, 1.0f, 0.0f);
    }

    float distanceAhead = 5.8f;
    if (vehInfo->m_nVehicleType == VEHICLE_PLANE ||
        vehInfo->m_nVehicleType == VEHICLE_FPLANE ||
        vehInfo->m_nVehicleType == VEHICLE_HELI ||
        vehInfo->m_nVehicleType == VEHICLE_FHELI ||
        vehInfo->m_nVehicleType == VEHICLE_BOAT ||
        vehInfo->m_nVehicleType == VEHICLE_MTRUCK) {
        distanceAhead = 7.5f;
    }

    CVector spawnPos = refEntity->GetPosition() + forward * distanceAhead;
    bool foundGround = false;
    float groundZ = CWorld::FindGroundZFor3DCoord(spawnPos.x, spawnPos.y, spawnPos.z + 3.0f, &foundGround, nullptr);
    if (foundGround) {
        spawnPos.z = groundZ + 0.8f;
    } else {
        spawnPos.z += 0.8f;
    }

    ClearSpawnAreaAndPrevious(spawnPos, 4.8f);

    if (CPools::ms_pVehiclePool->GetNoOfFreeSpaces() == 0) {
        g_StatusMessage = "Error: Vehicle pool is full.";
        return;
    }

    CVehicle* newVeh = nullptr;
    CAutomobile* asAutomobile = nullptr;
    CBike* asBike = nullptr;

    switch (vehInfo->m_nVehicleType) {
        case VEHICLE_MTRUCK: {
            CMonsterTruck* v = new CMonsterTruck(modelId, kSpawnCreatedBy);
            asAutomobile = v;
            newVeh = v;
            break;
        }
        case VEHICLE_QUAD: {
            CQuadBike* v = new CQuadBike(modelId, kSpawnCreatedBy);
            asAutomobile = v;
            newVeh = v;
            break;
        }
        case VEHICLE_HELI:
        case VEHICLE_FHELI:
            newVeh = new CHeli(modelId, kSpawnCreatedBy);
            break;
        case VEHICLE_PLANE:
        case VEHICLE_FPLANE:
            newVeh = new CPlane(modelId, kSpawnCreatedBy);
            break;
        case VEHICLE_BOAT:
            newVeh = new CBoat(modelId, kSpawnCreatedBy);
            break;
        case VEHICLE_BIKE: {
            CBike* bike = new CBike(modelId, kSpawnCreatedBy);
            bike->m_nBikeFlags |= 0x10; // bOnSideStand
            asBike = bike;
            newVeh = bike;
            break;
        }
        case VEHICLE_BMX: {
            CBmx* bmx = new CBmx(modelId, kSpawnCreatedBy);
            bmx->m_nBikeFlags |= 0x10; // bOnSideStand
            asBike = bmx;
            newVeh = bmx;
            break;
        }
        case VEHICLE_TRAILER:
            newVeh = new CTrailer(modelId, kSpawnCreatedBy);
            break;
        case VEHICLE_AUTOMOBILE:
        default: {
            CAutomobile* v = new CAutomobile(modelId, kSpawnCreatedBy, true);
            asAutomobile = v;
            newVeh = v;
            break;
        }
    }

    if (!newVeh) {
        g_StatusMessage = "Error: Failed to create vehicle.";
        return;
    }

    newVeh->SetPosn(spawnPos);
    newVeh->SetHeading(refEntity->GetHeading());
    newVeh->m_nStatus = STATUS_ABANDONED;
    newVeh->m_eDoorLock = DOORLOCK_UNLOCKED;

    newVeh->m_nPrimaryColor = kSpawnColorId;
    newVeh->m_nSecondaryColor = kSpawnColorId;
    newVeh->m_nTertiaryColor = kSpawnColorId;
    newVeh->m_nQuaternaryColor = kSpawnColorId;
    newVeh->bHasBeenOwnedByPlayer = true;

    CWorld::Add(newVeh);

    if (asAutomobile) {
        asAutomobile->PlaceOnRoadProperly();
    } else if (asBike) {
        asBike->PlaceOnRoadProperly();
    }

    CStreaming::SetModelIsDeletable(modelId);
    CStreaming::SetModelTxdIsDeletable(modelId);

    g_LastSpawnedHandle = CPools::GetVehicleRef(newVeh);

    std::string vehName = ResolveVehicleName(modelId, vehInfo);
    g_StatusMessage = "Spawned: " + vehName + " [" + std::to_string(modelId) + "]";
}

void SyncPlayerControlLock() {
    CPad* pad = CPad::GetPad(0);
    if (!pad) return;

    if (g_MenuOpen) {
        if (!g_ControlsLockedByMod) {
            g_SavedPadDisableFlags = pad->DisablePlayerControls;
            g_ControlsLockedByMod = true;
        }
        pad->Clear(false, true);
        pad->DisablePlayerControls |= 1;
    } else if (g_ControlsLockedByMod) {
        pad->DisablePlayerControls = g_SavedPadDisableFlags;
        g_ControlsLockedByMod = false;
    }
}

bool IsGameBusy() {
    return FrontEndMenuManager.m_bMenuActive || CTimer::m_UserPause || CTimer::m_CodePause || CCutsceneMgr::ms_running;
}

bool IsGameWindowForeground() {
    HWND fg = GetForegroundWindow();
    return fg && RsGlobal.ps && fg == RsGlobal.ps->window;
}

void HandleInput() {
    if (IsGameBusy()) {
        g_MenuOpen = false;
        SyncPlayerControlLock();
        UpdateKeyStates();
        return;
    }

    if (!IsGameWindowForeground()) {
        UpdateKeyStates();
        return;
    }

    bool ctrlHeld = (GetAsyncKeyState(VK_CONTROL) & 0x8000) != 0;
    bool fivePressed = IsKeyJustPressed('5') || IsKeyJustPressed(VK_NUMPAD5);

    if (ctrlHeld && fivePressed) {
        g_MenuOpen = !g_MenuOpen;
        if (g_MenuOpen) {
            BuildVehicleLists();
            g_Screen = MenuScreen::Main;
            g_MainIndex = 0;
            g_CategoryIndex = 0;
            g_ListIndex = 0;
            g_ManualIdBuffer.clear();
            g_StatusMessage = "Ori: " + std::to_string(g_OriginalVehicles.size()) +
                              " | Addon: " + std::to_string(g_AddonVehicles.size());
        }
        SyncPlayerControlLock();
        UpdateKeyStates();
        return;
    }

    SyncPlayerControlLock();

    if (!g_MenuOpen) {
        UpdateKeyStates();
        return;
    }

    bool upPressed = IsKeyJustPressed(VK_UP);
    bool downPressed = IsKeyJustPressed(VK_DOWN);
    bool leftPressed = IsKeyJustPressed(VK_LEFT);
    bool rightPressed = IsKeyJustPressed(VK_RIGHT);
    bool enterPressed = IsKeyJustPressed(VK_RETURN);
    bool backPressed = IsKeyJustPressed(VK_BACK);

    if (g_Screen == MenuScreen::Main) {
        constexpr int kMainCount = 3;
        if (upPressed) {
            g_MainIndex = (g_MainIndex - 1 + kMainCount) % kMainCount;
        } else if (downPressed) {
            g_MainIndex = (g_MainIndex + 1) % kMainCount;
        } else if (enterPressed) {
            if (g_MainIndex == 0) {
                g_SelectedSource = VehicleSource::Original;
                g_CategoryIndex = 0;
                g_Screen = MenuScreen::CategorySelect;
                g_StatusMessage = "Select an Original category.";
            } else if (g_MainIndex == 1) {
                g_SelectedSource = VehicleSource::Addon;
                g_CategoryIndex = 0;
                g_Screen = MenuScreen::CategorySelect;
                g_StatusMessage = g_AddonVehicles.empty()
                    ? ("No IDs found in " + std::to_string(kAddonIdMin) + "-" + std::to_string(kAddonIdMax) + ".")
                    : "Select an Add-on FLA category.";
            } else if (g_MainIndex == 2) {
                g_Screen = MenuScreen::ManualInput;
                g_ManualIdBuffer.clear();
                g_StatusMessage = "Type Model ID and press ENTER.";
            }
        } else if (backPressed) {
            g_MenuOpen = false;
            SyncPlayerControlLock();
        }
    } else if (g_Screen == MenuScreen::CategorySelect) {
        constexpr int kCatCount = static_cast<int>(VehicleCategory::Count);
        if (backPressed) {
            g_Screen = MenuScreen::Main;
            g_StatusMessage = "Back to main menu.";
        } else if (upPressed) {
            g_CategoryIndex = (g_CategoryIndex - 1 + kCatCount) % kCatCount;
        } else if (downPressed) {
            g_CategoryIndex = (g_CategoryIndex + 1) % kCatCount;
        } else if (enterPressed) {
            VehicleCategory chosenCat = static_cast<VehicleCategory>(g_CategoryIndex);
            ApplyCategoryFilter(g_SelectedSource, chosenCat);
            g_ListIndex = 0;
            g_Screen = MenuScreen::VehicleList;

            if (g_FilteredVehicles.empty()) {
                g_StatusMessage = "No vehicles in this category.";
            } else {
                g_StatusMessage = std::string(GetCategoryShortName(chosenCat)) +
                                  " (" + std::to_string(g_FilteredVehicles.size()) + " found).";
            }
        }
    } else if (g_Screen == MenuScreen::VehicleList) {
        int total = static_cast<int>(g_FilteredVehicles.size());

        if (backPressed) {
            g_Screen = MenuScreen::CategorySelect;
            g_StatusMessage = "Select a category.";
        } else if (total > 0) {
            if (upPressed) {
                g_ListIndex = (g_ListIndex - 1 + total) % total;
            } else if (downPressed) {
                g_ListIndex = (g_ListIndex + 1) % total;
            } else if (leftPressed) {
                g_ListIndex -= kItemsPerPage;
                if (g_ListIndex < 0) g_ListIndex = 0;
            } else if (rightPressed) {
                g_ListIndex += kItemsPerPage;
                if (g_ListIndex >= total) g_ListIndex = total - 1;
            } else if (enterPressed) {
                SpawnVehicleInFront(g_FilteredVehicles[g_ListIndex].modelId);
            }
        }
    } else if (g_Screen == MenuScreen::ManualInput) {
        if (!ctrlHeld) {
            for (int d = 0; d <= 9; ++d) {
                if (IsKeyJustPressed('0' + d) || IsKeyJustPressed(VK_NUMPAD0 + d)) {
                    if (g_ManualIdBuffer.size() < kMaxManualDigits) {
                        g_ManualIdBuffer.push_back(static_cast<char>('0' + d));
                    }
                }
            }
        }

        if (backPressed) {
            if (!g_ManualIdBuffer.empty()) {
                g_ManualIdBuffer.pop_back();
            } else {
                g_Screen = MenuScreen::Main;
                g_StatusMessage = "Back to main menu.";
            }
        } else if (enterPressed) {
            if (g_ManualIdBuffer.empty()) {
                g_StatusMessage = "Enter a Model ID first!";
            } else {
                int targetId = std::stoi(g_ManualIdBuffer);
                SpawnVehicleInFront(targetId);
            }
        }
    }

    UpdateKeyStates();
}

inline float SX(float x) {
    return x * (static_cast<float>(RsGlobal.maximumWidth) / 640.0f);
}
inline float SY(float y) {
    return y * (static_cast<float>(RsGlobal.maximumHeight) / 448.0f);
}
inline float PxToVirtualX(float px) {
    return px / (static_cast<float>(RsGlobal.maximumWidth) / 640.0f);
}

constexpr float kGlyphHeight = 26.0f;
constexpr float kMinShrink = 0.62f;

inline float TextY(float rowTop, float rowHeight, float scaleH) {
    return rowTop + (rowHeight - scaleH * kGlyphHeight) * 0.5f + 1.0f;
}

void ApplyFontState(float scaleW, float scaleH, const CRGBA& color) {
    CFont::SetBackground(false, false);
    CFont::SetProportional(true);
    CFont::SetJustify(false);
    CFont::SetOrientation(ALIGN_LEFT);
    CFont::SetWrapx(SX(640.0f));
    CFont::SetCentreSize(SX(640.0f));
    CFont::SetRightJustifyWrap(0.0f);
    CFont::SetAlphaFade(255.0f);
    CFont::SetEdge(0);
    CFont::SetDropShadowPosition(1);
    CFont::SetDropColor(CRGBA(0, 0, 0, 230));
    CFont::SetScale(SX(scaleW), SY(scaleH));
    CFont::SetFontStyle(FONT_SUBTITLES);
    CFont::SetColor(color);
}

float MeasureTextV(const char* text, float scaleW, float scaleH) {
    ApplyFontState(scaleW, scaleH, CRGBA(255, 255, 255, 255));
    return PxToVirtualX(CFont::GetStringWidth(text, true, false));
}

void DrawTextFit(float x, float y, float scaleW, float scaleH, const CRGBA& color,
                 bool rightAlign, const std::string& textIn, float maxW) {
    if (textIn.empty()) return;

    std::string text = textIn;
    float w = MeasureTextV(text.c_str(), scaleW, scaleH);

    if (maxW > 0.0f && w > maxW) {
        float k = (std::max)(maxW / w, kMinShrink);
        scaleW *= k;
        scaleH *= k;
        w = MeasureTextV(text.c_str(), scaleW, scaleH);

        if (w > maxW) {
            while (text.size() > 1) {
                text.pop_back();
                std::string candidate = text + "..";
                w = MeasureTextV(candidate.c_str(), scaleW, scaleH);
                if (w <= maxW) {
                    text = candidate;
                    break;
                }
            }
        }
    }

    float drawX = rightAlign ? (x - w) : x;
    ApplyFontState(scaleW, scaleH, color);
    CFont::PrintString(SX(drawX), SY(y), text.c_str());
}

void DrawBox(float x, float y, float w, float h, const CRGBA& color) {
    CSprite2d::DrawRect(CRect(SX(x), SY(y), SX(x + w), SY(y + h)), color);
}

void RenderMenu() {
    if (!g_MenuOpen) return;
    if (IsGameBusy()) return;

    const CRGBA colBorder(96, 96, 104, 255);
    const CRGBA colBgDark(14, 14, 16, 232);
    const CRGBA colHeaderBg(26, 26, 30, 248);
    const CRGBA colSubHeaderBg(20, 20, 24, 245);
    const CRGBA colRowSelected(64, 64, 72, 238);
    const CRGBA colRowEven(20, 20, 23, 180);
    const CRGBA colAccentWhite(245, 245, 245, 255);
    const CRGBA colTextWhite(248, 248, 248, 255);
    const CRGBA colTextSilver(195, 195, 202, 255);
    const CRGBA colTextGray(138, 138, 146, 255);

    const float panelX = 16.0f;
    const float panelY = 34.0f;
    const float panelW = 205.0f;
    const float headerH = 20.0f;
    const float subHeaderH = 13.0f;
    const float rowH = 14.0f;
    const float statusH = 13.0f;
    const float footerH = 13.0f;
    const float bodyPad = 2.0f;
    const float padL = 7.0f;
    const float padR = 6.0f;

    const float hdrSW = 0.27f, hdrSH = 0.58f;
    const float langSW = 0.15f, langSH = 0.32f;
    const float subSW = 0.19f, subSH = 0.40f;
    const float rowSW = 0.21f, rowSH = 0.45f;
    const float idSW = 0.18f, idSH = 0.40f;
    const float statSW = 0.18f, statSH = 0.38f;
    const float footSW = 0.16f, footSH = 0.34f;

    int visibleRows = 3;
    if (g_Screen == MenuScreen::CategorySelect) {
        visibleRows = static_cast<int>(VehicleCategory::Count);
    } else if (g_Screen == MenuScreen::VehicleList) {
        visibleRows = g_FilteredVehicles.empty()
            ? 1
            : (std::min)(kItemsPerPage, static_cast<int>(g_FilteredVehicles.size()));
    } else if (g_Screen == MenuScreen::ManualInput) {
        visibleRows = 3;
    }

    const float bodyH = static_cast<float>(visibleRows) * rowH + bodyPad * 2.0f;
    const float totalH = headerH + subHeaderH + bodyH + statusH + footerH;

    DrawBox(panelX - 1.0f, panelY - 1.0f, panelW + 2.0f, totalH + 2.0f, colBorder);
    DrawBox(panelX, panelY, panelW, totalH, colBgDark);

    DrawBox(panelX, panelY, panelW, headerH, colHeaderBg);
    DrawBox(panelX, panelY, 2.5f, headerH, colAccentWhite);

    const char* langTag = "ENG/US";
    const float langW = MeasureTextV(langTag, langSW, langSH);
    DrawTextFit(panelX + panelW - padR, TextY(panelY, headerH, langSH), langSW, langSH,
                colTextGray, true, langTag, 0.0f);
    DrawTextFit(panelX + padL + 2.0f, TextY(panelY, headerH, hdrSH), hdrSW, hdrSH,
                colTextWhite, false, "Vehicle Spawner By Vynnn",
                panelW - (padL + 2.0f) - padR - langW - 6.0f);

    const float subY = panelY + headerH;
    DrawBox(panelX, subY, panelW, subHeaderH, colSubHeaderBg);
    DrawBox(panelX, subY + subHeaderH - 0.7f, panelW, 0.7f, colBorder);

    std::string subLeft;
    std::string subRight;
    if (g_Screen == MenuScreen::Main) {
        subLeft = "MAIN MENU";
        subRight = "3 OPTIONS";
    } else if (g_Screen == MenuScreen::CategorySelect) {
        subLeft = (g_SelectedSource == VehicleSource::Original)
            ? "ORIGINAL CATEGORIES"
            : "ADD-ON FLA CATEGORIES";
        subRight = "7 TYPES";
    } else if (g_Screen == MenuScreen::VehicleList) {
        const char* srcTag = (g_SelectedSource == VehicleSource::Original) ? "ORI" : "FLA";
        subLeft = std::string(srcTag) + " - " + GetCategoryShortName(g_SelectedCategory) + " (A-Z)";

        char counterBuf[32];
        if (g_FilteredVehicles.empty()) {
            snprintf(counterBuf, sizeof(counterBuf), "0 / 0");
        } else {
            snprintf(counterBuf, sizeof(counterBuf), "%d / %d",
                     g_ListIndex + 1, static_cast<int>(g_FilteredVehicles.size()));
        }
        subRight = counterBuf;
    } else {
        subLeft = "MANUAL SPAWN";
        subRight = "MODEL ID";
    }

    const float subTextY = TextY(subY, subHeaderH, subSH);
    const float subRightW = MeasureTextV(subRight.c_str(), subSW, subSH);
    DrawTextFit(panelX + panelW - padR, subTextY, subSW, subSH, colTextGray, true, subRight, 0.0f);
    DrawTextFit(panelX + padL, subTextY, subSW, subSH, colTextSilver, false, subLeft,
                panelW - padL - padR - subRightW - 6.0f);

    const float bodyTop = subY + subHeaderH;
    const float curY = bodyTop + bodyPad;

    auto drawRowBackground = [&](float ry, bool sel, bool alt) {
        if (sel) {
            DrawBox(panelX + 2.0f, ry, panelW - 4.0f, rowH - 1.0f, colRowSelected);
            DrawBox(panelX + 2.0f, ry, 2.0f, rowH - 1.0f, colAccentWhite);
        } else if (alt) {
            DrawBox(panelX + 2.0f, ry, panelW - 4.0f, rowH - 1.0f, colRowEven);
        }
    };

    const float rowTextX = panelX + padL + 2.0f;
    const float rowTextMaxW = panelW - (padL + 2.0f) - padR;

    if (g_Screen == MenuScreen::Main) {
        char oriLabel[48];
        snprintf(oriLabel, sizeof(oriLabel), "1. Original Vehicles (%d)", static_cast<int>(g_OriginalVehicles.size()));

        char addonLabel[48];
        snprintf(addonLabel, sizeof(addonLabel), "2. Add-on FLA (%d)", static_cast<int>(g_AddonVehicles.size()));

        const char* items[3] = { oriLabel, addonLabel, "3. Manual Spawn (ID)" };

        for (int i = 0; i < 3; ++i) {
            float ry = curY + i * rowH;
            bool sel = (i == g_MainIndex);
            drawRowBackground(ry, sel, i % 2 == 1);
            DrawTextFit(rowTextX, TextY(ry, rowH - 1.0f, rowSH), rowSW, rowSH,
                        sel ? colTextWhite : colTextSilver, false, items[i], rowTextMaxW);
        }
    } else if (g_Screen == MenuScreen::CategorySelect) {
        constexpr int kCatCount = static_cast<int>(VehicleCategory::Count);
        for (int i = 0; i < kCatCount; ++i) {
            float ry = curY + i * rowH;
            bool sel = (i == g_CategoryIndex);
            drawRowBackground(ry, sel, i % 2 == 1);

            VehicleCategory cat = static_cast<VehicleCategory>(i);
            int count = GetCategoryCount(g_SelectedSource, cat);

            char countBuf[24];
            snprintf(countBuf, sizeof(countBuf), "(%d)", count);
            const float countW = MeasureTextV(countBuf, idSW, idSH);

            const float textY = TextY(ry, rowH - 1.0f, rowSH);
            const float countY = TextY(ry, rowH - 1.0f, idSH);

            DrawTextFit(panelX + panelW - padR, countY, idSW, idSH,
                        sel ? colTextWhite : colTextGray, true, countBuf, 0.0f);
            DrawTextFit(rowTextX, textY, rowSW, rowSH,
                        sel ? colTextWhite : colTextSilver, false,
                        GetCategoryLabel(cat), rowTextMaxW - countW - 5.0f);
        }
    } else if (g_Screen == MenuScreen::VehicleList) {
        if (g_FilteredVehicles.empty()) {
            DrawTextFit(rowTextX, TextY(curY, rowH - 1.0f, rowSH), rowSW, rowSH, colTextGray, false,
                        "No vehicles in this category.", rowTextMaxW);
        } else {
            int total = static_cast<int>(g_FilteredVehicles.size());
            int pageStart = (g_ListIndex / kItemsPerPage) * kItemsPerPage;
            int pageEnd = (std::min)(pageStart + kItemsPerPage, total);

            for (int idx = pageStart; idx < pageEnd; ++idx) {
                int row = idx - pageStart;
                float ry = curY + row * rowH;
                bool sel = (idx == g_ListIndex);
                drawRowBackground(ry, sel, row % 2 == 1);

                const float textY = TextY(ry, rowH - 1.0f, rowSH);
                const float idTextY = TextY(ry, rowH - 1.0f, idSH);

                char idBuf[24];
                snprintf(idBuf, sizeof(idBuf), "[%d]", g_FilteredVehicles[idx].modelId);
                const float idW = MeasureTextV(idBuf, idSW, idSH);
                DrawTextFit(panelX + panelW - padR, idTextY, idSW, idSH,
                            sel ? colTextWhite : colTextGray, true, idBuf, 0.0f);

                DrawTextFit(rowTextX, textY, rowSW, rowSH,
                            sel ? colTextWhite : colTextSilver, false,
                            g_FilteredVehicles[idx].displayName, rowTextMaxW - idW - 5.0f);
            }
        }
    } else if (g_Screen == MenuScreen::ManualInput) {
        DrawTextFit(rowTextX, TextY(curY, rowH, rowSH), rowSW, rowSH, colTextSilver, false,
                    "Enter Model ID (e.g. 411 / 20000):", rowTextMaxW);

        const float boxY = curY + rowH;
        DrawBox(panelX + padL, boxY, panelW - padL * 2.0f, rowH, colBorder);
        DrawBox(panelX + padL + 1.0f, boxY + 1.0f, panelW - padL * 2.0f - 2.0f, rowH - 2.0f, colRowSelected);

        std::string inputDisplay = g_ManualIdBuffer.empty() ? "_" : (g_ManualIdBuffer + "_");
        DrawTextFit(panelX + padL + 5.0f, TextY(boxY, rowH, 0.50f), 0.24f, 0.50f, colTextWhite, false,
                    inputDisplay, panelW - padL * 2.0f - 10.0f);

        std::string previewText = "Preview: -";
        if (!g_ManualIdBuffer.empty()) {
            int typedId = std::stoi(g_ManualIdBuffer);
            CVehicleModelInfo* info = nullptr;
            if (IsValidVehicleModel(typedId, &info)) {
                if (IsSpawnableVehicleType(info->m_nVehicleType)) {
                    previewText = "Preview: " + ResolveVehicleName(typedId, info);
                } else {
                    previewText = "Preview: unsupported type";
                }
            } else {
                previewText = "Preview: invalid model ID";
            }
        }
        const float previewTop = curY + rowH * 2.0f + 1.0f;
        DrawTextFit(rowTextX, TextY(previewTop, rowH - 1.0f, subSH), subSW, subSH, colTextGray, false,
                    previewText, rowTextMaxW);
    }

    const float statusY = bodyTop + bodyH;
    DrawBox(panelX, statusY, panelW, statusH, colSubHeaderBg);
    DrawBox(panelX, statusY, panelW, 0.7f, colBorder);
    DrawTextFit(panelX + padL, TextY(statusY, statusH, statSH), statSW, statSH, colTextWhite, false,
                g_StatusMessage, panelW - padL - padR);

    const float footerY = statusY + statusH;
    DrawBox(panelX, footerY, panelW, footerH, colHeaderBg);

    const char* hint = "";
    if (g_Screen == MenuScreen::ManualInput) {
        hint = "[0-9] Type  [ENTER] Spawn  [BKSP] Del/Back";
    } else if (g_Screen == MenuScreen::Main) {
        hint = "[UP/DN] Select  [ENTER] Open  [BKSP] Close";
    } else if (g_Screen == MenuScreen::CategorySelect) {
        hint = "[UP/DN] Select  [ENTER] Open  [BKSP] Back";
    } else {
        hint = "[UP/DN] Select  [LT/RT] Page  [ENTER] Spawn  [BKSP] Back";
    }
    DrawTextFit(panelX + padL, TextY(footerY, footerH, footSH), footSW, footSH, colTextGray, false,
                hint, panelW - padL - padR);
}

class VehicleSpawnerByVynnn {
public:
    VehicleSpawnerByVynnn() {
        Events::gameProcessEvent += [] {
            HandleInput();
        };

        Events::drawingEvent += [] {
            RenderMenu();
        };
    }
} g_VehicleSpawnerByVynnn;

} // namespace