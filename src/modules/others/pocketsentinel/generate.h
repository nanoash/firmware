#pragma once
#include "core/sd_functions.h"
#include "decoder.h"

namespace PocketLanguage {
inline bool matchesAsset(File &file, size_t size, uint32_t expected) {
    if (!file || file.size() != size) return false;
    uint32_t hash = 2166136261u;
    uint8_t buffer[128];
    while (size) {
        size_t n = size < sizeof(buffer) ? size : sizeof(buffer);
        if (file.read(buffer, n) != n) return false;
        for (size_t i = 0; i < n; ++i) hash = (hash ^ buffer[i]) * 16777619u;
        size -= n;
    }
    return hash == expected && file.seek(0);
}

inline String explain(unsigned condition) {
    if (!setupSdCard()) return "SD unavailable for language inference.";
    File tokens = SD.open("/pocketsentinel/tokens.txt");
    File weights = SD.open("/pocketsentinel/weights.bin");
    if (!matchesAsset(tokens, 345, 1853405734u) ||
        !matchesAsset(weights, weightBytes, 1653279600u)) return "Model files missing or damaged.";
    char vocabulary[346];
    if (tokens.read(reinterpret_cast<uint8_t *>(vocabulary), 345) != 345) return "Token read failed.";
    vocabulary[345] = 0;
    const char *words[vocab];
    char *start = vocabulary;
    for (unsigned i = 0; i < vocab; ++i) {
        words[i] = start;
        char *end = strchr(start, '\n');
        if (!end) return "Invalid tokenizer.";
        *end = 0;
        start = end + 1;
    }
    String answer;
    if (!answer.reserve(192)) return "Insufficient heap for explanation.";
    bool ok = decode(weights, condition, [&](unsigned token) {
        if (answer.length()) answer += " ";
        answer += words[token];
    });
    return ok ? String("Interpretation\n") + answer + "." : String("Inference read failed.");
}
}
