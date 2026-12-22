#include "online_session.h"

#include "game_runtime.h"
#include "hostwin.h"
#include "lf2_log.h"
#include "lobby_list.h"
#include "main_loop.h"
#include "options.h"
#include "packet.h"
#include "paths.h"
#include "rmlui.h"
#include "script.h"
#include "session_inputs.h"
#include "start_state.h"
#include "startup_init.h"
#include "view_width.h"

#include <lucent/content.h>
#include <lucent/p2p/connector.h>
#include <lucent/p2p/crypto.h>
#include <lucent/p2p/http_directory.h>
#include <lucent/p2p/nostr_directory.h>
#include <lucent/p2p/reliable_link.h>
#include <lucent/platform.h>
#include <lucent/rollback/session.h>
#include <lucent/worker.h>

#include <algorithm>
#include <array>
#include <chrono>
#include <cstring>
#include <memory>
#include <optional>
#include <stdexcept>
#include <string>
#include <string_view>
#include <type_traits>
#include <vector>

namespace lf2::netplay {
namespace {

using namespace std::chrono_literals;
using lucent::p2p::Connector;
using lucent::p2p::Role;

constexpr lucent::p2p::CodePrefixes kPrefixes{"LF2", "LFR"};
constexpr std::string_view kKeyLabel = "lf2-online";
constexpr std::string_view kSessionPurpose = "lf2-session";
constexpr std::string_view kDirectoryGame = "lf2";
// A friend is asked to pass the reply on by hand only once the relays have had this long.
constexpr auto kRelaysTakeReplyWithin = 12s;
constexpr std::uint8_t kHelloKind = 1;
constexpr std::uint8_t kRollbackKind = 3;
constexpr std::uint8_t kSyncKind = 4;
constexpr std::size_t kRollbackMessageBytes = 4096;
constexpr std::size_t kSyncMessageBytes = 256;
// A final hash is logged this often, for a check that both peers played the same frames.
constexpr std::int64_t kHashReportFrames = 60;

// What both say before play. Neither ever sends the other its memory.
enum class SyncStep : std::uint8_t {
    // This game is back at its start; its state hash.
    Ready = 1,
    // Why the session cannot start.
    Refuse = 2,
};

lucent::p2p::LinkCaps link_caps()
{
    lucent::p2p::LinkCaps caps{};
    caps[kHelloKind] = LF2_NETPLAY_HELLO_BYTES;
    caps[kRollbackKind] = kRollbackMessageBytes;
    caps[kSyncKind] = kSyncMessageBytes;
    return caps;
}

class Writer {
  public:
    explicit Writer(SyncStep step)
    {
        out_.push_back(static_cast<char>(step));
    }
    template <typename T> void put(const T &value)
    {
        static_assert(std::is_trivially_copyable_v<T>);
        out_.append(reinterpret_cast<const char *>(&value), sizeof value);
    }
    void put_bytes(std::span<const std::uint8_t> bytes)
    {
        out_.append(reinterpret_cast<const char *>(bytes.data()), bytes.size());
    }
    [[nodiscard]] const std::string &body() const noexcept
    {
        return out_;
    }

  private:
    std::string out_;
};

class Reader {
  public:
    explicit Reader(std::string_view in) : in_(in)
    {
    }
    template <typename T> bool get(T &value)
    {
        static_assert(std::is_trivially_copyable_v<T>);
        if (in_.size() - at_ < sizeof value) {
            return false;
        }
        std::memcpy(&value, in_.data() + at_, sizeof value);
        at_ += sizeof value;
        return true;
    }

