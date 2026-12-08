#include "response.h"

#include <print>
#include <utility>

#include "fields.h"
#include "text.h"

namespace nano_edr {
namespace {

bool IsSystemPath(const std::string& path) {
    const std::string windows = R"(C:\Windows\)";
    const std::string programs = R"(C:\Program Files)";
    return EqualsIgnoreCase(path.substr(0, windows.size()), windows) ||
           EqualsIgnoreCase(path.substr(0, programs.size()), programs);
}

}

ResponsePlanner::ResponsePlanner(const EntityModel* model,
                                 std::string quarantine_dir)
    : model_(model), quarantine_dir_(std::move(quarantine_dir)) {}

std::string ResponsePlanner::QuarantinePath(const std::string& path,
                                            const std::string& pid) const {
    if (quarantine_dir_.empty())
        return {};

    const auto separator = path.find_last_of("\\/");
    const auto name = path.substr(separator == std::string::npos ? 0 : separator + 1);
    std::string target = quarantine_dir_;
    if (target.back() != '\\' && target.back() != '/')
        target += '\\';
    return target + pid + '-' + name;
}

ResponsePlan ResponsePlanner::Plan(const Detection& detection) const {
    ResponsePlan plan;
    if (!model_)
        return plan;

    const auto add_file = [this, &plan, &detection](
        ActionKind kind, const std::string& path, const std::string& reason) {
        if (path.empty() || IsSystemPath(path))
            return;

        Action action;
        action.kind = kind;
        action.path = path;
        action.reason = detection.rule + reason;
        if (kind == ActionKind::kQuarantineFile) {
            action.to = QuarantinePath(path, detection.pid);
            if (action.to.empty())
                return;
        }
        plan.Add(std::move(action));
    };

    const auto tree = model_->GetProcessTree(detection.pid);
    for (const auto& name : detection.actions) {
        if (name == "kill_process") {
            for (std::size_t i = tree.size(); i > 0; --i) {
                const auto& pid = tree[i - 1];
                Action action;
                action.kind = ActionKind::kKillProcess;
                action.pid = pid;
                action.expected_start = model_->FindProcess(pid)->start;
                action.reason = detection.rule;
                if (pid != detection.pid)
                    action.reason += ", потомок " + detection.pid;
                plan.Add(std::move(action));
            }
        } else if (name == "quarantine_source") {
            const FileRecord* source = model_->FindSpawnSource(detection.pid);
            if (source) {
                add_file(ActionKind::kQuarantineFile, source->path,
                         ", источник запуска");
            }
        } else if (name == "quarantine_image") {
            const ProcessRecord* process = model_->FindProcess(detection.pid);
            if (process) {
                add_file(ActionKind::kQuarantineFile, process->image,
                         ", образ процесса");
            }
        } else if (name == "delete_dropped") {
            for (const auto& pid : tree) {
                for (const auto& path : model_->GetFilesCreatedBy(pid, true))
                    add_file(ActionKind::kDeleteFile, path, ", принесён " + pid);
            }
        } else if (name == "delete_evidence") {
            for (const auto& event : detection.evidence) {
                if (!event)
                    continue;

                const auto* path = FindField(
                    *event, event->event_type() == EventType::kFileMove ? "to" : "path");
                if (path)
                    add_file(ActionKind::kDeleteFile, *path, ", файл из детекта");
            }
        }
    }
    return plan;
}

Responder::Responder(OsHandle* os, bool dry_run) : os_(os), dry_run_(dry_run) {}

void Responder::Execute(const ResponsePlan& plan) {
    for (const auto& action : plan.actions()) {
        ++stats_.planned;

        bool repeat = false;
        for (const auto& target : done_) {
            if (target == action.target()) {
                repeat = true;
                break;
            }
        }
        if (repeat) {
            ++stats_.skipped_repeat;
            continue;
        }
        done_.push_back(action.target());

        if (dry_run_ || !os_) {
            std::print("[PLAN] {}\n", ToString(action));
            continue;
        }

        switch (action.kind) {
            case ActionKind::kKillProcess:
                Kill(action);
                break;
            case ActionKind::kQuarantineFile:
                MoveToQuarantine(action);
                break;
            case ActionKind::kDeleteFile:
                Delete(action);
                break;
        }
    }
}

}
