// 壓測結果的統計與輸出。
#ifndef BANK_BENCHMARK_REPORT_H_
#define BANK_BENCHMARK_REPORT_H_

#include <string>

#include "common/result.h"
#include "load_generator.h"

namespace bank::benchmark {

// 以表格輸出到 stdout。
void PrintReport(const LoadOptions& options, const LoadReport& report);

// 以 JSON 寫入檔案，方便比較不同機器或設定的結果。
Status WriteJsonReport(const std::string& path, const LoadOptions& options,
                       const LoadReport& report);

}  // namespace bank::benchmark

#endif  // BANK_BENCHMARK_REPORT_H_
