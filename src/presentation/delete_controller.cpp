#include "presentation/delete_controller.h"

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

    std::uint64_t delete_controller::start(std::shared_ptr<const delete_plan> plan, std::wstring workspace_root, std::wstring log_directory, const open_mode mode)
    {
        stop();
        ++generation_;
        progress_ = std::make_shared<delete_progress>();
        progress_->set_total(plan != nullptr ? static_cast<std::uint32_t>(plan->items.size()) : 0);

        const std::uint64_t generation { generation_ };
        worker_ = std::jthread { [post = post_, mover = mover_, progress = progress_, generation, mode, plan = std::move(plan), root = std::move(workspace_root), logs = std::move(log_directory)](const std::stop_token stop)
            {
                delete_finished_intent finished {};
                finished.generation = generation;
                if (plan != nullptr)
                {
                    // 옮기기 직전에 계획 줄을 남긴다. 기록을 남기지 못해도 사용자가 고른 정리는 하고, 이유는 화면에 알린다.
                    std::u8string log_error {};
                    if (logs.empty() == false
                        && append_delete_log(logs, make_delete_plan_log_entry(root, mode, plan->items), &log_error) == false)
                        finished.log_error = log_error;
                    try
                    {
                        finished.report = std::make_shared<const std::vector<delete_report_item>>(mover != nullptr
                            ? mover(plan->items, root, *progress, stop)
                            : recycle_items(plan->items, root, *progress, stop)
                        );
                    }
                    catch (const std::exception&)
                    {
                        finished.report = std::make_shared<const std::vector<delete_report_item>>(failed_report(*plan, u8"정리 작업이 예기치 않게 멈췄습니다."));
                    }
                    catch (...)
                    {
                        finished.report = std::make_shared<const std::vector<delete_report_item>>(failed_report(*plan, u8"정리 작업이 알 수 없는 오류로 멈췄습니다."));
                    }
                }
                else
                {
                    finished.report = std::make_shared<const std::vector<delete_report_item>>();
                }
                if (plan != nullptr
                    && logs.empty() == false)
                {
                    std::u8string log_error {};
                    if (append_delete_log(logs, make_delete_log_entry(root, mode, *finished.report), &log_error) == false
                        && finished.log_error.empty())
                        finished.log_error = log_error;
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
