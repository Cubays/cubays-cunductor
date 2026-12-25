// A small project and the four kinds of step of the example task: a track, an instrument, notes, a volume.
#pragma once

#include "cunductor/task_book.h"

#include <map>
#include <memory>
#include <string>
#include <vector>

namespace cunductor::edit::test {

struct Note {
    int pitch = 0;
    int velocity = 100;
    bool operator==(const Note&) const = default;
};

struct Track {
    std::string name;
    std::string instrument;
    double      volume = 0.0;    // dB
    std::map<int, Note> notes;   // by position
};

struct Project {
    std::map<int, Track> tracks;
    int nextTrack = 1;

    int add(const std::string& name)
    {
        tracks[nextTrack].name = name;
        return nextTrack++;
    }
    Track* at(int id) { return tracks.count(id) ? &tracks[id] : nullptr; }
};

// What a creating step fills in and the steps built on it read; 0 = not made yet.
using TrackRef = std::shared_ptr<int>;

inline Check go(const std::string& detail = {}) { return { Check::Verdict::Go, Refusal::None, detail }; }
inline Check no(const std::string& detail) { return { Check::Verdict::Refuse, Refusal::ValueChanged, detail }; }
inline Check nothing() { return { Check::Verdict::Nothing, Refusal::None, {} }; }
inline Progress done() { return { Progress::Status::Done, {} }; }
inline Reading reading(bool ok, const std::string& detail = {})
{
    return { ok ? Result::Applied : Result::NotConfirmed, std::nullopt, detail };
}

class CreateTrack final : public Step {
public:
    CreateTrack(Project& p, std::string name, TrackRef out) : p_(p), name_(std::move(name)), out_(std::move(out)) {}
    Description describe() const override
    {
        Description d;
        d.action = Action::Create;
        d.noun = "track";
        d.target = { name_ };
        return d;
    }
    Limits limits() const override { return { 0, 30000 }; }
    Check check() override { return go(); }
    Progress write() override
    {
        *out_ = p_.add(name_);
        return done();
    }
    std::optional<Reading> readBack() override { return reading(p_.at(*out_) != nullptr); }
    Check checkPutBack(bool) override
    {
        const Track* t = p_.at(*out_);
        if (!t) return nothing();
        if (t->name != name_ || !t->instrument.empty() || !t->notes.empty()) return no("the track is not empty");
        return go();
    }
    Progress putBack() override
    {
        p_.tracks.erase(*out_);
        return done();
    }
    std::optional<Reading> readPutBack() override { return reading(!p_.at(*out_)); }

private:
    Project&    p_;
    std::string name_;
    TrackRef    out_;
};

class LoadInstrument final : public Step {
public:
    LoadInstrument(Project& p, TrackRef track, std::string name, int turns)
        : p_(p), track_(std::move(track)), name_(std::move(name)), turns_(turns)
    {
    }
    Description describe() const override
    {
        Description d;
        d.action = Action::Create;
        d.noun = "instrument";
        d.target = { "Bass", name_ };
        d.wanted.text = name_;
        d.needs = { 0 };
        return d;
    }
    Check check() override
    {
        if (!*track_) return { Check::Verdict::Later, Refusal::None, "whether the new track takes " + name_ };
        const Track* t = p_.at(*track_);
        return t && t->instrument.empty() ? go() : no("the track has an instrument");
    }
    Progress write() override
    {
        left_ = turns_;
        return { Progress::Status::Working, {} };
    }
    Progress resume() override
    {
        if (--left_ > 0) return { Progress::Status::Working, {} };
        p_.at(*track_)->instrument = name_;
        return done();
    }
    std::optional<Reading> readBack() override { return reading(p_.at(*track_) && p_.at(*track_)->instrument == name_); }
    Check checkPutBack(bool) override
    {
        const Track* t = p_.at(*track_);
        if (!t || t->instrument.empty()) return nothing();
        return t->instrument == name_ ? go() : no("another instrument is loaded");
    }
    Progress putBack() override
    {
        p_.at(*track_)->instrument.clear();
        return done();
    }
    std::optional<Reading> readPutBack() override { return reading(p_.at(*track_)->instrument.empty()); }

private:
    Project&    p_;
    TrackRef    track_;
    std::string name_;
    int         turns_;
    int         left_ = 0;
};

class WriteNotes final : public Step {
public:
    // `takes` below the number of notes stands for a write that gives out half way.
    WriteNotes(Project& p, TrackRef track, std::map<int, Note> notes, size_t takes = SIZE_MAX)
        : p_(p), track_(std::move(track)), notes_(std::move(notes)), takes_(takes)
    {
    }
    Description describe() const override
    {
        Description d;
        d.action = Action::Create;
        d.noun = "note";
        d.count = static_cast<int32_t>(notes_.size());
        d.target = { "Bass" };
        d.needs = { 0, 1 };  // the part plays that instrument: while notes stay, so does it
        return d;
    }
    Limits limits() const override { return { 0, 30000 }; }
    Check check() override
    {
        if (!*track_) return { Check::Verdict::Later, Refusal::None, "whether the new track takes notes" };
        return p_.at(*track_) && p_.at(*track_)->notes.empty() ? go() : no("there are notes already");
    }
    Progress write() override
    {
        for (const auto& [at, note] : notes_)
            if (p_.at(*track_)->notes.size() < takes_) p_.at(*track_)->notes[at] = note;
        return done();
    }
    std::optional<Reading> readBack() override
    {
        const size_t there = still().size();
        return reading(there == notes_.size(),
                       std::to_string(there) + " of " + std::to_string(notes_.size()) + " notes");
    }
    Check checkPutBack(bool) override
    {
        const Track* t = p_.at(*track_);
        if (!t || t->notes.empty()) return nothing();
        const size_t ours = still().size();
        if (!ours) return no("every note there has changed since");
        const size_t changed = t->notes.size() - ours;
        return go(changed ? std::to_string(changed) + " note changed since and stays" : "");
    }
    Progress putBack() override
    {
        for (int at : still()) p_.at(*track_)->notes.erase(at);
        return done();
    }
    std::optional<Reading> readPutBack() override
    {
        const Track* t = p_.at(*track_);
        return Reading{ t->notes.empty() ? Result::Applied : Result::Partly, std::nullopt, {} };
    }

private:
    // Positions of the notes that are still exactly what we wrote.
    std::vector<int> still() const
    {
        std::vector<int> at;
        const Track* t = p_.at(*track_);
        for (const auto& [position, note] : notes_) {
            const auto found = t->notes.find(position);
            if (found != t->notes.end() && found->second == note) at.push_back(position);
        }
        return at;
    }

