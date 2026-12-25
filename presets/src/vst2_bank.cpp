#include "vst2_bank.h"

#include <algorithm>

namespace cunductor::presets {
namespace {

constexpr size_t kBankHeader = 160, kBankChunkSize = 156;
constexpr size_t kProgramHeader = 60, kProgramChunkSize = 56;

} // namespace

std::optional<Bank> findBank(Bytes state)
{
    if (state.size() < 8 || !startsWith(state, "VstW")) return std::nullopt;
    uint64_t start = 8ull + be32(state, 4);
    if (start + kBankHeader > state.size()) return std::nullopt;
    Bytes bank = state.subspan((size_t)start);
    if (!startsWith(bank, "CcnK") || !startsWith(bank, "FBCh", 8)) return std::nullopt;
    uint32_t size = be32(bank, kBankChunkSize);
    if (size > bank.size() - kBankHeader || kBankHeader - 8 + size > be32(bank, 4)) return std::nullopt;
    return Bank{ (size_t)start, be32(bank, 16), bank.subspan(kBankHeader, size) };
}

std::vector<uint8_t> withChunk(Bytes state, const Bank& bank, Bytes chunk)
{
    size_t from = bank.start + kBankHeader, to = from + bank.chunk.size();
    std::vector<uint8_t> out;
    out.reserve(state.size() - bank.chunk.size() + chunk.size());
    out.insert(out.end(), state.begin(), state.begin() + from);
    out.insert(out.end(), chunk.begin(), chunk.end());
    out.insert(out.end(), state.begin() + to, state.end());
    putBe32(out.data() + bank.start + kBankChunkSize, (uint32_t)chunk.size());
    putBe32(out.data() + bank.start + 4, be32(state, bank.start + 4) - (uint32_t)bank.chunk.size() + (uint32_t)chunk.size());
    return out;
}

std::optional<Program> findProgram(Bytes file)
{
    if (file.size() < kProgramHeader || !startsWith(file, "CcnK") || !startsWith(file, "FPCh", 8)) return std::nullopt;
    size_t size = be32(file, kProgramChunkSize);
    size_t there = std::min(size, file.size() - kProgramHeader);
    return Program{ be32(file, 16), file.subspan(28, 28), file.subspan(kProgramHeader, there), there == size };
}

} // namespace cunductor::presets
