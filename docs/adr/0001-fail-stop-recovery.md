# ADR-0001：交易中斷採 fail-stop recovery

- 狀態：已接受
- 日期：2026-12-12

## 背景

Server 是多 process 架構：master process 建立 shared memory 與 listener，fork 出多個 server processes 處理連線。交易期間若某個 server process 死亡，shared memory 可能停在「WAL 已寫入但狀態只套用一半」的狀態；此時若讓其他 process 繼續服務，必須判斷中斷交易要完成還是撤銷，並處理 robust mutex 的 `EOWNERDEAD`。

完整 ACID 要求 crash 後可恢復，且不能出現重複扣款或部分轉帳。

## 決策

採 fail-stop recovery：

1. master process 監督所有 server processes；收到 `SIGCHLD` 或偵測到非預期結束時，停止其餘 server processes。
2. master 停止接受新連線，等待或強制結束現有 server processes。
3. master 重新載入 snapshot，重放 WAL 中已完整 commit 的紀錄，忽略不完整的 tail。
4. master 重建 shared memory 狀態，重新 fork server processes，恢復服務。

交易 commit 規則不變：WAL record 先寫入並 `fdatasync`，成功後才套用到 shared memory，最後才回傳 ACK。

## 後果

- 正確性容易驗證：復原路徑只有一條，不需要處理「單一 process 死亡後繼續服務」的多種中間狀態。
- 服務會短暫中斷：從偵測死亡到重建完成期間，client 會收到連線錯誤或 timeout，必須自行重試。
- master 必須可靠：master 不得在交易或 recovery 中死亡；master 的失敗視為整個服務失敗，由外部 supervisor（Docker restart policy 或 systemd）重啟。
- 必須有 crash tests：在 WAL 寫入前、`fdatasync` 後、套用 shared memory 中、回 ACK 前分別 `kill -9`，驗證 recovery 結果與 idempotency。
- Client 必須帶 `(client_id, request_id)`；重試時 server 回傳已快取的結果，不重複執行交易。

## 未採用的方案

**Idempotent redo / rollback**：由下一個取得 robust mutex 的 server process 根據 WAL 與 per-account `last_txid` 完成或撤銷中斷交易，服務不中斷。此方案可用性較好，但需要處理更多中間狀態、鎖擁有者死亡、部分套用與並行恢復，實作與測試成本高。若未來需求改為服務不中斷，再以新的 ADR 重新評估。
