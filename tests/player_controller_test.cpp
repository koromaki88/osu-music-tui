#include "osu_player/player_controller.hpp"
#include "fake_audio_player.hpp"

#include <algorithm>
#include <chrono>
#include <iomanip>
#include <iostream>
#include <memory>
#include <numeric>
#include <sstream>
#include <stdexcept>
#include <string>
#include <utility>
#include <vector>

namespace {

using namespace std::chrono_literals;
using osu_player::PlayerState;
using osu_player::RepeatMode;

void check(const bool condition, const char* message)
{
    if (!condition) {
        throw std::runtime_error{std::string{"FAIL: "} + message};
    }
}

osu_player::Library make_library(const std::size_t size)
{
    std::vector<osu_player::Track> tracks;
    for (std::size_t index = 0; index < size; ++index) {
        std::ostringstream id;
        id << std::setw(5) << std::setfill('0') << index;
        osu_player::Track track;
        track.stable_id = id.str();
        track.beatmap_set_id = id.str();
        track.title = id.str();
        track.artist = "Artist";
        track.audio_hash = std::string(64, 'a');
        track.audio_path = "/fake/" + id.str();
        tracks.push_back(std::move(track));
    }
    return osu_player::Library{std::move(tracks)};
}

struct Fixture {
    FakeAudioPlayer* audio;
    osu_player::PlayerController controller;

    explicit Fixture(const std::size_t count)
        : Fixture{count, std::make_unique<FakeAudioPlayer>()} { }

    Fixture(const std::size_t count, std::unique_ptr<FakeAudioPlayer> backend)
        : audio{backend.get()}, controller{make_library(count), std::move(backend), 12345} { }

    std::string path(const std::size_t index) const
    {
        return controller.library().tracks()[index].audio_path.string();
    }