  private:
    std::string_view in_;
    std::size_t at_ = 0;
};

std::string encode(const Lf2NetplayHello &hello)
{
    std::array<std::uint8_t, LF2_NETPLAY_HELLO_BYTES> bytes{};
    const std::size_t size = lf2_netplay_hello_encode(&hello, bytes.data(), bytes.size());
    return {reinterpret_cast<const char *>(bytes.data()), size};
}

std::string connector_problem(Connector::Failure failure)
{
    switch (failure) {
    case Connector::Failure::Unreachable:
        return "Your two networks do not let each other in. One of you: try another network, such as a phone hotspot";
    case Connector::Failure::Lapsed: return "The code ran out before anyone came";
    case Connector::Failure::NoNetwork: return "No network";
    case Connector::Failure::None: break;
    }
    return "The meeting failed";
}

std::string code_problem(lucent::p2p::CodeProblem problem)
{
    switch (problem) {
    case lucent::p2p::CodeProblem::Empty: return "Copy a code first";
    case lucent::p2p::CodeProblem::Unknown: return "Not a Little Fighter 2 code";
    case lucent::p2p::CodeProblem::WrongKind: return "That is an invite; paste the friend's reply instead";
    case lucent::p2p::CodeProblem::Damaged: return "A letter is wrong or missing";
    case lucent::p2p::CodeProblem::Version: return "The code is from another version";
    case lucent::p2p::CodeProblem::OtherInvite: return "A reply to another invite";
    }
    return "Not a code";
}

// The Nostr relays that list games and carry a friend's reply; empty when the player wants none.
std::vector<std::string> relays()
{
    if (!opt_nostr_lobbies()) {
        return {};
    }
    const char *configured = opt_nostr_relays();
    if (!configured || !*configured) {
        return {lucent::p2p::kDefaultNostrRelays.begin(), lucent::p2p::kDefaultNostrRelays.end()};
    }
    std::vector<std::string> list;
    for (std::string_view left{configured}; !left.empty();) {
        const std::size_t comma = std::min(left.find(','), left.size());
        if (comma > 0) {
            list.emplace_back(left.substr(0, comma));
        }
        left.remove_prefix(std::min(comma + 1, left.size()));
    }
    return list;
}

// Ends a meeting on a thread of its own: a relay may keep the connector waiting a few seconds,
// and the game does not wait with it.
void retire(std::unique_ptr<Connector> connector)
{
    static lucent::Worker retiring;
    if (connector) {
        retiring = lucent::Worker{[done = std::move(connector)](const lucent::StopToken &) mutable { done.reset(); }};
    }
}

std::vector<std::unique_ptr<lucent::p2p::Directory>> directories()
{
    std::vector<std::unique_ptr<lucent::p2p::Directory>> list;
    const std::string game{kDirectoryGame};
    if (const char *server = opt_lobby_server(); server && *server) {
        try {
            list.push_back(std::make_unique<lucent::p2p::HttpDirectory>(game, server, lucent::p2p::TlsTrust{}));
        } catch (const std::invalid_argument &problem) {
            lf2_log_writef(LF2_LOG_WARNING, "lobby", "the lobby server %s is not usable: %s", server, problem.what());
        }
    }
    if (std::vector<std::string> urls = relays(); !urls.empty()) {
        list.push_back(std::make_unique<lucent::p2p::NostrDirectory>(game, std::move(urls), lucent::p2p::TlsTrust{}));
    }
    return list;
}

std::string hex(std::span<const std::uint8_t> bytes)
{
    static constexpr std::string_view kDigits = "0123456789abcdef";
    std::string out;
    for (const std::uint8_t byte : bytes) {
        out.push_back(kDigits[byte >> 4U]);
        out.push_back(kDigits[byte & 15U]);
    }
    return out;
}

// This game as it loaded, taken once by `lf2_online_game_loaded`.
std::optional<StartState> loaded;

const StartState &game_start()
{
    return loaded.value();
}

// A peer's words for this player's screen: short, and plain text whatever it sent.
std::string peer_reason(std::string_view text)
{
    std::string reason{"The other player's game refused: "};
    for (const char letter : text.substr(0, 80)) {
        const bool plain = (letter >= 'a' && letter <= 'z') || (letter >= 'A' && letter <= 'Z') ||
                           (letter >= '0' && letter <= '9') ||
                           std::string_view{" .,'-"}.find(letter) != std::string_view::npos;
        reason.push_back(plain ? letter : '?');
    }
    return reason;
}

// One attempt, from the code to the end of play: the meeting, the hello, both
// games going back to their start, then every frame through the rollback engine.
class Attempt {
  public:
    // `start` outlives the attempt.
    Attempt(const StartState &start, const lucent::content::Sha256 &executable, const lucent::content::Sha256 &port,
            std::unique_ptr<Connector> connector, bool host)
        : start_{&start}, executable_{executable}, port_{port}, connector_{std::move(connector)}, host_{host}
    {
    }
    ~Attempt()
    {
        if (link_ || failed_) {
            play_alone();
        }
        retire(std::move(connector_));
    }
    Attempt(const Attempt &) = delete;
    Attempt &operator=(const Attempt &) = delete;
    Attempt(Attempt &&) = delete;
    Attempt &operator=(Attempt &&) = delete;

