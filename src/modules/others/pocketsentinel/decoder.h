#pragma once
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <cstring>

namespace PocketLanguage {
constexpr unsigned vocab = 51, hidden = 24, conditions = 8;
constexpr unsigned recurrentOffset = (vocab + conditions) * hidden;
constexpr unsigned outputOffset = recurrentOffset + hidden * hidden;
constexpr unsigned weightBytes = (outputOffset + vocab * hidden) * sizeof(float);
static_assert(sizeof(float) == 4, "Requires float32");

template<class Reader, class Emit>
bool decode(Reader &file, unsigned condition, Emit emit) {
    if (condition >= conditions) return false;
    unsigned token = vocab + condition;
    float previous[hidden] = {}, state[hidden], row[hidden];
    auto readRow = [&](float *values) {
        return file.read(reinterpret_cast<uint8_t *>(values), sizeof(row)) == sizeof(row);
    };
    for (unsigned step = 0; step < 32; ++step) {
        if (!file.seek(token * sizeof(row)) || !readRow(state) ||
            !file.seek(recurrentOffset * sizeof(float))) return false;
        for (unsigned i = 0; i < hidden; ++i) {
            if (!readRow(row)) return false;
            for (unsigned j = 0; j < hidden; ++j) state[i] += row[j] * previous[j];
            state[i] = std::tanh(state[i]);
        }
        float best = -INFINITY;
        for (unsigned i = 0; i < vocab; ++i) {
            if (!readRow(row)) return false;
            float score = 0;
            for (unsigned j = 0; j < hidden; ++j) score += row[j] * state[j];
            if (score > best) { best = score; token = i; }
        }
        if (!token) return true;
        emit(token);
        std::memcpy(previous, state, sizeof(state));
    }
    return false;
}
}
