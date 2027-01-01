#include "mm6r/game/story.h"

#include <doctest/doctest.h>

#include <algorithm>
#include <array>
#include <cstddef>
#include <filesystem>
#include <initializer_list>
#include <string>
#include <string_view>
#include <utility>

namespace {
using namespace mm6r::game;

Story loadStory(const char* file) {
    auto parsed = readStory(std::filesystem::path(MM6R_UI_DIR) / "stories" / file);
    if (!parsed)
        FAIL(parsed.error().message, " ", parsed.error().context);
    return std::move(parsed).value();
}

// Identify replies by their destination, then press the corresponding visible button.
struct Play {
    const Story& story;
    StoryFlags flags;
    using Route = std::initializer_list<std::string_view>;

    const StoryResident& resident(std::string_view id) const {
        const auto found = std::ranges::find(story.residents, id, &StoryResident::id);
        REQUIRE(found != story.residents.end());
        return *found;
    }

    const StoryNode& follow(const StoryResident& who, const Conversation& talk, Route route) {
        CAPTURE(who.id);
        if (!story.local)
            REQUIRE(story.known(who, flags));
        auto* node = story.greeting(talk, flags);
        REQUIRE(node != nullptr);
        for (const auto reply : route) {
            CAPTURE(reply);
            const auto buttons = story.options(*node, flags);
            const auto button = std::ranges::find(buttons, reply, &StoryChoice::next);
            REQUIRE(button != buttons.end());
            node = story.choose(who, talk, *node, static_cast<std::size_t>(button - buttons.begin()), flags);
            REQUIRE(node != nullptr);
            REQUIRE(node->id == reply);
        }
        return *node;
    }

    const StoryNode& talk(std::string_view id, Route route = {}) {
        const auto& who = resident(id);
        return follow(who, who.talk, route);
    }

    const StoryNode& inspect(std::string_view id, Route route = {}) {
        const auto& who = resident(id);
        REQUIRE(who.clue.has_value());
        return follow(who, *who.clue, route);
    }