    [[nodiscard]] OnlineView view() const
    {
        OnlineView view;
        view.host = host_;
        view.problem = problem_;
        if (failed_) {
            view.stage = OnlineView::Stage::Failed;
        } else if (session_) {
            view.stage = OnlineView::Stage::Playing;
        } else if (link_) {
            view.stage = OnlineView::Stage::Syncing;
        } else {
            const Connector::View meeting = connector_->view();
            view.code = meeting.code;
            switch (meeting.step) {
            case Connector::Step::Gathering: view.stage = OnlineView::Stage::Starting; break;
            case Connector::Step::Replying:
                view.stage = by_hand(meeting) ? OnlineView::Stage::Replying : OnlineView::Stage::Joining;
                if (!by_hand(meeting)) {
                    view.code.clear();
                }
                break;
            default: view.stage = host_ ? OnlineView::Stage::Inviting : OnlineView::Stage::Joining; break;
            }
        }
        return view;
    }

    // The host's code while nobody has arrived.
    [[nodiscard]] std::string invite() const
    {
        if (!host_ || link_ || failed_) {
            return {};
        }
        const Connector::View meeting = connector_->view();
        return meeting.step == Connector::Step::Inviting ? meeting.code : std::string{};
    }

    // A host still meeting takes a friend's reply.
    [[nodiscard]] bool takes_reply() const noexcept
    {
        return host_ && !link_ && !failed_;
    }
    std::optional<lucent::p2p::CodeProblem> reply(std::string_view code)
    {
        return connector_->reply(code);
    }

    [[nodiscard]] bool holding() const noexcept
    {
        return link_ && !session_ && !failed_;
    }
    [[nodiscard]] bool playing() const noexcept
    {
        return session_ != nullptr;
    }

    // Between frames, while the game runs or holds.
    void poll()
    {
        if (failed_) {
            return;
        }
        if (!link_) {
            meet();
            return;
        }
        if (holding()) {
            hostwin_pump();
        }
        pump(holding() ? 1ms : 0ms);
    }

    // One logic frame of the session, waiting while the peer is too far behind. false on quit.
    bool advance()
    {
        for (;;) {
            if (!pump(0ms)) {
                return end_play();
            }
            hostwin_pump();
            const std::uint8_t local = input_sample_local() & 0x7fU;
            const lucent::rollback::Status status = session_->tick(std::span<const std::uint8_t>{&local, 1});
            link().send(kRollbackKind, session_->message_for(0));
            if (runtime_->quit()) {
                return false;
            }
            if (status == lucent::rollback::Status::Desynced) {
                lf2_log_writef(LF2_LOG_ERROR, "online", "desync at frame %lld; the session is over",
                               static_cast<long long>(session_->desync_frame().value_or(-1)));
                fail("The two games went out of step");
                return end_play();
            }
            if (status == lucent::rollback::Status::Advanced) {
                report_hashes();
                return true;
            }
            if (!pump(1ms)) {
                return end_play();
            }
        }
    }

  private:
    // Whether the friend must pass the reply on: no relay took it in time.
    [[nodiscard]] bool by_hand(const Connector::View &meeting) const
    {
        return !meeting.reply_left && std::chrono::steady_clock::now() >= by_hand_at_;
    }

    void meet()
    {
        const Connector::View meeting = connector_->view();
        if (meeting.step == Connector::Step::Failed) {
            fail(connector_problem(meeting.failure));
            return;
        }
        // The code itself admits a player, so no log holds it.
        if (!meeting.code.empty() && meeting.code != shown_code_) {
            shown_code_ = meeting.code;
            const bool replying = meeting.step == Connector::Step::Replying;
            if (replying && !relays().empty()) {
                by_hand_at_ = std::chrono::steady_clock::now() + kRelaysTakeReplyWithin;
            }
            lf2_log_writef(LF2_LOG_INFO, "online", "the %s code is ready", replying ? "reply" : "invite");
        }
        if (meeting.step == Connector::Step::Connected) {
            connect();
        }
    }

