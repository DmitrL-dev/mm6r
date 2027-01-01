#pragma once

#include "mm6r/core/result.h"

#include <filesystem>
#include <map>
#include <optional>
#include <set>
#include <string>
#include <string_view>
#include <vector>

namespace mm6r::game {

struct StoryText {
    std::string en, ru;
    [[nodiscard]] const std::string& in(bool russian) const noexcept { return russian ? ru : en; }
};

using StoryFlags = std::set<std::string>;
using StoryKeys = std::vector<std::string>;
using WeatherRemarks = std::map<std::string, StoryText, std::less<>>;

struct StoryChoice {
    StoryText say;
    StoryKeys when, set, leads;
    std::string next;
};

enum class StoryLook { None, Player, Clue, Away, Counter };
enum class StoryAttention { Eyes, Sound, Lips };
enum class StoryGesture { None, Palms, WetLeft, Fists, RevealLeft };

struct StoryNode {
    std::string id;
    StoryText text;
    // A missing condition marks a reply, an empty one is a default greeting.
    std::optional<StoryKeys> when;
    std::vector<StoryChoice> choices;
    StoryLook look = StoryLook::None;
    std::string foley; // a single physical action on entering a reply
    StoryGesture gesture = StoryGesture::None;
    WeatherRemarks weather; // specific to this greeting, after its conditions have been met
    std::string pose;       // temporary change while handling a clue, never a saved flag
};

struct Conversation {
    StoryText name;
    std::vector<StoryNode> nodes;
};

struct PropAppearance {
    StoryKeys when;
    std::string phase;
};

struct StoryResident {
    std::string id, map, type, effect;
    bool female = false;
    Conversation talk;
    std::string prop;
    std::optional<Conversation> clue;
    std::optional<StoryText> note;
    WeatherRemarks weather;
    std::vector<PropAppearance> appearance;
    StoryAttention attention = StoryAttention::Eyes;
};

struct JournalEntry {
    StoryKeys when;
    StoryText text;
};

struct StoryEffect {
    StoryKeys when;
    std::string north, south;
};

struct Story {
    std::string id;
    bool local = false; // discovered on a visit, never tracked as a quest
    StoryText title;
    std::vector<StoryResident> residents;
    std::vector<StoryEffect> effects;
    std::vector<JournalEntry> journal;

    [[nodiscard]] bool matches(const StoryKeys& conditions, const StoryFlags& flags) const;
    [[nodiscard]] const StoryNode* greeting(const Conversation& talk, const StoryFlags& flags) const;
    [[nodiscard]] std::vector<const StoryChoice*> options(const StoryNode& node,
                                                          const StoryFlags& flags) const;
    // The index refers to visible choices. An invalid selection makes no
    // changes. An explicit ending returns null.
    [[nodiscard]] const StoryNode* choose(const StoryResident& resident, const Conversation& talk,
                                          const StoryNode& node, std::size_t index, StoryFlags& flags) const;
    [[nodiscard]] bool known(const StoryResident& resident, const StoryFlags& flags) const;
    [[nodiscard]] bool met(const StoryResident& resident, const StoryFlags& flags) const;
    [[nodiscard]] std::string state(const StoryResident& resident, const StoryFlags& flags) const;
    [[nodiscard]] std::string appearance(const StoryResident& resident, const StoryFlags& flags,
                                         const StoryNode* inspection = nullptr,
                                         std::string_view current = {}) const;
};

[[nodiscard]] core::Result<Story> parseStory(std::string_view text, std::string_view source);
[[nodiscard]] core::Result<Story> readStory(const std::filesystem::path& file);

} // namespace mm6r::game
