#include "mm6r/app/in_game.h"

#include <algorithm>
#include <array>
#include <cmath>

#include "counter_action.h"
#include "local_weather.h"
#include "visits.h"

namespace mm6r::app {
namespace {
using Key = platform::Key;
using Type = platform::Event::Type;

// Share one effects channel between replies. A new choice or Escape
// cuts the previous action short, including a delayed splash or impact.
constexpr int kActionSound = -4;

void soundOfAction(audio::Mixer& mixer, const audio::SceneSounds* sounds, const game::StoryNode* line) {
    if (const auto cue = line ? actionCue(line->foley) : std::nullopt)
        (void)mixer.once(kActionSound, sounds ? sounds->action(*cue) : audio::foley(*cue));
    else
        mixer.stop(kActionSound);
}

std::size_t next(std::size_t index, int step, std::size_t size) {
    if (!size)
        return 0;
    return (index + (step < 0 ? size - 1 : 1)) % size;
}
} // namespace

const game::Story& Visits::story() const {
    return m_stories.at(m_room->occupant->story);
}

const game::StoryResident& Visits::resident() const {
    return story().residents.at(m_room->occupant->resident);
}

std::string_view Visits::weatherLine() const {
    return m_weatherNote ? std::string_view(m_weatherNote->in(m_russian)) : std::string_view{};
}

const game::StoryText* Visits::weatherNote() const {
    const auto& air = m_play.m_options.sky.atmosphere;
    if (!air.active || !m_room || !m_room->occupant || !m_node)
        return {};
    const auto& notes = resident().weather;
    const bool eclipse =
        assets::solarEclipse(air.sun, air.moon) > 0.28f || assets::lunarEclipse(air.sun, air.moon) > 0.28f;
    // A moderate shower can produce a bolt. By the time the room rattles
    // the flash has already faded, even if the party just crossed the sill.
    const bool rumble = m_play.m_localWeather && m_play.m_localWeather->thunderImpulse() > 0;
    // An observation can only offer context. It must never change a
    // greeting, a clue or the available decisions.
    const std::array<std::pair<bool, std::string_view>, 10> conditions{{
        {eclipse && air.cover < 0.72f, "eclipse"},
        {air.events.x > 0 || rumble || (air.weather.x > 0.65f && air.cover > 0.89f), "thunder"},
        {air.events.z > 0.34f, "aurora"},
        {air.events.w > 0.32f, "rainbow"},
        {air.weather.y > 0.15f, "snow"},
        {air.weather.z > 0.19f, "dust"},
        {air.weather.w > 0.19f, "fog"},
        {air.weather.x > 0.06f, "rain"},
        {air.sun.x > 0 && air.sun.z > -0.07f && air.sun.z < 0.18f, "dawn"},
        {air.sun.z < -0.14f && air.cover < 0.56f, "nightsky"},
    }};
    for (const auto& [present, name] : conditions) {
        if (!present)
            continue;
        // A resident may have a different memory of the same rain after
        // the investigation. A stronger phenomenon still comes first.
        if (const auto it = m_node->weather.find(name); it != m_node->weather.end())
            return &it->second;
        if (const auto found = notes.find(name); found != notes.end())
            return &found->second;
    }
    return {};
}

void Visits::resetInput() {
    // The journal can open and close on the street before the next world tick.
    m_play.playFootsteps(std::nullopt, m_room != nullptr);
    auto& controls = m_play.m_controls;
    controls.setKeys(controls.keys());
    (void)controls.takeAction();
    (void)controls.takeTrigger();
    (void)controls.takeAttack(0);
    (void)controls.takeCastCombat(0);
    (void)controls.takeCastNonCombat();
    (void)controls.takeYell();
    (void)controls.takeLook();
    (void)controls.takeTilt();
    m_play.m_characterStep = {};
    m_buttons.clear();
}

void Visits::leave(bool toService) {
    resetInput();
    m_talk = nullptr;
    m_node = nullptr;
    m_weatherNote = nullptr;
    m_inspecting = false;
    if (m_room && !toService) {
        if (m_room->native)
            m_play.m_world.leaveHouse();
        doorSound(false);
    }
    m_room.reset();
    if (m_play.m_localWeather)
        m_play.m_localWeather->applyExposure(m_play, false);
}

void Visits::use(Target at) {
    if (!m_room || m_node || m_journal || at == Target::None)
        return;
    if (at == Target::Exit || (at == Target::Talk && m_room->native)) {
        leave(at == Target::Talk);
        return;
    }
    if (!m_room->occupant || (at == Target::Clue && !resident().clue))
        return;
    m_inspecting = at == Target::Clue;
    m_talk = m_inspecting ? &*resident().clue : &resident().talk;
    m_node = story().greeting(*m_talk, m_play.m_world.storyFlags());
    if (!m_node) {
        m_talk = nullptr;
        m_inspecting = false;
        return;
    }
    m_answer = 0;
    resetInput();
    beginLine();
}

void Visits::beginLine(bool fromWetPalms) {
    auto& room = *m_room;
    // Closing an inspection (including Escape) also comes through here.
    // Only carry a temporary pose between replies of this inspection.
    const auto& flags = m_play.m_world.storyFlags();
    const auto state = story().state(resident(), flags);
    const auto phase =
        story().appearance(resident(), flags, m_inspecting ? m_node : nullptr, room.decor.phase);
    if (state != room.decor.state || phase != room.decor.phase) {
        const bool sameState = room.decor.state == state;
        const bool pulse = room.decor.phase != phase && !phase.empty();
        room.decor.state = state;
        room.decor.phase = phase;
        const bool posed = sameState && room.view->refreshClue(room.decor);
        if (!posed && !furnish(room)) {
            // The choice is already recorded. A fresh visit will rebuild from
            // those flags without replaying the action or a temporary pose.
            if (m_play.m_mixer)
                m_play.m_mixer->stop(kActionSound);
            leave(false);
            return;
        }
        if (pulse)
            room.shock = room.time;
    }
    using Hands = render::ActorFocus::Hands;
    const bool offering = room.focus.hands == Hands::Fists;
    room.focus.offeredFor = offering ? room.time - room.lineStart : 1.;
    room.focus.hands = Hands::Palms;
    if (m_node && !m_inspecting) {
        if (m_node->gesture == game::StoryGesture::Fists)
            room.focus.hands = Hands::Fists;
        else if (m_node->gesture == game::StoryGesture::RevealLeft)
            room.focus.hands = Hands::RevealLeft;
    }
    const bool lower = fromWetPalms && m_node && m_node->gesture == game::StoryGesture::None &&
                       m_node->look != game::StoryLook::Counter;
    room.focus.lowerAfter = lower ? room.time - room.lineStart : -1.;
    room.lineStart = room.time;
    if (!lower)
        room.drops = {};
    room.feather = {};
    if (m_play.m_mixer)
        soundOfAction(*m_play.m_mixer, m_play.m_sceneSounds.get(), m_node);
    // The speaker is still holding out both hands. Restarting the chest
    // motion halfway through a spoken phrase displaces both wrists.
    const bool carry = lower || (offering && room.focus.hands == Hands::RevealLeft);
    const float spoken = carry && room.speaking > 0 ? room.speechLength - room.speaking : 0.f;
    room.speaking = room.speechLength = 0;
    // Remember the observation in both languages. A flash or a language
    // switch can happen before the player has finished reading this line.
    m_weatherNote = !m_inspecting && m_node && m_node->when ? weatherNote() : nullptr;
    render::ActorFocus::Target target;
    if (m_node) {
        using assets::Attention;
        const auto sense = resident().attention;
        target.point = m_inspecting ? room.camera.position : room.portraitEye();
        switch (m_node->look) {
        case game::StoryLook::Player:
            target.mode = sense == game::StoryAttention::Sound  ? Attention::Ear
                          : sense == game::StoryAttention::Lips ? Attention::Lips
                                                                : Attention::Player;
            break;
        case game::StoryLook::Clue:
            if (room.clue) {
                target.point = *room.clue;
                target.mode = sense == game::StoryAttention::Sound ? Attention::Ear : Attention::Clue;
            }
            break;
        case game::StoryLook::Counter:
            if (const auto point = assets::counterFocus(room.decor)) {
                target.point = *point;
                target.mode = Attention::Clue;
            }
            break;
        case game::StoryLook::Away:
            target.mode = Attention::Away;
            break;
        case game::StoryLook::None:
            target = {};
            break;
        }
    }
    if (target != room.focus.to) {
        room.focus.to = target;
        room.focus.seconds = 0;
        ++room.focus.revision;
    }
    if (!m_node && !m_inspecting && room.clue)
        room.guideUntil = room.time + 6;
    if (m_inspecting || !m_node)
        return;
    const auto& line = m_node->text.in(m_russian);
    const auto letters = std::ranges::count_if(line, [](unsigned char c) { return (c & 0xc0) != 0x80; });
    room.speaking = std::clamp(static_cast<float>(letters) / 16, 1.0f, 15.0f);
    room.speechLength = spoken + room.speaking;
}

void Visits::answer(std::size_t choice) {
    if (!m_node || !m_room || !m_talk)
        return;
    auto& flags = m_play.m_world.storyFlags();
    const bool fromWetPalms = m_node->gesture == game::StoryGesture::WetLeft;
    const auto options = story().options(*m_node, flags);
    if (choice < options.size()) {
        m_node = story().choose(resident(), *m_talk, *m_node, choice, flags);
    } else if (!options.empty()) {
        return;
    } else {
        m_node = nullptr;
    }
    m_answer = 0;
    beginLine(fromWetPalms);
    if (!m_room)
        return;
    if (!m_node) {
        m_talk = nullptr;
        m_inspecting = false;
    }
    resetInput();
}

std::vector<game::Address> Visits::leads() const {
    std::vector<game::Address> result;
    if (m_page >= m_pages.size())
        return result;
    const auto s = m_pages[m_page];
    const auto& book = m_stories[s];
    for (std::size_t r = 0; r < book.residents.size(); ++r) {
        if (book.known(book.residents[r], m_play.m_world.storyFlags()))
            result.push_back({s, r});
    }
    return result;
}

void Visits::journal(bool show) {
    resetInput();
    m_journal = show;
    m_observations = false;
    m_guideTime = 0;
    if (show) {
        const auto list = leads();
        if (m_row >= list.size())
            m_top = m_row = 0;
    }
}

void Visits::nextPage(int step) {
    m_page = next(m_page, step, m_pages.size());
    m_top = m_row = 0;
    m_buttons.clear();
}

void Visits::select(int action) {
    if (action == -1) {
        if (m_journal)
            journal(false);
        else if (m_node) {
            m_node = nullptr;
            m_talk = nullptr;
            beginLine();
            if (!m_room)
                return;
            m_inspecting = false;
            resetInput();
        } else if (m_room)
            leave(false);
    } else if ((action == -2 || action == -7 || action == -8) && m_text.supportsCyrillic()) {
        // F2 toggles the language. Each language label selects it directly.
        const bool russian = action == -2 ? !m_russian : action == -8;
        if (russian == m_russian)
            return;
        m_russian = russian;
        if (m_room && m_room->occupant)
            m_room->name = resident().talk.name.in(m_russian);
        m_buttons.clear();
    } else if (action == -6 && m_journal) {
        m_observations = !m_observations;
        m_buttons.clear();
    } else if (m_journal && !m_observations) {
        if (action == -3 || action == -4) {
            nextPage(action == -3 ? -1 : 1);
            return;
        }
        const auto list = leads();
        if (action == -5 || (action >= 0 && static_cast<std::size_t>(action) == m_row)) {
            if (m_row >= list.size())
                return;
            if (m_mark == list[m_row])
                m_mark.reset();
            else
                m_mark = list[m_row];
        } else if (action >= 0 && static_cast<std::size_t>(action) < list.size()) {
            m_row = static_cast<std::size_t>(action);
        }
    } else if (m_node && action >= 0) {
        answer(static_cast<std::size_t>(action));
    }
}

bool Visits::input(const platform::Event& event) {
    const bool down = event.type == Type::KeyDown;
    // A key rebound to tilt or zoom can repeat through the world input
    // filter. One press must never choose an answer on the next line.
    if (down && event.repeat)
        return true;
    const auto key = down ? event.key : Key::Unknown;
    if (key == Key::Escape || (m_journal && m_play.m_controls.keys().localJournal.pressedBy(event))) {
        select(-1);
    } else if (m_journal && m_play.m_controls.keys().liveWeather.pressedBy(event)) {
        select(-6);
    } else if (key == Key::F2) {
        select(-2);
    } else if (event.type == Type::MouseDown && event.button == platform::MouseButton::Left) {
        // The next reply can put another choice or Goodbye directly under
        // the cursor. Keep a double click on the original line. Journal
        // entries still accept a second click to pin the selected address.
        if (m_node && event.clicks > 1)
            return true;
        const auto hit =
            std::ranges::find_if(m_buttons, [&](const Button& b) { return b.contains(m_play.m_pointer); });
        if (hit != m_buttons.end())
            select(hit->action);
    } else if (m_observations) {
        return true;
    } else if (m_journal && (key == Key::Left || key == Key::Right || key == Key::Tab)) {
        nextPage(key == Key::Left ? -1 : 1);
    } else if (key == Key::Up || key == Key::Down || (event.type == Type::MouseWheel && event.wheel.y != 0)) {
        const int step = (key == Key::Up || (event.type == Type::MouseWheel && event.wheel.y > 0)) ? -1 : 1;
        if (m_journal)
            m_row = next(m_row, step, leads().size());
        else
            m_answer = next(m_answer, step, story().options(*m_node, m_play.m_world.storyFlags()).size());
    } else if (key == Key::Enter || key == Key::Space) {
        select(m_journal ? -5 : static_cast<int>(m_answer));
    } else if (m_node && key >= Key::Digit1 && key <= Key::Digit4) {
        // Only Enter and Space confirm a line with no numbered replies.
        if (!story().options(*m_node, m_play.m_world.storyFlags()).empty())
            select(static_cast<int>(key) - static_cast<int>(Key::Digit1));
    }
    return true;
}

bool Visits::handle(const platform::Event& event) {
    auto& controls = m_play.m_controls;
    if (!active()) {
        if (!available() || m_play.m_world.house() || m_play.m_world.paused())
            return false;
        if (controls.keys().localJournal.pressedBy(event) && !m_pages.empty()) {
            journal(true);
            return true;
        }
        if (controls.keys().liveWeather.pressedBy(event)) {
            m_liveWeather = !m_liveWeather;
            return true;
        }
        return false;
    }
    if (m_journal || m_node) {
        controls.release(event);
        return input(event);
    }
    if (event.type == Type::KeyDown && event.key == Key::Escape) {
        leave(false);
        return true;
    }
    if (controls.keys().localJournal.pressedBy(event) && !m_pages.empty()) {
        journal(true);
        return true;
    }
    controls.handle(event);
    return true;
}
} // namespace mm6r::app
