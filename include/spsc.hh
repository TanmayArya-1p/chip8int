#include <condition_variable>
#include <cstddef>
#include <mutex>
#include <type_traits>
#include <utility>


namespace utils {

template<class T , size_t N = 1024>
class SPSC {
    static_assert((N&(N-1)) == 0, "N needs to be power of 2");
    T* buffer;
    int c;
    int p;
    mutable std::mutex _mut;
    std::condition_variable cvcons;
    std::condition_variable cvprod;

    std::size_t _size() const {
        return (p - c + N)&(N-1);
    }

    bool _empty() const {
        return _size() == 0;
    }

    bool _full() const {
        return _size() == N-1;
    }

    public:
    SPSC() : buffer(new T[N]), c(0) , p(0) {
    }

    std::size_t size() const {
        std::lock_guard<std::mutex> lg(_mut);
        return _size();
    }

    bool empty() const {
        std::lock_guard<std::mutex> lg(_mut);
        return _empty();
    }

    bool full() const {
        std::lock_guard<std::mutex> lg(_mut);
        return _full();
    }

    T consume() {
        std::unique_lock<std::mutex> lock(_mut);
        if(_empty()) {
            cvcons.wait(lock);
        }

        T ret = std::move(buffer[c++]);
        cvprod.notify_one();

        return ret;
    }

    template<class U>
    requires std::is_same_v<std::decay_t<U>, T>
    void produce(U&& elem) {
        std::unique_lock<std::mutex> lock(_mut);
        if(_full()) {
            cvprod.wait(lock);
        }

        buffer[p++] = std::forward<U>(elem);
        cvcons.notify_one();
    }
};
};
