#include "agent.h"

#include <print>
#include <utility>

#include "agent_rules.h"
#include "dedup_sink.h"

namespace nano_edr {

Agent::Agent(const bool quiet, uint64_t dedup_period_ms)
    : rule_engine_(BuildAgentRules(&model_)), quiet_(quiet),
      dedup_period_ms_(dedup_period_ms) {
    rule_engine_.SetModel(&model_);
}

void Agent::Subscribe(AlertSink sink) {
    FanOutSink all;
    all.Add([this](const Detection&) { PrintContextOnce(); });
    all.Add(std::move(sink));
    rule_engine_.Subscribe(
        DedupSink(std::move(all), dedup_period_ms_, &suppressed_));
}

void Agent::EnableResponse(OsHandle* os, bool dry_run,
                           const std::string& quarantine_dir) {
    planner_ = std::make_unique<ResponsePlanner>(&model_, quarantine_dir);
    responder_ = std::make_unique<Responder>(os, dry_run);
    rule_engine_.Subscribe([this](const Detection& detection) {
        responder_->Execute(planner_->Plan(detection));
    });
}

void Agent::HandleEvent(const Event& event) {
    model_.Observe(event);
    context_printed_ = false;
    if (!responder_ || !responder_->Recognize(event))
        rule_engine_.ProcessEvent(event, nullptr);

    WindowEntry entry;
    entry.ts = event.ts();
    entry.type = event.type();
    entry.pid = event.pid();
    window_.PushBack(std::move(entry));

    ++events_;
    ++events_by_type_[event.type()];
}

void Agent::PrintContextOnce() {
    if (quiet_ || context_printed_)
        return;

    context_printed_ = true;
    if (window_.empty())
        return;

    if (window_.size() >= 2) {
        const auto& entry = window_[window_.size() - 2];
        std::print(
            "[CTX] -2: {} {} pid={}\n",
            entry.ts.ms,
            entry.type,
            entry.pid);
    }

    const auto& entry = window_.back();
    std::print(
        "[CTX] -1: {} {} pid={}\n",
        entry.ts.ms,
        entry.type,
        entry.pid);
}

void Agent::PrintSummary() const {
    if (quiet_) return;
    std::print("--------------------------------------------\n");
    std::print("Всего событий: {}\n", events_);
    std::print("Пропущено строк: {}\n", skipped_);
    std::print("Испорчено событий: {}\n", broken_);

    for (const auto& [type, count] : events_by_type_)
        std::print("{}: {}\n", type, count);

    std::print("[STAT] в модели процессов {}, файлов {}\n",
               model_.process_count(), model_.file_count());
    if (suppressed_ != 0) {
        std::print("[STAT] подавлено дубликатов {} (срок {} мс)\n",
                   suppressed_, dedup_period_ms_);
    }

    if (responder_) {
        const auto& stats = responder_->stats();
        std::print("[STAT] действий запланировано {}, повторов отброшено {}\n",
                   stats.planned, stats.skipped_repeat);
        std::print("[STAT] завершено процессов {}, изолировано файлов {}, удалено файлов {}\n",
                   stats.killed, stats.quarantined, stats.deleted);
        if (stats.own_events != 0)
            std::print("[STAT] своих событий {}\n", stats.own_events);
    }

    std::print("Правила, детектов:\n");
    for (std::size_t i = 0; i < rule_engine_.size(); ++i) {
        const auto& rule = rule_engine_.rule(i);
        std::print("  {}  {}\n", rule.id(), rule.hits());
    }
}

void Agent::OnBroken() {
    ++broken_;
}

void Agent::OnSkipped() {
    ++skipped_;
}
void Agent::OnTick() {}

}  // namespace nano_edr