    void finish()
    {
        audio->finish_on_update = true;
        controller.update();
    }
};

void test_empty_and_bounds()
{
    Fixture empty{0};
    empty.controller.play();
    empty.controller.next();
    empty.controller.previous();
    empty.controller.pause();
    empty.controller.stop();
    empty.controller.seek(500ms);
    empty.controller.update();
    empty.controller.set_shuffle(true);
    empty.controller.set_repeat(RepeatMode::all);
    check(empty.controller.state() == PlayerState::empty && !empty.controller.current_index(),
          "empty queue stays empty under all transport commands");
    check(!empty.controller.current_track() && !empty.controller.duration(), "empty queue has no current media");
    check(empty.audio->attempts.empty(), "empty queue never asks backend to load");
    bool rejected = false;
    try {
        osu_player::PlayerController invalid{make_library(1), nullptr};
    } catch (const std::invalid_argument&) { rejected = true; }
    check(rejected, "a null backend is rejected");

    Fixture one{1};
    one.controller.play();
    rejected = false;
    try {
        one.controller.play_track(1);
    } catch (const std::out_of_range&) { rejected = true; }
    check(rejected && one.controller.state() == PlayerState::playing
          && one.controller.current_index() == 0, "invalid selection preserves playback");
}

void test_transport()
{
    Fixture fixture{3};
    auto& player = fixture.controller;
    player.play();
    check(player.current_index() == 0 && player.state() == PlayerState::playing, "play starts first track");
    check(player.current_track()->stable_id == "00000", "current track comes from owned library");
    player.play();
    check(fixture.audio->attempts.size() == 1, "play while playing is idempotent");
    player.pause();
    const auto updates = fixture.audio->update_calls;
    player.update();
    check(player.state() == PlayerState::paused && fixture.audio->update_calls == updates,
          "paused controller does not pump audio");
    player.seek(400ms);
    check(player.position() == 400ms, "seek delegates to backend");
    player.play();
    check(fixture.audio->attempts.size() == 1, "resume does not reload audio");
    player.set_volume(0.3F);
    check(player.volume() == 0.3F, "volume delegates to backend");
    player.stop();
    check(player.state() == PlayerState::stopped && player.position() == 0ms && player.current_index() == 0,
          "stop rewinds and retains selection");
    player.play();
    check(fixture.audio->attempts.size() == 2, "play after stop reloads from scratch");
    player.next();
    check(player.current_index() == 1, "next advances");
    player.previous();
    check(player.current_index() == 0, "previous returns to prior entry");
    player.previous();
    check(player.current_index() == 0, "previous at head restarts first entry without underflow");
    player.play_track(2);
    check(player.current_index() == 2, "explicit selection uses library index");
    player.stop();
    player.seek(200ms);
    check(player.state() == PlayerState::paused && player.position() == 200ms,
          "seeking a stopped track makes the target resumable");
}

void test_eof_and_repeat()
{
    Fixture fixture{2};
    auto& player = fixture.controller;
    player.play();
    fixture.finish();
    check(player.current_index() == 1, "EOF automatically advances");
    fixture.finish();
    check(player.state() == PlayerState::finished && player.current_index() == 1,
          "EOF at tail finishes without wrapping when repeat is off");
    const auto attempts = fixture.audio->attempts.size();
    player.update();
    check(fixture.audio->attempts.size() == attempts, "completed queue does not keep loading");
    player.play();
    check(player.current_index() == 0, "playing a completed queue starts from its beginning");
    player.set_repeat(RepeatMode::one);
    fixture.finish();
    check(player.current_index() == 0, "repeat-one restarts current track on EOF");
    player.next();
    check(player.current_index() == 1, "manual next ignores repeat-one");
    player.previous();
    check(player.current_index() == 0, "manual previous ignores repeat-one");
    player.set_repeat(RepeatMode::all);
    player.previous();
    check(player.current_index() == 1, "repeat-all wraps backwards");
    fixture.finish();
    check(player.current_index() == 0 && player.state() == PlayerState::playing,
          "repeat-all wraps forward on EOF");

    Fixture single{1};
    single.controller.set_repeat(RepeatMode::all);
    single.controller.play();
    single.finish();
    check(single.controller.current_index() == 0, "single-entry repeat-all wraps safely");
}

void test_shuffle()
{
    Fixture first{20};
    Fixture second{20};
    first.controller.set_shuffle(true);
    second.controller.set_shuffle(true);
    check(first.controller.queue() == second.controller.queue(), "shuffle is reproducible with an injected seed");
    auto sorted = first.controller.queue();
    std::ranges::sort(sorted);
    std::vector<std::size_t> canonical(20);
    std::iota(canonical.begin(), canonical.end(), std::size_t{0});
    check(sorted == canonical, "shuffle produces a permutation without omissions or duplicates");
    const auto order = first.controller.queue();
    first.controller.set_shuffle(true);
    check(first.controller.queue() == order, "enabling shuffle twice is idempotent");
    first.controller.play();
    check(first.controller.current_index() == order.front(), "play follows shuffled order");
    first.controller.next();
    first.controller.previous();
    check(first.controller.current_index() == order.front(), "previous follows actual shuffle history");
    for (std::size_t index = 1; index < order.size(); ++index) {
        first.controller.next();
        check(first.controller.current_index() == order[index], "manual next follows every shuffled queue entry");
    }
    first.controller.pause();
    for (std::size_t index = order.size() - 1; index > 0; --index) {
        first.controller.previous();
        check(first.controller.current_index() == order[index - 1], "manual previous retraces shuffled history");
        check(first.controller.state() == PlayerState::playing, "manual navigation starts playback from pause");
    }
    check(first.controller.queue() == order, "manual navigation does not reshuffle within a cycle");
    first.controller.play_track(order.back());
    first.controller.set_repeat(RepeatMode::all);
    first.controller.next();
    check(first.controller.current_index() != order.back(), "new shuffled cycle avoids immediate repeat at boundary");

    Fixture midway{20};
    midway.controller.play_track(3);
    const auto loads = midway.audio->attempts.size();
    midway.controller.set_shuffle(true);
    check(midway.controller.current_index() == 3 && midway.audio->attempts.size() == loads,
          "enabling shuffle does not reload or change current song");
    check(std::equal(midway.controller.queue().begin(), midway.controller.queue().begin() + 4,
                     canonical.begin()), "enabling shuffle preserves played prefix");
    midway.controller.set_shuffle(false);
    check(midway.controller.current_index() == 3 && midway.controller.queue() == canonical,
          "disabling shuffle restores canonical order while preserving song");
}

void test_scoped_queue()
{
    Fixture fixture{8};
    auto& player = fixture.controller;
    player.play_track(0);
    const auto before = player.queue();
    try { player.play_queue({5,5},5); check(false,"duplicate queue must fail"); }
    catch (const std::invalid_argument&) { }
    check(player.current_index()==0 && player.queue()==before, "invalid scope cannot alter playback");
    player.play_queue({6,2,4},6);
    check(player.queue()==std::vector<std::size_t>({6,2,4}), "playlist insertion order is canonical");
    player.next(); check(player.current_index()==2,"next remains within playlist");
    player.set_shuffle(true);
    player.next(); check(player.current_index()==4,"shuffle preserves current/history and remaining scope");
    player.previous(); check(player.current_index()==2,"previous follows scoped shuffle history");
    player.set_shuffle(false);
    check(player.queue()==std::vector<std::size_t>({6,2,4}) && player.current_index()==2,"shuffle off restores playlist order, not library order");
    player.set_repeat(RepeatMode::all);
    player.play_track(4); player.next(); check(player.current_index()==6,"repeat-all wraps within playlist");
    player.set_shuffle(true);
    player.play_queue({6,2,4},2);
    check(player.current_index()==2 && player.queue().front()==2,"explicit shuffled playlist starts selected track");
    player.replace_library(make_library(10));
    auto sorted=player.queue(); std::ranges::sort(sorted);
    check(sorted==std::vector<std::size_t>({2,4,6}),"refresh cannot append unrelated library entries to scoped queue");
    player.replace_library(make_library(3));
    check(player.queue()==std::vector<std::size_t>{2},"refresh removes absent playlist tracks safely");
    player.play_track(0);
    check(player.current_index()==0 && player.queue().size()==3,"explicit outside selection restores full library safely");
    player.play_queue({2},2);
    player.replace_library(make_library(2));
    check(player.queue().empty() && !player.current_index() && player.state()==PlayerState::empty,
        "removing all scoped tracks leaves an empty queue without autoplaying outsiders");
}

void test_load_play_and_runtime_failures()
{
    Fixture fixture{4};
    auto& player = fixture.controller;
    fixture.audio->bad_loads.insert(fixture.path(0));
    fixture.audio->bad_plays.insert(fixture.path(1));
    player.play();
    check(player.current_index() == 2, "load/play failures are skipped until a playable track is found");
    auto errors = player.take_errors();
    check(errors.tracks.size() == 2 && errors.tracks[0].stable_id == "00000", "failures retain track identity");
    check(player.take_errors().tracks.empty(), "taking errors drains the report");
    fixture.audio->bad_updates.insert(fixture.path(2));
    player.set_repeat(RepeatMode::one);
    player.update();
    check(player.current_index() == 3, "decoder failures advance even in repeat-one");
    fixture.audio->bad_updates.insert(fixture.path(3));
    player.update();
    check(player.state() == PlayerState::failed && !player.current_index(),
          "a runtime failure at queue tail leaves no fake current track");
    check(fixture.audio->state() != osu_player::PlaybackState::playing,
          "failed queue does not leave stale source audible");

    Fixture looping{3};
    looping.controller.set_repeat(RepeatMode::all);
    for (std::size_t index = 0; index < 3; ++index) {
        looping.audio->bad_updates.insert(looping.path(index));
    }
    looping.controller.play();
    for (int tick = 0; tick < 10; ++tick) {
        looping.controller.update();
    }
    check(looping.controller.state() == PlayerState::failed && looping.audio->attempts.size() == 3,
          "decode failures are remembered across repeat-all cycles, preventing retry storms");
    looping.audio->bad_updates.clear();
    looping.controller.play();
    check(looping.controller.state() == PlayerState::playing, "explicit play retries a failed session");
}

void test_large_broken_queue_and_error_bound()
{
    Fixture fixture{10'001};
    for (const auto& track : fixture.controller.library().tracks()) {
        fixture.audio->bad_loads.insert(track.audio_path.string());
    }
    fixture.controller.set_repeat(RepeatMode::all);
    fixture.controller.play();
    check(fixture.audio->attempts.size() == 10'001 && fixture.controller.state() == PlayerState::failed,
          "all-broken 10001-track queue terminates after one pass, not recursion");
    auto errors = fixture.controller.take_errors();
    check(errors.tracks.size() == 32 && errors.omitted == 10'001 - 32,
          "error buffering is bounded and reports omitted count");
    check(fixture.controller.take_errors().omitted == 0, "draining resets omitted count");
    fixture.audio->bad_loads.clear();
    fixture.controller.play_track(123);
    check(fixture.controller.current_index() == 123, "explicit selection retries a previously broken entry");
}

void test_directional_failure_skipping()
{
    Fixture fixture{4};
    fixture.audio->bad_loads.insert(fixture.path(1));
    fixture.controller.play_track(2);
    fixture.controller.previous();
    check(fixture.controller.current_index() == 0, "previous skips bad tracks backwards");
    fixture.audio->bad_loads.insert(fixture.path(3));
    fixture.controller.set_repeat(RepeatMode::all);
    fixture.controller.previous();
    check(fixture.controller.current_index() == 2, "backwards wrapping skips bad tail entries");
    fixture.controller.next();
    check(fixture.controller.current_index() == 0, "forward wrapping skips known bad entries");
    const auto state = fixture.controller.state();
    bool rejected = false;
    try {
        fixture.controller.set_volume(2.0F);
    } catch (const std::invalid_argument&) { rejected = true; }
    check(rejected && fixture.controller.state() == state, "invalid volume does not disturb playback state");
}

void test_seek_stop_and_resume_failures()
{
    Fixture fixture{3};
    auto& player = fixture.controller;
    player.play();
    player.pause();
    fixture.audio->bad_plays.insert(fixture.path(0));
    player.play();
    check(player.current_index() == 1, "resume failure advances to a playable track");
    fixture.audio->fail_seek = true;
    player.seek(500ms);
    check(player.current_index() == 2, "seek failure advances safely");
    fixture.audio->fail_stop = true;
    player.stop();
    check(player.state() == PlayerState::stopped && player.position() == 0ms,
          "stop failure still pauses output and displays stopped state");
    fixture.audio->fail_stop = false;
    player.play();
    check(player.current_index() == 2, "play reloads selected track after stop failure");

    Fixture paused{2};
    paused.controller.play();
    paused.controller.pause();
    paused.audio->fail_seek = true;
    paused.controller.seek(100ms);
    check(paused.controller.current_index() == 1 && paused.controller.state() == PlayerState::paused,
          "seek failure while paused must not unexpectedly start audible playback");
    check(paused.audio->play_calls == 1, "paused seek recovery never briefly starts the replacement");
}

void test_output_failure_is_not_a_bad_track()
{
    Fixture fixture{100};
    fixture.audio->fail_output_load = true;
    bool rejected = false;
    try {
        fixture.controller.play();
    } catch (const osu_player::AudioOutputError&) { rejected = true; }
    check(rejected && fixture.audio->attempts.size() == 1,
          "device failure aborts immediately rather than scanning all tracks");
    check(fixture.controller.state() == PlayerState::failed && !fixture.controller.current_index(),
          "device failure clears current selection and reports failed state");
    check(fixture.controller.take_errors().tracks.empty(), "device errors are not mislabeled as bad tracks");
    fixture.audio->fail_output_load = false;
    fixture.controller.play();
    fixture.audio->fail_output_update = true;
    rejected = false;
    try {
        fixture.controller.update();
    } catch (const osu_player::AudioOutputError&) { rejected = true; }
    check(rejected && fixture.controller.state() == PlayerState::failed
          && fixture.audio->state() != osu_player::PlaybackState::playing,
          "device failure during output stops the session");
}

void test_library_refresh()
{
    Fixture fixture{4};
    auto& player = fixture.controller;
    player.play_track(2);
    player.seek(450ms);
    player.set_volume(0.25F);
    player.set_repeat(RepeatMode::all);
    auto tracks = make_library(5).tracks();
    tracks[2].title = "! new metadata"; // Sorts the current ID to row zero.
    player.replace_library(osu_player::Library{tracks});
    check(player.current_index() == 0 && player.current_track()->stable_id == "00002",
          "refresh remaps current selection by stable ID, not sorted index");
    check(player.state() == PlayerState::playing && player.position() == 450ms &&
          fixture.audio->attempts.size() == 1 && fixture.audio->play_calls == 1,
          "surviving stream is not reloaded, paused, rewound, or restarted");
    check(player.volume() == 0.25F && player.repeat() == RepeatMode::all,
          "refresh preserves playback preferences");
    player.pause();
    player.replace_library(make_library(10'001));
    check(player.current_index() == 2 && player.state() == PlayerState::paused && player.position() == 450ms,
          "large refresh retains paused state and position");
    player.set_shuffle(true);
    const auto old_queue = player.queue();
    player.replace_library(make_library(10'003));
    check(std::equal(old_queue.begin(), old_queue.end(), player.queue().begin()) &&
          player.queue().size() == 10'003 && player.current_index() == 2,
          "shuffle refresh preserves surviving queue order and appends new entries");
    auto removed = make_library(10).tracks();
    removed.erase(removed.begin() + 2);
    player.play();
    player.replace_library(osu_player::Library{removed});
    check(!player.current_index() && player.state() == PlayerState::stopped &&
          fixture.audio->state() != osu_player::PlaybackState::playing,
          "removing current track pauses without autoplaying another");
    player.play_track(0);
    auto changed_hash = player.library().tracks();
    changed_hash[0].audio_hash = std::string(64, 'b');
    player.replace_library(osu_player::Library{changed_hash});
    check(!player.current_index() && player.state() == PlayerState::stopped,
          "same ID with changed audio hash must not inherit the old stream");
    player.replace_library(osu_player::Library{});
    check(player.queue().empty() && player.state() == PlayerState::empty, "empty refresh clears queue safely");
    player.replace_library(make_library(2));
    check(player.state() == PlayerState::stopped && !player.current_index(), "nonempty refresh never autoplays");
}

void test_mute()
{
    Fixture fixture{3};
    auto& player = fixture.controller;
    player.set_volume(0.3F);
    player.play();
    const auto session = player.playback_snapshot()->session_id;
    const auto queue = player.queue();
    (void)player.take_playback_events();
    player.set_muted(true);
    check(player.muted() && player.volume() == 0.3F && fixture.audio->volume() == 0.0F, "mute preserves selected volume but silences backend");
    check(player.state() == PlayerState::playing && player.queue() == queue &&
        player.playback_snapshot()->session_id == session && player.take_playback_events().events.empty(), "mute leaves transport and listening session unchanged");
    player.set_volume(0.5F);
    check(player.volume() == 0.5F && fixture.audio->volume() == 0.0F, "changing volume while muted keeps output silent");
    bool rejected{};
    try { player.set_volume(2.0F); } catch (const std::invalid_argument&) { rejected = true; }
    check(rejected && player.volume() == 0.5F && player.muted(), "invalid volume rejected even while muted");
    player.next();
    player.replace_library(make_library(3));
    check(player.muted() && fixture.audio->volume() == 0.0F, "track changes and refresh retain mute");
    player.pause();
    player.set_muted(false);
    check(!player.muted() && fixture.audio->volume() == 0.5F && player.state() == PlayerState::paused, "unmute restores volume without resuming");
    player.set_volume(0.0F);
    player.set_muted(true); player.set_muted(false);
    check(player.volume() == 0.0F && fixture.audio->volume() == 0.0F, "unmute never invents volume when chosen level is zero");
}

void test_duplicate_toggle(const bool metadata_match = false)
{
    Fixture fixture{4};
    auto& player = fixture.controller;
    auto tracks = make_library(4).tracks();
    tracks[2].audio_hash = std::string(64, 'b');
    tracks[3].audio_hash = std::string(64, 'c');
    if (metadata_match) {
        tracks[1].audio_hash = std::string(64, 'd');
        tracks[1].title = tracks[0].title;
        tracks[1].artist = "ARTIST";
    }
    player.replace_library(osu_player::Library{tracks});
    player.play_track(1);
    player.seek(500ms);
    player.pause();
    const auto session = player.playback_snapshot()->session_id;
    const auto loads = fixture.audio->attempts.size();
    (void)player.take_playback_events();
    player.set_hide_duplicates(true);
    check(player.queue() == std::vector<std::size_t>({1,2,3}), "current duplicate is retained instead of first representative");
    check(player.current_index() == 1 && player.position() == 500ms && player.state() == PlayerState::paused &&
        fixture.audio->attempts.size() == loads && player.playback_snapshot()->session_id == session &&
        player.take_playback_events().events.empty(), "toggle preserves decoder, cursor, time, pause and listening identity");
    player.set_hide_duplicates(false);
    check(player.queue() == std::vector<std::size_t>({0,1,2,3}) && player.current_index() == 1, "show all restores canonical queue without restarting");
    player.set_shuffle(true);
    const auto shuffled = player.queue();
    player.set_hide_duplicates(true);
    auto expected = shuffled;
    std::erase(expected, std::size_t{0});
    check(player.queue() == expected, "dedup retains surviving shuffle/history order");
    player.set_hide_duplicates(false);
    check(player.queue().size() == 4 && std::equal(expected.begin(), expected.end(), player.queue().begin()), "restored duplicates append to shuffled queue");
    player.set_shuffle(false);
    player.play_queue({3,1,0}, 1);
    player.set_hide_duplicates(true);
    check(player.queue() == std::vector<std::size_t>({3,1}), "subset duplicate filtering keeps playlist order and current");
    player.replace_library(osu_player::Library{tracks});
    check(player.queue() == std::vector<std::size_t>({3,1}) && player.current_index() == 1, "refresh keeps hidden mode and restricted queue");
    player.set_hide_duplicates(false);
    check(player.queue() == std::vector<std::size_t>({3,1,0}), "subset restore uses original snapshot, not library or edited list");
    player.set_hide_duplicates(true);
    player.play_queue({0,1,2}, 0);
    check(player.queue() == std::vector<std::size_t>({0,2}), "new queue observes enabled duplicate filtering");
    player.next();
    check(player.current_index() == 2, "next skips identical audio");
    player.set_hide_duplicates(false);
    check(player.queue() == std::vector<std::size_t>({0,1,2}), "new queue retains full membership for restore");
    Fixture empty{0};
    empty.controller.set_hide_duplicates(true); empty.controller.set_hide_duplicates(false);
    check(empty.controller.queue().empty() && !empty.controller.current_index(), "toggle handles empty library");
}

}  // namespace

int main()
{
    try {
        test_empty_and_bounds();
        test_transport();
        test_mute();
        test_duplicate_toggle();
        test_duplicate_toggle(true);
        test_eof_and_repeat();
        test_shuffle();
        test_scoped_queue();
        test_load_play_and_runtime_failures();
        test_large_broken_queue_and_error_bound();
        test_directional_failure_skipping();
        test_seek_stop_and_resume_failures();
        test_output_failure_is_not_a_bad_track();
        test_library_refresh();
        std::cout << "all player controller tests passed\n";
        return 0;
    } catch (const std::exception& error) {
        std::cerr << error.what() << '\n';
        return 1;
    }
}
