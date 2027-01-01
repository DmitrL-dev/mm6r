#pragma once

#include "mm6r/app/controls.h"
#include "mm6r/app/story_text.h"
#include "mm6r/assets/actor_gesture.h"
#include "mm6r/assets/atmosphere.h"
#include "mm6r/data/house_table.h"
#include "mm6r/game/fixed_step.h"
#include "mm6r/game/settlement.h"
#include "mm6r/render/map_view.h"

#include <filesystem>
#include <map>
#include <memory>
#include <optional>

namespace mm6r::app {
class InGame;

// The room owns its view, clock and moving body. The actual party and map
// stay exactly where the player left them. Only the normal house event and
// explicit dialogue choices affect the persistent world.
class Visits {
public:
    Visits(InGame& play, const std::filesystem::path& directory);
    [[nodiscard]] std::unique_ptr<render::MapViewLoad> load();
    [[nodiscard]] std::optional<Vec3> wagonExit(Vec3 feet) const;
    [[nodiscard]] bool active() const { return m_room || m_journal; }
    [[nodiscard]] bool inRoom() const { return m_room && !m_journal; }
    [[nodiscard]] bool looking() const;
    [[nodiscard]] bool offersEntry(Vec3 direction) const;
    bool tryDoor(Vec3 direction, bool used);
    bool confirmedDoor(const game::World::OutdoorFace& hit);
    bool tryFocused(Vec3 direction);
    bool handle(const platform::Event& event);
    void update(float seconds);
    void draw(IVec2 viewport);
    void street(IVec2 viewport);

private:
    friend struct VisitCheck;
    struct Room {
        std::size_t door = 0;
        std::optional<game::Address> occupant;
        std::string name;
        game::BuildingRoom plan;
        assets::FurnishingRoom decor;
        render::RoomWindow window;
        [[nodiscard]] render::RoomWindow sideWindow() const;
        [[nodiscard]] std::string_view courtNote(u32 house, const assets::Atmosphere& air, float base,
                                                 float aspect) const;
        std::vector<Vec3> vertices;
        game::Collider collider;
        assets::AttentionTrack attention; // survives replacing the view when the room changes
        assets::PalmDrops drops;
        assets::FeatherFlight feather;
        std::unique_ptr<render::MapView> view;
        game::PartyBody body;
        game::FixedStep clock;
        render::Camera camera;
        std::optional<Vec3> clue;
        bool native = false;
        bool keeper = false;
        double time = 0, guideUntil = 5, lineStart = 0;
        render::ActorFocus focus;
        [[nodiscard]] Vec3 hostPosition() const { return {0, decor.size.y + 62, 1}; }
        [[nodiscard]] render::Camera dialogueCamera(IVec2 viewport, const game::StoryNode& node,
                                                    bool inspecting) const;
        [[nodiscard]] Vec3 portraitEye() const {
            // Keep the line of sight to the player on the opposite side
            // of the face from the object, even in a very long room.
            return {clue && clue->x < 0 ? 32.f : -32.f, decor.size.y - 103, 161};
        }
        float speaking = 0;
        float speechLength = 0;
        float damp = 0, frost = 0;
        double shock = -10;
    };

    enum class Target { None, Exit, Talk, Clue };
    struct Button {
        Vec2 at, size;
        int action = -1;
        bool contains(Vec2 p) const {
            return p.x >= at.x && p.y >= at.y && p.x < at.x + size.x && p.y < at.y + size.y;
        }
    };

    InGame& m_play;
    StoryText m_text;
    std::map<std::string, game::StoryText, std::less<>> m_labels;
    std::vector<game::Story> m_stories;
    game::Settlement m_town;
    std::unique_ptr<Room> m_room;
    const game::Conversation* m_talk = nullptr;
    const game::StoryNode* m_node = nullptr;
    const game::StoryText* m_weatherNote = nullptr;
    bool m_journal = false, m_russian = false, m_inspecting = false;
    bool m_observations = false, m_liveWeather = false, m_invited = false;
    std::size_t m_answer = 0;
    std::size_t m_page = 0, m_row = 0, m_top = 0;
    std::optional<game::Address> m_mark;
    std::vector<Button> m_buttons;
    std::vector<std::size_t> m_pages;
    float m_guideTime = 0;

    [[nodiscard]] const game::Story& story() const;
    [[nodiscard]] const game::StoryResident& resident() const;
    [[nodiscard]] std::string_view words(std::string_view key) const;
    [[nodiscard]] std::string_view weatherLine() const;
    [[nodiscard]] const game::StoryText* weatherNote() const;
    [[nodiscard]] std::string mapName(std::string_view file) const;
    [[nodiscard]] bool available() const;
    [[nodiscard]] Target target(Vec3 direction) const;
    [[nodiscard]] Vec3 pointed() const;
    [[nodiscard]] bool open(std::size_t index, const data::House* native);
    [[nodiscard]] bool furnish(Room& room);
    void resetInput();
    void leave(bool toService);
    void doorSound(bool entering);
    void use(Target at);
    void answer(std::size_t choice);
    void beginLine(bool fromWetPalms = false);
    void journal(bool open);
    void nextPage(int step);
    void select(int action);
    [[nodiscard]] std::vector<game::Address> leads() const;
    [[nodiscard]] bool input(const platform::Event& event);
    void panel(IVec2 viewport);
    void ledger(IVec2 viewport);
    [[nodiscard]] std::string observationCaption(IVec2 viewport, float base);
    void observationPage(IVec2 viewport);
    void hint(IVec2 viewport, std::string_view action);
    void threshold(IVec2 viewport);
    void toggle(IVec2 viewport, float unit);
    void paintScene(IVec2 viewport);
};
} // namespace mm6r::app
