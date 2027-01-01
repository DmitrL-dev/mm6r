#include "mm6r/game/story.h"

#include <doctest/doctest.h>

#include <algorithm>
#include <string>

namespace {
using namespace mm6r::game;
constexpr auto kStory = R"({
    "id":"test", "title":{"en":"The ferry","ru":"Паром"},
    "journal":[{"when":["agreed"],"text":{"en":"Cross over","ru":"Переправиться"}}],
    "residents":[
      {"id":"a","map":"outa1.odm","name":{"en":"A","ru":"А"},"effect":"north","attention":"lips",
       "note":{"en":"Dock","ru":"Причал"},"weather":{"fog":{"en":"Lost","ru":"Не видно берега"}},
       "nodes":[
        {"id":"done","when":["agreed","!late"],"weather":{"fog":{"en":"Lit","ru":"Светло"}},
         "text":{"en":"Done","ru":"Готово"}},
        {"id":"answer","look":"away","foley":"cord","text":{"en":"Thanks","ru":"Спасибо"}},
        {"id":"first","when":[],"text":{"en":"Wait","ru":"Жди"},"choices":[
          {"say":{"en":"Lost","ru":"Пропало"},"when":["late"],"set":["lost"]},
          {"say":{"en":"Yes","ru":"Да"},"set":["agreed"],"next":"answer","leads":["b"]}
        ]}]},
      {"id":"b","map":"outb1.odm","name":{"en":"B","ru":"Б"},"attention":"sound","nodes":[
        {"id":"hi","look":"player","gesture":"palms","when":[],"text":{"en":"Here","ru":"Вот"}}],
       "clue":{"prop":"lantern","name":{"en":"Lamp","ru":"Лампа"},
       "appearance":[{"when":["agreed","late"],"phase":"broken"},{"when":["agreed"],"phase":"lit"}],
       "nodes":[
        {"id":"hi","look":"clue","when":[],"text":{"en":"Hot","ru":"Тепло"}}]}}],
    "effects":[{"when":["agreed"],"north":"safe","south":"lost"},
               {"when":[],"north":"frost","south":"dark"}]
})";

TEST_CASE("Stories: first matching greeting, a private reply and the visible choice index") {
    const auto parsed = parseStory(kStory, "sample");
    REQUIRE(parsed.ok());
    const auto& story = parsed.value();
    const auto& a = story.residents.at(0);
    const auto& b = story.residents.at(1);
    StoryFlags flags;
    CHECK(a.attention == StoryAttention::Lips);
    CHECK(b.attention == StoryAttention::Sound);
    CHECK(a.talk.nodes.at(0).look == StoryLook::None);
    CHECK(a.talk.nodes.at(0).foley.empty());
    CHECK(a.talk.nodes.at(0).gesture == StoryGesture::None);
    CHECK(a.talk.nodes.at(0).weather.at("fog").ru == "Светло");
    CHECK(a.talk.nodes.at(1).look == StoryLook::Away);
    CHECK(a.talk.nodes.at(1).foley == "cord");
    CHECK(b.talk.nodes.at(0).look == StoryLook::Player);
    CHECK(b.talk.nodes.at(0).gesture == StoryGesture::Palms);
    REQUIRE(b.clue);
    CHECK(b.clue->nodes.at(0).look == StoryLook::Clue);
    REQUIRE(a.note.has_value());
    CHECK(a.note->ru == "Причал");
    REQUIRE(a.weather.contains("fog"));
    CHECK(a.weather.at("fog").ru == "Не видно берега");
    REQUIRE(story.journal.size() == 1);
    CHECK_FALSE(story.matches(story.journal.front().when, flags));
    CHECK(story.state(a, flags) == "frost");
    CHECK(story.known(a, flags));
    CHECK_FALSE(story.known(b, flags));
    CHECK(story.appearance(b, flags).empty());
    CHECK(story.appearance(b, {"other.agreed"}).empty());
    CHECK(story.appearance(b, {"test.agreed", "test.late"}) == "broken");
    const auto* start = story.greeting(a.talk, flags);
    REQUIRE(start != nullptr);
    CHECK(start->id == "first");
    const auto options = story.options(*start, flags);
    REQUIRE(options.size() == 1);
    CHECK(options.front()->say.in(true) == "Да");
    CHECK(story.choose(a, a.talk, *start, 1, flags) == start);
    CHECK(flags.empty());
    const auto* reply = story.choose(a, a.talk, *start, 0, flags);
    REQUIRE(reply != nullptr);
    CHECK(reply->text.en == "Thanks");
    CHECK(story.state(a, flags) == "safe");
    CHECK(story.appearance(b, flags) == "lit");
    CHECK(story.known(b, flags));
    CHECK(story.met(a, flags));
    CHECK(story.matches(story.journal.front().when, flags));
    CHECK_FALSE(story.met(b, flags));
    REQUIRE(b.clue.has_value());
    CHECK(story.greeting(*b.clue, flags)->text.ru == "Тепло");
    CHECK(story.greeting(a.talk, flags)->id == "done");
    auto other = story;
    other.id = "other";
    CHECK(other.greeting(a.talk, flags) == start);
    CHECK_FALSE(other.known(b, flags));
}