    Project&            p_;
    TrackRef            track_;
    std::map<int, Note> notes_;
    size_t              takes_;
};

class SetVolume final : public Step {
public:
    SetVolume(Project& p, int track, double wanted)
        : p_(p), track_(track), old_(p.at(track)->volume), wanted_(wanted)
    {
    }
    Description describe() const override
    {
        Description d;
        d.action = Action::Change;
        d.replaces = true;
        d.noun = "volume";
        d.target = { "Drums" };
        d.old.text = std::to_string(static_cast<int>(old_)) + " dB";
        d.wanted.text = std::to_string(static_cast<int>(wanted_)) + " dB";
        return d;
    }
    Check check() override { return p_.at(track_)->volume == old_ ? go() : no("the fader has moved"); }
    Progress write() override
    {
        p_.at(track_)->volume = wanted_;
        return done();
    }
    std::optional<Reading> readBack() override { return reading(p_.at(track_)->volume == wanted_); }
    Check checkPutBack(bool) override { return p_.at(track_)->volume == wanted_ ? go() : no("the fader has moved"); }
    Progress putBack() override
    {
        p_.at(track_)->volume = old_;
        return done();
    }
    std::optional<Reading> readPutBack() override { return reading(p_.at(track_)->volume == old_); }

private:
    Project& p_;
    int      track_;
    double   old_;
    double   wanted_;
};

}  // namespace cunductor::edit::test
