#include <cstdio>
#include <exception>
#include <memory>
#include <print>
#include <string>
#include <string_view>
#include <utility>

#include "agent.h"
#include "copy_stats.h"
#include "edr_handle.h"
#include "field_traits.h"
#include "file_source.h"
#include "os_source.h"

namespace {
struct Options {
    std::string path;
    std::string out;
    bool quiet = false;
    bool copies = false;
    bool dry_run = false;
    bool file = false;
};
}  // namespace

static bool ParseOptions(const int argc, char** argv, Options* out) {
    if (!out || argc < 2)
        return false;

    Options options;
    for (int i = 1; i < argc; ++i) {
        const std::string_view arg = argv[i];

        if (arg == "--quiet") {
            options.quiet = true;
        } else if (arg == "--copies") {
            options.copies = true;
        } else if (arg == "--dry-run") {
            options.dry_run = true;
        } else if (arg == "--out") {
            if (i + 1 >= argc || !options.out.empty())
                return false;

            const std::string_view path = argv[++i];
            if (path.empty() || path.front() == '-')
                return false;

            options.out = path;
        } else if (arg == "--file") {
            if (i + 1 >= argc || !options.path.empty())
                return false;

            const std::string_view path = argv[++i];
            if (path.empty() || path.front() == '-')
                return false;

            options.path = path;
            options.file = true;

        } else if (!arg.empty() && arg.front() != '-' &&
                   options.path.empty()) {
            options.path = arg;
        } else {
            return false;
        }
    }

    if (options.path.empty())
        return false;

    *out = std::move(options);
    return true;
}

int main(const int argc, char** argv) {
    Options options;
    if (!ParseOptions(argc, argv, &options)) {
        std::print(
            stderr,
            "Использование:\n"
            "  nano-edr [опции] <журнал.log>          — события через os.h\n"
            "  nano-edr [опции] --file <журнал.log>   — прямое чтение файла\n"
            "\n"
            "Опции:\n"
            "  --quiet           без контекста и итоговой сводки\n"
            "  --copies          показать счётчики копий и перемещений\n"
            "  --dry-run         показать план действий без исполнения\n"
            "  --out <файл>      дополнительно записывать детекты в файл\n"
            "\n"
            "Пример:\n"
            "  nano-edr --quiet --file scenarios/phishing_macro.log\n");
        return 2;
    }
    try {
        nano_edr::EdrHandle edr(options.path);
        const std::string text = edr.Config("dedup_period_ms", "10000");
        uint64_t dedup_period_ms = 0;
        if (!nano_edr::FieldTraits<uint64_t>::Parse(text, &dedup_period_ms)) {
            std::print(stderr, "[WARN] dedup_period_ms не разбирается: {}\n", text);
            dedup_period_ms = 10000;
        }
        std::unique_ptr<nano_edr::IEventSource> source;
        if (options.file) {
            source = std::make_unique<nano_edr::FileSource>(options.path);
        } else {
            source = std::make_unique<nano_edr::OsSource>(options.path);
        }
        nano_edr::Agent agent(options.quiet, dedup_period_ms);
        nano_edr::FanOutSink targets;
        targets.Add(nano_edr::ConsoleSink());
        if (!options.out.empty())
            targets.Add(nano_edr::FileSink(options.out));
        targets.Add(nano_edr::EdrSink(&edr));
        agent.Subscribe(std::move(targets));
        agent.EnableResponse(source->os(), options.dry_run,
                             edr.Config("quarantine_dir", R"(C:\quarantine)"));

        source->Run(&agent);
        if (edr.Flush() != EDR_OK)
            std::print(stderr, "[WARN] детекты не отправлены\n");

        agent.PrintSummary();
        if (options.copies) {
            const auto& stats = nano_edr::copy_stats();
            std::print("[COPY] строк события скопировано {}, перемещено {}\n",
                       stats.event_strings_copied, stats.event_strings_moved);
            std::print("[COPY] записей WindowEntry скопировано {}, перемещено {}\n",
                       stats.window_copied, stats.window_moved);
            std::print("[COPY] событий скопировано в детекты {}\n",
                       stats.evidence_copied);
            std::print("[COPY] копий всего {}\n", stats.total());
        }
    } catch (const std::exception& error) {
        std::print(stderr, "Ошибка: {}\n", error.what());
        return 1;
    }

    return 0;
}
