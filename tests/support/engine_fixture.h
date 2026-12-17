// 在暫存目錄與 shared memory 上建立可直接使用的 TransactionEngine。
#ifndef BANK_TESTS_SUPPORT_ENGINE_FIXTURE_H_
#define BANK_TESTS_SUPPORT_ENGINE_FIXTURE_H_

#include <gtest/gtest.h>

#include <cstdint>
#include <optional>
#include <utility>

#include "ledger/shared_region.h"
#include "ledger/storage.h"
#include "ledger/transaction_engine.h"
#include "support/temp_directory.h"

namespace bank::testing {

// 帳本有 4 個帳戶，每個帳戶的初始餘額為 1000。
class EngineFixture : public ::testing::Test {
 protected:
  void SetUp() override {
    auto storage = ledger::Storage::Open(directory_.path());
    ASSERT_TRUE(storage.ok());
    storage_.emplace(std::move(storage).value());
    auto region = ledger::SharedRegion::Create();
    ASSERT_TRUE(region.ok());
    region_.emplace(std::move(region).value());
    ASSERT_TRUE(storage_->Recover(4, 1000, &region_->get()->ledger).ok());
  }

  // 預設的間隔夠大，測試期間不會觸發 snapshot。
  ledger::TransactionEngine MakeEngine(
      std::uint64_t snapshot_interval = 1000000) {
    return ledger::TransactionEngine(region_->get(), &*storage_,
                                     snapshot_interval);
  }

  TempDirectory directory_;
  std::optional<ledger::Storage> storage_;
  std::optional<ledger::SharedRegion> region_;
};

}  // namespace bank::testing

#endif  // BANK_TESTS_SUPPORT_ENGINE_FIXTURE_H_
