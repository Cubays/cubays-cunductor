// Held by every function of this piece that writes into the mixer or into a plug-in, while it writes: his next move and ours do not
// become one row of Cubase's MixConsole History. Those rows do not say who made them, only when. UI thread.
#pragma once

namespace cunductor::host {

class OwnChange {
public:
    OwnChange();
    ~OwnChange();
    OwnChange(const OwnChange&) = delete;
    OwnChange& operator=(const OwnChange&) = delete;

    void drop() { dropped_ = true; }    // nothing more is asked of Cubase

private:
    int began_ = 0;
    bool dropped_ = false;
};

// Cubase posts mixer rows late. This is a time range, not proof of authorship.
inline constexpr int kHistoryGraceSeconds = 5;
void editingRound(bool active);
bool wroteAround(int second);

} // namespace cunductor::host
