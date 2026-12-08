#include "alert_sink.h"

#include <print>
#include <stdexcept>
#include <utility>

#include "dedup_sink.h"

namespace nano_edr {

void ConsoleSink::operator()(const Detection& detection) const {
    std::print("{}\n", ToString(detection));
}

FileSink::FileSink(const std::string& path) : out_(path) {
    if (!out_.is_open()) {
        throw std::runtime_error("не удалось открыть файл: " + path);
    }
}

void FileSink::operator()(const Detection& detection) {
    out_ << ToString(detection) << '\n';
}

void CountingSink::operator()(const Detection& detection) const {
    if (!counter_)
        return;

    ++counter_->total;
    counter_->seen.push_back(SeenAlert{
        detection.rule, detection.severity, detection.ts,
        detection.pid, detection.actions
    });
}

void FanOutSink::Add(AlertSink sink) {
    sinks_.push_back(std::move(sink));
}

void FanOutSink::operator()(const Detection& detection) const {
    for (const auto& sink : sinks_)
        sink(detection);
}

DedupSink::DedupSink(AlertSink inner, uint64_t period_ms,
                     std::size_t* suppressed)
    : inner_(std::move(inner)), period_ms_(period_ms), suppressed_(suppressed) {}

void DedupSink::operator()(const Detection& detection) {
    if (period_ms_ == 0) {
        inner_(detection);
        return;
    }

    for (auto& record : records_) {
        if (record.rule != detection.rule || record.pid != detection.pid)
            continue;

        if (detection.ts.ms >= record.ts_ms &&
            detection.ts.ms - record.ts_ms <= period_ms_) {
            if (suppressed_)
                ++*suppressed_;
            return;
        }

        record.ts_ms = detection.ts.ms;
        inner_(detection);
        return;
    }

    records_.push_back(Record{
        .rule = detection.rule,
        .pid = detection.pid,
        .ts_ms = detection.ts.ms
    });
    inner_(detection);
}

}
