#pragma once

#include <Windows.h>

#include "validator.hpp"

#include <string>
#include <utility>

struct RuntimeContext
{
    explicit RuntimeContext(
        memory::IMemoryReader& reader,
        std::string moduleNameValue = "Discovery.exe")
        : memory(reader), validator(reader), moduleName(std::move(moduleNameValue))
    {
    }

    RuntimeContext(const RuntimeContext&) = delete;
    RuntimeContext& operator=(const RuntimeContext&) = delete;

    memory::IMemoryReader& memory;
    sdk_validation::RuntimeValidator validator;
    std::string moduleName;
};
