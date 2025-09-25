#pragma once
#include <cstddef>

namespace utils {
    template<std::size_t X , size_t MOD>
    concept is_multiple_v = (X%MOD == 0);
}