TEST_CASE("Stories: a neighbour may read another story's ending, but may not write it") {
    const auto replace = [](std::string_view old, std::string_view key) {
        auto sample = std::string(kStory);
        sample.replace(sample.find(old), old.size(), key);
        return parseStory(sample, "neighbour");
    };
    auto story = replace("\"late\"", "\"@winter.end_free\"");
    REQUIRE(story.ok());
    CHECK_FALSE(story.value().matches({"@winter.end_free"}, {"test.winter.end_free"}));
    CHECK(story.value().matches({"@winter.end_free", "!late"}, {"winter.end_free"}));
    CHECK_FALSE(replace("\"set\":[\"agreed\"]", "\"set\":[\"@winter.end_free\"]").ok());
    for (const auto* key : {"\"@winter\"", "\"@x..f\"", "\"!@winter.end_free\"", "\"@x.met.c\""}) {
        CHECK_FALSE(replace("\"late\"", key).ok());
    }
}

TEST_CASE("Stories: hand gestures require a visible speaker") {
    const auto replace = [](std::string_view old, const std::string& replacement) {
        auto sample = std::string(kStory);
        sample.replace(sample.find(old), old.size(), replacement);
        return parseStory(sample, "gesture.json");
    };
    REQUIRE(replace("\"look\":\"away\"", "\"look\":\"counter\"").ok());
    for (const auto* gesture : {"palms", "wet_left", "fists", "reveal_left"}) {
        CAPTURE(gesture);
        const std::string field = "\"gesture\":\"" + std::string(gesture) + "\"";
        CHECK_FALSE(replace("\"look\":\"clue\"", field).ok());
        CHECK_FALSE(replace("\"look\":\"away\"", "\"look\":\"counter\"," + field).ok());
    }
}

TEST_CASE("Stories: a broken optional tale cannot lead to blank or missing dialogue") {
    for (const auto& [from, to] : std::vector<std::pair<std::string, std::string>>{
             {"\"next\":\"answer\"", "\"next\":\"missing\""},
             {"\"leads\":[\"b\"]", "\"leads\":[\"c\"]"},
             {"\"id\":\"answer\"", "\"id\":\"first\""},
             {"\"id\":\"b\"", "\"id\":\"a\""},
             {"\"ru\":\"Паром\"", "\"ru\":\"\""},
             {"\"when\":[]", "\"when\":12"},
             {"\"set\":[\"agreed\"]", "\"set\":[\"!flag\"]"},
             {"\"prop\":\"lantern\"", "\"prop\":[]"},
             {"\"phase\":\"broken\"", "\"phase\":\"../glass\""},
             {"\"phase\":\"broken\"", "\"phase\":\"frost_hook\""},
             {"\"look\":\"clue\"", "\"pose\":\"frost_hook\""},
             {"\"look\":\"away\"", "\"pose\":\"frost_hook\""},
             {"\"attention\":\"sound\"", "\"attention\":\"unknown\""},
             {"\"look\":\"away\"", "\"look\":\"clue\""},
             {"\"look\":\"player\"", "\"look\":\"counter\""},
             {"\"look\":\"clue\"", "\"look\":true"},
             {"\"look\":\"player\"", "\"look\":\"outside\""},
             {"\"gesture\":\"palms\"", "\"gesture\":\"unknown\""},
             {"\"gesture\":\"palms\"", "\"gesture\":true"},
             {"\"en\":\"Lit\"", "\"en\":\"\""},
             {"\"id\":\"answer\"", "\"id\":\"answer\",\"weather\":{}"},
             {"\"look\":\"clue\"", "\"weather\":{}"},
             {"\"id\":\"done\"", "\"id\":\"done\",\"gesture\":\"wet_right\""},
             {"\"foley\":\"cord\"", "\"foley\":true"},
             {"\"foley\":\"cord\"", "\"foley\":\"../knock\""},
             {"\"look\":\"player\"", "\"foley\":\"lid\""},
             {"\"appearance\":[", "\"appearance\":[null,"},
             {"\"id\":\"test\"", "\"id\":\"a.b\""},
             {"\"north\":\"safe\"", "\"north\":\"unseen\""}}) {
        auto bad = std::string(kStory);
        CAPTURE(from);
        bad.replace(bad.find(from), from.size(), to);
        const auto parsed = parseStory(bad, "broken.json");
        REQUIRE_FALSE(parsed.ok());
        CHECK(parsed.error().context.find("broken.json") != std::string::npos);
    }
    CHECK_FALSE(parseStory("null", "no story"));
    CHECK_FALSE(parseStory("[", "incomplete"));
}

TEST_CASE("Stories: residents and inspectable objects always have an opening in the shipped tales") {
    const auto directory = std::filesystem::path(MM6R_UI_DIR) / "stories";
    REQUIRE(std::filesystem::exists(directory));
    std::set<std::string> ids;
    std::set<std::string> maps;
    for (const auto& file : std::filesystem::directory_iterator(directory)) {
        if (file.path().extension() != ".json")
            continue;
        const auto story = readStory(file.path());
        INFO(file.path().filename().string());
        if (!story)
            FAIL(story.error().message, " ", story.error().context);
        REQUIRE(ids.insert(story.value().id).second);
        for (const auto& resident : story.value().residents) {
            CAPTURE(resident.id);
            CHECK(story.value().greeting(resident.talk, {}) != nullptr);
            if (resident.clue)
                CHECK(story.value().greeting(*resident.clue, {}) != nullptr);
            if (!story.value().local)
                maps.insert(resident.map);
        }
    }
    CHECK(maps.size() == 15);
}
} // namespace
