#include "ship/controller/physicaldevice/ConnectedPhysicalDeviceManager.h"
#include <algorithm>
#include <spdlog/spdlog.h>
#include "ship/Context.h"
#include "ship/config/ConsoleVariable.h"
#include "ship/utils/StringHelper.h"

#define CVAR_DEVICE_PORTS CVAR_PREFIX_CONTROLLERS ".DevicePorts"

namespace Ship {
static constexpr int32_t portCount = 4;

ConnectedPhysicalDeviceManager::ConnectedPhysicalDeviceManager() {
    const int32_t keyboardPort =
        Context::GetRawInstance()->GetConsoleVariables()->GetInteger(CVAR_DEVICE_PORTS ".Keyboard", -1);
    mKeyboardPortChosen = keyboardPort >= 0 && keyboardPort < portCount;
    mKeyboardPort = mKeyboardPortChosen ? keyboardPort : 0;
}

ConnectedPhysicalDeviceManager::~ConnectedPhysicalDeviceManager() {
}

std::unordered_map<int32_t, SDL_GameController*>
ConnectedPhysicalDeviceManager::GetConnectedSDLGamepadsForPort(uint8_t portIndex) {
    std::lock_guard<std::mutex> lock(mMutex);
    std::unordered_map<int32_t, SDL_GameController*> result;

    for (const auto& [instanceId, gamepad] : mSDLGamepads) {
        if (mSinglePlayer ? portIndex == 0 : gamepad.Port == portIndex) {
            result[instanceId] = gamepad.Handle;
        }
    }

    return result;
}

std::unordered_map<int32_t, SDL_GameController*> ConnectedPhysicalDeviceManager::GetConnectedSDLGamepads() {
    std::lock_guard<std::mutex> lock(mMutex);
    std::unordered_map<int32_t, SDL_GameController*> result;

    for (const auto& [instanceId, gamepad] : mSDLGamepads) {
        result[instanceId] = gamepad.Handle;
    }

    return result;
}

std::unordered_map<int32_t, std::string> ConnectedPhysicalDeviceManager::GetConnectedSDLGamepadNames() {
    std::lock_guard<std::mutex> lock(mMutex);
    std::unordered_map<int32_t, std::string> result;

    for (const auto& [instanceId, gamepad] : mSDLGamepads) {
        result[instanceId] = gamepad.Name;
    }

    return result;
}

uint8_t ConnectedPhysicalDeviceManager::GetPortForSDLGamepad(int32_t instanceId) {
    std::lock_guard<std::mutex> lock(mMutex);
    const auto gamepad = mSDLGamepads.find(instanceId);
    return gamepad == mSDLGamepads.end() ? 0 : gamepad->second.Port;
}

void ConnectedPhysicalDeviceManager::SetPortForSDLGamepad(int32_t instanceId, uint8_t portIndex) {
    std::string configKey;
    {
        std::lock_guard<std::mutex> lock(mMutex);
        const auto gamepad = mSDLGamepads.find(instanceId);
        if (gamepad == mSDLGamepads.end()) {
            return;
        }
        gamepad->second.Port = portIndex;
        configKey = gamepad->second.ConfigKey;
        PlaceKeyboard();
    }

    const std::string cvar = CVAR_DEVICE_PORTS "." + configKey;
    Context::GetRawInstance()->GetConsoleVariables()->SetInteger(cvar.c_str(), portIndex);
    Context::GetRawInstance()->GetConsoleVariables()->Save();
}

uint8_t ConnectedPhysicalDeviceManager::GetKeyboardPort() {
    return mKeyboardPort;
}

void ConnectedPhysicalDeviceManager::SetKeyboardPort(uint8_t portIndex) {
    {
        std::lock_guard<std::mutex> lock(mMutex);
        mKeyboardPort = portIndex;
        mKeyboardPortChosen = true;
    }
    Context::GetRawInstance()->GetConsoleVariables()->SetInteger(CVAR_DEVICE_PORTS ".Keyboard", portIndex);
    Context::GetRawInstance()->GetConsoleVariables()->Save();
}

void ConnectedPhysicalDeviceManager::ResetPorts() {
    {
        std::lock_guard<std::mutex> lock(mMutex);
        mKeyboardPortChosen = false;
        for (auto& [instanceId, gamepad] : mSDLGamepads) {
            gamepad.Port = -1;
        }
        PlaceGamepads(mSDLGamepads);
        PlaceKeyboard();
    }
    Context::GetRawInstance()->GetConsoleVariables()->ClearBlock(CVAR_DEVICE_PORTS);
    Context::GetRawInstance()->GetConsoleVariables()->Save();
}

bool ConnectedPhysicalDeviceManager::PortUsesKeyboard(uint8_t portIndex) {
    return mSinglePlayer ? portIndex == 0 : portIndex == mKeyboardPort;
}

bool ConnectedPhysicalDeviceManager::PortHasDevice(uint8_t portIndex) {
    if (portIndex == mKeyboardPort) {
        return true;
    }

    std::lock_guard<std::mutex> lock(mMutex);
    return std::any_of(mSDLGamepads.begin(), mSDLGamepads.end(),
                       [portIndex](const auto& gamepad) { return gamepad.second.Port == portIndex; });
}

bool ConnectedPhysicalDeviceManager::IsSinglePlayer() {
    return mSinglePlayer;
}

void ConnectedPhysicalDeviceManager::SetSinglePlayer(bool singlePlayer) {
    mSinglePlayer = singlePlayer;
}

void ConnectedPhysicalDeviceManager::HandlePhysicalDeviceConnect(int32_t sdlDeviceIndex) {
    RefreshConnectedSDLGamepads();
}

void ConnectedPhysicalDeviceManager::HandlePhysicalDeviceDisconnect(int32_t sdlJoystickInstanceId) {
    RefreshConnectedSDLGamepads();
}

int32_t ConnectedPhysicalDeviceManager::FirstFreePort(const SDLGamepads& gamepads) {
    for (int32_t port = 0; port < portCount; port++) {
        if ((!mKeyboardPortChosen || port != mKeyboardPort) &&
            std::none_of(gamepads.begin(), gamepads.end(),
                         [port](const auto& gamepad) { return gamepad.second.Port == port; })) {
            return port;
        }
    }

    return 0;
}

void ConnectedPhysicalDeviceManager::PlaceGamepads(SDLGamepads& gamepads) {
    for (auto& [instanceId, gamepad] : gamepads) {
        if (gamepad.Port < 0) {
            gamepad.Port = FirstFreePort(gamepads);
        }
    }
}

void ConnectedPhysicalDeviceManager::PlaceKeyboard() {
    if (!mKeyboardPortChosen) {
        mKeyboardPort = FirstFreePort(mSDLGamepads);
    }
}

void ConnectedPhysicalDeviceManager::RefreshConnectedSDLGamepads() {
    static SDL_JoystickGUID sZeroGuid;
    SDLGamepads gamepads;
    std::unordered_map<std::string, int32_t> guidCounts;

    for (int32_t i = 0; i < SDL_NumJoysticks(); i++) {

        SDL_JoystickGUID deviceGUID = SDL_JoystickGetDeviceGUID(i);
        if (SDL_memcmp(&deviceGUID, &sZeroGuid, sizeof(deviceGUID)) == 0) {
            SPDLOG_WARN(
                "Calling SDL JoystickGetDeviceGUID with index ({:d}) returned zero GUID. This is likely due to an "
                "invalid index. Refer to https://wiki.libsdl.org/SDL2/SDL_JoystickGetDeviceGUID for more information.",
                i);
            continue;
        }

        char deviceGuidCStr[33] = "";
        SDL_JoystickGetGUIDString(deviceGUID, deviceGuidCStr, sizeof(deviceGuidCStr));

        if (!SDL_IsGameController(i)) {
            SPDLOG_WARN("SDL Joystick (GUID: {}) not recognized as gamepad."
                        "This is likely due to a missing mapping string in gamecontrollerdb.txt."
                        "Refer to https://github.com/mdqinc/SDL_GameControllerDB for more information.",
                        deviceGuidCStr);
            continue;
        }

        auto gamepad = SDL_GameControllerOpen(i);
        if (gamepad == nullptr) {
            SPDLOG_ERROR("SDL GameControllerOpen error (GUID: {}): {}", deviceGuidCStr, SDL_GetError());
            continue;
        }

        auto instanceId = SDL_JoystickInstanceID(SDL_GameControllerGetJoystick(gamepad));
        if (instanceId < 0) {
            SPDLOG_ERROR("SDL JoystickInstanceID error (GUID: {}): {}", deviceGuidCStr, SDL_GetError());
            continue;
        }

        std::string gamepadName;
        auto name = SDL_GameControllerName(gamepad);
        if (name == nullptr) {
            gamepadName = deviceGuidCStr;
            SPDLOG_WARN("SDL_GameControllerName returned null. Setting name to GUID \"{}\" instead.", gamepadName);
        } else {
            gamepadName = name;
        }

        const int32_t guidCount = ++guidCounts[deviceGuidCStr];
        std::string configKey =
            guidCount == 1 ? deviceGuidCStr : StringHelper::Sprintf("%s_%d", deviceGuidCStr, guidCount);
        gamepads[instanceId] = { gamepad, gamepadName, configKey, -1 };
    }

    std::lock_guard<std::mutex> lock(mMutex);
    for (auto& [instanceId, gamepad] : gamepads) {
        const auto known = mSDLGamepads.find(instanceId);
        if (known != mSDLGamepads.end()) {
            gamepad.Port = known->second.Port;
            continue;
        }

        const std::string cvar = CVAR_DEVICE_PORTS "." + gamepad.ConfigKey;
        const int32_t savedPort = Context::GetRawInstance()->GetConsoleVariables()->GetInteger(cvar.c_str(), -1);
        if (savedPort >= 0 && savedPort < portCount) {
            gamepad.Port = savedPort;
        }
    }
    PlaceGamepads(gamepads);
    mSDLGamepads = std::move(gamepads);
    PlaceKeyboard();
}
} // namespace Ship
