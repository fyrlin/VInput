// Copyright (C) 2026 fyrlin
// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
// What a game adapter reports, and which picture each prompt in the game should show.
// No addresses and no game code: an adapter fills in GameState, or a fake does.
#include "kbm/input.hpp"
#include <initializer_list>
#include <map>
#include <string>
#include <vector>

namespace kbm {

// ---- Controller outputs and how actions reach them ------------------------------

enum class PadOutput : std::uint8_t {
    Cross, Circle, Square, Triangle, L1, R1, L2, R2, L3, R3, Up, Down, Left, Right, Options, Create, Touchpad,
    LeftStickUp, LeftStickDown, LeftStickLeft, LeftStickRight,
    RightStickUp, RightStickDown, RightStickLeft, RightStickRight,
    Count
};
inline constexpr std::size_t pad_output_count = static_cast<std::size_t>(PadOutput::Count);
constexpr std::size_t index(PadOutput o) { return static_cast<std::size_t>(o); }

// One or several at once: some actions need two buttons, such as both sticks pressed.
struct PadOutputs {
    std::bitset<pad_output_count> set;
    PadOutputs() = default;
    PadOutputs(PadOutput one) { add(one); }
    PadOutputs(std::initializer_list<PadOutput> all) { for (const auto o : all) add(o); }
    void add(PadOutput o) { if (index(o) < pad_output_count) set.set(index(o)); }
    [[nodiscard]] bool has(PadOutput o) const { return index(o) < pad_output_count && set[index(o)]; }
    [[nodiscard]] bool empty() const { return set.none(); }
};

// What mouse and wheel do in a minigame, apart from pressing buttons.
struct MinigameMotion {
    enum class Mouse : std::uint8_t { Nothing, StickPosition, StickSpeed };
    enum class Stick : std::uint8_t { Left, Right };
    Mouse mouse = Mouse::Nothing;
    Stick mouse_stick = Stick::Right;
    std::optional<Stick> wheel_turns{};  // the wheel turns this stick round and round
    bool turn_faster = false;          // a quarter turn for each notch instead of a twelfth
    bool split_triggers = false;       // it reads each trigger on its own
    bool new_press_each_repetition = false;  // let go of the triggers where the meter turns upwards
};
// For the minigames we know of, by the name an adapter should report. After TrueKeys, where the
// PC game was observed; the buttons on the console are not known. See docs/MINIGAMES.md.
const std::map<std::string, MinigameMotion, std::less<>>& minigame_motions();

// Which controller input the game expects for each action. Plain data, one row per
// context. The real values for the game are not known yet, so there is no default.
struct PadLayout {
    using Row = std::array<PadOutputs, action_count>;
    using Stick = MinigameMotion::Stick;

    std::array<Row, context_count> contexts{};
    std::map<std::string, Row, std::less<>> minigames;  // by the adapter's name for each one
    // Other buttons for some actions while a layer is open: R1 shoots in a car, but steps
    // through the stations in the radio menu. An action with a button only here does nothing
    // while the layer is closed.
    std::map<std::pair<Context, Layer>, Row> layers;
    std::map<std::string, MinigameMotion, std::less<>> motions = minigame_motions();
    std::optional<Stick> radial_stick = Stick::Right;  // follows an open radial menu
    std::optional<Stick> map_stick = Stick::Left;      // moves the map while it is dragged

    std::optional<Stick> wheel_scrolls;                // set while the phone is open in play: the wheel pushes this stick up and down
    bool wheel_steps = false;                          // the same for its lists of apps: each notch is a press of the D-pad up or down
    std::optional<Stick> menu_stick;                   // in menus the mouse turns what the right stick turns

    // The map has a ring in the middle instead of a pointer: the mouse steers it without holding
    // a button. Dragging still pulls the map itself, the other way.
    bool map_follows_mouse = false;

    // The mouse on a stick, where nothing turns the camera directly (GameLink::aim_in_use). How the
    // game answers the stick is in the settings: StickAimSettings.
    struct Camera { Stick stick = Stick::Right; };
    std::optional<Camera> camera{};
    // How long a button stays down at least, and up between two presses. A game at 30 frames
    // per second may look only every 33.3 ms, so a click of the wheel must last that long.
    Time shortest_press{0};

