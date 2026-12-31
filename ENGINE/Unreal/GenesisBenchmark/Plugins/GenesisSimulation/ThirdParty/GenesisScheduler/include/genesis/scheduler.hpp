#pragma once

#include "genesis/core.hpp"
#include <cstdint>
#include <deque>
#include <set>
#include <string>
#include <vector>

namespace genesis::scheduler {

struct SchedulerConfig {
    std::uint64_t fixed_interval_microseconds = 16666;
    std::uint64_t max_ticks_per_invocation = 8;
    std::size_t max_queue = 1024;
};

struct SchedulerStatus {
    std::uint64_t accumulated_microseconds = 0;
    std::uint64_t tick_debt = 0;
    std::uint64_t accepted_ticks = 0;
    std::uint64_t rejected_ticks = 0;
    bool paused = false;
    bool overloaded = false;
};

struct SchedulerResult {
    bool accepted = false;
    std::uint64_t processed_ticks = 0;
    std::string message;
};

struct QueuedCommand {
    std::uint64_t sequence = 0;
    SimulationCommand command;
};

class Scheduler {
public:
    Scheduler(SimulationWorld& world, SchedulerConfig config = {});

    const SchedulerConfig& config() const noexcept { return config_; }
    const SchedulerStatus& status() const noexcept { return status_; }
    bool enqueue(SimulationCommand command);
    SchedulerResult advance_elapsed(std::uint64_t elapsed_microseconds);
    SchedulerResult manual_step(std::uint64_t ticks = 1);
    void pause() noexcept { status_.paused = true; }
    void resume() noexcept { status_.paused = false; }
    std::vector<RenderSnapshot> observe() const { return world_.render_snapshot(); }
    const SimulationWorld& world() const noexcept { return world_; }
    std::string serialize() const;
    static Scheduler restore(SimulationWorld& world, std::string_view encoded);

private:
    Scheduler(SimulationWorld& world, SchedulerConfig config, SchedulerStatus status,
              std::deque<QueuedCommand> queue, std::set<std::uint64_t> seen);
    bool process_one();
    std::uint64_t allocate_sequence();
    SimulationWorld& world_;
    SchedulerConfig config_;
    SchedulerStatus status_;
    std::deque<QueuedCommand> queue_;
    std::set<std::uint64_t> seen_;
    std::uint64_t next_sequence_ = 1;
    std::uint64_t world_binding_ = 0;
};

} // namespace genesis::scheduler
