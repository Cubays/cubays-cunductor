#include "spectrum.h"

#include <algorithm>
#include <cmath>

#include "../measured.h"
#include "../target.h"

namespace cunductor::helper {

Json spectrumSchema()
{
    Json pair = Json::object().set("type", "array").set("minItems", 2).set("maxItems", 2)
                               .set("items", Json::object().set("type", "number"));
    Json p = Json::object();
    p.set("listen_id", Json::object().set("type", "string").set("description", "Top-level listen_id from one of the last 16 previews, not a stem id."));
    p.set("bands_hz", Json::object().set("type", "array").set("items", pair).set("minItems", 1).set("maxItems", 10)
          .set("description", "1 to 10 [low,high] ranges in Hz, e.g. [[30,200],[2000,4000]]. Default: ten octave bands."));
    p.set("unit", Json::object().set("type", "string").set("enum", Json::array().push("bar").push("beat").push("ms"))
          .set("description", "One row per bar (default), beat (even within each bar), or interval in ms."));
    p.set("step_ms", Json::object().set("type", "integer").set("minimum", 50).set("maximum", 10000)
          .set("description", "Interval in milliseconds, implies unit ms. Default 100 in ms mode."));
    p.set("offset", Json::object().set("type", "integer").set("minimum", 0).set("description", "Zero-based row to start at. Use next_offset for the next page."));
    p.set("limit", Json::object().set("type", "integer").set("minimum", 1).set("maximum", 64).set("description", "Rows, 1 to 64. Default 16, at most 256 levels per reply."));
    return Json::object().set("type", "object").set("properties", std::move(p)).set("required", Json::array().push("listen_id"))
        .set("additionalProperties", false).set("description", "Read cached spectrum levels without rendering. Use only with optional tracks (up to eight from the preview) and instance.");
}

namespace {

struct Slice {
    double start, end;
    int bar, beat;
};

std::vector<Slice> slices(const Json& spec, const Json& bars, double seconds)
{
    std::vector<Slice> out;
    const bool ms = spec["unit"].str() == "ms" || spec.has("step_ms");
    const auto& map = bars.items();
    if (ms) {
        const double step = double(spec["step_ms"].intOr(100)) / 1000;
        for (int i = 0; i * step < seconds - 1e-9; ++i)
            out.push_back({ i * step, std::min(seconds, (i + 1) * step), 0, 0 });
        return out;
    }
    for (size_t i = 0; i + 1 < map.size(); ++i) {
        const auto& here = map[i].items();
        const auto& next = map[i + 1].items();
        if (here.size() < 3 || next.size() < 2) return {};
        const double from = here[1].numberOr(-1), to = next[1].numberOr(-1);
        const int count = spec["unit"].str() == "beat" ? int(here[2].intOr(0)) : 1;
        if (count < 1 || count > 128 || from < 0 || to <= from) return {};
        for (int b = 0; b < count; ++b) {
            const double a = from + (to - from) * b / count;
            const double z = from + (to - from) * (b + 1) / count;
            if (a < seconds - 1e-9) out.push_back({ a, std::min(seconds, z), int(here[0].intOr(0)), b + 1 });
        }
    }
    return out;
}

std::vector<measure::FrequencyRange> rangesOf(const Json& spec)
{
    std::vector<measure::FrequencyRange> ranges;
    if (spec.has("bands_hz")) {
        for (const Json& pair : spec["bands_hz"].items()) {
            const auto& p = pair.items();
            if (p.size() != 2) return {};
            const double lo = p[0].numberOr(-1), hi = p[1].numberOr(-1);
            if (!(lo >= 0 && hi > lo && hi <= 192000)) return {};
            ranges.push_back({ lo, hi });
        }
    } else {
        for (double hz = 31.25; hz <= 16000; hz *= 2)
            ranges.push_back({ std::round(hz / std::sqrt(2.0)), std::round(hz * std::sqrt(2.0)) });
    }
    return ranges;
}

} // namespace

ToolResult spectrumPage(const Json& args, const Json& preview, HANDLE cancel)
{
    const Json& spec = args["spectrum"];
    const auto bad = [](std::string why) { return ToolResult::error("bad_argument", std::move(why)); };
    const auto unavailable = [] { return ToolResult::error("bad_audio", "This preview is unavailable. Listen again for a new top-level listen_id."); };
    if (preview["did"].str() != "rendered" || preview["listen_id"].str() != spec["listen_id"].str()) return unavailable();
    const auto offset = spec["offset"].intOr(0), limit = spec["limit"].intOr(16), step = spec["step_ms"].intOr(100);
    if (offset < 0 || limit < 1 || limit > 64) return bad("Use offset >= 0 and limit 1 to 64.");
    if (step < 50 || step > 10000 || (spec.has("step_ms") && spec.has("unit") && spec["unit"].str() != "ms"))
        return bad("Use step_ms from 50 to 10000 only with unit ms.");
    const bool ms = spec.has("step_ms") || spec["unit"].str() == "ms";
    auto ranges = rangesOf(spec);
    if (ranges.empty() || ranges.size() > 10) return bad("Give 1 to 10 frequency ranges with 0 <= low < high in Hz.");
    std::vector<const Json*> files;
    const auto& all = preview["files"].items();
    if (all.empty()) return unavailable();
    if (!args.has("tracks")) {
        for (const auto& f : all) files.push_back(&f);
    } else {
        for (const Json& id : args["tracks"].items()) {
            auto it = std::find_if(all.begin(), all.end(), [&](const Json& f) { return !id.str().empty() && f["track"].str() == id.str(); });
            if (it == all.end()) return bad("Choose only track ids from this preview.");
            if (std::find(files.begin(), files.end(), &*it) != files.end()) return bad("Choose each track only once.");
            files.push_back(&*it);
        }
    }
    if (files.empty() || files.size() > 8) return bad("Choose 1 to 8 tracks from this preview.");
    const size_t page = std::min(size_t(limit), 256 / (files.size() * ranges.size()));
    Json result = Json::object().set("listen_id", spec["listen_id"]).set("offset", offset)
        .set("unit", ms ? "ms" : spec["unit"].str() == "beat" ? "beat" : "bar");
    if (ms) result.set("step_ms", step);
    Json tracks = Json::array();
    std::vector<Slice> grid;
    int rate = 0;
    int64_t frames = 0;
    for (const Json* f : files) {
        const auto& path = (*f)["file"].str();
        const auto info = readAudioFile(path);
        if (!info || info->aiff || info->seconds() > 600 || info->sampleRate > 384000) return unavailable();
        if (!rate) {
            rate = info->sampleRate;
            frames = info->frames;
            grid = slices(spec, preview["bars"], info->seconds());
            if (grid.empty()) return bad("No bar timing for this preview. Use step_ms instead.");
            if (offset >= int64_t(grid.size())) return bad("offset is beyond the last row.");
            Json bands = Json::array();
            for (auto& r : ranges) {
                if (!spec.has("bands_hz")) r.high = std::min(r.high, rate / 2.0);
                if (r.high > rate / 2.0 || r.low >= r.high) return bad("Choose bands below half the sample rate for this preview.");
                bands.push(Json::array().push(r.low).push(r.high));
            }
            result.set("bands_hz", std::move(bands)).set("total_rows", int64_t(grid.size()));
            if (size_t(offset) + page < grid.size()) result.set("next_offset", offset + int64_t(page));
            Json rows = Json::array();
            for (size_t i = size_t(offset); i < grid.size() && i < size_t(offset) + page; ++i) {
                const Slice& w = grid[i];
                Json row = Json::array().push(std::round(w.start * 1000)).push(std::round(w.end * 1000));
                if (!ms) row.push(w.bar).push(w.beat);
                rows.push(std::move(row));
            }
            result.set("windows", std::move(rows));
        } else if (info->sampleRate != rate || info->frames != frames) return unavailable();
        Json levels = Json::array();
        for (size_t i = size_t(offset); i < grid.size() && i < size_t(offset) + page; ++i) {
            if (cancel && WaitForSingleObject(cancel, 0) == WAIT_OBJECT_0) return ToolResult::error("cancelled", "Spectrum query cancelled.");
            const auto first = std::llround(grid[i].start * rate);
            const auto last = std::min(frames, std::llround(grid[i].end * rate));
            const auto sound = readSoundRange(path, first, last);
            if (!sound || sound->sampleRate != rate) return unavailable();
            Json row = Json::array();
            for (double db : measure::bandLevels(viewOf(*sound), ranges))
                row.push(std::isfinite(db) && db > -90 ? Json(std::round(db * 10) / 10) : Json());
            levels.push(std::move(row));
        }
        Json track = Json::object().set("name", (*f)["name"]).set("levels_dbfs", std::move(levels));
        if (f->has("track")) track.set("track", (*f)["track"]);
        tracks.push(std::move(track));
    }
    result.set("tracks", std::move(tracks));
    return { std::move(result) };
}

ToolResult readSpectrum(const Json& args, const Caller& caller)
{
    for (const auto& arg : args.members())
        if (arg.first != "spectrum" && arg.first != "tracks" && arg.first != "instance")
            return ToolResult::error("bad_argument", "Give spectrum alone, optionally with tracks and instance. No rendering options.");
    const Json& id = args["spectrum"]["listen_id"];
    if (!id.str().starts_with("listen-")) return ToolResult::error("bad_argument", "Give a top-level listen_id from a recent preview.");
    Request lookup;
    lookup.op = "listen";
    lookup.args = Json::object().set("listening", id);
    Asked asked = askChosen(args, lookup, caller.cancel);
    if (!asked.instance) return asked.refusal;
    ToolResult page = spectrumPage(args, asked.result, caller.cancel);
    if (page.isError) return page;
    asked.result = std::move(page.data);
    return { answerOf(asked, "Cached measurements only. Windows are [start_ms,end_ms] from preview start, with [bar,beat] appended in musical units. Beats are estimated evenly within each bar. Each track has one row per window, columns in bands_hz order. Null means at or below -90 dBFS. Short windows blur low frequencies. Overlap alone does not prove masking.") };
}

} // namespace cunductor::helper
