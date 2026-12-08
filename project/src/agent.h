#ifndef NANO_EDR_AGENT_AGENT_H
#define NANO_EDR_AGENT_AGENT_H
#include <cstddef>
#include <cstdint>
#include <map>
#include <memory>
#include <string>

#include "alert_sink.h"
#include "entity_model.h"
#include "event.h"
#include "event_source.h"
#include "ring_buffer.h"
#include "response.h"
#include "rule_engine.h"
#include "window_entry.h"

namespace nano_edr {

class Agent : public IEventHandler {
 public:
    static constexpr std::size_t kWindowCapacity = 256;

    Agent(bool quiet, uint64_t dedup_period_ms);
    void Subscribe(AlertSink sink);
    void EnableResponse(OsHandle* os, bool dry_run,
                        const std::string& quarantine_dir);
    void HandleEvent(const Event& event) override;
    void PrintSummary() const;
    void OnSkipped() override;
    void OnBroken() override;
    void OnTick() override;

 private:
    void PrintContextOnce();

    RingBuffer<WindowEntry, kWindowCapacity> window_;
    EntityModel model_;
    std::unique_ptr<ResponsePlanner> planner_;
    std::unique_ptr<Responder> responder_;
    RuleEngine rule_engine_;
    bool quiet_;
    bool context_printed_ = false;
    uint64_t dedup_period_ms_ = 0;
    std::size_t suppressed_ = 0;
    std::size_t events_ = 0;
    std::map<std::string, std::size_t> events_by_type_;
    std::size_t skipped_ = 0;
    std::size_t broken_ = 0;
};

}  // namespace nano_edr

#endif  //NANO_EDR_AGENT_AGENT_H