    void connect()
    {
        connection_ = connector_->take();
        retire(std::move(connector_));
        const Role own = connection_->role;
        const Role other = own == Role::Host ? Role::Friend : Role::Host;
        send_key_ = connection_->keys.key(lucent::p2p::kLinkPurpose, own);
        receive_key_ = connection_->keys.key(lucent::p2p::kLinkPurpose, other);
        link_.emplace(*connection_->path, connection_->peer, lucent::p2p::LinkKeys{send_key_, receive_key_},
                      link_caps());
        const lucent::p2p::crypto::Bytes session = connection_->keys.key(kSessionPurpose, Role::Host);
        std::copy_n(session.begin(), session_id_.size(), session_id_.begin());
        lf2_log_writef(LF2_LOG_INFO, "online", "connected as %s, player slot %d", host_ ? "host" : "friend",
                       host_ ? 0 : 1);
        // From here the guest takes no input of its own.
        if (rmlui_active()) {
            pause_menu_close();
        }
        hostwin_set_input_mode(HOST_INPUT_WITHHELD);
        Lf2NetplayHello hello{};
        std::copy(session_id_.begin(), session_id_.end(), hello.session_id);
        std::copy(executable_.begin(), executable_.end(), hello.executable_sha256);
        std::copy(port_.begin(), port_.end(), hello.port_sha256);
        view_width_ = hostwin_view_width();
        hello.view_width = static_cast<std::uint16_t>(view_width_);
        link().send(kHelloKind, encode(hello));
    }

    // false once the link is gone.
    bool pump(std::chrono::milliseconds wait)
    {
        link().pump(wait);
        while (std::optional<lucent::p2p::LinkMessage> message = link().take()) {
            take(*message);
            if (failed_) {
                return false;
            }
        }
        if (link().broken() || link().silent()) {
            lf2_log_write(LF2_LOG_ERROR, "online", "the peer's link broke or went silent; the session is over");
            fail("The other player's connection went quiet");
            return false;
        }
        return true;
    }

    void take(const lucent::p2p::LinkMessage &message)
    {
        if (message.kind == kRollbackKind) {
            if (session_) {
                session_->receive(0, message.body);
            }
            return;
        }
        if (message.kind == kSyncKind) {
            take_sync(message.body);
            return;
        }
        Lf2NetplayHello hello{};
        if (message.kind != kHelloKind ||
            !lf2_netplay_hello_decode(reinterpret_cast<const std::uint8_t *>(message.body.data()), message.body.size(),
                                      &hello)) {
            lf2_log_write(LF2_LOG_ERROR, "online", "the peer sent a malformed message; ignoring it");
            return;
        }
        take_hello(hello);
    }

    void take_hello(const Lf2NetplayHello &hello)
    {
        if (entered_) {
            lf2_log_write(LF2_LOG_ERROR, "online", "the peer said hello twice; ignoring it");
            return;
        }
        if (!std::equal(session_id_.begin(), session_id_.end(), hello.session_id)) {
            lf2_log_write(LF2_LOG_ERROR, "online", "the peer's hello names another session; refusing it");
            return;
        }
        if (!std::equal(executable_.begin(), executable_.end(), hello.executable_sha256)) {
            refuse("The other player runs a different lf2.exe");
            return;
        }
        if (!std::equal(port_.begin(), port_.end(), hello.port_sha256)) {
            refuse("The other player runs a different version of this port");
            return;
        }
        lf2_log_write(LF2_LOG_INFO, "online", "the peer runs the same lf2.exe");
        // Neither player sees more of the stage than the other.
        if (hostwin_hold_view_width(std::min<int>(view_width_, hello.view_width)) == 0) {
            refuse("The other player's window does not fit");
            return;
        }
        lf2_paths_hold_writes(1);
        start_->enter(session_seed());
        entered_ = true;
        state_ = RollbackState::start();
        if (!state_) {
            refuse("Online play cannot run on this platform");
            return;
        }
        Writer out{SyncStep::Ready};
        out.put(state_->hash());
        link().send(kSyncKind, out.body());
    }

