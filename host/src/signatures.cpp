#include "cunductor/signatures.h"

#include "global_api.h"
#include "internal.h"

namespace cunductor::host {

std::vector<Signature> readSignatures()
{
    std::vector<Signature> out;
    if (G)
        for (const CuGlbSignature& s : allOf(G->signatureList, CuGlbSignature{})) out.push_back({ s.bar, s.numerator, s.denominator, s.ppq });
    return out;
}

Outcome setSignature(int bar, int beats, int unit) { return globalOutcome(G ? G->signatureSet(H, bar, 0, beats, unit, nullptr) : 0); }
Outcome removeSignature(int bar) { return globalOutcome(G ? G->signatureRemove(H, bar) : 0); }

} // namespace cunductor::host
