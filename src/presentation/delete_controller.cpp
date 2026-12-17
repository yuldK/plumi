#include "presentation/delete_controller.h"
#include "domain/text_catalog.h"

#include "infrastructure/win32/delete_log.h"
#include "infrastructure/win32/recycle_bin.h"
#include "presentation/intents.h"

#include <exception>
#include <stop_token>
#include <utility>
#include <vector>

namespace wsc {
    namespace {
        // 실행이 통째로 실패하면 항목마다 같은 사유로 실패를 적는다. 결과 카드가 비어 보이지 않게 한다.
        [[nodiscard]] std::vector<delete_report_item> failed_report(const delete_plan& plan, const std::u8string& message)
        {
            std::vector<delete_report_item> report {};
            report.reserve(plan.items.size());
            for (const delete_item& item : plan.items)
            {
                delete_report_item entry {};
                entry.item = item;
                entry.outcome = delete_outcome::failed;
                entry.message = message;
                report.push_back(std::move(entry));
            }
            return report;
        }
    }

    delete_controller::delete_controller(post_function post, mover_function mover)
        : post_ { std::move(post) }
        , mover_ { std::move(mover) }
        , progress_ { std::make_shared<delete_progress>() }
    {
    }

    delete_controller::~delete_controller()
    {
        stop();
    }

    std::uint64_t delete_controller::start(
        std::shared_ptr<const delete_plan> plan
        , std::shared_ptr<const scan_result> scan
        , std::wstring log_directory
        , const open_mode mode
        , const user_rule_set& rules
        , delete_protection_check check_protection
    )
    {
        stop();
        ++generation_;
        progress_ = std::make_shared<delete_progress>();
        progress_->set_total(plan != nullptr ? static_cast<std::uint32_t>(plan->items.size()) : 0);

        const std::uint64_t generation { generation_ };
        worker_ = std::jthread { [post = post_, mover = mover_, progress = progress_, generation, mode, rules
            , plan = std::move(plan), scan = std::move(scan), logs = std::move(log_directory)
            , check_protection = std::move(check_protection)](const std::stop_token stop)
            {
                delete_finished_intent finished {};
                finished.generation = generation;
                if (plan != nullptr && scan != nullptr)
                {
                    // 로그를 만들다 예외가 나도 정리 여부와 이미 나온 결과를 잃지 않는다. 첫 오류만 알린다.
                    const auto write_log = [&](const auto& make_entry)
                    {
                        if (logs.empty())
                            return;

                        std::u8string error {};
                        try
                        {
                            if (append_delete_log(logs, make_entry(), &error))
                                return;
                        }
                        catch (...)
                        {
                            error = tr(u8"delete_error.save");
                        }
                        if (finished.log_error.empty())
                            finished.log_error = std::move(error);
                    };
                    write_log([&]
                    {
                        return make_delete_plan_log_entry(scan->root_path, mode, plan->items);
                    });
                    try
                    {
                        finished.report = std::make_shared<const std::vector<delete_report_item>>(mover != nullptr
                            ? mover(plan->items, scan->root_path, *progress, stop)
                            : recycle_items(plan->items, *scan, *progress, stop, rules, check_protection)
                        );
                    }
                    catch (const std::exception&)
                    {
                        finished.report = std::make_shared<const std::vector<delete_report_item>>(failed_report(*plan, tr(u8"delete_error.stopped")));
                    }
                    catch (...)
                    {
                        finished.report = std::make_shared<const std::vector<delete_report_item>>(failed_report(*plan, tr(u8"delete_error.unknown")));
                    }
                    write_log([&]
                    {
                        return make_delete_log_entry(scan->root_path, mode, *finished.report);
                    });
                }
                else if (plan != nullptr)
                {
                    finished.report = std::make_shared<const std::vector<delete_report_item>>(failed_report(*plan, tr(u8"delete_error.rescan")));
                }
                else
                {
                    finished.report = std::make_shared<const std::vector<delete_report_item>>();
                }
                if (post != nullptr)
                    post(luil::app_message { std::move(finished) });
            }
        };
        return generation;
    }

    void delete_controller::cancel() noexcept
    {
        worker_.request_stop();
    }

    void delete_controller::stop()
    {
        if (worker_.joinable() == false)
            return;
        worker_.request_stop();
        worker_.join();
    }

    std::uint32_t delete_controller::completed() const
    {
        return progress_ != nullptr ? progress_->completed() : 0;
    }

    std::uint32_t delete_controller::total() const
    {
        return progress_ != nullptr ? progress_->total() : 0;
    }
}