    // Both derive it from the session's keys, so each match has its own random numbers.
    [[nodiscard]] std::uint32_t session_seed() const
    {
        std::uint32_t seed = 0;
        for (std::size_t i = 0; i < sizeof seed; ++i) {
            seed = seed << 8U | session_id_.at(i);
        }
        return seed;
    }

    void take_sync(std::string_view body)
    {
        if (body.empty() || session_) {
            lf2_log_write(LF2_LOG_ERROR, "online", "the peer sent a sync message out of turn; ignoring it");
            return;
        }
        Reader in{body.substr(1)};
        switch (static_cast<SyncStep>(body.front())) {
        case SyncStep::Ready: take_ready(in); break;
        case SyncStep::Refuse: fail(peer_reason(body.substr(1))); break;
        default: lf2_log_write(LF2_LOG_ERROR, "online", "the peer sent an unknown sync step; ignoring it"); break;
        }
    }

    void take_ready(Reader &in)
    {
        std::uint64_t theirs = 0;
        if (!state_ || !in.get(theirs)) {
            refuse("The other player's start did not read");
            return;
        }
        const std::uint64_t ours = state_->hash();
        if (theirs != ours) {
            lf2_log_writef(LF2_LOG_ERROR, "online", "the peer starts from %016llx, not %016llx",
                           static_cast<unsigned long long>(theirs), static_cast<unsigned long long>(ours));
            refuse("The two games have different files");
            return;
        }
        start_play();
    }

    void start_play()
    {
        runtime_ = std::make_unique<GameRuntime>(std::move(state_));
        lucent::rollback::Config config;
        config.slots = 2;
        config.input_bytes = 1;
        config.local_slots = {host_ ? 0 : 1};
        config.max_rollback = RollbackState::kSlots - 1;
        session_ = std::make_unique<lucent::rollback::Session>(config, *runtime_, 1);
        lf2_log_write(LF2_LOG_INFO, "online", "playing through the rollback engine");
        script_observe_session();
    }

    // The host's devices, window and files drive the game again.
    void play_alone()
    {
        if (entered_) {
            entered_ = false;
            startup_frontend_load_controls();
        }
        lf2_paths_hold_writes(0);
        hostwin_hold_view_width(0);
        hostwin_set_input_mode(HOST_INPUT_LIVE);
    }

    // The session is over; the game goes on alone from where it is.
    bool end_play()
    {
        session_.reset();
        runtime_.reset();
        play_alone();
        return main_loop_advance() != 0;
    }

    void refuse(const std::string &why)
    {
        if (link_ && !failed_) {
            Writer out{SyncStep::Refuse};
            out.put_bytes({reinterpret_cast<const std::uint8_t *>(why.data()), why.size()});
            link().send(kSyncKind, out.body());
            link().pump(0ms);
        }
        fail(why);
    }

    void fail(const std::string &why)
    {
        if (failed_) {
            return;
        }
        failed_ = true;
        problem_ = why;
        lf2_log_writef(LF2_LOG_ERROR, "online", "the session ended: %s", why.c_str());
        if (!session_) {
            state_.reset();
            play_alone();
        }
    }

    void report_hashes()
    {
        while (next_report_ < session_->finalized_frame()) {
            lf2_log_writef(LF2_LOG_INFO, "online", "frame %lld final hash %016llx, %lld frames resimulated",
                           static_cast<long long>(next_report_),
                           static_cast<unsigned long long>(session_->final_hash(next_report_).value()),
                           static_cast<long long>(session_->resimulated_frames()));
            next_report_ += kHashReportFrames;
        }
    }

    // The connected peer's link; it throws when there is none, which no caller past connecting meets.
    lucent::p2p::ReliableLink &link()
    {
        return link_.value();
    }