    const StoryText& journal() const {
        const auto entry = std::ranges::find_if(
            story.journal, [&](const JournalEntry& note) { return story.matches(note.when, flags); });
        REQUIRE(entry != story.journal.end());
        return entry->text;
    }
};

std::array<StoryFlags, 3> deliverMail(const Story& post) {
    Play party{post, {}};
    const auto& meret = party.resident("washer");
    CHECK(party.talk("washer").id == "wet");
    party.inspect("washer", {"short", "wax", "fit"});
    CHECK_FALSE(post.met(meret, party.flags));
    CHECK(party.journal().en.find("four threads") != std::string::npos);
    party.talk("washer", {"cuffs", "debt", "roads"});
    CHECK(post.met(meret, party.flags));
    party.talk("stitch", {"four", "swatch"});
    party.inspect("bell", {"ring", "stamp"});
    party.talk("bell", {"tug"});
    party.inspect("ledger", {"reverse"});
    party.talk("ledger", {"answer"});
    party.talk("crew", {"terms", "pot"});
    party.inspect("barrel", {"echo", "paper"});
    party.talk("barrel", {"baker"});
    party.talk("runner", {"name", "signed"});
    party.inspect("glass", {"marks"});
    party.talk("glass", {"send"});

    // Hearing the terms and walking away leaves time to find the guarantors.
    CHECK(party.talk("washer").id == "question");
    const auto& offer = party.talk("washer", {"truth"});
    const auto before = party.flags;
    CHECK(post.choose(meret, meret.talk, offer, 1, party.flags) == nullptr);
    CHECK(party.flags == before);
    auto open = party;
    auto quiet = party;
    open.talk("washer", {"truth", "filed"});
    quiet.talk("washer", {"price", "paid"});
    CHECK(open.inspect("washer").id == "cut");
    CHECK(quiet.talk("washer").id == "at_the_step");
    CHECK(quiet.journal().ru.find("дом Мерет") != std::string::npos);

    party.talk("sand", {"nail", "seal"});
    party.talk("watch", {"page", "flame"});
    party.talk("oven", {"bread", "measure"});
    party.talk("grain", {"count", "pledged"});
    party.talk("sled", {"load", "cart"});
    party.talk("orchard", {"empty", "sign"});
    party.talk("burnt", {"cost", "roof"});
    CHECK(party.talk("washer").id == "meeting");
    party.talk("washer", {"terms", "signed"});
    CHECK(party.inspect("washer").id == "new");
    CHECK(party.journal().en.find("fifteen signatures") != std::string::npos);
    return {open.flags, quiet.flags, party.flags};
}

std::array<StoryFlags, 3> crossIce(const Story& thaw) {
    Play party{thaw, {}};
    const auto& north = party.resident("lock");
    const auto& south = party.resident("kiln");
    CHECK(thaw.state(north, party.flags) == "warm");
    CHECK(party.talk("pilot").gesture == StoryGesture::WetLeft);
    party.inspect("pilot", {"move", "palm"});
    CHECK(thaw.state(south, party.flags) == "frost");
    party.talk("pilot", {"isles", "course"});
    party.inspect("lock", {"free"});
    party.talk("lock", {"give"});
    party.inspect("kiln", {"first", "same"});
    party.talk("kiln", {"give"});
    CHECK(party.inspect("switch").id == "still");
    party.talk("switch", {"fit"});
    party.inspect("switch", {"third"});
    CHECK(party.inspect("switch").id == "decision");

    auto locks = party;
    auto kilns = party;
    locks.inspect("switch", {"north", "save_n"});
    kilns.inspect("switch", {"south", "save_s"});
    CHECK(thaw.state(north, locks.flags) == "safe");
    CHECK(thaw.state(south, locks.flags) == "lost");
    CHECK(thaw.state(north, kilns.flags) == "lost");
    CHECK(thaw.state(south, kilns.flags) == "safe");
    CHECK(locks.inspect("switch").id == "after_n");
    CHECK(kilns.inspect("switch").id == "after_s");

    party.inspect("echo", {"long", "heard"});
    party.talk("echo", {"dark"});
    CHECK(thaw.state(north, party.flags) == "dark");
    CHECK(thaw.state(south, party.flags) == "frost");
    party.inspect("forger", {"wheel", "catch"});
    auto mercy = party;
    party.talk("forger", {"bed", "out"});
    mercy.talk("forger", {"bed", "own"});
    CHECK(thaw.state(south, party.flags) == "dark");
    party.inspect("switch", {"test", "miss", "rhythm", "save_b"});
    mercy.inspect("switch", {"test", "rhythm", "save_b"});
    CHECK(thaw.state(north, party.flags) == "safe");
    CHECK(thaw.state(south, party.flags) == "safe");
    CHECK(party.talk("forger").id == "prison");
    CHECK(mercy.talk("forger").id == "spared");
    CHECK(party.journal().en.find("chains") != std::string::npos);
    CHECK(mercy.journal().en.find("kindling") != std::string::npos);
    return {locks.flags, kilns.flags, party.flags};
}

TEST_CASE("Stories: turning the cuffs lasts only for that inspection of the coat") {
    const auto post = loadStory("last_post.json");
    Play party{post, {}};
    const auto& meret = party.resident("washer");
    const auto& start = party.inspect("washer");
    auto direct = party;
    const auto& seam = direct.inspect("washer", {"wax"});
    CHECK(post.appearance(meret, direct.flags, &seam).empty());

    const auto& cuffs = party.inspect("washer", {"short"});
    const auto turned = post.appearance(meret, party.flags, &cuffs);
    REQUIRE(turned == "turned_cuffs");
    CHECK(party.flags == direct.flags);
    CHECK(post.appearance(meret, party.flags, nullptr, turned).empty());
    CHECK(post.appearance(meret, party.flags, &start, turned).empty());
    CHECK(post.appearance(party.resident("bell"), party.flags, &cuffs, turned).empty());
    const auto* wax = post.choose(meret, *meret.clue, cuffs, 0, party.flags);
    REQUIRE(wax == &seam);
    CHECK(post.appearance(meret, party.flags, wax, turned) == turned);
    CHECK(post.appearance(meret, party.flags).empty());
    const auto* fitted = post.choose(meret, *meret.clue, *wax, 0, party.flags);
    REQUIRE(fitted != nullptr);
    CHECK(post.appearance(meret, party.flags, fitted, turned) == "coat");
    CHECK(post.appearance(meret, party.flags) == "coat");
}

TEST_CASE("Stories: the hook lasts only while following the moving lamp") {
    const auto ice = loadStory("thaw.json");
    Play direct{ice, {}}, moving{ice, {}};
    const auto& pilot = moving.resident("pilot");
    const auto& lamp = moving.inspect("pilot");
    CHECK(ice.appearance(pilot, moving.flags, &lamp).empty());
    const auto& move = moving.inspect("pilot", {"move"});
    const auto phase = ice.appearance(pilot, moving.flags, &move);
    REQUIRE(phase == "frost_hook");
    CHECK(moving.flags == StoryFlags{"thaw.seen.pilot"});
    CHECK(ice.appearance(pilot, moving.flags, nullptr, phase).empty());
    CHECK(ice.appearance(pilot, moving.flags, &lamp, phase).empty());

    const auto& palm = direct.inspect("pilot", {"palm"});
    CHECK(ice.appearance(pilot, direct.flags, &palm) == "border");
    REQUIRE(ice.choose(pilot, *pilot.clue, move, 0, moving.flags) == &palm);
    CHECK(moving.flags == direct.flags);
    CHECK(ice.appearance(pilot, moving.flags, &palm, phase) == "border");
    CHECK(ice.appearance(pilot, moving.flags) == "border");
}

TEST_CASE("Stories: Tann opens his left fist only for the noisy choice") {
    const auto town = loadStory("neighbours.json");
    Play local{town, {}};
    const auto& offer = local.talk("luck");
    CHECK(offer.id == "start");
    CHECK(offer.gesture == StoryGesture::Fists);
    CHECK(offer.foley.empty());
    for (const auto* other : {"half", "road"}) {
        auto branch = local;
        const auto& reply = branch.talk("luck", {other});
        CHECK(reply.gesture == StoryGesture::None);
        CHECK(reply.foley.empty());
    }
    const auto& reveal = local.talk("luck", {"honk"});
    CHECK(reveal.gesture == StoryGesture::RevealLeft);
    CHECK(reveal.foley == "honk");
    const auto& again = local.talk("luck");
    CHECK(again.id == "whole");
    CHECK(again.gesture == StoryGesture::None);
    CHECK(again.foley.empty());
    CHECK(local.talk("drum").gesture == StoryGesture::Palms);
}

TEST_CASE("Stories: Tann's offer changes the next greeting but never the two investigations") {
    const auto town = loadStory("neighbours.json");
    const auto post = loadStory("last_post.json");
    const auto thaw = loadStory("thaw.json");
    struct Visit {
        std::string_view reply, meret, runa, tann;
    };
    constexpr std::array routes = {Visit{"honk", "buckle", "cold", "whole"},
                                   Visit{"half", "wet", "halves", "share"},
                                   Visit{"road", "wet", "pockets", "refuse"}};
    for (std::size_t i = 0; i < routes.size(); ++i) {
        const auto& route = routes[i];
        CAPTURE(route.reply);
        Play local{town, {}};
        const auto& tann = local.resident("luck");
        const auto* reply = town.choose(tann, tann.talk, local.talk("luck"), i, local.flags);
        REQUIRE(reply != nullptr);
        CHECK(reply->id == route.reply);

        Play mail{post, local.flags};
        const auto& meret = mail.talk("washer");
        CHECK(meret.id == route.meret);
        CHECK(meret.foley.empty());
        CHECK(mail.flags == local.flags);
        mail.talk("washer", {"hint"});
        mail.inspect("washer", {"short", "wax", "fit"});
        CHECK(mail.talk("washer").id == "seen");

        Play ice{thaw, mail.flags};
        const auto& runa = ice.talk("pilot");
        CHECK(runa.id == route.runa);
        CHECK(runa.gesture == StoryGesture::WetLeft);
        CHECK(runa.foley.empty());
        CHECK(ice.flags == mail.flags);
        ice.talk("pilot", {"lesson"});
        const auto& pilot = ice.resident("pilot");
        const auto& moved = ice.inspect("pilot", {"move"});
        CHECK(moved.foley == "hinge");
        const auto* palm = thaw.choose(pilot, *pilot.clue, moved, 0, ice.flags);
        REQUIRE(palm != nullptr);
        CHECK(palm->foley == "thaw");
        CHECK(ice.talk("pilot").id == "light");

        Play back{town, ice.flags};
        CHECK(back.talk("luck").id == route.tann);
    }
}

TEST_CASE("Stories: play both investigations and hear all nine endings of the Snow Bell") {
    const auto mail = deliverMail(loadStory("last_post.json"));
    const auto ice = crossIce(loadStory("thaw.json"));
    const auto town = loadStory("neighbours.json");
    constexpr std::string_view scenes[3][3] = {
        {"lesson", "receipt", "bench"}, {"interval", "wool", "blanket"}, {"starboard", "package", "round"}};
    Play local{town, {}};
    local.talk("bellows", {"bird"});
    const auto& smith = local.resident("bellows");
    const auto& greeting = local.talk("bellows");
    CHECK(town.options(greeting, local.flags).empty());
    for (std::size_t i = 0; i < mail.size(); ++i) {
        CAPTURE(i);
        auto flags = local.flags;
        flags.insert(mail[i].begin(), mail[i].end());
        REQUIRE(town.options(greeting, flags).size() == 1);
        const auto* topic = town.choose(smith, smith.talk, greeting, 0, flags);
        REQUIRE(topic != nullptr);
        CHECK(town.options(*topic, flags).empty());
        for (std::size_t j = 0; j < ice.size(); ++j) {
            CAPTURE(j);
            auto pair = flags;
            pair.insert(ice[j].begin(), ice[j].end());
            const auto before = pair;
            REQUIRE(town.greeting(smith.talk, pair) == &greeting);
            REQUIRE(town.options(greeting, pair).size() == 1);
            REQUIRE(town.choose(smith, smith.talk, greeting, 0, pair) == topic);
            REQUIRE(town.options(*topic, pair).size() == 1);
            CHECK(town.choose(smith, smith.talk, *topic, 1, pair) == topic);
            const auto* scene = town.choose(smith, smith.talk, *topic, 0, pair);
            REQUIRE(scene != nullptr);
            CHECK(scene->id == scenes[i][j]);
            CHECK(town.options(*scene, pair).empty());
            CHECK(pair == before);
        }
    }
}
} // namespace
