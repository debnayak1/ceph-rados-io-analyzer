#pragma once

#include "config.hpp"

#include <rados/librados.h>

namespace analyzer {

void run_bench(rados_ioctx_t io, const Config& config);

}  // namespace analyzer
