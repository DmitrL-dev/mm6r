#include "mm6r/game/story.h"

#include <nlohmann/json.hpp>

#include <algorithm>
#include <fstream>
#include <iterator>
#include <utility>

namespace mm6r::game {
namespace {
using Json = nlohmann::json;

const Json& field(const Json& object, std::string_view name) {
    static const Json missing;
    const auto i = object.find(name);
    return i == object.end() ? missing : *i;
}

bool text(const Json& parent, std::string_view key, std::string& into, bool optional = false) {
    const auto& value = field(parent, key);
    if (optional && !parent.contains(key))
        return true;
    if (!value.is_string())
        return false;
    into = value.get<std::string>();
    return !into.empty() && into.size() <= 2048 && into.find('\0') == std::string::npos;
}

bool identifier(std::string_view key) {
    return !key.empty() && key.size() <= 48 && key.front() >= 'a' && key.front() <= 'z' &&
           std::ranges::all_of(
               key, [](char c) { return c == '_' || (c >= 'a' && c <= 'z') || (c >= '0' && c <= '9'); });
}

bool words(const Json& object, std::string_view key, StoryText& into) {
    const auto& phrase = field(object, key);
    return text(phrase, "en", into.en) && text(phrase, "ru", into.ru);
}

bool keys(const Json& parent, std::string_view key, StoryKeys& into) {
    if (!parent.contains(key))
        return true;
    const auto& values = field(parent, key);
    if (!values.is_array())
        return false;
    for (const auto& value : values) {
        if (!value.is_string())
            return false;
        auto name = value.get<std::string>();
        std::string_view check = name;
        if (key == "when" && check.starts_with('@')) {
            const auto dot = check.find('.');
            if (dot == check.npos || !identifier(check.substr(1, dot - 1)))
                return false;
            check.remove_prefix(dot + 1);
        } else if (key == "when" && check.starts_with('!'))
            check.remove_prefix(1);
        if (!identifier(check))
            return false;
        into.push_back(std::move(name));
    }
    return true;
}

bool remarks(const Json& weather, WeatherRemarks& into) {
    if (!weather.is_object() || weather.empty())
        return false;
    for (const auto& [key, value] : weather.items()) {
        auto& remark = into[key];
        if (!identifier(key) || !text(value, "en", remark.en) || !text(value, "ru", remark.ru))
            return false;
    }
    return true;
}

// Temporary poses belong to a prop, never to a quest or a saved phase.
std::string_view poseProp(std::string_view pose) {
    if (pose == "turned_cuffs")
        return "coat";
    if (pose == "frost_hook")
        return "lantern";
    return {};
}

enum class Speaker { Resident, ResidentWithClue, Object };

bool dialogue(const Json& place, Conversation& out, StoryKeys& links, Speaker speaker) {
    const auto& nodes = field(place, "nodes");
    if (!words(place, "name", out.name) || !nodes.is_array() || nodes.empty())
        return false;
    std::set<std::string> ids;
    bool fallback = false;
    for (const auto& item : nodes) {
        auto& node = out.nodes.emplace_back();
        if (!text(item, "id", node.id) || !identifier(node.id) || !ids.insert(node.id).second ||
            !words(item, "text", node.text))
            return false;
        if (item.contains("foley") &&
            (item.contains("when") || !text(item, "foley", node.foley) || !identifier(node.foley)))
            return false;
        if (item.contains("pose")) {
            if (speaker != Speaker::Object || item.contains("when") || !text(item, "pose", node.pose))
                return false;
            const auto prop = poseProp(node.pose);
            if (prop.empty() || field(place, "prop") != std::string(prop))
                return false;
        }
        if (item.contains("look")) {
            const auto& look = field(item, "look");
            if (look == "player")
                node.look = StoryLook::Player;
            else if (look == "clue" && speaker != Speaker::Resident)
                node.look = StoryLook::Clue;
            else if (look == "counter" && speaker == Speaker::Resident && !item.contains("when"))
                node.look = StoryLook::Counter;
            else if (look == "away")
                node.look = StoryLook::Away;
            else
                return false;
        }
        if (item.contains("gesture")) {
            if (speaker == Speaker::Object || node.look == StoryLook::Counter)
                return false;
            const auto& gesture = field(item, "gesture");
            if (gesture == "palms")
                node.gesture = StoryGesture::Palms;
            else if (gesture == "wet_left")
                node.gesture = StoryGesture::WetLeft;
            else if (gesture == "fists")
                node.gesture = StoryGesture::Fists;
            else if (gesture == "reveal_left")
                node.gesture = StoryGesture::RevealLeft;
            else
                return false;
        }
        if (item.contains("weather") && (speaker == Speaker::Object || !item.contains("when") ||
                                         !remarks(field(item, "weather"), node.weather)))
            return false;
        if (item.contains("when")) {
            if (!keys(item, "when", node.when.emplace()))
                return false;
            fallback |= node.when->empty();
        }
        if (!item.contains("choices"))
            continue;
        const auto& choices = field(item, "choices");
        if (!choices.is_array() || choices.size() > 3)
            return false;
        for (const auto& action : choices) {
            auto& choice = node.choices.emplace_back();
            if (!words(action, "say", choice.say) || !keys(action, "when", choice.when) ||
                !keys(action, "set", choice.set) || !keys(action, "leads", choice.leads) ||
                !text(action, "next", choice.next, true))
                return false;
            links.insert(links.end(), choice.leads.begin(), choice.leads.end());
        }
    }
    for (const auto& node : out.nodes)
        for (const auto& choice : node.choices)
            if (!choice.next.empty() && !ids.contains(choice.next))
                return false;
    return fallback;
}

bool validState(std::string_view name) {
    return name == "warm" || name == "frost" || name == "dark" || name == "safe" || name == "lost";
}
} // namespace

core::Result<Story> parseStory(std::string_view input, std::string_view source) {
    const auto root = Json::parse(input.begin(), input.end(), nullptr, false);
    Story story;
    const auto& cast = field(root, "residents");
    if (!text(root, "id", story.id) || !identifier(story.id) || !words(root, "title", story.title) ||
        !cast.is_array() || cast.empty())
        return core::makeError("Invalid story header", std::string(source));
    if (root.contains("local")) {
        if (!field(root, "local").is_boolean())
            return core::makeError("Expected a boolean for local", std::string(source));
        story.local = field(root, "local").get<bool>();
    }
    std::set<std::string> residents;
    StoryKeys links;
    for (const auto& record : cast) {
        auto& person = story.residents.emplace_back();
        if (!text(record, "id", person.id) || !identifier(person.id) || !residents.insert(person.id).second ||
            !text(record, "map", person.map) || !person.map.ends_with(".odm") ||
            person.map.find_first_of("/\\") != std::string::npos ||
            !text(record, "type", person.type, true) || !text(record, "effect", person.effect, true) ||
            (!person.effect.empty() && person.effect != "north" && person.effect != "south") ||
            !dialogue(record, person.talk, links,
                      record.contains("clue") ? Speaker::ResidentWithClue : Speaker::Resident))
            return core::makeError("Invalid resident or conversation", std::string(source) + "/" + person.id);
        if (record.contains("attention")) {
            const auto& attention = field(record, "attention");
            if (attention == "sound")
                person.attention = StoryAttention::Sound;
            else if (attention == "lips")
                person.attention = StoryAttention::Lips;
            else
                return core::makeError("Invalid resident attention", std::string(source) + "/" + person.id);
        }
        if (record.contains("female")) {
            if (!field(record, "female").is_boolean())
                return core::makeError("Expected a boolean for female",
                                       std::string(source) + "/" + person.id);
            person.female = field(record, "female").get<bool>();
        }
        if (record.contains("note") && !words(record, "note", person.note.emplace()))
            return core::makeError("Invalid address note", std::string(source) + "/" + person.id);
        if (record.contains("weather") && !remarks(field(record, "weather"), person.weather))
            return core::makeError("Invalid weather remarks", std::string(source) + "/" + person.id);
        if (record.contains("clue")) {
            const auto& clue = field(record, "clue");
            if (!text(clue, "prop", person.prop) || !identifier(person.prop) ||
                !dialogue(clue, person.clue.emplace(), links, Speaker::Object))
                return core::makeError("Invalid clue", std::string(source) + "/" + person.id);
            if (clue.contains("appearance")) {
                const auto& changes = field(clue, "appearance");
                if (!changes.is_array())
                    return core::makeError("Invalid clue appearances", std::string(source));
                for (const auto& change : changes) {
                    auto& look = person.appearance.emplace_back();
                    if (!change.contains("when") || !keys(change, "when", look.when) ||
                        !text(change, "phase", look.phase) || !identifier(look.phase) ||
                        !poseProp(look.phase).empty())
                        return core::makeError("Invalid clue phase", std::string(source) + "/" + person.id);
                }
            }
        }
    }
    for (const auto& link : links)
        if (!residents.contains(link))
            return core::makeError("Unknown recipient of a lead", std::string(source) + "/" + link);
    if (root.contains("journal")) {
        const auto& entries = field(root, "journal");
        if (!entries.is_array())
            return core::makeError("Expected a journal", std::string(source));
        for (const auto& item : entries) {
            auto& entry = story.journal.emplace_back();
            if (!item.contains("when") || !keys(item, "when", entry.when) || !words(item, "text", entry.text))
                return core::makeError("Invalid journal entry", std::string(source));
        }
    }
    if (root.contains("effects")) {
        const auto& effects = field(root, "effects");
        if (!effects.is_array())
            return core::makeError("Expected a list of effects", std::string(source));
        for (const auto& item : effects) {
            auto& effect = story.effects.emplace_back();
            if (!item.contains("when") || !keys(item, "when", effect.when) ||
                !text(item, "north", effect.north) || !validState(effect.north) ||
                !text(item, "south", effect.south) || !validState(effect.south))
                return core::makeError("Invalid room effect", std::string(source));
        }
    }
    return story;
}

core::Result<Story> readStory(const std::filesystem::path& file) {
    std::ifstream stream(file, std::ios::binary);
    if (!stream)
        return core::makeError("Cannot open story", file.string());
    const std::string text(std::istreambuf_iterator<char>{stream}, {});
    return parseStory(text, file.string());
}

bool Story::matches(const StoryKeys& conditions, const StoryFlags& flags) const {
    return std::ranges::all_of(conditions, [&](const std::string& key) {
        if (key.starts_with('@'))
            return flags.contains(key.substr(1));
        const bool absent = key.starts_with('!');
        return flags.contains(id + "." + (absent ? key.substr(1) : key)) != absent;
    });
}

const StoryNode* Story::greeting(const Conversation& talk, const StoryFlags& flags) const {
    for (const auto& node : talk.nodes)
        if (node.when && matches(*node.when, flags))
            return &node;
    return nullptr;
}

std::vector<const StoryChoice*> Story::options(const StoryNode& node, const StoryFlags& flags) const {
    std::vector<const StoryChoice*> visible;
    for (const auto& choice : node.choices)
        if (matches(choice.when, flags))
            visible.push_back(&choice);
    return visible;
}

const StoryNode* Story::choose(const StoryResident& resident, const Conversation& talk, const StoryNode& node,
                               std::size_t index, StoryFlags& flags) const {
    const auto visible = options(node, flags);
    if (index >= visible.size())
        return &node;
    const auto& answer = *visible[index];
    if (&talk == &resident.talk)
        flags.insert(id + ".met." + resident.id);
    if (resident.clue && &talk == &*resident.clue)
        flags.insert(id + ".seen." + resident.id);
    for (const auto& key : answer.set)
        flags.insert(id + "." + key);
    for (const auto& person : answer.leads)
        flags.insert(id + ".lead." + person);
    if (answer.next.empty())
        return nullptr;
    const auto next = std::ranges::find(talk.nodes, answer.next, &StoryNode::id);
    return next == talk.nodes.end() ? nullptr : &*next;
}

bool Story::met(const StoryResident& resident, const StoryFlags& flags) const {
    return flags.contains(id + ".met." + resident.id);
}

bool Story::known(const StoryResident& resident, const StoryFlags& flags) const {
    return (!residents.empty() && residents.front().id == resident.id) || met(resident, flags) ||
           flags.contains(id + ".seen." + resident.id) || flags.contains(id + ".lead." + resident.id);
}

std::string Story::appearance(const StoryResident& resident, const StoryFlags& flags,
                              const StoryNode* inspection, std::string_view current) const {
    for (const auto& look : resident.appearance)
        if (matches(look.when, flags))
            return look.phase;
    // A fresh inspection starts at the saved appearance. During the same
    // inspection, only this object's own poses can survive another reply.
    if (inspection && !inspection->when && resident.clue) {
        const std::string_view pose = inspection->pose.empty() ? current : std::string_view(inspection->pose);
        const auto& steps = resident.clue->nodes;
        if (!pose.empty() && std::ranges::find(steps, pose, &StoryNode::pose) != steps.end())
            return std::string(pose);
    }
    return {};
}

std::string Story::state(const StoryResident& resident, const StoryFlags& flags) const {
    if (!resident.effect.empty()) {
        for (const auto& effect : effects)
            if (matches(effect.when, flags))
                return resident.effect == "north" ? effect.north : effect.south;
    }
    return {};
}
} // namespace mm6r::game
