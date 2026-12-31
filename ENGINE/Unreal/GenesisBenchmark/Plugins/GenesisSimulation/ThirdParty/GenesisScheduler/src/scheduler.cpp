#include "genesis/scheduler.hpp"
#include <limits>
#include <sstream>
#include <stdexcept>
#include <charconv>
#include <algorithm>

namespace genesis::scheduler {

static std::uint64_t persisted_sequence(const SimulationWorld& world) {
    const auto text = world.canonical_state(); const std::string key = "SEQUENCE "; const auto p = text.find(key);
    if (p == std::string::npos) throw std::invalid_argument("missing world sequence watermark");
    const auto b = p + key.size(); const auto e = text.find('\n', b); const auto token = text.substr(b, e == std::string::npos ? text.size()-b : e-b);
    std::uint64_t value{}; const auto r = std::from_chars(token.data(), token.data()+token.size(), value);
    if (r.ec != std::errc{} || r.ptr != token.data()+token.size()) throw std::invalid_argument("invalid world sequence watermark"); return value;
}

Scheduler::Scheduler(SimulationWorld& world, SchedulerConfig config)
    : world_(world), config_(config) {
    if (config_.fixed_interval_microseconds == 0 || config_.max_ticks_per_invocation == 0 || config_.max_queue == 0)
        throw std::invalid_argument("invalid scheduler configuration");
    if (config_.fixed_interval_microseconds != world.clock().fixed_interval_microseconds())
        throw std::invalid_argument("scheduler/world interval mismatch");
    const auto watermark = persisted_sequence(world);
    if (watermark == std::numeric_limits<std::uint64_t>::max()) throw std::invalid_argument("authoritative sequence exhausted");
    next_sequence_ = std::max(next_sequence_, watermark + 1);
    world_binding_ = world.canonical_hash();
}

Scheduler::Scheduler(SimulationWorld& world, SchedulerConfig config, SchedulerStatus status,
                     std::deque<QueuedCommand> queue, std::set<std::uint64_t> seen)
    : world_(world), config_(config), status_(status), queue_(std::move(queue)), seen_(std::move(seen)) {
    if (config_.fixed_interval_microseconds != world.clock().fixed_interval_microseconds()) throw std::invalid_argument("scheduler/world interval mismatch");
    world_binding_ = world.canonical_hash();
}

bool Scheduler::enqueue(SimulationCommand command) {
    if (command.sequence == 0 || queue_.size() >= config_.max_queue || seen_.contains(command.sequence) ||
        !std::holds_alternative<CreateEntityCommand>(command.payload)) return false;
    seen_.insert(command.sequence);
    queue_.push_back({command.sequence, std::move(command)});
    return true;
}

bool Scheduler::process_one() {
    if (queue_.empty()) return true;
    auto q = std::move(queue_.front()); queue_.pop_front();
    auto cmd = q.command; cmd.sequence = allocate_sequence();
    auto result = world_.apply(cmd);
    if (!result.accepted) { ++status_.rejected_ticks; return false; }
    return true;
}

std::uint64_t Scheduler::allocate_sequence() {
    if (next_sequence_ == std::numeric_limits<std::uint64_t>::max()) throw std::overflow_error("command sequence overflow");
    return next_sequence_++;
}

SchedulerResult Scheduler::advance_elapsed(std::uint64_t elapsed_microseconds) {
    SchedulerResult out{true, 0, {}};
    if (std::numeric_limits<std::uint64_t>::max() - status_.accumulated_microseconds < elapsed_microseconds) {
        out.accepted = false; out.message = "elapsed time overflow"; return out;
    }
    const auto old_accum = status_.accumulated_microseconds;
    const auto old_debt = status_.tick_debt;
    const auto total = old_accum + elapsed_microseconds;
    const auto owed = total / config_.fixed_interval_microseconds;
    const auto residual = total % config_.fixed_interval_microseconds;
    if (std::numeric_limits<std::uint64_t>::max() - old_debt < owed) { out.accepted=false; out.message="tick debt overflow"; return out; }
    if (status_.paused) {
        status_.accumulated_microseconds = residual;
        return out;
    }
    const auto new_debt = old_debt + owed;
    const auto count = std::min(new_debt, config_.max_ticks_per_invocation);
    const auto queued = std::min<std::uint64_t>(count, queue_.size());
    const auto max = std::numeric_limits<std::uint64_t>::max();
    // The allocator reserves UINT64_MAX as the exhausted sentinel.
    // One queued command can be consumed before EACH tick.
    if (count != 0 &&
        (count > max - next_sequence_ ||
         queued > max - next_sequence_ - count ||
         count > max - status_.accepted_ticks ||
         status_.rejected_ticks == max ||
         !world_.clock().can_advance(count) ||
         next_sequence_ <= persisted_sequence(world_))) {
        return {false, 0, "scheduler capacity or sequence watermark exhausted"};
    }
    status_.accumulated_microseconds = residual;
    status_.tick_debt = new_debt;
    status_.overloaded = new_debt > config_.max_ticks_per_invocation;
    for (std::uint64_t i = 0; i < count; ++i) {
        if (!process_one()) { out.accepted = false; out.message = "authoritative command rejected"; break; }
        const auto before = world_.clock().tick();
        if (next_sequence_ == std::numeric_limits<std::uint64_t>::max()) { out.accepted=false; out.message="command sequence exhausted"; break; }
        auto r = world_.apply({allocate_sequence(), AdvanceSimulationCommand{1}});
        if (!r.accepted || world_.clock().tick() != before + 1) { ++status_.rejected_ticks; out.accepted = false; out.message = r.accepted ? "authoritative clock did not advance" : "authoritative tick rejected"; break; }
        ++status_.accepted_ticks; ++out.processed_ticks; --status_.tick_debt;
    }
    return out;
}

SchedulerResult Scheduler::manual_step(std::uint64_t ticks) {
    if (ticks == 0 || ticks > config_.max_ticks_per_invocation) return {false, 0, "manual step limit"};
    SchedulerResult out{true, 0, {}};
    if (status_.accepted_ticks > std::numeric_limits<std::uint64_t>::max() - ticks || status_.rejected_ticks == std::numeric_limits<std::uint64_t>::max() || next_sequence_ == std::numeric_limits<std::uint64_t>::max() || ticks > std::numeric_limits<std::uint64_t>::max() - next_sequence_ || !world_.clock().can_advance(ticks) || next_sequence_ <= persisted_sequence(world_)) return {false, 0, "scheduler capacity exhausted"};
    for (std::uint64_t i = 0; i < ticks; ++i) {
        if (next_sequence_ == std::numeric_limits<std::uint64_t>::max()) { out.accepted=false; out.message="command sequence exhausted"; break; }
        const auto before = world_.clock().tick();
        auto r = world_.apply({allocate_sequence(), StepSimulationCommand{1}});
        if (!r.accepted || world_.clock().tick() != before + 1) { ++status_.rejected_ticks; out.accepted = false; out.message = "manual step rejected"; break; }
        ++status_.accepted_ticks; ++out.processed_ticks;
    }
    return out;
}

std::string Scheduler::serialize() const {
    const auto binding = world_.canonical_hash();
    std::set<std::uint64_t> queued_ids;
    for (const auto& q : queue_) queued_ids.insert(q.sequence);
    std::ostringstream s;
    s << "SCHED2 " << config_.fixed_interval_microseconds << ' ' << config_.max_ticks_per_invocation << ' '
      << config_.max_queue << ' ' << status_.accumulated_microseconds << ' ' << status_.tick_debt << ' '
      << status_.accepted_ticks << ' ' << status_.rejected_ticks << ' ' << status_.paused << ' ' << status_.overloaded
      << ' ' << queue_.size() << ' ' << next_sequence_ << ' ' << binding << ' ' << (seen_.size() - queue_.size());
    for (const auto& q : queue_) {
        if (std::holds_alternative<CreateEntityCommand>(q.command.payload)) s << ' ' << q.sequence << " C";
        else throw std::invalid_argument("unsupported queued payload persistence");
    }
    for (auto id : seen_) if (!queued_ids.contains(id)) s << ' ' << id;
    return s.str();
}

Scheduler Scheduler::restore(SimulationWorld& world, std::string_view encoded) {
    std::istringstream s{std::string(encoded)}; std::vector<std::string> t; std::string tok;
    while (s >> tok) t.push_back(tok);
    if (t.size() < 14 || t[0] != "SCHED2") throw std::invalid_argument("malformed scheduler state");
    auto u=[&](std::size_t i)->std::uint64_t{if(i>=t.size()||t[i].empty()||t[i][0]=='+'||t[i][0]=='-')throw std::invalid_argument("invalid unsigned");std::uint64_t v{};auto r=std::from_chars(t[i].data(),t[i].data()+t[i].size(),v);if(r.ec!=std::errc{}||r.ptr!=t[i].data()+t[i].size())throw std::invalid_argument("invalid unsigned");return v;};
    auto b=[&](std::size_t i)->bool{if(i>=t.size()||(t[i]!="0"&&t[i]!="1"))throw std::invalid_argument("invalid boolean");return t[i]=="1";};
    auto size_token=[&](std::size_t i)->std::size_t{const auto v=u(i);if(v>std::numeric_limits<std::size_t>::max())throw std::invalid_argument("size overflow");return static_cast<std::size_t>(v);};
    SchedulerConfig c{u(1),u(2),size_token(3)}; SchedulerStatus st{u(4),u(5),u(6),u(7),b(8),b(9)};
    const auto n=size_token(10); const auto next=u(11); const auto binding=u(12); const auto seen_count=size_token(13);
    if (c.fixed_interval_microseconds == 0 || c.max_ticks_per_invocation == 0 || c.max_queue == 0 || n > c.max_queue) throw std::invalid_argument("invalid scheduler limits");
    if(st.accumulated_microseconds>=c.fixed_interval_microseconds || n>(t.size()-14)/2 || seen_count!=t.size()-14-2*n)throw std::invalid_argument("invalid scheduler invariant");
    const auto watermark = persisted_sequence(world);
    if (binding != world.canonical_hash() || next == 0 || next <= watermark) throw std::invalid_argument("scheduler/world binding mismatch");
    std::deque<QueuedCommand> q; std::set<std::uint64_t> seen;
    std::size_t pos=14; for (std::size_t i = 0; i < n; ++i) { if(pos+1>=t.size())throw std::invalid_argument("truncated queue"); auto seq=u(pos++); if(t[pos++]!="C"||seq==0||!seen.insert(seq).second)throw std::invalid_argument("invalid scheduler queue"); q.push_back({seq, {seq, CreateEntityCommand{}}}); }
    for(std::size_t i=0;i<seen_count;++i){auto id=u(pos++);if(id==0||!seen.insert(id).second)throw std::invalid_argument("invalid processed sequence");}
    if(pos!=t.size())throw std::invalid_argument("trailing scheduler data");
    Scheduler result(world,c,st,std::move(q),std::move(seen)); result.next_sequence_=next; return result;
}
} // namespace genesis::scheduler
