#pragma once
#include <cstddef>

namespace utils {
    template<std::size_t X , size_t MOD>
    concept is_multiple_v = (X%MOD == 0);

    template<size_t X, size_t P>
    struct is_power_v_struct;


    template<size_t P>
    struct is_power_v_struct<1,P> {
        static constexpr bool value = true;
    };

    template<size_t X, size_t P>
    struct is_power_v_struct  {
        static constexpr bool value = (X%P == 0) && is_power_v_struct<X/P, P>::value;
    };

    template<size_t X, size_t P>
    concept is_power_of = is_power_v_struct<X, P>::value;
}
