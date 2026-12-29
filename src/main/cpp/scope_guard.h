#pragma once

#include <type_traits>
#include <utility>

namespace fsr3 {
namespace util {

template <typename Cleanup>
class ScopeGuard {
public:
    explicit ScopeGuard(Cleanup cleanup) : cleanup_(std::move(cleanup)) {}
    ~ScopeGuard() {
        if (active_) {
            cleanup_();
        }
    }

    ScopeGuard(const ScopeGuard&) = delete;
    ScopeGuard& operator=(const ScopeGuard&) = delete;

    void Dismiss() { active_ = false; }

private:
    Cleanup cleanup_;
    bool active_ = true;
};

template <typename Cleanup>
auto MakeScopeGuard(Cleanup&& cleanup) {
    return ScopeGuard<std::decay_t<Cleanup>>(std::forward<Cleanup>(cleanup));
}

} // namespace util
} // namespace fsr3
