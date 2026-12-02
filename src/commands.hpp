#pragma once

#include "config.hpp"
#include "objects.hpp"

namespace analyzer {

void run_smoke(ObjectOps& ops, const Config& config);
void run_cleanup(ObjectOps& ops, const Config& config);

}  // namespace analyzer
