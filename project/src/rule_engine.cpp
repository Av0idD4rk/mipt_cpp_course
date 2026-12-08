#include "rule_engine.h"

#include <utility>

namespace nano_edr {

void RuleEngine::AddRule(std::unique_ptr<IRule> rule) {
    rules_.push_back(std::move(rule));
}

void RuleEngine::Subscribe(AlertSink sink) {
    sinks_.push_back(std::move(sink));
}

Detection RuleEngine::MakeDetection(const IRule& rule, const Event& event) const {
    return Detection{
        .rule = rule.id(),
        .severity = rule.severity(),
        .ts = event.ts(),
        .pid = event.pid(),
        .chain = model_ ? model_->DescribeChain(event.pid()) : std::string{},
        .actions = rule.actions()
    };
}

std::size_t RuleEngine::ProcessEvent(
    const Event& event, std::vector<const IRule*>* fired) {
    std::size_t detected = 0;

    for (const auto& rule : rules_) {
        if (rule->Check(event)) {
            ++detected;

            if (fired)
                fired->push_back(rule.get());

            const Detection detection = MakeDetection(*rule, event);
            for (const auto& sink : sinks_)
                sink(detection);
        }
    }
    return detected;
}


}  // namespace nano_edr