    PadOutputs& at(Context c, Action a) { return contexts.at(index(c)).at(index(a)); }
    PadOutputs& at(Context c, Layer l, Action a) { return layers[{c, l}].at(index(a)); }
    // Through a scope or binoculars the D-pad zooms. Without one, up would take out the phone.
    void scope(bool yes) {
        at(Context::Gameplay, Layer::Aim, Action::ZoomIn) = yes ? PadOutputs{PadOutput::Up} : PadOutputs{};
        at(Context::Gameplay, Layer::Aim, Action::ZoomOut) = yes ? PadOutputs{PadOutput::Down} : PadOutputs{};
    }
    // In a minigame without a row of its own, the general minigame row.
    [[nodiscard]] Row row(Context context, std::string_view minigame, const LayerSet& open = {}) const;
    // Whether an open menu uses the action's button for something else, so that it cannot act.
    [[nodiscard]] bool covered(Context context, const Row& row, const LayerSet& open, Action action) const;
    [[nodiscard]] bool in_layer(Context context, Layer layer, Action action) const;  // whether it has a button of its own there
    [[nodiscard]] MinigameMotion motion(Context context, std::string_view minigame) const;
    // Which stick the mouse moves. The camera counts as one, also when the mouse turns it directly.
    [[nodiscard]] std::optional<Stick> mouse_on(Context context, std::string_view minigame = {}) const;
};

// The buttons that stand for more than one action in a context. Pressing such a button may
// make the game do any of them, so a prompt for it needs to say which action it means.
struct SharedButton {
    PadOutput button;
    std::vector<Action> actions;
};
std::vector<SharedButton> shared_buttons(const PadLayout& layout, Context context, std::string_view minigame = {});

// The other way round: the key to show where the game shows a controller button and we do not
// know what the prompt is for. Any key that sends the button is right, whatever the game means by
// it: on foot both E and F press Triangle. So this names one that works for every meaning, a hold
// included, and nothing where there is none; the game's own picture stays there.
// `open`: a menu that is open, where keys mean something else. Follows the player's own keys.
std::array<std::optional<Binding>, pad_output_count> button_keys(const Config& config, const PadLayout& layout, Context context,
                                                                 std::optional<Layer> open = {});

// ---- What the game reports ------------------------------------------------------

struct GamePrompt {
    std::uint32_t id = 0;          // this prompt on the screen; stable while it is shown
    std::optional<Action> action;  // empty: we do not know what it stands for
    PadOutput button = PadOutput::Count;  // the controller icon the game wants to show
    Time hold{0};
    bool enabled = true;
};
// Observed: the game itself says so. Assumed: the player chose it, because the game does not
// say. Keyboard and mouse then work, but prompts keep the controller's icons.
enum class Origin : std::uint8_t { Observed, Assumed };

// An empty field means "unknown", never "no".
struct GameState {
    Time time{0};  // when it was observed, on the clock given to Input
    Origin origin = Origin::Observed;  // of the context
    bool by_hand = false;  // observed, but it applies now because the player ended their own choice
    std::optional<Context> context;
    std::optional<std::string> minigame;
    std::optional<bool> ads;
    Facts facts;
    std::optional<double> aim_scale;
    std::optional<Vec2> viewport;
    std::optional<std::vector<GamePrompt>> prompts;
};
class GameStateSource {
public:
    virtual ~GameStateSource() = default;
    virtual std::optional<GameState> poll(Time now) = 0;
};

// What to do while the game does not say what it is doing. By default nothing: no answer
// means a neutral controller. The player can choose a context instead, and has to change it
// by hand. Nothing here guesses.
// UntilObserved: the game's own answer wins and ends the choice, so that losing the game later
// means neutral again and not an old choice. UntilCleared: an override. It stays until the
// player ends it, also against a wrong answer from the game.
// Use it from the thread that polls.
class AssumableSource : public GameStateSource {
public:
    enum class Lasts : std::uint8_t { UntilObserved, UntilCleared };
    explicit AssumableSource(GameStateSource* observed = nullptr, Lasts lasts = Lasts::UntilObserved) : observed_(observed), lasts_(lasts) {}
    // `minigame` only counts in Context::Minigame. Empty context: stop.
    void assume(std::optional<Context> context, std::string minigame = {}) {
        ended_ = ended_ || (assumed_ && !context);
        back_ = !context && (back_ || assumed_);
        assumed_ = context;
        minigame_ = std::move(minigame);
    }
    [[nodiscard]] std::optional<Context> assumed() const { return assumed_; }
    std::optional<GameState> poll(Time now) override;
private:
    GameStateSource* observed_;
    Lasts lasts_;
    std::optional<Context> assumed_;
    std::string minigame_;
    bool back_ = false;   // the first observed context after a choice is a change by hand too
    bool ended_ = false;  // the next answer must say so, or the last one would count a while longer
};

inline constexpr Time game_state_lifetime = std::chrono::milliseconds(250);
bool is_fresh(const std::optional<GameState>& game, Time now);
// Passes on what is known. Unknown or old: aiming follows the aim key, the zoom factor
// returns to 1, and context and viewport stay as they were.
void apply_game_state(Input& input, const std::optional<GameState>& game, Time now);

// ---- Prompts in the game --------------------------------------------------------

// Why the game's own controller icon stays. For diagnostics, not for players.
enum class OriginalReason : std::uint8_t {
    None, ControllerActive, Unfocused, CaptureWaiting, NoGameState, ContextUnknown, ContextMismatch,
    ActionUnknown, ActionUnavailable, ButtonMismatch, DuplicateId, Unbound, PathTooLong,
    StateAssumed
};
std::string_view original_reason_id(OriginalReason reason);

struct PromptView {
    std::uint32_t id = 0;
    // One key that does it with a press. Empty: a display that can only show one key must
    // leave the game's controller icon alone.
    std::optional<Key> key;
    std::vector<PromptStep> path;  // the same as steps, at most two keys; empty: leave the icon
    OriginalReason reason = OriginalReason::None;
    std::optional<Action> action;
    PromptState state = PromptState::Idle;
    Time hold{0};
    double progress = 0;
    // Total for this prompt. Counts every tap, but of several holds between two updates only the last.
    std::uint32_t completions = 0;
};

// Chooses a key only when it is certain which action a prompt stands for and that the
// key performs it: a wrong key is worse than a controller icon. Progress belongs to one
// prompt on the screen, so a new prompt never inherits it from another. When several
// prompts share an action, none claims progress: we cannot tell which one is meant.
class PromptResolver {
public:
    std::vector<PromptView> update(const InputView& view, const PadLayout& layout,
                                   const std::optional<GameState>& game, Time now);
private:
    struct Tracked {
        Action action;
        PressMark seen;
        std::uint64_t press = 0;  // the one being held
        std::optional<Time> start{};
        bool counted = false;
        std::uint32_t completions = 0;
    };
    std::optional<std::pair<std::uint32_t, std::string>> scene_;  // which context, counted, and minigame
    std::uint64_t config_revision_ = 0;
    std::map<std::uint32_t, Tracked> tracked_;
};

}  // namespace kbm
