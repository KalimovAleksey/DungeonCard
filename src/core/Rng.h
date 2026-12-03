#pragma once
#include <algorithm>
#include <cstdint>
#include <istream>
#include <ostream>
#include <random>
#include <vector>

namespace dc {

class Rng {
public:
    explicit Rng(uint32_t seed = 1) : eng_(seed), seed_(seed) {}
    void reseed(uint32_t s) { seed_ = s; eng_.seed(s); }
    uint32_t seed() const { return seed_; }

    // Полное состояние генератора для сохранения забега: seed и поток mt19937.
    void saveState(std::ostream& os) const { os << seed_ << ' ' << eng_; }
    bool loadState(std::istream& is) {
        uint32_t s = 0;
        if (!(is >> s >> eng_)) return false;
        seed_ = s;
        return true;
    }

    // Целое в диапазоне [lo, hi] включительно.
    int range(int lo, int hi) {
        std::uniform_int_distribution<int> d(lo, hi);
        return d(eng_);
    }
    bool chance(double p) {
        std::uniform_real_distribution<double> d(0.0, 1.0);
        return d(eng_) < p;
    }
    template <class T>
    void shuffle(std::vector<T>& v) { std::shuffle(v.begin(), v.end(), eng_); }

private:
    std::mt19937 eng_;
    uint32_t seed_;
};

}  // namespace dc
