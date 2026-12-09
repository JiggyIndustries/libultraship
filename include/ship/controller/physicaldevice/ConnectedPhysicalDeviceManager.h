#pragma once

#include <atomic>
#include <map>
#include <mutex>
#include <unordered_map>
#include <string>
#include <SDL2/SDL.h>

namespace Ship {

/**
 * @brief Tracks connected SDL game controllers and the controller port each device drives.
 *
 * The keyboard (with the mouse) and each SDL gamepad have a port. Gamepads take the first
 * ports in connection order and the keyboard the next one. A port set with SetKeyboardPort()
 * or SetPortForSDLGamepad() is saved, a gamepad's by GUID, and a chosen keyboard port stays put.
 *
 * In single player, the default, every device drives port 1.
 */
class ConnectedPhysicalDeviceManager {
  public:
    /** @brief Constructs the manager and loads the keyboard's saved port. */
    ConnectedPhysicalDeviceManager();
    ~ConnectedPhysicalDeviceManager();

    /**
     * @brief Returns the connected SDL gamepads that drive the given port.
     *
     * In single player that's every gamepad for port 1 and none for the others.
     *
     * @param portIndex Zero-based controller port index.
     * @return Map of SDL joystick instance ID to SDL_GameController pointer.
     */
    std::unordered_map<int32_t, SDL_GameController*> GetConnectedSDLGamepadsForPort(uint8_t portIndex);

    /**
     * @brief Returns every connected SDL gamepad, whatever its port.
     *
     * The mapping factories bind from these, since a binding belongs to the port and in single
     * player ports 2-4 have no gamepads.
     *
     * @return Map of SDL joystick instance ID to SDL_GameController pointer.
     */
    std::unordered_map<int32_t, SDL_GameController*> GetConnectedSDLGamepads();

    /**
     * @brief Returns the display names of all connected SDL gamepads.
     * @return Map of SDL joystick instance ID to human-readable gamepad name.
     */
    std::unordered_map<int32_t, std::string> GetConnectedSDLGamepadNames();

    /**
     * @brief Returns the port a connected gamepad is assigned to.
     * @param instanceId SDL joystick instance ID.
     * @return Zero-based controller port index, 0 for an unknown instance.
     */
    uint8_t GetPortForSDLGamepad(int32_t instanceId);

    /**
     * @brief Assigns a connected gamepad to a port and saves it by the gamepad's GUID.
     * @param instanceId SDL joystick instance ID.
     * @param portIndex  Zero-based controller port index.
     */
    void SetPortForSDLGamepad(int32_t instanceId, uint8_t portIndex);

    /** @brief Returns the zero-based port the keyboard and mouse are assigned to. */
    uint8_t GetKeyboardPort();

    /**
     * @brief Assigns the keyboard and mouse to a port and saves it.
     * @param portIndex Zero-based controller port index.
     */
    void SetKeyboardPort(uint8_t portIndex);

    /** @brief Forgets every chosen port and places the devices by connection order again. */
    void ResetPorts();

    /**
     * @brief Checks whether the keyboard and mouse drive a port, which is port 1 in single player.
     * @param portIndex Zero-based controller port index.
     */
    bool PortUsesKeyboard(uint8_t portIndex);

    /**
     * @brief Checks whether any device is assigned to a port, single player or not.
     * @param portIndex Zero-based controller port index.
     */
    bool PortHasDevice(uint8_t portIndex);

    /** @brief Returns true while every device drives port 1. */
    bool IsSinglePlayer();

    /**
     * @brief Sets whether every device drives port 1 or each drives its own port.
     *
     * Safe to call from any thread.
     *
     * @param singlePlayer true to send every device to port 1.
     */
    void SetSinglePlayer(bool singlePlayer);

    /**
     * @brief Handles an SDL device-added event by opening the new controller.
     * @param sdlDeviceIndex SDL device index from the SDL_CONTROLLERDEVICEADDED event.
     */
    void HandlePhysicalDeviceConnect(int32_t sdlDeviceIndex);

    /**
     * @brief Handles an SDL device-removed event by closing the controller.
     * @param sdlJoystickInstanceId SDL joystick instance ID from the SDL_CONTROLLERDEVICEREMOVED event.
     */
    void HandlePhysicalDeviceDisconnect(int32_t sdlJoystickInstanceId);

    /**
     * @brief Re-scans all connected SDL gamepads and rebuilds the internal maps.
     *
     * A gamepad still connected keeps its port.
     */
    void RefreshConnectedSDLGamepads();

  private:
    struct SDLGamepad {
        SDL_GameController* Handle;
        std::string Name;
        std::string ConfigKey; // the GUID, and for a second identical gamepad onward its place in connection order
        int32_t Port;          // -1 until placed
    };

    // Ordered by instance ID, which is connection order.
    using SDLGamepads = std::map<int32_t, SDLGamepad>;

    int32_t FirstFreePort(const SDLGamepads& gamepads);
    void PlaceGamepads(SDLGamepads& gamepads);
    void PlaceKeyboard();

    // Rumble can read the gamepads from the game's thread while a hotplug refreshes them.
    std::mutex mMutex;
    SDLGamepads mSDLGamepads;
    std::atomic<uint8_t> mKeyboardPort;
    bool mKeyboardPortChosen;
    std::atomic<bool> mSinglePlayer = true;
};
} // namespace Ship
