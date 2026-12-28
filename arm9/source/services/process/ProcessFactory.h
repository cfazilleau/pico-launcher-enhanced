#pragma once
#include <memory>
#include "IProcess.h"

class ProcessFactory
{
    ProcessFactory() { }
public:
    template <class T>
    static std::unique_ptr<IProcess> Construct();

    /// @brief Whether the settings say to start with the DS menu.
    static bool IsDsMenuEnabled();
};