    const StartState *start_;
    lucent::content::Sha256 executable_;
    lucent::content::Sha256 port_;
    std::unique_ptr<Connector> connector_;
    bool host_ = false;
    std::unique_ptr<lucent::p2p::Connection> connection_;
    lucent::p2p::crypto::Bytes send_key_;
    lucent::p2p::crypto::Bytes receive_key_;
    std::optional<lucent::p2p::ReliableLink> link_;
    std::array<std::uint8_t, 16> session_id_{};
    std::string shown_code_;
    std::chrono::steady_clock::time_point by_hand_at_{};
    // The stage this window shows, as the hello said.
    int view_width_ = 0;
    std::unique_ptr<RollbackState> state_;
    std::unique_ptr<GameRuntime> runtime_;
    std::unique_ptr<lucent::rollback::Session> session_;
    std::int64_t next_report_ = kHashReportFrames;
    bool failed_ = false;
    std::string problem_;
    // This game went back to its start for the session.
    bool entered_ = false;
};

// Everything online this process holds: what identifies its game, the open games and one attempt at a time.
class Online {
  public:
    Online() : listed_(opt_online_listed() != 0), lobbies_(directories())
    {
    }

    [[nodiscard]] OnlineView view() const
    {
        OnlineView view = attempt_ ? attempt_->view() : OnlineView{};
        if (asking_) {
            view.stage = OnlineView::Stage::Asking;
        }
        if (!problem_.empty()) {
            view.problem = problem_;
        }
        view.listed = listed_ && attempt_ && !attempt_->invite().empty();
        return view;
    }

    void host()
    {
        if (!ready()) {
            return;
        }
        asking_ = false;
        attempt_.reset();
        lobby_id_ =
            hex(std::span<const std::uint8_t>{port_.data(), 4}) + "-" + hex(lucent::p2p::crypto::random_bytes(4));
        attempt_ = std::make_unique<Attempt>(game_start(), executable_, port_,
                                             std::make_unique<Connector>(connector_config()), true);
        lf2_log_write(LF2_LOG_INFO, "online", "hosting: waiting for the invite code");
    }

    std::string paste(std::string_view code)
    {
        if (attempt_ && attempt_->takes_reply()) {
            const std::optional<lucent::p2p::CodeProblem> problem = attempt_->reply(code);
            return problem ? code_problem(*problem) : std::string{};
        }
        lucent::p2p::CodeProblem problem{};
        std::optional<lucent::p2p::Invite> invite = lucent::p2p::read_invite(code, kPrefixes, problem);
        if (!invite) {
            return code_problem(problem);
        }
        if (!ready()) {
            return problem_;
        }
        asking_ = false;
        attempt_.reset();
        attempt_ =
            std::make_unique<Attempt>(game_start(), executable_, port_,
                                      std::make_unique<Connector>(connector_config(), std::move(*invite)), false);
        lf2_log_write(LF2_LOG_INFO, "online", "joining the invite");
        return {};
    }

    void join(const lucent::p2p::Lobby &lobby)
    {
        if (!ready()) {
            return;
        }
        attempt_.reset();
        lobbies_.offer(std::nullopt);
        asking_ = true;
        lobbies_.ask(lobby);
    }

    void leave()
    {
        asking_ = false;
        attempt_.reset();
        lobbies_.offer(std::nullopt);
        input_use_session(nullptr, 0);
    }

    void set_listed(bool listed)
    {
        listed_ = listed;
        opt_set_online_listed(listed ? 1 : 0);
    }

    [[nodiscard]] std::vector<lucent::p2p::Lobby> lobbies() const
    {
        std::vector<lucent::p2p::Lobby> open = lobbies_.lobbies();
        std::erase_if(open, [this](const lucent::p2p::Lobby &lobby) { return lobby.version != version_; });
        return open;
    }

    void refresh_lobbies()
    {
        if (ready()) {
            lobbies_.refresh();
        }
    }

    void poll()
    {
        if (asking_) {
            take_seat();
        }
        if (!attempt_) {
            return;
        }
        attempt_->poll();
        const std::string invite = attempt_->invite();
        if (!listed_ || invite.empty()) {
            lobbies_.offer(std::nullopt);
            return;
        }
        lucent::p2p::Lobby lobby;
        lobby.id = lobby_id_;
        lobby.title = "Little Fighter 2";
        lobby.players = 1;
        lobby.capacity = 2;
        lobby.version = version_;
        lobbies_.offer(LobbyList::Offer{std::move(lobby), invite});
    }

