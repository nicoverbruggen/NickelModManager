#pragma once
#include "mods/store.h"
#include <functional>

namespace NickelModManager {
// startController connects the process-lifetime store to the manager and Nickel.
// Call once on the GUI thread. The controller starts the store once Home is up
// (or on first open). The application owns the controller.
// homeReady runs once when Nickel integration reports that Home is visible,
// and invokes its callback once the manager's startup failsafe has cleared.
void startController(ModStore *store, const QString &self,
                     const QString &storage, std::function<void(std::function<void()>)> homeReady);
} // namespace NickelModManager
