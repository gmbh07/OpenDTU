// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once

#include <cstdint>

class ModbusSettingsClass {
public:
    ModbusSettingsClass();
    void init();

    void performConfig();

private:
    void startTCP();

    void stopTCP();

    // Server IDs the workers were registered with. They are remembered here
    // because the configuration may already hold new IDs when the server is
    // stopped, which would leave the old workers registered.
    uint8_t _registeredIds[3] = { 0, 0, 0 };
    bool _workersRegistered = false;
};

extern ModbusSettingsClass ModbusSettings;
