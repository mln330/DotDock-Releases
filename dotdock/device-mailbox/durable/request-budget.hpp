#pragma once
#include <cstdint>
namespace ddprod {
// Optional idle requests have a distinct total elapsed budget. Existing
// ordinary request budget is unchanged. Cancellation only affects idle.
constexpr int64_t IdleHttpBudgetUs=3000000,NormalHttpBudgetUs=15000000;
inline constexpr bool requestBudgetAllows(int64_t elapsed,bool idle,bool cancelled=false){
 return elapsed>=0&&(idle?elapsed<IdleHttpBudgetUs&&!cancelled:elapsed<=NormalHttpBudgetUs);
}
}
