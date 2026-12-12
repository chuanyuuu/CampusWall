#pragma once

#include <memory>
#include "IDatabase.hpp"
#include "common/Config.hpp"

std::unique_ptr<IDatabase> createDatabase(const DbConfig& cfg);