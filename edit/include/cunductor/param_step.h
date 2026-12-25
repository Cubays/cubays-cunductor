// The first kind of step: one plug-in parameter gets another value.
#pragma once

#include "cunductor/step.h"

#include <cstdint>
#include <optional>
#include <string>

namespace cunductor::edit {

// Normalised values closer than this are the same value: above the noise of a plug-in that keeps a float (6e-8),
// below the finest step a control takes (14 bit: 6e-5). The value Cubase holds is in single precision and fits as well: at most 2e-8
// away in five plug-ins (16.0.10).
inline constexpr double kValueTolerance = 1e-6;

// One parameter of one plug-in. The ids are the caller's: each names one thing for the session and is never reused.
struct Target {
    uint64_t project = 0;
    uint64_t track = 0;
    uint64_t plugin = 0;      // one instance; a replacement gets a new id
    int32_t  slot = 0;        // where it sits on the track
    uint32_t param = 0;       // VST3 ParamID
    int32_t  generation = 0;  // parameter metadata generation
};

// The state now at the place a Target names. The defaults refuse a write.
struct Observation {
    uint64_t    project = 0;
    uint64_t    selectedTrack = 0;  // 0 = none, or one Cunductor does not cover
    uint64_t    plugin = 0;         // what sits in target.slot of target.track, 0 = nothing
    int32_t     generation = -1;    // of that plug-in, -1 = unknown
    bool        readable = false;   // value and text were read
    double      value = 0.0;        // normalised, as the plug-in has it
    std::string text;               // the value as the plug-in shows it
    bool        writeAutomation = true;
    bool        modulated = true;
    bool        readAutomation = true;
    std::optional<double> held;  // the value Cubase holds for the parameter; empty = cannot be read
    enum class Curve { No, Rests, Moves } curve = Curve::No;    // an automation curve moves the value, or has left it where it is
};

class ParamHost {
public:
    // observe() and the edit calls of one write run in the same UI turn: nothing may change the project between them.
    virtual Observation observe(const Target& target) = 0;
    virtual std::string valueText(const Target& target, double normalized) = 0;

    virtual void resetMergeWindow() = 0;
    virtual void beginEdit(const Target& target) = 0;
    virtual void performEdit(const Target& target, double normalized) = 0;
    virtual void endEdit(const Target& target) = 0;

protected:
    ~ParamHost() = default;
};

struct ParamRequest {
    Target      target;
    Words       track;
    Words       plugin;
    std::string param;
    double      seen = 0.0;  // the value the client read
    double      wanted = 0.0;
    // Refuse unless the target's track is the selected one. Off for a task that works on several tracks or makes one.
    bool needsSelection = true;
};

class ParamStep final : public Step {
public:
    // Reads the parameter once for the texts that are shown; both come from the host, never from the client.
    ParamStep(ParamHost& host, ParamRequest request);

    Description describe() const override { return shown_; }
    Limits      limits() const override;

    Check    check() override;
    Progress write() override;
    std::optional<Reading> readBack() override;
    Check    checkPutBack(bool over) override;
    Progress putBack() override;
    std::optional<Reading> readPutBack() override;

    // The same parameter of the same plug-in goes by another track id and generation now: its project was away.
    void foundAgain(uint64_t track, int32_t generation);

private:
    void    edit(double normalized);
    Reading look(double aim, double previous, Observation& now);
    bool late(const Reading& reading, const Observation& now, double aim);      // it can still come, look again

    ParamHost&   host_;
    ParamRequest request_;
    Description  shown_;
    Observation  checked_;       // what the last check saw
    Observation  atOnce_;        // read in the turn of the write
    int          late_ = 0;      // looks since the write that found the old value
    double       before_ = 0.0;  // the value just before our write, what put back writes
    double       from_ = 0.0;    // the value the put back found: ours, or his where he had agreed
    double       ours_ = 0.0;    // the value our write left, what the plug-in made of it included: put back expects to find it
    int32_t      generation_ = 0;  // parameter generation after our write
};

}  // namespace cunductor::edit