    [[nodiscard]] bool holding() const
    {
        return attempt_ && attempt_->holding();
    }
    [[nodiscard]] bool playing() const
    {
        return attempt_ && attempt_->playing();
    }
    bool advance()
    {
        return attempt_->advance();
    }

  private:
    void take_seat()
    {
        const std::optional<LobbyList::SeatAnswer> answer = lobbies_.seat();
        if (!answer || answer->seat == LobbyList::Seat::Waiting) {
            return;
        }
        asking_ = false;
        switch (answer->seat) {
        case LobbyList::Seat::Given:
            if (std::string problem = paste(answer->invite); !problem.empty()) {
                problem_ = std::move(problem);
            }
            return;
        case LobbyList::Seat::Full: problem_ = "That game is full"; return;
        case LobbyList::Seat::Unanswered: problem_ = "That game's host did not answer"; return;
        case LobbyList::Seat::Failed:
        case LobbyList::Seat::Waiting: problem_ = "Could not reach that game's list"; return;
        }
    }

    // What the hello compares, read the first time it is needed.
    bool ready()
    {
        problem_.clear();
        if (identified_) {
            return true;
        }
        std::string error;
        const std::optional<lucent::content::Sha256> executable = lucent::content::sha256_file("lf2.exe", error);
        const std::optional<std::filesystem::path> self = lucent::platform::executable_path();
        std::optional<lucent::content::Sha256> port;
        if (self) {
            port = lucent::content::sha256_file(*self, error);
        }
        if (!executable || !port) {
            lf2_log_writef(LF2_LOG_ERROR, "online", "cannot identify this game for a session: %s", error.c_str());
            problem_ = "This game cannot identify itself";
            return false;
        }
        executable_ = *executable;
        port_ = *port;
        version_ = hex(std::span<const std::uint8_t>{port_.data(), 8});
        identified_ = true;
        return true;
    }

    [[nodiscard]] lucent::p2p::ConnectorConfig connector_config() const
    {
        lucent::p2p::ConnectorConfig config;
        config.prefixes = kPrefixes;
        config.label = std::string{kKeyLabel};
        config.relays.urls = relays();
        return config;
    }

    bool identified_ = false;
    lucent::content::Sha256 executable_{};
    lucent::content::Sha256 port_{};
    std::string version_;
    std::string problem_;
    bool listed_;
    bool asking_ = false;
    std::string lobby_id_;
    LobbyList lobbies_;
    std::unique_ptr<Attempt> attempt_;
};

std::unique_ptr<Online> online;

Online &the_online()
{
    if (!online) {
        online = std::make_unique<Online>();
    }
    return *online;
}

} // namespace

OnlineView online_view()
{
    return the_online().view();
}

void online_host()
{
    the_online().host();
}

std::string online_paste(std::string_view code)
{
    return the_online().paste(code);
}

void online_leave()
{
    the_online().leave();
}

void online_set_listed(bool listed)
{
    the_online().set_listed(listed);
}

std::vector<lucent::p2p::Lobby> online_lobbies()
{
    return the_online().lobbies();
}

void online_join(const lucent::p2p::Lobby &lobby)
{
    the_online().join(lobby);
}

void online_refresh_lobbies()
{
    the_online().refresh_lobbies();
}

} // namespace lf2::netplay

extern "C" void lf2_online_game_loaded(void)
{
    lf2::netplay::loaded = lf2::netplay::StartState::take();
}

extern "C" void lf2_online_poll(void)
{
    if (lf2::netplay::online) {
        lf2::netplay::online->poll();
    }
}

extern "C" int lf2_online_holding(void)
{
    return lf2::netplay::online && lf2::netplay::online->holding() ? 1 : 0;
}

extern "C" int lf2_online_playing(void)
{
    return lf2::netplay::online && lf2::netplay::online->playing() ? 1 : 0;
}

extern "C" int lf2_online_advance(void)
{
    return lf2::netplay::online->advance() ? 1 : 0;
}

extern "C" void lf2_online_shutdown(void)
{
    lf2::netplay::online.reset();
}
