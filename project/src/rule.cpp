#include "rule.h"

#include <algorithm>
#include <utility>
#include <vector>

namespace nano_edr {

RuleBase::RuleBase(const std::string& id, const Severity severity) : id_(id), severity_(severity) {}

void RuleBase::AddAction(const std::string& action) {
    actions_.push_back(action);
}

MatchRule::MatchRule(const std::string& id, const Severity severity) : RuleBase(id, severity) {}

void MatchRule::AddCondition(std::unique_ptr<ICondition> condition) {
    conditions_.push_back(std::move(condition));
}

bool MatchRule::Check(const Event& event) {
    if (!std::ranges::all_of(conditions_, [&event](const auto& condition) {
            return condition->Matches(event);
        }))
        return false;

    CountHit();
    return true;
}

SequenceRule::SequenceRule(const std::string& id, const Severity severity, uint64_t window_ms) : RuleBase(id, severity), window_ms_(window_ms) {}

void SequenceRule::SetFirst(std::unique_ptr<ICondition> condition) {
    first_ = std::move(condition);
}

void SequenceRule::SetSecond(std::unique_ptr<ICondition> condition) {
    second_ = std::move(condition);
}

bool SequenceRule::Linked(const Pending& first, const Event& second) const {
    if (child_of_prev_) {
        if (!model_)
            return false;

        const ProcessRecord* process = model_->FindProcess(second.pid());
        return process && process->ppid == first.pid;
    }

    return !same_pid_ || first.pid == second.pid();
}

bool SequenceRule::Check(const Event& event) {
    if (!first_ || !second_)
        return false;

    const auto now = event.ts().ms;

    std::erase_if(pending_, [this, now](const Pending& pending) {
        return now - pending.ts_ms > window_ms_;
    });

    if (second_->Matches(event)) {
        const auto found = std::ranges::find_if(
            pending_, [this, &event](const Pending& pending) {
                return Linked(pending, event);
            });
        if (found != pending_.end()) {
            pending_.erase(found);
            CountHit();
            return true;
        }
    }

    if (first_->Matches(event)) {
        pending_.push_back(Pending{
            .ts_ms = now,
            .pid = event.pid()
        });
    }

    return false;
}

LambdaRule::LambdaRule(const std::string& id, const Severity severity,
                       Predicate predicate)
    : RuleBase(id, severity), predicate_(std::move(predicate)) {}

bool LambdaRule::Check(const Event& event) {
    if (!predicate_ || !predicate_(event))
        return false;

    CountHit();
    return true;
}

}  // namespace nano_edr
