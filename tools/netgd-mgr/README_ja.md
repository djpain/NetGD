# netgd-mgr：NetGD マネージャの Dreamcast 側サーバ / netgd-mgr: the Dreamcast-side server of the NetGD manager

Dreamcast で動く HTTP/1.1 + JSON のサーバ。BBA の直結ケーブル（PC 192.168.10.1 ／ DC 192.168.10.2、ポート 80）で、
PC 側の `tools/netgd`（CLI・GUI・MCP）から SD カードと VMU を操作する。
API の正は **`docs/design/netgd-manager.md`**（参照実装 `tools/netgd/tests/fake_dc.py`）。この README は作りと使い方だけ。画面写真つきの操作ガイドは [`docs/manual/index.html`](../../docs/manual/index.html)。

An HTTP/1.1 + JSON server that runs on the Dreamcast. `tools/netgd` on the PC (CLI, GUI, MCP) operates the SD card and VMUs through it over a cable directly between the BBA and the PC (PC 192.168.10.1 / DC 192.168.10.2, port 80). The authority for the API is **`docs/design/netgd-manager.md`** (reference implementation `tools/netgd/tests/fake_dc.py`); this README covers only the construction and use. The operation manual with screen pictures is [`docs/manual/index.html`](../../docs/manual/index.html).

**状態：KOS ビルドは警告なしで通る。PC 上のホスト版で単体テストと HTTP テストが通る。実機（GDEMU 6.0 + BBA）で dcload-ip からの起動と単体起動の両方が動く（LOG R219・R220・R221・R235・R243・R256・R258・R261）。2026-12-13 に実機で、新しい画面、DC Toolbox からの起動、PC なしの VMU バックアップ（A1 を SD へ）を確認。VMU の書き戻しとその失敗の画面は実機未確認。ほかの未確認の点は下の「実機でしか確かめられないこと」。**

**Status: the KOS build passes without warnings. The unit tests and HTTP tests pass with the host build on the PC. On hardware (GDEMU 6.0 + BBA) both starting from dcload-ip and standalone start work (LOG R219, R220, R221, R235, R243, R256, R258, R261). On 2026-12-13 the new screens, starting from DC Toolbox, and the VMU backup without a PC (A1 to the SD card) were verified on hardware. VMU restore and its failure screens are not verified on hardware. Other unverified points are under "Things only hardware can confirm" below.**

## 起動のしかた / How to start it

| 形態 / Form | 起動 / How to start | できること / What it can do |
|------|------|------------|
| 単体 / standalone | `make cdi`（`.\build.ps1 -Cdi`）で作った `build/sd/netgd-mgr/` の中身を SD の新しいフォルダに置き、GDmenu から起動（下の「単体起動の入れ方」） / put the contents of `build/sd/netgd-mgr/`, made by `make cdi` (`.\build.ps1 -Cdi`), in a new folder on the SD card and start it from GDmenu ("Installing for standalone start" below) | HTTP だけ（イメージは `PUT .../data` で送る） / HTTP only (images are sent with `PUT .../data`) |
| dcload | `dc-tool-ip -t 192.168.10.2 -x netgd-mgr.elf` | HTTP だけ（2026-12-04 から）。`/api/info` は `pc_sources: false`、`pc:` の取り込みは `409 no_dcload`（`netgd` の `via="auto"` は HTTP に切り替える）。`POST /api/session/end` の `exit: true` で dc-tool-ip に戻る / HTTP only (since 2026-12-04). `/api/info` has `pc_sources: false`, taking in `pc:` sources gives `409 no_dcload` (`netgd` `via="auto"` switches to HTTP). `POST /api/session/end` with `exit: true` returns to dc-tool-ip |
| DC TOOLBOX | DC TOOLBOX（`tools/netgd-menu`）の X →「SD / VMU Manager」/ X → "SD / VMU Manager" in DC TOOLBOX | 単体と同じ。Y を 1 秒で DC Toolbox のメニューに戻る / same as standalone; hold Y 1 s to return to the DC Toolbox menu |

- 網の立ち上げは netgd-menu の `nm_net` 層（`../netgd-menu/src/net_kos.c` と `nm_netup.c` をその場でコンパイル、読むだけ）。IP は固定（`NET_IP`、DHCP を待たない）、dcload のときは dcload の IP。`eth_init()` を 1 回 → 全 netif に IP → `net_init(0)` を別スレッドで時間制限つき（30 秒）→ PC の ARP を 8 秒まで → `fs_dclsocket` は終了の引き渡し（DC00）のためだけ。`net_init` が失敗したら二度目はしない（KOS 2.3 は assert で落ちる）。

  The network bring-up uses netgd-menu's `nm_net` layer (`../netgd-menu/src/net_kos.c` and `nm_netup.c` are compiled in place, read only). The IP is fixed (`NET_IP`, no DHCP wait), or dcload's IP under dcload. `eth_init()` once → IP on all netifs → `net_init(0)` in another thread with a time limit (30 s) → ARP the PC for up to 8 s → `fs_dclsocket` is only for the hand-over on exit (DC00). If `net_init` fails it is not tried a second time (KOS 2.3 crashes on an assert).
  - 2026-12-04 実機：前の上げ方（セーブマネージャ `net.c` と同じ、`net_init` のあと `fs_dclsocket_init`）は dcload の下で「bringing up the BBA ...」のまま止まった（ping は返るが 80 番が開かない。`fs_dclsocket_init()` が PC の ARP で回り続ける、R175）。

    2026-12-04 on hardware: the previous way of bringing it up (the same as the save manager's `net.c`: `fs_dclsocket_init` after `net_init`) stayed at "bringing up the BBA ..." under dcload (ping answered but port 80 did not open; `fs_dclsocket_init()` keeps spinning on the PC's ARP, R175).
  - 各段階は画面の下 3 行（`net: ...`）に出る。dcload のコンソールに出るのは KOS が BBA を取るまで（`NET: DC ... PC ...` あたりまで）。そのあとは画面だけ。

    Each step is shown in the bottom 3 lines of the screen (`net: ...`). The dcload console shows output only until KOS takes the BBA (up to about `NET: DC ... PC ...`). After that, the screen only.
  - KOS が BBA を持っている間は dcload の `/pc/`（同じ BBA で dcload のシステムコール）を使わない。`fs_dclsocket` の `/pc/`（KOS の網の上）は未試験なので使わない（`g_mgr.pc_sources = 0`）。

    While KOS holds the BBA, dcload's `/pc/` (dcload system calls over the same BBA) is not used. The `/pc/` of `fs_dclsocket` (on KOS's network) is untested and not used (`g_mgr.pc_sources = 0`).
  - 受付のソケットは `bind`/`listen` の前に `SO_RCVBUF` = 20 KiB（受けたソケットが引き継ぐ。16 KiB の `recv` が窓に入る、R178）。受付は 1 回だけ作って閉じない（KOS 2.3 は受付の受信バッファを解放しない）。

    The listening socket gets `SO_RCVBUF` = 20 KiB before `bind` / `listen` (accepted sockets inherit it; a 16 KiB `recv` fits in the window, R178). The listener is created once and never closed (KOS 2.3 does not free a listener's receive buffer).
- 画面の言語（R275、実機未検証）：本体の言語の設定（フラッシュ ROM の syscfg、起動時に 1 回）が日本語なら日本語、それ以外と読めないときは英語。切り替えの操作は無い。

  Screen language (R275, not verified on hardware): Japanese if the console's language setting (flash ROM syscfg, read once at start) is Japanese, English otherwise or if it cannot be read. There is no control to switch it.
- 画面：版と IP、SD セッションの状態（ARM の残り秒）、最後の要求、許可の確認（**A：許可／B：拒否**）、「Dreamcast をリセットしてください」。**START** で「この起動中は全部許可」（`GDEMU.ini` の書き込みは対象外）。

  Screen: version and IP, state of the SD session (seconds left on ARM), the last request, the approval question (**A: approve / B: deny**), "reset the Dreamcast". **START** = "approve everything during this run" (writing `GDEMU.ini` is excluded).
- 終わりの画面：`POST /api/session/end` の後（と、書いた後にセッションを失ったとき）は画面全体が赤くなり、大きな「RESET THE / DREAMCAST NOW」と「Dreamcast をリセットしてください」を出し続ける（R219 の実機で 1 行の案内に気づかなかったため）。PC がまた ARM すると普通の画面に戻る。VMU の許可待ちの間だけは普通の画面（A／B）。**SD に何も書いていないとき**（`ls`・`df` だけで `end`）は赤くせず、普通の画面の 5 行目に `SD session closed (nothing written, no reset)`（リセット不要。2026-12-05 の実機の指摘）。

  End screen: after `POST /api/session/end` (and when the session is lost after writing) the whole screen turns red and keeps showing a large "RESET THE / DREAMCAST NOW" and "Reset the Dreamcast" (because the one-line notice was missed on hardware in R219). If the PC ARMs again it returns to the normal screen. Only while waiting for a VMU approval is the normal screen (A / B) shown. **When nothing was written to the SD card** (`end` after only `ls` / `df`) it does not turn red; line 5 of the normal screen says `SD session closed (nothing written, no reset)` (no reset needed; feedback from hardware on 2026-12-05).
- 画面の幅：中核の行は **1 行 50 文字**（`MGR_UI_COLS`。もとの BIOS フォント 12×24、x = 16 の幅。KOS の画面は今は下の「DC の画面」の描画で、BIOS フォントは使わない）。決まった文は 50 文字以下、長さが決まらない行（許可の質問・状態の 1 行・G1 の診断）は `mgr_ui_wrap` が空白で折るか `..` で切る。許可の画面の行は `APPROVAL NEEDED (58 s left):`／質問（2 行まで）／`A: approve    B: deny    (no answer = deny)`（新しい画面は質問の全文を枠の中で折り返し、切らない）。ホスト版は 50 文字を超える描画を数える（`GET /api/test/screen` の `overflow`、テストは 0 を確かめる）。

  Screen width: a core row is **50 characters** (`MGR_UI_COLS`; the width of the former BIOS font 12×24 at x = 16. The KOS screen is now drawn by the renderer in "Screens on the DC" below and does not use the BIOS font). Fixed texts are 50 characters or fewer; rows of variable length (approval question, state line, G1 diagnostics) are folded at blanks or cut with `..` by `mgr_ui_wrap`. The rows of the approval screen are `APPROVAL NEEDED (58 s left):` / the question (up to 2 lines) / `A: approve    B: deny    (no answer = deny)` (the new screen wraps the whole question inside a box and never cuts it). The host build counts drawing beyond 50 characters (`overflow` of `GET /api/test/screen`; the test checks it is 0).
- 許可の 60 秒は**質問が画面に出ていた時間**で数える（`mgr_approval_prompt` を画面のスレッドが呼ぶたびに足す。1 回に最大 1 秒、時計が戻ったら 0）。出せないまま 300 秒で切る。時間切れの `message` と `GET /api/approvals/{id}` の `shown_ms`・`frames`・`age_ms` に DC の見え方が出る（2026-12-05 の実機：selftag の許可が画面に出ないまま時間切れ。原因はコードからは特定できていない。直したあとの実機では `install-mgr` の質問が出て A が通った（R221）。

  The 60 s of an approval are counted as **the time the question was on the screen** (added each time the screen thread calls `mgr_approval_prompt`; at most 1 s per call, 0 if the clock goes back). Cut off at 300 s if it cannot be shown. The `message` on timeout and `shown_ms`, `frames`, `age_ms` of `GET /api/approvals/{id}` show how the DC saw it (hardware, 2026-12-05: the selftag approval timed out without appearing on screen; the cause could not be identified from the code. On hardware after the fix, the `install-mgr` question appeared and A went through (R221)).

### 単体起動の入れ方（GDmenu） / Installing for standalone start (GDmenu)

1. `.\build.ps1 -Cdi`（または DreamSDK で `make cdi`）。`netgd-mgr.cdi`（`mkdcdisc -N`：データトラックを詰め物で埋めない、約 6 MB）と、SD に写すフォルダ `build/sd/netgd-mgr/`（`netgd-mgr.cdi`・`name.txt`・`NETGD-MGR.TAG`・`FONT-OFL.txt` = 画面のフォントのライセンス）ができる。

   `.\build.ps1 -Cdi` (or `make cdi` in DreamSDK). This makes `netgd-mgr.cdi` (`mkdcdisc -N`: the data track is not padded; about 6 MB) and the folder to copy to the SD card, `build/sd/netgd-mgr/` (`netgd-mgr.cdi`, `name.txt`, `NETGD-MGR.TAG`, `FONT-OFL.txt` = the licence of the screen font).
2. SD のルートに空いている番号のフォルダ（例 `/90`）を作り、`build/sd/netgd-mgr/` のファイルを入れる。GDmenu の一覧を作り直す道具（GDMenu Card Manager など）を使うなら、それで足してもよい（`NETGD-MGR.TAG` を消さないこと）。

   Create a folder with a free number in the SD root (e.g. `/90`) and put the files of `build/sd/netgd-mgr/` in it. If you use a tool that rebuilds GDmenu's list (GDMenu Card Manager etc.), you may add it with that (do not delete `NETGD-MGR.TAG`).
3. GDmenu から「NETGD MANAGER」を起動する。画面に `(standalone)` と IP が出る。

   Start "NETGD MANAGER" from GDmenu. The screen shows `(standalone)` and the IP.

**`NETGD-MGR.TAG` が自分のフォルダの印**：b4 には GDmenu が起動したフォルダを答えるコマンドが無い（`E0 13` INFO・`52 00` VERSION を調べたが無い）ので、単体起動の netgd-mgr は ARM のたびにルート直下のフォルダで `NETGD-MGR.TAG` を探し、見つけたフォルダ（最大 32 個。超えたら変更を全部断る：`self_unknown`）をガード G5（`reason: "self"`）で守る（`/api/info` の `guard.self_folders`）。中身は何でもよい。**目印は普通の書き込みでは作れない**（`reason: "tag"`）。置くのは、カードリーダーで `make cdi` のフォルダを写すか、**PC から `netgd install-mgr --slot N`**（CDI を送り、`POST /api/sd/selftag` で DC が「netgd-mgr の CDI（IP.BIN の題名 `NETGD MANAGER`、または netgd-mgr を Tools メニューから起動する DC TOOLBOX ディスクの `DC TOOLBOX`（2026-12-10、`tools/netgd-menu/README_ja.md`））1 つと `name.txt`・`NETGD.MF` だけのフォルダ」と確かめ、**DC の A** のあとで目印を作る。外すのは `netgd install-mgr --untag /N`、これも A。仕様 §9.3）。探すのはルートを 1 回読むだけ（各フォルダはエントリのクラスタから開く）で、ARM の時間はフォルダ数に比例。置き忘れると守られない（netgd-mgr は RAM で動くので消されても動き続けるが、カードからは無くなる）。dcload の下では守らない（カードから動いていないので、PC から更新できる）。netgd-mgr を入れ替えるときは dcload で起動するか、カードを PC で直接書き換える。

**`NETGD-MGR.TAG` marks its own folder**: b4 has no command that answers which folder GDmenu started (`E0 13` INFO and `52 00` VERSION were checked; neither does), so a standalone netgd-mgr searches the folders directly under the root for `NETGD-MGR.TAG` at every ARM and protects the folders found (up to 32; above that it refuses all changes: `self_unknown`) with guard G5 (`reason: "self"`) (`guard.self_folders` of `/api/info`). The contents do not matter. **The marker cannot be created by ordinary writes** (`reason: "tag"`). It is placed either by copying the folder of `make cdi` with a card reader, or **from the PC with `netgd install-mgr --slot N`** (sends the CDI; with `POST /api/sd/selftag` the DC checks that the folder holds only "one netgd-mgr CDI (IP.BIN title `NETGD MANAGER`, or `DC TOOLBOX` of the DC TOOLBOX disc that starts netgd-mgr from its Tools menu (2026-12-10, `tools/netgd-menu/README_ja.md`)) plus `name.txt` and `NETGD.MF`", and creates the marker after **A on the DC**. Removing it is `netgd install-mgr --untag /N`, also with A. Spec §9.3). The search reads the root once (each folder is opened from its entry's cluster), so ARM time is proportional to the number of folders. If the marker is forgotten the folder is not protected (netgd-mgr runs in RAM, so it keeps running if deleted, but it is gone from the card). Under dcload it is not protected (it is not running from the card, so it can be updated from the PC). To replace netgd-mgr, start it under dcload or rewrite the card directly on a PC.

### DC Toolbox のメニューに戻る（Y を 1 秒、2026-12-11） / Returning to the DC Toolbox menu (hold Y for 1 s, 2026-12-11)

DC TOOLBOX（`tools/netgd-menu` の `make toolsdisc`）の X →「SD / VMU Manager」で起動したあと、リセットせずに DC Toolbox のメニューへ戻る（`src/mgr_back.c`）。

After being started by X → "SD / VMU Manager" in DC TOOLBOX (`make toolsdisc` of `tools/netgd-menu`), it returns to the DC Toolbox menu without a reset (`src/mgr_back.c`).

- 操作：**Y だけを 1 秒押し続ける**（`MGR_BACK_HOLD_MS`）。画面の 15 行目（0 から数えて 14）に `hold Y 1 s: back to the DC Toolbox menu`。Y そのものを一度離したのを見てから数える（`ng_btnguard` に Y だけの状態を渡す。押しっぱなしの Y に A などを足しても「Y を離した」にはならない、Sonnet レビュー 2026-12-11）、他のボタン（A・B・X・START）を一緒に押すと時間を数え直し、ありえないパッドの状態では数えない（離したのを見るところからやり直し）。1 回押し続けて 1 回だけ。

  Operation: **hold only Y for 1 s** (`MGR_BACK_HOLD_MS`). Line 15 of the screen (14 counting from 0) says `hold Y 1 s: back to the DC Toolbox menu`. It counts only after Y itself has been seen released (`ng_btnguard` is given a Y-only state; adding A etc. to a stuck Y does not count as "Y released"; Sonnet review 2026-12-11). Pressing another button (A, B, X, START) with it restarts the count, and an impossible pad state is not counted (it starts over from seeing the release). Once per hold.
- 断る場合（何も触らず、5 行目に理由）：

  When it refuses (touches nothing, reason on line 5):
  - dcload の下：`dcload mode: no back here (PC: netgd end --exit)`。dc-tool-ip に戻るのは今までどおり PC の `netgd end --exit`（`POST /api/session/end` の `exit: true`）。

    Under dcload: `dcload mode: no back here (PC: netgd end --exit)`. Returning to dc-tool-ip is still `netgd end --exit` on the PC (`exit: true` of `POST /api/session/end`).
  - 許可の質問が出ている（または A のあとで実行中）：`Back refused: answer the question (A / B) first`。

    An approval question is up (or running after A): `Back refused: answer the question (A / B) first`.
  - ジョブ・イメージのジョブ・**VMU の書き込み**が動いている：`Back refused: an SD job or VMU write is running`。START の「全部許可」中の VMU の書き込みは許可（A）を通らずに HTTP のスレッドでそのまま書くので、書き込みの数を数えて（`mgr_vmu_write_begin`／`end`、g_st の中）断る。「戻る」が始まった後（`leaving`、同じ g_st の中で立てる）は VMU の書き込みを始めない（`503 leaving`）ので、確かめてから始まるまでの隙間も無い（Sonnet レビュー 2026-12-11）。

    A job, image job or **VMU write** is running: `Back refused: an SD job or VMU write is running`. A VMU write during START's "approve everything" is written directly in the HTTP thread without an approval (A), so writes are counted (`mgr_vmu_write_begin` / `end`, inside g_st) and refused. After "back" has started (`leaving`, set in the same g_st) no VMU write is started (`503 leaving`), so there is no gap between the check and the start (Sonnet review 2026-12-11).
  - **NetGD と分からない**（純正 GDEMU など）：単体起動の Manager は起動時に `52 00`（GDEMU_VERSION、純正の記録と同じ CDB、`fw_probe_gdemu`）だけを 1 回送る。5.20.0（NetGD）と答えたか、前に `E0 03` VERSION が `OGDM` と答えたときだけ 15 行目に「戻る」を出す。それ以外は 15 行目 `no back here (NetGD not found): RESET to leave`、Y には `Back refused: GDEMU 5.20.5 is not NetGD` と出して**何も送らない**（パッドだけで純正ファームに `E0 03`・`E0 10` が出ていた、R254 の低、段階 0）。起動時に `52 00` に答えが無かったときは、Y のときに SD の鍵の下で `52 00` だけをもう一度送り、NetGD でなければ `Back refused: no NetGD answer to 52 00`。

    **Not known to be NetGD** (stock GDEMU etc.): a standalone Manager sends only `52 00` (GDEMU_VERSION, the same CDB as in the stock records, `fw_probe_gdemu`) once at start. Line 15 offers "back" only if the answer was 5.20.0 (NetGD) or `E0 03` VERSION had answered `OGDM` before. Otherwise line 15 says `no back here (NetGD not found): RESET to leave`, Y shows `Back refused: GDEMU 5.20.5 is not NetGD` and **sends nothing** (`E0 03` / `E0 10` had been sent to stock firmware by the pad alone; R254 low, stage 0). If `52 00` got no answer at start, only `52 00` is sent once more under the SD lock at Y, and if it is not NetGD: `Back refused: no NetGD answer to 52 00`.
  - **SD に何か書いた後**（`reset_required`）：`Back refused: SD written, press RESET instead`。NetGD はリセットのあとでないカードを読み直さないので、この場合は今までどおり RESET（GDmenu に戻る）→ GDmenu から DC TOOLBOX を選び直す。

    **After anything has been written to the SD card** (`reset_required`): `Back refused: SD written, press RESET instead`. NetGD does not re-read the card except after a reset, so in this case, as before: RESET (back to GDmenu) → choose DC TOOLBOX again from GDmenu.
- 戻り方（どれかが失敗したら Manager に残る。理由は 5 行目）：

  How it returns (if any step fails it stays in the Manager, reason on line 5):
  1. PC の接続を終わらせる（`mgr_http_quiesce`、3 秒まで）：新しい接続は受けない、開いている接続は答えのあと閉じる、処理中の要求は終わるまで待つ。長い待ち（`GET /api/events` の long poll、`DELETE /api/jobs/{id}` の停止待ち、`POST /api/session/end` の `abort` の待ち）は保留（`http_hold`）を見てすぐ答える（段階 0）。API は `503 leaving`。3 秒で終わらなければ何も触らずに断る（`Back refused: the PC is still busy, try again`）。網を落とすときに、ソケットの呼び出しの途中のスレッドを残さないため（2026-12-11 の追加）。

     Finish the PC's connections (`mgr_http_quiesce`, up to 3 s): new connections are not accepted, open ones are closed after their answer, requests in progress are waited for. Long waits (the long poll of `GET /api/events`, the stop wait of `DELETE /api/jobs/{id}`, the `abort` wait of `POST /api/session/end`) see the hold (`http_hold`) and answer at once (stage 0). The API gives `503 leaving`. If not finished in 3 s, it refuses without touching anything (`Back refused: the PC is still busy, try again`), so that no thread is left inside a socket call when the network is taken down (added 2026-12-11).
  2. SD の鍵を取る（5 秒まで）。上の条件をもう一度確かめる。

     Take the SD lock (up to 5 s). Check the conditions above again.
  3. SD セッションが ARM でなければ ARM（読むだけ。カードを読む道はデバイス 1 しかない）。

     If the SD session is not ARMed, ARM it (read only; the only way to read the card is device 1).
  4. `NETGD-MGR.TAG` のフォルダのうち、イメージの IP.BIN の題名が `DC TOOLBOX` のものを探す。**ちょうど 1 つ**でなければ断る（0 個：`no tagged DC TOOLBOX folder`、2 個以上：どれが動いているか分からないので `Back failed: N DC TOOLBOX folders: press RESET`、フォルダの名前はログに。印のフォルダが `MGR_SELF_MAX`（32）を超えると残りが見えないので `Back failed: N tagged folders (max 32)`）。b4 には今のフォルダを答えるコマンドが無く、GDmenu から起動された DC TOOLBOX のメニュー自身も自分のフォルダを知らないので、メニューからの RAM の引き渡しでは足りるものが増えない。だからカードで決める（G5 の印と同じ考え）。そのフォルダの b4 の位置（`52 82 n` の n は「イメージのあるフォルダの何番目か」）を netgd-menu の `nm_fw_position`（`../netgd-menu/src/nm_fwpos.c`、ファームと同じ生のディレクトリの読み方）で求める。

     Among the folders with `NETGD-MGR.TAG`, find those whose image has the IP.BIN title `DC TOOLBOX`. Refuse unless there is **exactly one** (0: `no tagged DC TOOLBOX folder`; 2 or more: it is unknown which one is running, so `Back failed: N DC TOOLBOX folders: press RESET`, folder names go to the log; if marked folders exceed `MGR_SELF_MAX` (32) the rest cannot be seen, so `Back failed: N tagged folders (max 32)`). b4 has no command that answers the current folder, and the DC TOOLBOX menu started from GDmenu does not know its own folder either, so a hand-over in RAM from the menu would add nothing. So it is decided from the card (the same idea as the G5 marker). The b4 position of that folder (the n of `52 82 n` is "which of the folders with images") is found with netgd-menu's `nm_fw_position` (`../netgd-menu/src/nm_fwpos.c`, reading the raw directory the same way as the firmware).
  5. セッションを終える（アンマウント、DISARM。b4 は ARM の間 `52 82` を断る）。INFO でまだ ARM なら、または INFO に答えが無ければ断る（`Back failed: no INFO after the session end`、段階 0）。G1 のバスの保護を確かめ直す。**ここまでの失敗は網を残したまま Manager に戻る。**

     End the session (unmount, DISARM; b4 refuses `52 82` while ARMed). Refuse if INFO still says armed or INFO gets no answer (`Back failed: no INFO after the session end`, stage 0). Check the G1 bus protection again. **A failure up to here keeps the network and returns to the Manager.**
  6. **網を落とす**（`mgr_plat_back_netdown` = `nm_net_shutdown`、netgd-menu の tool の起動と `netgd end --exit` と同じ）：KOS の `net_shutdown`（`kernel/net/net_core.c`：網のスレッド、TCP/UDP/ソケット、各 netif の `if_stop`・`if_shutdown` = `broadband_adapter.c` の `bba_if_stop`（受信スレッドを join）と `bba_hw_shutdown`（`RT_RXCONFIG = 0` で受信を止め、G2 の `ASIC_EVT_EXP_PCI` 割り込みを切って外す））。`52 82` の前にするのは、rstgrace の 8 秒の中に遅い処理を入れないため。

     **Take the network down** (`mgr_plat_back_netdown` = `nm_net_shutdown`, the same as starting a tool from netgd-menu and `netgd end --exit`): KOS's `net_shutdown` (`kernel/net/net_core.c`: network threads, TCP/UDP/sockets, `if_stop` / `if_shutdown` of each netif = `bba_if_stop` (joins the receive thread) and `bba_hw_shutdown` of `broadband_adapter.c` (stops reception with `RT_RXCONFIG = 0`, disables and removes the G2 `ASIC_EVT_EXP_PCI` interrupt)). Done before `52 82` so that no slow processing falls inside rstgrace's 8 s.
  7. `52 82 n`。**断られたら**（CHECK、ディスクは前のまま）網はもう戻せない（KOS 2.3 は 2 回目の `net_init` ができない）ので、5 行目に `Back failed (52 82 n refused): press RESET`、15 行目に `Network off after a failed back: press RESET`、Y はもう効かない（`Network is off: press RESET`）。

     `52 82 n`. **If refused** (CHECK; the disc stays as before) the network cannot be restored (KOS 2.3 cannot do a second `net_init`), so line 5 says `Back failed (52 82 n refused): press RESET`, line 15 says `Network off after a failed back: press RESET`, and Y no longer works (`Network is off: press RESET`).
  8. 割り込みを止める（`mgr_plat_back_irqoff`：`irq_disable`、始まっている maple の DMA は終わるまで待つ、上限つき）。KOS 9ba0350f の `arch_menu`（`kernel/arch/dreamcast/kernel/init.c`）は `syscall_system_bios_menu`（`hardware/syscalls.c`：BIOS の system ベクタ 0x8C0000E0 へ飛ぶだけ）で、`irq_disable` も `arch_shutdown` もしない。そのままだと BIOS（または GDmenu のフック、R242）が機械を取る間に KOS のタイマー・vblank（maple）の割り込みが KOS の VBR で入りうる。いまの再起動の `arch_reboot`（9）は自分でも `irq_disable` する（2 回目は何もしない）が、maple の DMA は待たないので、この手順は残す。`arch_abort`・`arch_auto_shutdown` も先に `irq_disable` する。この後はロック・ログ・描画をしない。

     Disable interrupts (`mgr_plat_back_irqoff`: `irq_disable`; a maple DMA already started is waited for, with a limit). `arch_menu` of KOS 9ba0350f (`kernel/arch/dreamcast/kernel/init.c`) is `syscall_system_bios_menu` (`hardware/syscalls.c`: only jumps to the BIOS system vector 0x8C0000E0) and does neither `irq_disable` nor `arch_shutdown`. Left like that, KOS's timer / vblank (maple) interrupts could arrive with KOS's VBR while the BIOS (or GDmenu's hook, R242) takes over the machine. The current restart's `arch_reboot` (9) does `irq_disable` itself (a second time does nothing) but does not wait for maple DMA, so this step is kept. `arch_abort` and `arch_auto_shutdown` also `irq_disable` first. No locks, logs or drawing after this.
  9. 再起動（`arch_reboot`。DC TOOLBOX のメニューの既定の起動と同じ。2026-12-12 R271 で `arch_menu` から変えた）。KOS 9ba0350f の `arch_reboot`（`kernel/arch/dreamcast/kernel/init.c`）は `dbglog`・`irq_disable` のあと 0xA0000000（P2、BIOS のリセットの入口）へ飛ぶだけで、`arch_menu` と同じく `arch_shutdown`・atexit・デストラクタを呼ばず、何も止めない（`arch_abort` のような WDT・UBC・maple の DMA・PVR・SPU の停止もしない）。だから準備（6 と 8）はそのまま。ファームの rstgrace（R242：`52 82` が GOOD のあと 8 秒以内の最初の DC_RSTn は `reset_goto` にしない）で BIOS が DC TOOLBOX のディスクを起動し、メニューが最初から出る。`arch_menu` をやめた理由：それがリセットになるのは GDmenu から起動したとき（GDmenu のベクタのフック、R242・R243）だけで、Toolbox を電源投入のメニュー（`GDEMU.ini` の `reset_goto` が Toolbox のフォルダ）にすると純正の BIOS メニューに止まった（LOG R270 B-5）。

     Restart (`arch_reboot`; the same as the DC TOOLBOX menu's default start. Changed from `arch_menu` in R271, 2026-12-12). `arch_reboot` of KOS 9ba0350f (`kernel/arch/dreamcast/kernel/init.c`) only does `dbglog` and `irq_disable`, then jumps to 0xA0000000 (P2, the BIOS reset entry); like `arch_menu` it calls neither `arch_shutdown`, atexit nor destructors and stops nothing (it does not stop the WDT, UBC, maple DMA, PVR or SPU as `arch_abort` does). So the preparation (6 and 8) stays. With the firmware's rstgrace (R242: the first DC_RSTn within 8 s after a GOOD `52 82` does not go to `reset_goto`), the BIOS boots the DC TOOLBOX disc and the menu appears from the start. Why `arch_menu` was dropped: it becomes a reset only when started from GDmenu (GDmenu's vector hook, R242/R243), and with the Toolbox as the power-on menu (`reset_goto` in `GDEMU.ini` being the Toolbox folder) it stopped at the stock BIOS menu (LOG R270 B-5).
  - 実機で確かめたこと：Toolbox を電源投入のメニューにしたとき、netgd-menu の起動を `restart the console`（`arch_reboot`）に切り替えるとゲームが自動で起動した（R270 B-3）。**「戻る」を `arch_reboot` にしたものと、`reset_goto=1`（GDmenu から起動）での `arch_reboot` の「戻る」は実機では未確認。**

    Verified on hardware: with the Toolbox as the power-on menu, switching netgd-menu's start to `restart the console` (`arch_reboot`) made the game start by itself (R270 B-3). **"Back" using `arch_reboot`, and "back" with `arch_reboot` under `reset_goto=1` (started from GDmenu), are not verified on hardware.**
- 失敗したときのセッション：「戻る」が自分で ARM した（PC がまだ何も頼んでいない idle だった）ときは、DISARM のあと **idle に戻す**（PC の次の SD の要求が今までどおり ARM する。何も書いていないときだけ）。PC が ARM していたセッションは、`52 82` の前に終えるので失敗のあとは `ended`（PC は `409 session_ended` を受けて `POST /api/session/arm` からやり直す）。

  Session after a failure: if "back" ARMed by itself (it was idle, the PC had not asked for anything), it **returns to idle** after DISARM (the PC's next SD request ARMs as before; only when nothing was written). A session ARMed by the PC is ended before `52 82`, so after a failure it is `ended` (the PC gets `409 session_ended` and starts again with `POST /api/session/arm`).
- 単体の netgd-mgr（`NETGD MANAGER`）から Y を押しても、カードの DC TOOLBOX のフォルダへ行く（同じ探し方）。

  Pressing Y in a standalone netgd-mgr (`NETGD MANAGER`) also goes to the card's DC TOOLBOX folder (found the same way).
- 網が上がらなかった（BBA なし）ときも Y は効く（そのときの画面ループが Y だけを見る）。このとき `nm_net_shutdown` は KOS の `net_shutdown` を呼ばないが、危険は無い：BBA に触れた後の失敗は `net_init` の -1 だけで、そのとき KOS の `net_dev_init` 自身が `if_shutdown`（= `bba_hw_shutdown`：受信を止め G2 の割り込みを切って外す）を呼び、網のスレッドやソケットの層は作らない。残るのは `bba_if_start` の受信スレッド（セマフォで止まったまま）だけで、再起動の前に割り込みも止める（`src/plat_kos.c` の `mgr_plat_back_netdown` の注釈）。

  Y also works when the network did not come up (no BBA) (the screen loop of that case watches Y only). `nm_net_shutdown` then does not call KOS's `net_shutdown`, but there is no danger: the only failure after touching the BBA is `net_init`'s -1, and then KOS's `net_dev_init` itself calls `if_shutdown` (= `bba_hw_shutdown`: stops reception, disables and removes the G2 interrupt) and creates neither the network threads nor the socket layer. Only the receive thread of `bba_if_start` remains (stopped on a semaphore), and interrupts are also disabled before the restart (see the comment of `mgr_plat_back_netdown` in `src/plat_kos.c`).
- ホストの試験：`test/test_unit.c` の `t_back_decide`（断る理由と順番）・`t_back_pad`（押し始めから押しっぱなし、短い押し、他のボタンと一緒、ありえない状態、1 回に 1 回）、`test/test_http.py` の `BackTest`（ARM なしから・PC の ARM 中・質問中・書いた後・2 つ・印なし・`52 82` を断られる（網は落ちた後なので RESET の表示）・ARM できない・dcload・PC の接続が終わらない（`pcbusy`）・`make toolsdisc` の本物の CDI・「全部許可」中の VMU の書き込み（`sim?vmu_delay=` で書き込みを長くする）。失敗のあと idle に戻ることも見る。手順の順番 `quiesce lock arm find end bus netdown mount irqoff reboot` と、`52 82` がセッション中に送られないことを確かめる）。ホスト版の `POST /api/test/back` が UI のスレッドと同じ処理を呼ぶ（`clear=1` で `leaving` を戻す）、`POST /api/test/sim?fw_list=1,3,5,7` が b4 の位置の表。

  Host tests: `t_back_decide` (refusal reasons and order) and `t_back_pad` (held from the start of the press, short press, with other buttons, impossible states, once per hold) in `test/test_unit.c`, and `BackTest` in `test/test_http.py` (from no ARM, during the PC's ARM, during a question, after writing, two folders, no marker, `52 82` refused (the RESET notice, as the network is already down), cannot ARM, dcload, PC connection not finishing (`pcbusy`), the real CDI of `make toolsdisc`, a VMU write during "approve everything" (`sim?vmu_delay=` makes the write long). It also checks the return to idle after failures, the order of steps `quiesce lock arm find end bus netdown mount irqoff reboot`, and that `52 82` is not sent during a session). The host build's `POST /api/test/back` calls the same processing as the UI thread (`clear=1` resets `leaving`), and `POST /api/test/sim?fw_list=1,3,5,7` is the table of b4 positions.
- 実機：T6a（PC なしで戻る、R256、2026-12-11、フォルダ 02 の DC TOOLBOX）、T6b（PC が読んだ後に戻る）・T6c（書いた後は戻らない、R258）、T6d（dcload の下では戻らない、R261）を確認。かかる秒数は未確認。段階 0 の修正（下の純正 GDEMU・INFO・印の数・長い待ち）は、そのディスクで単体の「戻る」と dcload の下の拒否を確認（R261）したが、純正 GDEMU・INFO に答えが無い場合・印が 32 を超える場合・長い待ちの道は実機未確認。

  Hardware: T6a (return without a PC, R256, 2026-12-11, DC TOOLBOX in folder 02), T6b (return after the PC had read) and T6c (no return after writing, R258), and T6d (no return under dcload, R261) verified. How many seconds it takes is not verified. The stage-0 fixes (stock GDEMU, INFO, number of markers, long waits below): standalone "back" and the refusal under dcload were verified with that disc (R261), but stock GDEMU, the case of no INFO answer, more than 32 markers and the long-wait paths are not verified on hardware.

## ゲームの名前（`GET /api/sd/title`、`GET /api/sd/ls?titles=1`） / Game names (`GET /api/sd/title`, `GET /api/sd/ls?titles=1`)

フォルダのイメージの IP.BIN（GDI は LBA 45000 のデータトラック、CDI は最後のセッションの最初のトラック（ファームが起動するトラック）の最初のセクタ）から題名・品番・版・日付・地域を読み、無ければ `name.txt` の 1 行目（`src/mgr_title.c`）。フォルダの中身の CRC で変化を見て RAM にキャッシュする（256 フォルダ、マウントのたびに捨てる）。壊れた `.gdi`・CDI は名前なしで、エラーにしない。仕様 §11.1。

Title, product number, version, date and region are read from the IP.BIN of the folder's image (GDI: the data track at LBA 45000; CDI: the first sector of the first track of the last session (the track the firmware boots)); otherwise line 1 of `name.txt` (`src/mgr_title.c`). Changes are detected by a CRC of the folder's contents and cached in RAM (256 folders, discarded at every mount). A broken `.gdi` / CDI has no name and is not an error. Spec §11.1.

## SD 書き込みセッション / SD write session

1. 最初の `/api/sd/*` 要求（か `POST /api/session/arm`）で、G1 バス保護を外す →（NetGD と分かっていなければ）`52 00` だけを送り、5.20.0（NetGD）でなければ `E0` を 1 個も送らずに `503 no_sdw`（純正 GDEMU、単体でも dcload でも。段階 0）→ `E0 03` VERSION（`FW_CAP_SDW` が無ければ `503 no_sdw`）→ `E0 10 "NGSW"` に 600 秒で ARM → INFO で armed を確かめてから初めてデバイス 1 に触る → FAT32 を速いマウント（netgd-recv R217）。

   At the first `/api/sd/*` request (or `POST /api/session/arm`): remove the G1 bus protection → (unless already known to be NetGD) send only `52 00`, and unless it is 5.20.0 (NetGD) answer `503 no_sdw` without sending a single `E0` (stock GDEMU, standalone or under dcload; stage 0) → `E0 03` VERSION (`503 no_sdw` without `FW_CAP_SDW`) → ARM for 600 s with `E0 10 "NGSW"` → confirm armed with INFO before touching device 1 for the first time → fast mount of FAT32 (netgd-recv R217).
2. 作業スレッドが 30 秒ごとに INFO（`E0 13`）を出してファームの無通信タイムアウトを延ばす。armed でない・拒否数が増えた → `lost`。以後 SD 要求は全部 `409 rearm_needed`。FatFs は**入出力なしで**忘れる（閉じたデバイス 1 に触ると KOS g1ata が止まるため）。

   A worker thread sends INFO (`E0 13`) every 30 s to extend the firmware's idle timeout. Not armed, or the refusal count increased → `lost`. From then on every SD request gives `409 rearm_needed`. FatFs is forgotten **without I/O** (touching the closed device 1 stops KOS g1ata).
3. `POST /api/session/end`：未完了のアップロードの `~NGTMP.$$$` を消す → アンマウント → DISARM（`E0 11`）→ 画面に「Dreamcast をリセット」。b4 はリセットのあとでしかカードを読み直さない。

   `POST /api/session/end`: delete `~NGTMP.$$$` of unfinished uploads → unmount → DISARM (`E0 11`) → "reset the Dreamcast" on screen. b4 re-reads the card only after a reset.

## ガード（DC 側で必ず守る） / Guards (always enforced on the DC side)

`/`・`/NETGD.BIT`・`/NETGD.OGF`・`/01` とその中・マウント中のイメージのフォルダ・自分のフォルダ（単体起動のとき）は、変更（書き込み・作成・名前変更・削除）しない。それらを中に含むフォルダは削除・名前変更しない。`/GDEMU.INI`・`/GDEMU.CFG` は `force=1` + DC の A のときだけ。再帰削除で 64 を超えるときは DC の A。パスは ASCII だけ、`..` なし。

`/`, `/NETGD.BIT`, `/NETGD.OGF`, `/01` and its contents, the folder of the mounted image and its own folder (standalone) are never changed (write, create, rename, delete). Folders that contain them are not deleted or renamed. `/GDEMU.INI` and `/GDEMU.CFG` only with `force=1` + A on the DC. A recursive delete of more than 64 entries needs A on the DC. Paths are ASCII only, without `..`.

マウント中のフォルダ：b4 にはそれを答えるコマンドが無いので、`GDEMU.INI` の `reset_goto`（b4 が起動するフォルダ）、無ければ `GDEMU.CFG` の `image=`（netgd-recv の `ngfs_default_image`）。どちらも無ければ b4 は 01 を起動する（01 は元から守られている）。ファームの許可リストは別に、マウント中のイメージのクラスタへの書き込みを拒否する（INFO の `refused`）。

The mounted folder: b4 has no command that answers it, so `reset_goto` of `GDEMU.INI` (the folder b4 boots), otherwise `image=` of `GDEMU.CFG` (netgd-recv's `ngfs_default_image`). With neither, b4 boots 01 (01 is protected anyway). The firmware's allow list separately refuses writes to the clusters of the mounted image (`refused` of INFO).

## ファイル / Files

| ファイル / File | 内容 / Contents |
|----------|------|
| `src/main_kos.c` | KOS の起動、BBA を上げる、スレッド、画面ループ / KOS start-up, bringing up the BBA, threads, screen loop |
| `src/plat_kos.c` | KOS の時計・ソケット・`/pc/`・画面（中核の行を取って `mgr_view.c` と netgd-ui で描く）・パッド・FatFs の時計 / KOS clock, sockets, `/pc/`, screen (takes the core's rows and draws them with `mgr_view.c` and netgd-ui), pad, FatFs time |
| `src/mgr_http.c` | HTTP サーバ（keep-alive、`Content-Length` の本体だけ、送受信は 16 KiB 以下、PUT の範囲は 16 KiB が既定）、ルータ / HTTP server (keep-alive, bodies with `Content-Length` only, transfers of 16 KiB or less, PUT ranges of 16 KiB by default), router |
| `src/mgr_json.c` | JSON の書き出しと読み取り / writing and reading JSON |
| `src/mgr_core.c` | 鍵、イベント（`/api/events`）、ジョブ、許可（A／B）、作業スレッド、`/api/info` / keys, events (`/api/events`), jobs, approvals (A / B), worker thread, `/api/info` |
| `src/mgr_session.c` | ARM・keepalive・lost・再 ARM・終了 / ARM, keepalive, lost, re-ARM, end |
| `src/mgr_guard.c` | パスの規則とガード（netgd-recv の `ngfs_norm_path` の上） / path rules and guards (on top of netgd-recv's `ngfs_norm_path`) |
| `src/mgr_title.c` | ゲームの名前（IP.BIN・`name.txt`、キャッシュ。netgd-menu の `nm_text.c` をその場でコンパイル） / game names (IP.BIN, `name.txt`, cache; netgd-menu's `nm_text.c` compiled in place) |
| `src/mgr_sd.c` | ls／stat／statfs／probe／範囲の GET・PUT（`~NGTMP.$$$` → 名前変更）／mkdir／rename／delete／verify / ls / stat / statfs / probe / ranged GET and PUT (`~NGTMP.$$$` → rename) / mkdir / rename / delete / verify |
| `src/mgr_image.c` | イメージのジョブ（netgd-recv と同じ置き方：`NETGD.MF`・`NETGD.CKP`・連続確保・8 MiB ごとの確認点・`.NGP` → `.GDI`） / image jobs (the same placement as netgd-recv: `NETGD.MF`, `NETGD.CKP`, contiguous allocation, checkpoints every 8 MiB, `.NGP` → `.GDI`) |
| `src/mgr_ui.c` | 画面と A／B／START／X／Y／十字キーの下（netgd-recv の `ng_btnguard` で「離したのを見てから」数える） / screen and A / B / START / X / Y / D-pad Down (counted "after release is seen" with netgd-recv's `ng_btnguard`) |
| `src/mgr_back.c` | Y を 1 秒：DC Toolbox のメニューに戻る（判断・フォルダ探し・DISARM → `52 82 n` → 再起動。netgd-menu の `nm_fwpos.c`・`nm_slot.c` をその場でコンパイル） / Y for 1 s: back to the DC Toolbox menu (decision, folder search, DISARM → `52 82 n` → restart; netgd-menu's `nm_fwpos.c` and `nm_slot.c` compiled in place) |
| `src/mgr_vmu.c` | VMU：取り込んだセーブマネージャ（`third_party/savemgr`）の答えを仕様の形に直す（エラーの形、許可、イベント、引数） / VMU: converts the answers of the imported save manager (`third_party/savemgr`) into the spec's form (error form, approvals, events, arguments) |
| `src/vmu_kos.c` | KOS の VMU（セーブマネージャの `store.c`：変わったブロックだけをデータ → FAT → ディレクトリ → ルートの順に書き、読み直して確かめる） / KOS VMU (the save manager's `store.c`: writes only the changed blocks in the order data → FAT → directory → root and reads back to check) |
| `src/mgr_view.c` | 画面の行とリセットの知らせから新しい見た目を作る / builds the new look from the screen rows and the reset notice |
| `src/mgr_vmul.c`・`mgr_vmul_view.c`・`mgr_vmuplat.h` | PC なしの VMU バックアップ・書き戻し（中核、見た目と訳の表、VMU の境界） / VMU backup and restore without a PC (core; look and translation table; VMU boundary) |
| `third_party/savemgr/` | vmu-workbench の `dc/savemgr` から写したもの（`VENDORED.txt`、fd43d79、MIT） / copied from `dc/savemgr` of vmu-workbench (`VENDORED.txt`, fd43d79, MIT) |
| `host/` | ホスト版：イメージファイルの上の FatFs、`/api/test/*`（ボタン・ARM 喪失・画面・シミュレータの数） / host build: FatFs over an image file, `/api/test/*` (buttons, ARM loss, screen, simulator numbers) |
| `test/test_unit.c` | C の単体テスト（パス・ガード・JSON・要求の解析・ルートを直接呼ぶ） / C unit tests (path, guard, JSON, request parsing, calling routes directly) |
| `test/test_http.py` | ホスト版を起動して `http.client` で API を通しで試す（`tools/mksdcard --small` のカードから FAT32 イメージを作る） / starts the host build and runs the API end to end with `http.client` (makes a FAT32 image from the card of `tools/mksdcard --small`) |

netgd-recv の `ngfs.c`・`ngblk.c`・`diskio.c`・`dev_kos.c`・`fwctl.c`・`fwxfer_kos.c`・`manifest.c`・`crc32.c` と FatFs は `../netgd-recv` から**その場でコンパイルする**（写さない。オブジェクトは `build/` に出す）。ホスト版は netgd-recv のテスト用の `test/dev_file.c`（カード）と `test/fwctl_sim.c`（NetGD b4 のファームのモデル）を使う。

netgd-recv's `ngfs.c`, `ngblk.c`, `diskio.c`, `dev_kos.c`, `fwctl.c`, `fwxfer_kos.c`, `manifest.c`, `crc32.c` and FatFs are **compiled in place** from `../netgd-recv` (not copied; objects go to `build/`). The host build uses netgd-recv's test `test/dev_file.c` (card) and `test/fwctl_sim.c` (model of the NetGD b4 firmware).

## VMU

`/api/vmu/...` はセーブマネージャ（vmu-workbench `dc/savemgr` の `vmuapi.c`／`vmucore.c`／`store.c`、fd43d79）をそのまま使い、`src/mgr_vmu.c` が仕様の形に直す：

`/api/vmu/...` uses the save manager (`vmuapi.c` / `vmucore.c` / `store.c` of vmu-workbench `dc/savemgr`, fd43d79) as it is, and `src/mgr_vmu.c` converts it to the spec's form:

- エラー：`{"error": メッセージ, "code": c}` → `{"error": 仕様のコード, "message": ...}`（`no_space` → `507 vmu_full` など）。

  Errors: `{"error": message, "code": c}` → `{"error": spec code, "message": ...}` (`no_space` → `507 vmu_full` etc.).
- 書き込み：セーブマネージャが RAM で組み立てて止めた操作（202）を netgd-mgr の許可（`/api/approvals/{id}`、`approval` イベント）にする。DC の A で `store_commit_if`（版が同じときだけ書く）、B で拒否。START の「全部許可」中は待たずに書いて `200`。

  Writes: an operation that the save manager assembled in RAM and stopped (202) becomes a netgd-mgr approval (`/api/approvals/{id}`, `approval` event). A on the DC: `store_commit_if` (writes only if the version is the same); B: denied. During START's "approve everything" it writes without waiting and returns `200`.
- 引数：`type`・`protected`・`overwrite`（既定 0）・`keep_date` をセーブマネージャのヘッダ・引数に直す。

  Arguments: `type`, `protected`, `overwrite` (default 0) and `keep_date` are converted to the save manager's headers and arguments.
- VMU の抜き差しは**作業スレッド**が 0.5 秒ごとに見て `vmu` イベントにし、画面の 18 行目に `VMU: A1 B1! (!=bad)`（`!` は読めなかった VMU）を出す。画面のスレッドは VMU に触らない（VMU を読む数秒のあいだ store の鍵が取られ、画面とパッドが止まっていた）。

  VMU insertion and removal are watched by **a worker thread** every 0.5 s and become `vmu` events; line 18 of the screen shows `VMU: A1 B1! (!=bad)` (`!` = a VMU that could not be read). The screen thread does not touch VMUs (the store lock is held for the seconds it takes to read a VMU, which froze the screen and pad).
- **起動時の maple の探索に上限（2 秒）**：KOS は `main()` の前に最初の探索の完了を無期限に待つ（`maple_wait_scan`）。KOS 2.3 は、コントローラが「ある」と言う拡張ソケットの機器がデバイス情報に答えないと、そのポートを完了にしない（`maple_irq.c`）。2026-12-05 の実機：答えない VMU を A2 に挿して起動すると黒い画面のまま（`main()` に来ない）。`main_kos.c` が待ちを自前の 2 秒までのものに差し替える。答えない機器は KOS が認識しないので `present: false` のまま（挿さっていることを知る手段が KOS に無い）。

  **Limit (2 s) on the maple scan at start**: KOS waits without limit for the first scan to complete before `main()` (`maple_wait_scan`). KOS 2.3 does not mark a port complete if a device in an expansion socket that the controller says is "there" does not answer the device information request (`maple_irq.c`). Hardware, 2026-12-05: starting with a non-answering VMU in A2 left a black screen (`main()` never reached). `main_kos.c` replaces the wait with its own of up to 2 s. KOS does not recognise a non-answering device, so it stays `present: false` (KOS has no way to know it is plugged in).
- 読めない VMU：`store.c` は 1 ブロック 3 回（KOS の待ちは 1 回 100 ms）で諦め、`present: true, readable: false`、中身の要求は `503 vmu_unreadable`。256 ブロック無いカードは答えなくなったブロックで止まる。雑音だけのカードは読めて「未フォーマット」。`test/test_store.c` が偽の maple（`test/fake_kos/kos.h`）で `store.c` を動かして、呼び出し回数に上限があることを確かめる。セーブマネージャ自身の `/api/events?id=` は出さない（`/api/events` は仕様のもの）。

  Unreadable VMU: `store.c` gives up after 3 tries per block (KOS's wait is 100 ms each): `present: true, readable: false`; requests for its contents give `503 vmu_unreadable`. A card without 256 blocks stops at the block that stops answering. A card of noise only can be read and is "unformatted". `test/test_store.c` runs `store.c` with a fake maple (`test/fake_kos/kos.h`) and checks that the number of calls is bounded. The save manager's own `/api/events?id=` is not exposed (`/api/events` is the spec's).
- 日時（`date`）：BCD でない書き方（KOS の vmufs は 1998 年を `19 fe`、2000 年以降の世紀を `0x1a` で書く。R219 の実機で `BLEEMMC`・`KOSVN00` などが「19fe」と出た）はセーブマネージャの `vc_decode_timestamp`（fd43d79）が直して読み、読めなければ `null`。

  Dates (`date`): non-BCD forms (KOS's vmufs writes 1998 as `19 fe` and the century from 2000 on as `0x1a`; on hardware in R219 `BLEEMMC`, `KOSVN00` etc. showed "19fe") are fixed by the save manager's `vc_decode_timestamp` (fd43d79); unreadable ones are `null`.
- 仕様と違うところ：`copy` の結果の `copied` は名前の並びでなく数（セーブマネージャが名前を残さない）。

  Difference from the spec: `copied` in the result of `copy` is a count, not a list of names (the save manager does not keep the names).

### PC なしの VMU バックアップ（十字キーの下、2026-12-13、R276。SD への保存は実機確認、書き戻しは実機未確認） / VMU backup without a PC (D-pad Down, 2026-12-13, R276; backup to SD verified on hardware, restore not verified)

メイン画面で**十字キーの下**を押すと、パッドだけで VMU を SD カードに保存・SD から書き戻す画面になる（BBA なしの画面でも使える）。
`src/mgr_vmul.c`（中核、行は `VMU BACKUP: ...`）と `src/mgr_vmul_view.c`（新しい見た目と訳の表）。

**書き戻しは実機で未確認。** VMU 全体が置き換わる：最初は中身を失っても困らない VMU で試し、書き込み中は VMU を抜かないこと。

Pressing **D-pad Down** on the main screen opens a screen to save a VMU to the SD card and write it back from the SD card with the pad alone (also on the screen without a BBA). `src/mgr_vmul.c` (core; its rows are `VMU BACKUP: ...`) and `src/mgr_vmul_view.c` (new look and translation table).

**Restore is not verified on hardware.** It replaces the whole VMU: try it first on a VMU whose contents you do not mind losing, and do not pull the VMU while it is being written.

- 開けるのは、承認の質問・PC の処理（ジョブ・画像の受信・VMU の書き込み）・PC の SD / VMU の要求のどれも無いときだけ。開いている間は
  `/api/sd/...`・`/api/vmu/...`・`/api/session/...` に `409 busy`（`"job": "vmu_local"`）。B で閉じる。

  It opens only when there is no approval question, no PC processing (job, image receive, VMU write) and no SD / VMU request from the PC. While it is open, `/api/sd/...`, `/api/vmu/...` and `/api/session/...` get `409 busy` (`"job": "vmu_local"`). B closes it.
- SD は PC の要求と同じ書き込みセッション（`mgr_session_arm`：52 00 の確認、NetGD b4 の VERSION caps bit 5、INFO が armed のときだけ
  デバイス 1、ガード）。無ければ「使えません」の画面。閉じるとき、書き込んだならセッションを終える（赤いリセットの知らせ）。何も書かず、
  この画面が開いたセッションなら終えて元の idle に戻す。

  The SD card uses the same write session as the PC's requests (`mgr_session_arm`: the 52 00 check, VERSION caps bit 5 of NetGD b4, device 1 only while INFO says armed, guards). Without it, a "not available" screen. On closing, if anything was written the session is ended (the red reset notice). If nothing was written and this screen opened the session, it is ended and the previous idle state restored.
- 保存先は `/NETGD/VMU/`。VMU の 131072 バイトをそのまま、8.3 の名前 `A1_00007.BIN`（スロット・通し番号）。書き戻しの前の自動保存は
  `A1R00008.BIN`（`A1_00008R.BIN` は 8.3 にならないため）。`~NGTMP.$$$` に書き、読み直して（NetGD の VERIFY か G1）大きさと CRC を
  比べてから名前を変える。全部残す（100 件を超えると一覧に警告）。

  Saved in `/NETGD/VMU/`. The VMU's 131072 bytes as they are, with 8.3 names `A1_00007.BIN` (slot, sequence number). The automatic save before a restore is `A1R00008.BIN` (because `A1_00008R.BIN` is not 8.3). Written to `~NGTMP.$$$`, read back (NetGD's VERIFY or G1), size and CRC compared, then renamed. All are kept (a warning in the list above 100).
- 書き戻し：ファイルを確かめる（大きさ・ルートブロック・`vc_check`）→ 書き戻す VMU を選ぶ（ファイル数、フォーマット日時が同じなら
  「同じ VMU」）→ 中身が同じなら何も書かない → それ以外は**必ず先に**書き戻す VMU の検証済みのバックアップ（`A1Rnnnnn.BIN`）→
  A を 2 秒押し続けて確定（変わるブロック数を表示）→ VMU に書く（`vmuplat_commit`：変わったブロックだけ、1 ブロックずつ読み直し、
  確認の前に読んだ CRC で守る＝差し替えた VMU には書かない）→ VMU 全体を読み直して比べる。失敗したら「中身が食い違っているかも」、
  A 長押しでやり直し・X 長押しで書き戻し前のバックアップに戻す。読めない VMU は 2 回目の確認が要る（書き込みは読めないと進まない）。

  Restore: check the file (size, root block, `vc_check`) → choose the VMU to write (number of files; "same VMU" if the format date matches) → if the contents are identical, write nothing → otherwise **always first** a verified backup of the VMU being written (`A1Rnnnnn.BIN`) → confirm by holding A for 2 s (the number of changing blocks is shown) → write to the VMU (`vmuplat_commit`: only changed blocks, each read back, guarded by the CRC read before the confirmation = a swapped VMU is not written) → read the whole VMU back and compare. On failure, "the contents may be inconsistent": hold A to retry, hold X to put back the pre-restore backup. An unreadable VMU needs a second confirmation (writing does not proceed unless it can be read).
- レビューの直し（R276 追記）：失敗の後のやり直し・書き戻しは、今の VMU の各ブロックが書き戻し前の中身かバックアップのどちらかと同じ（違うのは 1 ブロックまで）でなければ書かない（差し替えた別の VMU を守る）。コミットの直前に VMU 全体を読み直して CRC を確かめる。整合性に問題のある VMU のバックアップは保存するが「ここでは復元できません」と出し、確認の画面でも書き戻し前のバックアップが一覧から戻せないことを出す。作業の後は全ボタンを離すまで数えない。一覧は 400 件を超えたら新しい方を残す。PC の転送が途中のときは閉じてもセッションを終えない。

  Fixes from review (R276 addendum): a retry or put back after a failure writes only if every block of the current VMU is the same as either the pre-restore contents or the backup (at most 1 differing block), protecting a different VMU that was swapped in. The whole VMU is read and its CRC checked again just before the commit. A backup of a VMU with integrity problems is saved but marked "cannot be restored here", and the confirmation screen also says that the pre-restore backup cannot be restored from the list. After an operation, nothing is counted until all buttons are released. Above 400 the list keeps the newer ones. If a PC transfer is paused, closing does not end the session.
- レビューの任意の指摘の直し（R280）：別の VMU が挿さっていてやり直し・書き戻しを断ったときも失敗の画面のまま（理由を表示、A のやり直しと X の書き戻しはそのまま）で、正しい VMU を挿し直せば続けられる。許す 1 ブロックは、書き戻し前の中身とバックアップで違うブロック（コミットが書いていたもの）だけ。

  Fixes of the optional review notes (R280): when a retry or put back is refused because another VMU is plugged in, it stays on the failure screen (with the reason; A retry and X put back remain), and you can continue after plugging the right VMU back in. The one permitted block is only one that differs between the pre-restore contents and the backup (one the commit was writing).
- 言語：ほかの画面と同じく本体の言語の設定に従う（R275。英語のときは中核の英語そのまま。DC TOOLBOX の情報画面の言語の選択は Manager には渡らない）。

  Language: follows the console's language setting like the other screens (R275; in English, the core's English as it is. The language chosen on DC TOOLBOX's Information screen is not passed to the Manager).
- ホスト試験：`test/test_vmul.py`（`make -f Makefile.host test` に入っている）。`NETGD_VMU_SHOTS=<フォルダ>` で各画面の PNG も書く。

  Host tests: `test/test_vmul.py` (included in `make -f Makefile.host test`). `NETGD_VMU_SHOTS=<folder>` also writes a PNG of each screen.

## DC の画面（新しい見た目、2026-12-12、R273。実機確認 2026-12-13） / Screens on the DC (new look, 2026-12-12, R273; verified on hardware 2026-12-13)

`mgr_ui_render` は今までどおり行（`mgr_plat_draw`）とリセットの知らせ（`mgr_plat_banner`）を描き、ホスト試験はそれを読む。
KOS では `plat_kos.c` が行を取っておき、`mgr_plat_present` で `src/mgr_view.c` のビューにして `tools/netgd-ui` で描く
（変わった矩形だけ、UI スレッドだけ）。ハートビートのスレッドは自分の箱に `mgr_plat_draw_hb` で直接描く（ロックなし）。
BIOS フォントは使わない（画面は起動の ROM を読まない）。ホストでは `/api/test/shot?path=<ppm>` が今の画面を描いて書き出す
（`tools/netgd-ui/shots/mgr_shots.py`）。設計と速さの見積もりは `docs/design/ui-a.md`。フォントは Noto Sans JP（SIL Open Font License 1.1、`../netgd-ui/fonts/OFL.txt`）から作る。

`mgr_ui_render` still draws rows (`mgr_plat_draw`) and the reset notice (`mgr_plat_banner`) as before, and the host tests read them. On KOS `plat_kos.c` keeps the rows, and at `mgr_plat_present` turns them into a view with `src/mgr_view.c` and draws it with `tools/netgd-ui` (only changed rectangles, UI thread only). The heartbeat thread draws directly into its own box with `mgr_plat_draw_hb` (no lock). The BIOS font is not used (the screen does not read the boot ROM). On the host, `/api/test/shot?path=<ppm>` draws the current screen and writes it out (`tools/netgd-ui/shots/mgr_shots.py`). Design and speed estimates: `docs/design/ui-a.md`. The font is rendered from Noto Sans JP (SIL Open Font License 1.1, `../netgd-ui/fonts/OFL.txt`).

## ビルド / Build

```powershell
cd tools\netgd-mgr
.\build.ps1                 # netgd-mgr.elf（DreamSDK、<Dreamcast-Dev-Tools-for-BBA> の Invoke-DreamSdkBash） / uses Invoke-DreamSdkBash of Dreamcast-Dev-Tools-for-BBA
.\build.ps1 -Cdi            # + netgd-mgr.cdi（単体起動用） / for standalone start
.\build.ps1 -NetIp 192.168.10.2
```

ホスト版とテスト（gcc と Python 3）：

Host build and tests (gcc and Python 3):

```sh
make -f Makefile.host           # build/netgd-mgr-host(.exe), build/test_unit(.exe)
make -f Makefile.host test      # 単体テスト + HTTP テスト / unit tests + HTTP tests
```

ホスト版を手で動かす：

Running the host build by hand:

```sh
build/netgd-mgr-host mkimage sd.img 128 1024
build/netgd-mgr-host import sd.img <フォルダ / folder>
build/netgd-mgr-host serve sd.img --port 8080 --mode dcload --pc-root <"/pc/" にするフォルダ / folder used as "/pc/">   # --no-pc-sources で KOS 版と同じ pc_sources: false / gives pc_sources: false as the KOS build
```

## 実機でしか確かめられないこと / Things only hardware can confirm

**確認済み**（`docs/research/LOG.md`）/ **Verified** (`docs/research/LOG.md`)：
- dcload の下の `nm_net` の立ち上げと HTTP（R219）。`netgd end --exit` で dc-tool-ip に戻る（R261）。

  Bringing up `nm_net` and HTTP under dcload (R219). Returning to dc-tool-ip with `netgd end --exit` (R261).
- ARM、SD の一覧・作成・移動・PUT・GET・イメージ送信、保護の拒否、VMU の一覧とバックアップ（R219）。ゲームの名前と VMU の日時（R220）。

  ARM, SD list / create / move / PUT / GET / image send, refusal by the guards, VMU list and backup (R219). Game names and VMU dates (R220).
- 小さい `make cdi` の CDI（詰め物なし）が GDmenu から単体起動する（R220）。

  The small `make cdi` CDI (no padding) starts standalone from GDmenu (R220).
- 書かずに `end` したときの普通の画面と、書いた後の赤い画面（R220・R221）。

  The normal screen on `end` without writing, and the red screen after writing (R220, R221).
- `netgd install-mgr` の A と `NETGD-MGR.TAG`、単体起動での保護（R221）。答えない VMU があっても起動が止まらない（R221）。

  A for `netgd install-mgr` and `NETGD-MGR.TAG`, protection in standalone start (R221). Start does not hang with a non-answering VMU (R221).
- VMU の書き込み・削除・書き戻しの A／B／時間切れ（`hwtest/vmu-write-test.ps1`、R221。コピー禁止の手順は未実施）。

  A / B / timeout of VMU write, delete and restore (from the PC; `hwtest/vmu-write-test.ps1`, R221. The copy-protected procedure was not run).
- cue/bin のイメージ・ジョブと再開（R235）、PUT のパイプライン（R243）。

  cue/bin image job and resume (R235), PUT pipelining (R243).
- Y の「戻る」（R256・R258・R261）。

  "Back" with Y (R256, R258, R261).
- 新しい画面、DC Toolbox からの起動、PC なしの VMU バックアップ（A1 を SD へ）（2026-12-13）。

  The new screens, starting from DC Toolbox, and the VMU backup without a PC (A1 to the SD card) (2026-12-13).

**未確認** / **Not verified**：
- PC なしの VMU の書き戻し（十字キーの下の画面）と、その失敗の画面（やり直し・書き戻し前に戻す・断り）。

  Restoring a VMU without a PC (the D-pad Down screen) and its failure screens (retry, put back, refusal).
- 64 を超える削除と `GDEMU.ini` の A、コピー禁止のセーブの `vmu copy` の拒否。

  A for a delete of more than 64 entries and for `GDEMU.ini`; refusal of `vmu copy` of a copy-protected save.
- KOS のスレッドと g1ata の鍵の組み合わせで、デバイス 1 が答えないときの 60 秒の見張り（dev_kos.c の `arch_abort`）。

  The 60 s watch when device 1 does not answer, with the combination of KOS threads and the g1ata lock (`arch_abort` of dev_kos.c).
- 大きな CDI（数百 MB）の題名を読む時間。

  Time to read the title of a large CDI (several hundred MB).
- 純正 GDEMU での動き（段階 0 の `52 00` の関門）。

  Behaviour on stock GDEMU (the stage-0 `52 00` gate).

## 誰の要求を受けるか（仕様 §3.1） / Whose requests are accepted (spec §3.1)

認証は無い（直結前提）。その代わり DC は次を必ず確かめ、外れた要求は `403 forbidden` にする。

There is no authentication (a direct cable is assumed). Instead the DC always checks the following and answers `403 forbidden` to requests that fail:

- `Host` は IP アドレスそのもの（DNS リバインディング対策）。ブラウザのページからの要求（`Origin`）は PC 上のもの（`localhost`・`127.0.0.1`）と DC 自身だけ（CSRF 対策）。CORS のヘッダもそのときだけ返す（`*` は返さない）。

  `Host` must be the IP address itself (against DNS rebinding). Requests from a browser page (`Origin`) only from the PC's own (`localhost`, `127.0.0.1`) and the DC itself (against CSRF). CORS headers are returned only then (never `*`).
- 最初に要求した PC のアドレスだけを、netgd-mgr が終わるまで受ける。画面の `PC:` と `/api/info` の `client` に出る。外すのは DC のパッドだけ：X を 2 秒押し続ける（次に要求した PC が持ち主になる。API からは外せない）。

  Only the address of the PC that made the first request is accepted until netgd-mgr ends. It is shown in `PC:` on screen and in `client` of `/api/info`. Only the DC's pad can release it: hold X for 2 s (the next PC that makes a request becomes the owner; it cannot be released through the API).
- 黙った接続は 10 秒（ヘッダ）／15 秒（本体の 1 回の受信）で閉じる。

  Silent connections are closed after 10 s (header) / 15 s (one receive of the body).
- アップロード中・途中で切れたときの `~NGTMP.$$$` は `GET /api/sd/ls` に出さない（`all=1` で出る）。

  `~NGTMP.$$$` during an upload or after an interrupted one is not shown by `GET /api/sd/ls` (shown with `all=1`).
- 8.3 の別名（`SONICA~1` のような名前）を通した変更は断る（`reason: "alias"`）。

  Changes through an 8.3 alias (a name like `SONICA~1`) are refused (`reason: "alias"`).

テスト：`make -f Makefile.host test`（単体テスト、パーサのファザ `test/test_fuzz.c`、HTTP テスト）。

Tests: `make -f Makefile.host test` (unit tests, the parser fuzzer `test/test_fuzz.c`, HTTP tests).
