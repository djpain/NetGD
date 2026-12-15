# netgd-menu（NetGD 専用メニュー） / netgd-menu (NetGD's own menu)

Dreamcast 用のメニュー。NetGD のファームにだけ対応する。設計は `docs/design/menu-app.md`。

A menu for the Dreamcast. It supports the NetGD firmware only. The design is in `docs/design/menu-app.md` (Japanese).

もとはフォルダ `01` に置くゲームの一覧として作った。今は **DC TOOLBOX ディスク**（下の「Tools メニュー」）として、GDmenu（フォルダ `01`、変更しない）から別のフォルダで起動する使い方も持つ（フェーズ 1、2026-12-10）。

It was first made as the game list placed in folder `01`. It can now also be used as the **DC TOOLBOX disc** (see "The Tools menu" below), started from GDmenu (folder `01`, left unchanged) out of another folder (phase 1, 2026-12-10).

> **実機で確かめたこと・まだのこと（LOG R243・R245・R251・R256・R258・R261・R264）** / What is and is not verified on hardware (LOG R243, R245, R251, R256, R258, R261, R264, and the check of 2026-12-13)
> - 実機で動いた：**dcload-ip から起動した** netgd-menu（R240 のビルド）。一覧、CRAZY TAXI（フォルダ 16）と cue/bin のフォルダ 179 の起動（`52 82` → BIOS への引き渡し → ゲームのタイトル画面、R245 M1・M2）、情報画面での引き渡し方の切り替え（R243）、起動したゲームの中のリセットで GDmenu に戻ること（R245 M3、ファームは R242 の rstgrace）。
>
>   Works on hardware: netgd-menu **started from dcload-ip** (the R240 build). The list, starting CRAZY TAXI (folder 16) and the cue/bin folder 179 (`52 82` → hand-off to the BIOS → the game's title screen, R245 M1/M2), switching the hand-off on the Information screen (R243), and returning to GDmenu on a reset inside the started game (R245 M3, firmware with R242's rstgrace).
> - DC TOOLBOX ディスク（`make toolsdisc`）：GDmenu から起動し、Tools メニューから SD / VMU Manager と dcload-ip が起動する（R251）。Manager から Y でこのメニューに戻る（R256・R258・R261）。R263 の版も起動して Tools メニューが出る（R264。「SD card (differs)」の表示は未確認）。
>
>   DC TOOLBOX disc (`make toolsdisc`): starts from GDmenu, and SD / VMU Manager and dcload-ip start from the Tools menu (R251). Y in the Manager returns to this menu (R256, R258, R261). The R263 build also starts and shows the Tools menu (R264; the "SD card (differs)" text is not verified).
> - 2026-12-13 に実機で確認：新しい画面、ディスクの絵（`0GDTEX.PVR`、ゲーム 3 本）、言語の切り替えが電源を切っても残ること、最後に遊んだゲーム、お気に入りが電源を切っても残ること、並び順の設定が保存されること（この 3 本では順番そのものは変わらなかった）、Toolbox からの SD / VMU Manager の起動。
>
>   Verified on hardware on 2026-12-13: the new screens, disc art (`0GDTEX.PVR`, three games), the language switch kept across a power-off, the last game played, favourites kept across a power-off, the sort setting being saved (the order itself did not change with these three games), and starting SD / VMU Manager from the Toolbox.
> - まだ：**`make cdi` の netgd-menu.cdi からの起動**、BBA からの取り込み（Y）、`NETGD.ART` の箱絵、**複数枚のゲームのまとめ**、**一覧のスクロールバー**、**名前順で順番が入れ替わること**、**SD の `/NETGD/TOOLS` 版の tool の起動**、PAL・VGA、純正 GDEMU、そのほか下の「初回確認リスト」の多く。
>
>   Not yet: **starting netgd-menu.cdi built by `make cdi`**, taking in games over the BBA (Y), box art from `NETGD.ART`, **grouping of multi-disc games**, **the list's scrollbar**, **the order actually changing when sorted by name**, **starting a tool from the SD card's `/NETGD/TOOLS`**, PAL / VGA, stock GDEMU, and much of the "First-time checklist" below.
> - ビルド：この PC の DreamSDK（R4、KOS 2.3、gcc 13.2.0）でビルドできる（2026-12-10、警告なし）。CI（`.github/workflows/kos.yaml`）でもコンパイルする。ホストの試験は下の「テスト」。
>
>   Build: builds with the DreamSDK on this project's PC (R4, KOS 2.3, gcc 13.2.0; 2026-12-10, no warnings). CI (`.github/workflows/kos.yaml`) compiles it too. For host tests see "Tests" below.
>
> 純正 GDEMU には対応しない。起動時にまず `52 00`（GDEMU_VERSION、純正の記録と同じ CDB）だけを送り、**NetGD の 5.20.0 と答えたときだけ** `E0 03`（VERSION）を送る（netgd-t2 と同じ `fw_probe_netgd`）。それ以外（純正の 5.20.5 など）には `E0` を 1 個も送らず、SD にも触らず、理由（例「GDEMU 5.20.5 is not NetGD: no NetGD command sent.」）を出して START で BIOS に戻るだけ。
>
> Stock GDEMU is not supported. At start the menu sends only `52 00` (GDEMU_VERSION, the same CDB as in the stock records), and sends `E0 03` (VERSION) **only when the answer is NetGD's 5.20.0** (the same `fw_probe_netgd` as netgd-t2). Otherwise (e.g. stock 5.20.5) it sends not a single `E0`, does not touch the SD card, shows the reason (e.g. "GDEMU 5.20.5 is not NetGD: no NetGD command sent.") and only returns to the BIOS on START.

## 何をするか / What it does

1. SD カードのルートを **メニュー自身が読み**（セカンダリ IDE ディスク + FatFs、読み取り専用）、番号フォルダ（`02`、`03`、…）と名前フォルダ（`netgd-send --name` で書いたもの）を一覧にする。フォルダ `01`（このメニュー）は出さない。

   The menu **reads the SD card root itself** (secondary IDE disk + FatFs, read-only) and lists the numbered folders (`02`, `03`, …) and named folders (written with `netgd-send --name`). Folder `01` (this menu) is not listed.
2. 十字キーで選び、**A** で起動。`0x52`（番号指定）または `E0 05`/`E0 02`（名前指定）でファームにマウントさせ、READY を待ってから BIOS に戻る。BIOS の画面で「プレイ」を選ぶ（フォルダ 01 用の `make` の既定）。情報画面（X → Information）で「本体を再起動する」方式に切り替えられる。DC TOOLBOX（`make TOOLS=1`）の既定は「本体を再起動する」（LOG R271、下の「段階 2 / 2a の準備」）。

   Select with the D-pad and press **A** to start. The firmware mounts it with `0x52` (by number) or `E0 05` / `E0 02` (by name); the menu waits for READY and returns to the BIOS. Choose "Play" on the BIOS screen (the default of the folder-01 `make` build). The Information screen (X → Information) switches to "restart the console". The default of DC TOOLBOX (`make TOOLS=1`) is "restart the console" (LOG R271; see "Preparation for stages 2 / 2a" below).
3. タイトルは先に見つかったもの：`GAME.CFG` の `title`、`NAME.TXT` の 1 行目、GDI の高密度トラックの IP.BIN、フォルダ名。ASCII 以外は `?`。

   The title is the first one found: `title` in `GAME.CFG`, line 1 of `NAME.TXT`, the IP.BIN of the GDI's high-density track, the folder name. Non-ASCII characters become `?`.

| ボタン / Button | 一覧 / List | 取り込み（手順 6 以降）/ Take-in (from step 6) |
|--------|------|-------------------------|
| 上下（アナログも）/ Up, Down (analog too) | 1 件移動（押し続けで連続）/ move by one (hold to repeat) | — |
| 左右、L/R / Left, Right, L/R | 1 ページ（7 件）/ one page (7 rows) | — |
| A | 起動（複数枚のまとめの行はディスクを選ぶ画面）/ start (on a multi-disc row: the disc chooser) | 確認画面で許可（1 秒押し続け）/ allow on the confirmation screen (hold 1 s) |
| B | お気に入りにする・外す / add or remove a favourite | 下の「BBA からの取り込み」/ see "Taking in games over the BBA" |
| X | Tools メニュー（情報画面・SD / VMU Manager・dcload-ip・GDmenu・並び順・戻る）/ Tools menu (Information, SD / VMU Manager, dcload-ip, GDmenu, Sort, Back) | — |
| Y | 取り込み画面へ / open the take-in screen | — |
| START | BIOS メニューへ（確認あり）/ to the BIOS menu (with confirmation) | — |

## ビルド / Build

DreamSDK のシェル（`KOS_BASE` 設定済み、KOS は 2.3.0 のユーザーフォーク）：

In the DreamSDK shell (`KOS_BASE` set; KOS is a user fork of 2.3.0):

```
cd tools/netgd-menu
make                 # netgd-menu.elf（KOS の TCP のまま：NGTP の窓 16 KiB × 1） / stock KOS TCP: NGTP window 16 KiB x 1
make tcpfix          # netgd-menu-tcpfix.elf（直した net_tcp.c を一緒にリンク：当面 16 KiB × 1） / links the fixed net_tcp.c: 16 KiB x 1 for now
make cdi             # netgd-menu.cdi（SD のフォルダ 01 用。CI では作らない） / for SD folder 01; not built by CI
```

PowerShell からは `.\build.ps1 [-Debug] [-TcpFix] [-Cdi] [-Make 'NM_IP=0x...'] -BbaTools <Dreamcast-Dev-Tools-for-BBA のフォルダ>`。

From PowerShell: `.\build.ps1 [-Debug] [-TcpFix] [-Cdi] [-Make 'NM_IP=0x...'] -BbaTools <Dreamcast-Dev-Tools-for-BBA folder>`.

- **B ボタン**：B は「離された」のを見てから数える（`../netgd-recv/src/ng_btnguard.h`。実機で B が押されっぱなしに見えるパッドがあった）。B が固まっている間は、情報画面・BIOS 確認・取り込み画面（待機中）・Drive not ready のダイアログは START で戻れ、画面にそう出る。転送中は PC 側から止める。A と START も離されたのを見てから数える。保護フォルダの強制の確認は、質問が出てから A をいったん離し、1 秒長押しすると許可になる（固まった A や全ボタン押下に見える状態では許可されない）。それ以外の正常なパッドの操作は変わらない。

  **The B button:** B is counted only after it has been seen released (`../netgd-recv/src/ng_btnguard.h`; on hardware there was a pad on which B looked held down). While B is stuck, the Information screen, the BIOS confirmation, the take-in screen (while waiting) and the "Drive not ready" dialog can be left with START, and the screen says so. A transfer in progress is stopped from the PC. A and START are also counted only after being seen released. Forcing a write to a protected folder is allowed only if, after the question appears, A is released once and then held for 1 s (not with a stuck A or a state that looks like every button pressed). Operation with a healthy pad is otherwise unchanged.
- オブジェクトは `build/kos/`（tcpfix は `build/kos-fix/`）に出る（`tools/netgd-recv/src/*.c` と FatFs のオブジェクトもここ。netgd-recv 側のビルドには触らない）。

  Objects go to `build/kos/` (tcpfix: `build/kos-fix/`), including those of `tools/netgd-recv/src/*.c` and FatFs; the netgd-recv build is not touched.
- **NGTP の窓**（WANT の大きさ × 同時数）：既定は **16 KiB × 1**。KOS 2.3 の TCP は窓より大きいフレームでほぼ止まる（R178：32〜64 KiB で 4〜6 KB/s）ため。`make tcpfix` も当面 **16 KiB × 1**（64 KiB × 2 は g2netbench p4 と同じ形で実機の Dreamcast が 2 回止まった。原因は未解明で、この既定は止まる形を避けるだけ。`make tcpfix NM_WANT=65536 NM_DEPTH=2` で明示できる（素の TCP のビルドでは無視）。`tools/netgd-t2` と同じ仕組み：`$(KOS_BASE)/kernel/net/net_tcp.c` を写して `../kos-patches/net_tcp-rx-fix.patch` を当て、ここでコンパイルしてリンク。リンクマップで直した版が入り KOS の `net_tcp.o` が入っていないことを確かめる。DreamSDK は変更しない）。受信バッファ（= TCP の窓）は両方とも listen の前に 20480 B（`make NM_RCVBUF=…` で変更）。取り込み画面の 4 行目に `window 16 KiB x 1 (stock tcp)` のように出る。

  **NGTP window** (WANT size × number in flight): the default is **16 KiB × 1**, because KOS 2.3 TCP almost stops with frames larger than the window (R178: 4–6 KB/s at 32–64 KiB). `make tcpfix` is also **16 KiB × 1** for now (64 KiB × 2, the same shape as g2netbench p4, stopped the real Dreamcast twice; the cause is unknown, and this default only avoids the shape that stops. `make tcpfix NM_WANT=65536 NM_DEPTH=2` sets it explicitly; ignored in the stock-TCP build). Same mechanism as `tools/netgd-t2`: `$(KOS_BASE)/kernel/net/net_tcp.c` is copied, patched with `../kos-patches/net_tcp-rx-fix.patch`, compiled here and linked; the link map is checked to show that the fixed version is in and KOS's `net_tcp.o` is not. DreamSDK is not modified. The receive buffer (= TCP window) is 20480 B before listen in both builds (change with `make NM_RCVBUF=…`). Line 4 of the take-in screen shows e.g. `window 16 KiB x 1 (stock tcp)`.
- `make NM_IP=0xC0A80A02`：固定 IP（既定 192.168.10.2）。数値だけ（引用符つきの `-D` は kos-cc を通らない）。

  `make NM_IP=0xC0A80A02`: fixed IP (default 192.168.10.2). Numbers only (a quoted `-D` does not get through kos-cc).
- `make cdi` が使うツール（`sh-elf-objcopy`、`scramble`、`makeip`、`mkisofs`、`cdi4dc`）は変数で差し替えられる（`MKISOFS=... make cdi`）。**`mkisofs`・`cdi4dc` が DreamSDK に入っているかは未確認**（無ければ `mkdcdisc` に替える）。`ip.txt` の書式も実機の DreamSDK の `makeip` で確かめること。

  The tools used by `make cdi` (`sh-elf-objcopy`, `scramble`, `makeip`, `mkisofs`, `cdi4dc`) can be replaced through variables (`MKISOFS=... make cdi`). **Whether `mkisofs` and `cdi4dc` come with DreamSDK is not verified** (if not, use `mkdcdisc` instead). Check the format of `ip.txt` with the real DreamSDK `makeip` too.
- `make NM_HANDOFF_DEFAULT=1`：既定の渡し方を再起動にする（0 = BIOS メニュー。指定しなければ `make` は 0、`make TOOLS=1` は 1）。`make NM_SHOW_SLOT1=1`：フォルダ `01` も一覧に出す。

  `make NM_HANDOFF_DEFAULT=1`: makes restart the default hand-off (0 = BIOS menu; if not given, `make` uses 0 and `make TOOLS=1` uses 1). `make NM_SHOW_SLOT1=1`: lists folder `01` too.
- `make NM_HANDOFF_TUR=1`：BIOS に渡す前に TEST UNIT READY を 20 ms ごとに送って待つ（2 回続けて READY で渡す。実機試験 H2 の変種 B）。**既定（0）は送らず、`52 82` が成功した時点で BIOS に渡す**（変種 A）。ファームは UNIT ATTENTION を BIOS に残す設計なので、メニューの TUR がそれを消費すると、BIOS が古い目次のままになるおそれがある（R104 の指摘 3、推測）。

  `make NM_HANDOFF_TUR=1`: before handing over to the BIOS, sends TEST UNIT READY every 20 ms and waits (hands over after two READY in a row; variant B of hardware test H2). **The default (0) sends none and hands over to the BIOS as soon as `52 82` succeeds** (variant A). The firmware is designed to leave UNIT ATTENTION for the BIOS, so if the menu's TUR consumes it, the BIOS may keep the old table of contents (point 3 of R104, a guess).

- Tools メニューの組み込み版：`make NM_TOOL_NGMGR=<netgd-mgr.bin> NM_TOOL_DCLOAD=<dcload-ip の loader.bin>`（どちらも省ける。省いた tool は SD の `/NETGD/TOOLS/` にあるときだけ起動できる）。`make tools-bins`・`make toolsdisc` は下の「Tools メニュー」。

  Tools built into the Tools menu: `make NM_TOOL_NGMGR=<netgd-mgr.bin> NM_TOOL_DCLOAD=<dcload-ip's loader.bin>` (either may be left out; a tool left out can be started only if it is in `/NETGD/TOOLS/` on the SD card). For `make tools-bins` and `make toolsdisc` see "The Tools menu" below.

開発中の実行：`dc-tool-ip -t <IP> -x netgd-menu.elf`（一覧と起動だけ。dcload-ip が BBA を使っているので、取り込みは無効：Y を押すと「Started from dcload: use netgd-recv」と出る）。

Running during development: `dc-tool-ip -t <IP> -x netgd-menu.elf` (list and start only. dcload-ip is using the BBA, so take-in is disabled: pressing Y shows "Started from dcload: use netgd-recv").

## 画面（新しい見た目、2026-12-12、R273。実機確認 2026-12-13） / Screens (new look, 2026-12-12, R273; verified on hardware 2026-12-13)

画面は `tools/netgd-ui` の共通の描画で描く（案 A：紺のグラデーション、橙の選択バー、右に箱絵の詳細パネル、色のついたパッドの
ボタンの案内、固定の文言は日本語）。中核のマス目（`nm_screen`）は今までどおり作られ、ホスト試験はそれを読む。新しい画面は
`src/nm_view.c` がマス目と一覧・カーソル・箱絵から作り、`src/view_kos.c` が変わった矩形だけを描く（`-DNM_VIEW=1`。
netgd-t2 は `plat_kos.c` を `NM_VIEW` なしで使い、文字の画面のまま）。画面の文字列を変えたら
`py -3 tools/netgd-ui/fonts/gen_font.py` でフォントを作り直す（`--check` はホスト試験の `TestView` が実行）。
全画面の写真：`py -3 tools/netgd-ui/shots/menu_shots.py <出力フォルダ>`。設計と見積もりは `docs/design/ui-a.md`。

フォントは Noto Sans JP（SIL Open Font License 1.1、`../netgd-ui/fonts/OFL.txt`）から作る。ライセンスの文は、作るディスクイメージと SD のフォルダにも入る。画面写真つきの操作ガイドは [`docs/manual/index.html`](../../docs/manual/index.html)。

The screens are drawn by the shared renderer in `tools/netgd-ui` (design A: navy gradient, orange selection bar, a detail panel with box art on the right, coloured pad-button hints; the fixed texts are Japanese or English, see R275 below). The core's text grid (`nm_screen`) is still built as before and the host tests read it. The new screen is built by `src/nm_view.c` from the grid plus the list, cursor and art, and `src/view_kos.c` draws only the rectangles that changed (`-DNM_VIEW=1`; netgd-t2 uses `plat_kos.c` without `NM_VIEW` and keeps the text screen). After changing screen strings, rebuild the font with `py -3 tools/netgd-ui/fonts/gen_font.py` (`--check` is run by the host test `TestView`). Pictures of all screens: `py -3 tools/netgd-ui/shots/menu_shots.py <output folder>`. Design and estimates: `docs/design/ui-a.md`.

The font atlas is rendered from Noto Sans JP (SIL Open Font License 1.1, `../netgd-ui/fonts/OFL.txt`); the licence text is put into the disc images and SD folders that are built.

The operation manual with screen pictures is [`docs/manual/index.html`](../../docs/manual/index.html).

## SD カードへの置き方 / Placing it on the SD card

DC TOOLBOX ディスクとして使うとき（GDmenu を `01` に残す）は、下の「Tools メニュー」の「SD への置き方」。

To use it as the DC TOOLBOX disc (keeping GDmenu in `01`), see "Placing it on the SD card" under "The Tools menu" below.

メニューをフォルダ `01` に置くときは、`01` に `netgd-menu.cdi` を入れる（他の `.gdi`／`.cdi` は置かない）。ゲームは `02`、`03`、…（2〜4 桁の数字）に置く。`GDEMU.INI` の `reset_goto=1` は、再起動方式を使うかどうか（H3）が分かるまで、渡し方を BIOS（既定）にしたときだけにする。

To put the menu in folder `01`, put `netgd-menu.cdi` in `01` (no other `.gdi` / `.cdi`). Games go in `02`, `03`, … (2–4 digit numbers). Until it is known whether the restart method is used (H3), set `reset_goto=1` in `GDEMU.INI` only when the hand-off is BIOS (the default).

## Tools メニューと DC TOOLBOX ディスク（フェーズ 1、2026-12-10） / The Tools menu and the DC TOOLBOX disc (phase 1, 2026-12-10)

目的：SD のフォルダ `02`（dcload-ip の CDI）と `03`（netgd-mgr の CDI）を、1 枚の「DC TOOLBOX」ディスクにまとめる（名前は NetGD のファームと紛れないように、ユーザーが決めた。IP.BIN の題名・`name.txt`・画面の 1 行目の `DC TOOLBOX` は `src/nm.h` の `NM_TOOLBOX_TITLE` の 1 か所で決め、Makefile もそこから読む。netgd-mgr の目印の判定 `MGR_SELF_TITLE_TOOLS` は同じ文字列を別に持つ）。フォルダの番号は決めていない（空いているどのフォルダでもよい）。GDmenu（`01`、クローズドソース）は変えない。DC TOOLBOX ディスクはこのメニューそのもの（ゲームの一覧としても使える）に、tool を 2 つ組み込んだもの。実機での確かめ方は `docs/research/hw-tools-disc.md`。

Purpose: to put SD folders `02` (the dcload-ip CDI) and `03` (the netgd-mgr CDI) together on one "DC TOOLBOX" disc. (The user chose the name so that it is not confused with the NetGD firmware. The IP.BIN title, `name.txt` and line 1 of the screen `DC TOOLBOX` are defined in one place, `NM_TOOLBOX_TITLE` in `src/nm.h`, and the Makefile reads it from there. netgd-mgr's marker check `MGR_SELF_TITLE_TOOLS` holds the same string separately.) The folder number is not fixed (any free folder). GDmenu (`01`, closed source) is not changed. The DC TOOLBOX disc is this menu itself (also usable as a game list) with two tools built in. How to check it on hardware: `docs/research/hw-tools-disc.md`.

### 画面と操作 / Screen and controls

一覧（または「NetGD firmware not found」「SD card ...」の画面）で **X** → Tools メニュー：

Press **X** on the list (or on the "NetGD firmware not found" or "SD card ..." screens) → Tools menu:

| 行 / Row | A | 右側の表示 / Right-hand text |
|----|---|-----------|
| Information | 今までの情報画面（X で出ていたもの。A で引き渡し方の切り替え、X で画面の言語（自動／日本語／English、R275）、B で Tools メニューへ） / the Information screen as before (what X used to show; A switches the hand-off, X the screen language: auto / 日本語 / English (R275), B back to the Tools menu) | `firmware, card, hand-off` |
| SD / VMU Manager | netgd-mgr を起動 / starts netgd-mgr | `SD card   524788 bytes`／`SD card (differs) 542612 bytes`／`built-in  …`／`not available`／`needs the NetGD firmware` |
| dcload-ip | dcload-ip を起動 / starts dcload-ip | 同上 / the same |
| GDmenu (folder 01) | フォルダ `01` をゲームと同じように起動する（出る条件は下の「段階 2 / 2a の準備」）/ starts folder `01` as a game is started (when it appears: see "Preparation for stages 2 / 2a" below) | `start it as a game` |
| Sort | 一覧の並び順を番号順と名前順で切り替える（R278）/ switches the list order between number and name (R278) | `by number`／`by name` |
| Back | 元の画面へ（B と同じ）/ back to the previous screen (same as B) | |

- 上下で選ぶ。B（B が固まっているときは START）で元の画面へ。tool の行では下に、カードの `/NETGD/TOOLS/<名前>.BIN` の状態・組み込み版の大きさ・A で何が起動するかが出る。

  Up / Down selects. B (START while B is stuck) goes back. On a tool row, the lower part shows the state of the card's `/NETGD/TOOLS/<name>.BIN`, the size of the built-in copy and what A will start.
- `SD card (differs)`：カードのファイルが起動に使われ、その大きさが組み込み版と違う（古い `/NETGD/TOOLS` のファイルが新しい組み込み版より黙って優先されるのを見えるように。R262 N1）。大きさ（`f_stat`）だけを比べ、ファイルは読まない（同じ大きさで中身が違うものは見分けない）。下の行も `A starts the SD card's copy (differs in size).`。

  `SD card (differs)`: the card's file is the one that will start and its size differs from the built-in copy (so that an old `/NETGD/TOOLS` file silently taking priority over a newer built-in one is visible; R262 N1). Only the size (`f_stat`) is compared, the file is not read (same size with different contents is not detected). The line below also says `A starts the SD card's copy (differs in size).`.
- **Y**（tool の行）：カードに使えるファイルがあっても**組み込み版**を起動する（カードのファイルが壊れていても tool を使えるように）。

  **Y** (on a tool row): starts **the built-in copy** even if the card has a usable file (so the tool can be used even when the card's file is broken).
- 起動：A →「Loading … from the SD card …」→（カードから読むときは RAM に読み込む）→「Starting SD / VMU Manager …」と、出どころ・大きさ・CRC-32 を 0.7 秒出す → 起動。tool からメニューへ直接は戻らない（arch_exec はメニューを消す）。**SD / VMU Manager からは Y を 1 秒押し続けるとこのメニューに戻れる**（2026-12-11、`feat/mgr-back`。実機ではフォルダ 02 の DC TOOLBOX → Manager → Y でこの一覧が出た（LOG R256、T6a）。PC が読んだ後に戻る・書いた後の拒否（T6b・c、R258）と dcload の下の拒否（T6d、R261）も確認）：Manager がカードで `NETGD-MGR.TAG` のある `DC TOOLBOX` のフォルダ（ちょうど 1 つ）を探し、SD セッションを終えてから `52 82 n` でそのフォルダをマウントし直して再起動する。rstgrace（R242）のファームで BIOS がこのディスクを起動し、メニューが最初から出る。SD に何か書いた後・許可の質問中・ジョブ中・dcload の下・NetGD と分からないとき（純正 GDEMU）では断る（書いた後は今までどおりリセット → GDmenu → DC TOOLBOX）。詳しくは `tools/netgd-mgr/README_ja.md` の「DC Toolbox のメニューに戻る」。dcload-ip からは戻らない（本体をリセット → GDmenu）。メニューは変えていない（Manager がカードで決めるので、メニューからの引き渡しは要らない）。

  Starting: A → "Loading … from the SD card …" → (read into RAM when loading from the card) → "Starting SD / VMU Manager …" with the source, size and CRC-32 for 0.7 s → start. A tool does not return to the menu directly (arch_exec erases the menu). **From SD / VMU Manager you can return to this menu by holding Y for 1 s** (2026-12-11, `feat/mgr-back`; on hardware, DC TOOLBOX in folder 02 → Manager → Y showed this list (LOG R256, T6a), and returning after the PC had read, refusal after writing (T6b/c, R258) and refusal under dcload (T6d, R261) were verified too): the Manager looks on the card for the `DC TOOLBOX` folder with `NETGD-MGR.TAG` (exactly one), ends the SD session, remounts that folder with `52 82 n` and restarts. With the rstgrace firmware (R242) the BIOS boots this disc and the menu appears from the start. It refuses after anything was written to the SD card, while an approval question is up, during a job, under dcload, and when the drive is not known to be NetGD (stock GDEMU) (after writing: reset → GDmenu → DC TOOLBOX, as before). Details: "Returning to the DC Toolbox menu" in `tools/netgd-mgr/README_ja.md`. From dcload-ip there is no return (reset the console → GDmenu). The menu is unchanged (the Manager decides from the card, so no hand-over from the menu is needed).
- 読めなかった・メモリが足りないときは、何も手放さずに Tools メニューに戻り、ステータス行に理由（組み込み版があれば `(Y: built-in)`）。

  If reading fails or memory is short, nothing is given up: it returns to the Tools menu with the reason on the status line (`(Y: built-in)` when there is a built-in copy).

### tool の出どころ（この順） / Where a tool comes from (in this order)

1. SD カードの **`/NETGD/TOOLS/NGMGR.BIN`**（netgd-mgr）・**`/NETGD/TOOLS/DCLOAD.BIN`**（dcload-ip）。8.3 の名前。メニューの軽いマウント（FatFs、読むだけ）で読む。**使えるのは 1,024〜4,194,304 バイトで、ELF でない（先頭が `7F 45 4C 46` でない）ファイル**。それ以外は理由を出して無視し、次へ（`too small`・`too large`・`an ELF file`・`read error`）。

   **`/NETGD/TOOLS/NGMGR.BIN`** (netgd-mgr) and **`/NETGD/TOOLS/DCLOAD.BIN`** (dcload-ip) on the SD card. 8.3 names. Read through the menu's light mount (FatFs, read only). **Usable files are 1,024–4,194,304 bytes and not ELF (not starting with `7F 45 4C 46`)**. Anything else is ignored with the reason shown, and the next source is tried (`too small`, `too large`, `an ELF file`, `read error`).
2. メニューに**組み込んだ版**（ビルドのとき `NM_TOOL_NGMGR=`・`NM_TOOL_DCLOAD=` で与えたファイル、`.incbin`）。

   The copy **built into** the menu (the file given at build time with `NM_TOOL_NGMGR=` / `NM_TOOL_DCLOAD=`, via `.incbin`).
3. どちらも無ければ `not available`（A を押しても何もしない）。

   If neither exists, `not available` (pressing A does nothing).

ファイルは**スクランブルしていない**バイナリ（ELF を `sh-elf-objcopy -R .stack -O binary` したもの。dcload-ip は `target-src/1st_read/loader.bin`）。CD の `1ST_READ.BIN`（スクランブル済み）は見分けられず、起動すると落ちる（そのときはリセット → Y で組み込み版）。フォルダ `NETGD` はゲームの一覧に出さない。

The files are **unscrambled** binaries (the ELF run through `sh-elf-objcopy -R .stack -O binary`; for dcload-ip, `target-src/1st_read/loader.bin`). A CD's `1ST_READ.BIN` (scrambled) cannot be told apart and crashes when started (in that case reset, then Y for the built-in copy). The folder `NETGD` is not shown in the game list.

### 起動の前に手放すもの（`nm_ui.c` の `tools_teardown`、この順。ホスト試験で順番と結果を確かめる） / What is given up before starting (`tools_teardown` in `nm_ui.c`, in this order; host tests check the order and results)

1. 箱絵の読みかけのファイルを閉じる。2. FatFs の軽いマウントを外す。3. SD セッションを DISARM（b4。ファームはディスクを出す状態に戻る）。4. ネットワーク：`nm_net_shutdown`（クライアント・UDP・リッスン・dc-tool-ip のコンソールのソケットを閉じ、スタックが上がっていれば KOS の `net_shutdown`：BBA の受信スレッドを止め、受信を止め、割り込みを外す。`net_init` のスレッドがまだ待っているときは呼ばない）。

   1. Close a partly read art file. 2. Remove the FatFs light mount. 3. DISARM the SD session (b4; the firmware goes back to serving the disc). 4. Network: `nm_net_shutdown` (closes the client, UDP, listen and the dc-tool-ip console sockets, and if the stack is up, KOS's `net_shutdown`: stops the BBA receive thread, stops reception and removes the interrupt. It is not called while the `net_init` thread is still waiting).
5. そのあと `nm_plat_exec` → KOS の `arch_exec`（`src/tools_kos.c`）：割り込みを止め、`arch_shutdown`（maple・PVR・映像・音・ASIC・タイマー。`INIT_NET` を付けていないのでネットワークには触らない → 上の 4 で済ませる）、ブートローダーの SR・VBR を戻し、スタック上のトランポリンがキャッシュを切ってイメージを **0x8C010000** に前から順に写して飛ぶ。写し先がトランポリン（main のスタック、RAM の上端）に届く大きさや、写し元と重なって壊れる場所は `tools_kos.c` が断る（そのときは一覧を読み直して Tools メニューに戻る）。

   5. Then `nm_plat_exec` → KOS's `arch_exec` (`src/tools_kos.c`): interrupts off, `arch_shutdown` (maple, PVR, video, sound, ASIC, timers; `INIT_NET` is not set, so the network is not touched → done in step 4 above), the boot loader's SR and VBR are restored, and a trampoline on the stack turns the cache off, copies the image front to back to **0x8C010000** and jumps. `tools_kos.c` refuses a size that would reach the trampoline (main's stack, top of RAM) or a position where overlap with the source would corrupt it (then the list is read again and it returns to the Tools menu).

### NetGD でないとき・SD が読めないとき / When the drive is not NetGD or the SD card cannot be read

- 純正 GDEMU など（「NetGD firmware not found」）：X → Tools。**dcload-ip だけ**（組み込み版）。SD / VMU Manager は E0 コマンドを送るので出さない（`needs the NetGD firmware`）。カードにも触らず、`52 00` 以外は何も送らない（ホスト試験）。

  Stock GDEMU etc. ("NetGD firmware not found"): X → Tools. **dcload-ip only** (the built-in copy). SD / VMU Manager sends E0 commands, so it is not offered (`needs the NetGD firmware`). The card is not touched and nothing but `52 00` is sent (host tests).
- 「SD card ...」の画面：組み込み版の tool は起動できる（カードは読まない）。

  The "SD card ..." screen: the built-in tools can be started (the card is not read).

### 子のプログラム（コードを読んで確かめたこと、LOG にはまだ書いていない） / The child programs (checked by reading the code; not yet written in the LOG)

- **netgd-mgr**：新しい KOS として 0x8C010000 から起動する（.bss も消える）。BBA は `bba_init` → `gaps_detect`（GAPS をいったん切る）→ `gaps_init` → `rtl_reset` で一から設定し直すので、メニューが BBA を使ったあとでも、dcload-ip が BBA を使ったあとに `dc-tool-ip -x` で起動するいつもの形（実機で使っている）と同じ。KOS 2.3 の「2 回目の `net_init` で落ちる」（`nm_netup.h`）は 1 つのプログラムの中の話で、子の `net_init` は子にとって 1 回目。

  **netgd-mgr**: starts from 0x8C010000 as a new KOS (.bss is cleared too). The BBA is set up again from scratch by `bba_init` → `gaps_detect` (turns GAPS off once) → `gaps_init` → `rtl_reset`, so after the menu has used the BBA it is the same as the usual way of starting it with `dc-tool-ip -x` after dcload-ip used the BBA (used on hardware). KOS 2.3's "crash on the second `net_init`" (`nm_netup.h`) is about one program; the child's `net_init` is its first.
- **netgd-mgr の守り（G5）**：GDmenu → DC TOOLBOX → SD / VMU Manager と起動すると `dcload_type` は NONE → **standalone**。standalone の netgd-mgr は `NETGD-MGR.TAG` のあるフォルダを自分のフォルダとして守る。**目印が無いと** GDEMU.INI の `reset_goto`（ふつう 01）か GDEMU.CFG の `image=` のフォルダを守るだけで、DC TOOLBOX のフォルダは PC から消せてしまう。そこで：

  **netgd-mgr's guard (G5)**: started as GDmenu → DC TOOLBOX → SD / VMU Manager, `dcload_type` is NONE → **standalone**. A standalone netgd-mgr protects folders with `NETGD-MGR.TAG` as its own. **Without the marker** it only protects the folder of `reset_goto` in GDEMU.INI (usually 01) or of `image=` in GDEMU.CFG, so the DC TOOLBOX folder could be deleted from the PC. Therefore:
  - `make toolsdisc` の SD フォルダ（`build/sd/dc-toolbox/`）は `NETGD-MGR.TAG` を持つ（カードリーダーで入れる）。

    The SD folder of `make toolsdisc` (`build/sd/dc-toolbox/`) contains `NETGD-MGR.TAG` (copy it with a card reader).
  - BBA で入れるときは `py -3 -m netgd install-mgr <…>\DC-Toolbox.cdi --slot N`（netgd-mgr を **IP.BIN の題名 `DC TOOLBOX`** のディスクにも目印を付けられるようにした：`tools/netgd-mgr/src/mgr_sd.c`、ホスト試験 `test_3_selftag_tools_disc`）。目印のあるフォルダは standalone の netgd-mgr からは変えられない（DC TOOLBOX ディスクの入れ替えは dcload の下の netgd-mgr か `install-mgr --untag`）。

    To install over the BBA: `py -3 -m netgd install-mgr <…>\DC-Toolbox.cdi --slot N` (netgd-mgr was changed so that it can also mark a disc whose **IP.BIN title is `DC TOOLBOX`**: `tools/netgd-mgr/src/mgr_sd.c`, host test `test_3_selftag_tools_disc`). A marked folder cannot be changed from a standalone netgd-mgr (to replace the DC TOOLBOX disc use netgd-mgr under dcload or `install-mgr --untag`).
  - `/NETGD/TOOLS/` は守らない（PC から `put` で tool を入れ替えられるように）。壊れたファイルを入れたら Y。

    `/NETGD/TOOLS/` is not protected (so tools can be replaced with `put` from the PC). If you put a broken file there, use Y.
- **dcload-ip**：ローダーから普通に起動する（0x8C004000〜0x8C00FFFF を消し、dcload と例外ハンドラを写して main へ）。`adapter_detect` → `bb_init` が GAPS を設定し直し（初期化済みの印のビットがもう立っているので待たない）、RTL8139 をソフトリセット 2 回で設定し直す。受信バッファは GAPS 側の 0x01840000（主記憶ではない）なので、止め損ねた RTL8139 があっても主記憶は壊さない。メニューがネットワークを使ったときは KOS の `net_shutdown` が受信を止めている。映像も dcload が自分で設定する（`disp_info`）。

  **dcload-ip**: starts normally from its loader (clears 0x8C004000–0x8C00FFFF, copies dcload and the exception handler and goes to main). `adapter_detect` → `bb_init` sets GAPS up again (the initialised flag bit is already set, so it does not wait) and reconfigures the RTL8139 with two soft resets. The receive buffer is at 0x01840000 on the GAPS side (not main memory), so even an RTL8139 that was not stopped does not corrupt main memory. If the menu used the network, KOS's `net_shutdown` has stopped reception. dcload sets up the video itself (`disp_info`).
- **実機で確認済み**（LOG R251・R261）：arch_exec の後に netgd-mgr が起動して PC から ping・ARM・一覧が通る、dcload-ip が起動して `dc_auto` の送信・実行・コンソール・`/pc/` の読みが通る、DC TOOLBOX のフォルダが `NETGD-MGR.TAG` で保護される、netgd-mgr が単体起動として「戻る」を出す。

  **Verified on hardware** (LOG R251, R261): netgd-mgr starts after arch_exec and ping, ARM and listing from the PC work; dcload-ip starts and `dc_auto` send, run, console and `/pc/` reads work; the DC TOOLBOX folder is protected by `NETGD-MGR.TAG`; netgd-mgr offers "back" as a standalone start.
- **実機でしか分からないこと**（上の項目のほかに、次の問いの残り）：arch_exec の後に netgd-mgr・dcload-ip の画面が正しく出るか（KOS の `vid_shutdown` の後）、dcload-ip が ping に答え `dc-tool-ip -x` を受け取るか（KOS の後の BBA。dcload 自体は `02` と同じバイト列なので、違いは「BIOS からでなく KOS の arch_exec から起動する」ことだけ）、netgd-mgr が BBA を上げ HTTP に答えるか、netgd-mgr が `(standalone)` と出るか（同じ電源投入の中で先に dcload-ip を動かしたとき、0x8C004004 の dcload の印が残っていて `(dcload)` と出ないか）、`NETGD-MGR.TAG` で DC TOOLBOX のフォルダが守られるか、GDmenu の In-Game Reset のフック（R243）がそのまま働くか、カードから 0.5 MB を読む時間。

  **Things only hardware can tell** (the rest of the questions beyond the item above): whether netgd-mgr / dcload-ip show their screens correctly after arch_exec (after KOS's `vid_shutdown`); whether dcload-ip answers ping and accepts `dc-tool-ip -x` (BBA after KOS; dcload itself is byte-identical to the one in `02`, so the only difference is being started by KOS's arch_exec rather than the BIOS); whether netgd-mgr brings up the BBA and answers HTTP; whether netgd-mgr shows `(standalone)` (and not `(dcload)` because dcload's mark at 0x8C004004 is left over when dcload-ip ran earlier in the same power-on); whether the DC TOOLBOX folder is protected by `NETGD-MGR.TAG`; whether GDmenu's In-Game Reset hook (R243) still works; and the time to read 0.5 MB from the card.

### dcload-ip の出どころ（組み込み版、2026-12-10 のビルド） / Where the built-in dcload-ip comes from (build of 2026-12-10)

**今 SD のフォルダ `02` から使っている dcload-ip と同じもの**を組み込む（ユーザーの指示、2026-12-10）。

**The same dcload-ip as the one currently used from SD folder `02`** is built in (the user's instruction, 2026-12-10).

- ソース：DreamSDK に入っている **dcload-ip 2.0.3**、`C:\DreamSDK\opt\toolchains\dc\dcload\dcload-ip`、commit **`a78576cde53220887f38bba68143265b2c66f5a5`**（2025-12-12、"Update version from 2.0.2 to 2.0.3 in README"）。その木の未コミットの変更は `Makefile.cfg` だけで、DreamSDK Manager が当てたもの（先頭と末尾の注記、`STANDALONE_BINARY = 1`：PC の dc-tool を静的リンクにする設定で、Dreamcast 側のビルドには関係しない）。

  Source: **dcload-ip 2.0.3** shipped with DreamSDK, `C:\DreamSDK\opt\toolchains\dc\dcload\dcload-ip`, commit **`a78576cde53220887f38bba68143265b2c66f5a5`** (2025-12-12, "Update version from 2.0.2 to 2.0.3 in README"). The only uncommitted change in that tree is `Makefile.cfg`, applied by DreamSDK Manager (notes at the top and bottom, and `STANDALONE_BINARY = 1`, which statically links the PC's dc-tool and has nothing to do with the Dreamcast build).
- 作り方：dc-bba-tools の `scripts\make_dcload_disc.ps1 -Ip 192.168.10.2`（`02` の CDI を作ったもの）と同じ。木を丸ごとではなく `Makefile.cfg`・`Makefile.hostdetect`・`COPYING`・`README.md`・`target-src`・`target-inc` を `build/dcload-ip/` に写し、写しの `DREAMCAST_IP` の行だけを `192.168.10.2` に書き換え、`make -C target-src distclean` と残ったビルドの出力（`*.o`・`*.bin`・`*.elf` など。DreamSDK の木には別の IP でビルドした物が入っている）を消してから `make -C target-src`。**元の木（DreamSDK）と dc-bba-tools は変えない。** ほかの設定は `Makefile.cfg` のまま（`USING_KOS_GCC = 1`、`-Os -ml -m4-single-only`、BBA の受信 FIFO の待ち 10 / 1800 µs など）。コンパイラは DreamSDK の sh-elf-gcc 13.2.0。警告なし。

  How it is built: the same as dc-bba-tools `scripts\make_dcload_disc.ps1 -Ip 192.168.10.2` (which made the CDI in `02`). Not the whole tree but `Makefile.cfg`, `Makefile.hostdetect`, `COPYING`, `README.md`, `target-src` and `target-inc` are copied to `build/dcload-ip/`, only the `DREAMCAST_IP` line of the copy is changed to `192.168.10.2`, `make -C target-src distclean` is run and leftover build outputs (`*.o`, `*.bin`, `*.elf` etc.; the DreamSDK tree holds ones built with another IP) are deleted, then `make -C target-src`. **The original tree (DreamSDK) and dc-bba-tools are not changed.** Other settings are as in `Makefile.cfg` (`USING_KOS_GCC = 1`, `-Os -ml -m4-single-only`, BBA receive FIFO waits 10 / 1800 µs and so on). The compiler is DreamSDK's sh-elf-gcc 13.2.0. No warnings.
- 結果：`build/tools/DCLOAD.BIN` = `target-src/1st_read/loader.bin`（スクランブル前）23,904 B、sha256 `3e6313f4c768fb0fe9195862a3eed457702f4ba31fc0f3a5fd4c0af3405c443c`。**dc-bba-tools の `build\dcload-ip\target-src\1st_read\loader.bin`（2026-11-03）とバイト単位で同じ**。その `1st_read.bin`（スクランブル後）は `out\dcload-ip.cdi` と `out\dcload-ip_gdemu.cdi`（= `gdemu_sd_cdpark\44\disc.cdi`、`DCLOAD-IP BBA 192.168.10.2`）の中にそのまま入っている（2,048 B ごとに照合）。`tools_bins.sh` はビルドの後、IP の文字列が `DCLOAD.BIN` の中にあることを確かめる。`build/tools/BUILDINFO.txt` に同じことを書く。

  Result: `build/tools/DCLOAD.BIN` = `target-src/1st_read/loader.bin` (before scrambling), 23,904 B, sha256 `3e6313f4c768fb0fe9195862a3eed457702f4ba31fc0f3a5fd4c0af3405c443c`. **Byte-identical to dc-bba-tools' `build\dcload-ip\target-src\1st_read\loader.bin` (2026-11-03)**. Its `1st_read.bin` (scrambled) is contained as is in `out\dcload-ip.cdi` and `out\dcload-ip_gdemu.cdi` (= `gdemu_sd_cdpark\44\disc.cdi`, `DCLOAD-IP BBA 192.168.10.2`) (compared in 2,048 B units). `tools_bins.sh` checks after the build that the IP string is in `DCLOAD.BIN`. The same is written to `build/tools/BUILDINFO.txt`.
- IP が効くこと（2.0.3 のソースで確かめた）：`target-src/dcload/Makefile` が `-DDREAMCAST_IP=\"192.168.10.2\"` を渡し、`dcload.c` の `set_ip_from_file()` が起動のたびにこの文字列を 10 進で読む（`192.168.10.2` も `192.168.010.002` も同じ。0.x.x.x なら DHCP）。読むのは `our_ip` の下位バイトが 0 のときだけ（例外から戻ったときに前の値を保つため）だが、ローダーが 0x8C004000〜0x8C00FFFF を 0 で埋めてから dcload を写すので、新しい起動では必ず読む。

  That the IP takes effect (checked in the 2.0.3 source): `target-src/dcload/Makefile` passes `-DDREAMCAST_IP=\"192.168.10.2\"`, and `set_ip_from_file()` in `dcload.c` reads this string as decimal at every start (`192.168.10.2` and `192.168.010.002` are the same; 0.x.x.x means DHCP). It reads it only when the low byte of `our_ip` is 0 (to keep the previous value when returning from an exception), but the loader zero-fills 0x8C004000–0x8C00FFFF before copying dcload, so a fresh start always reads it.
- arch_exec で起動してよいこと（2.0.3 のソースで確かめた）：ローダーは `-Ttext=0x8c010000` でリンクされ、BIOS から受け取るレジスタやメモリの状態を何も使わない（SR を `0x500000F0` にし、キャッシュを切り、上の領域を消し、例外ハンドラを 0xAC00F400・dcload を 0xAC004000 に写して飛ぶ）。dcload の `start`（`dcload-crt0.s`）も SR・キャッシュ・自分のスタック・.bss を自分で設定する。KOS の `arch_exec` が 0xAC010000 に写して飛ぶのは、BIOS が 1ST_READ.BIN を置いて飛ぶのと同じ番地。BIOS の領域（0x8C000000〜0x8C003FFF、GD-ROM のシステムコール）は KOS もメニューも書かないので、GDmenu から `02` を起動したときと同じものが残る。

  That it can be started with arch_exec (checked in the 2.0.3 source): the loader is linked with `-Ttext=0x8c010000` and uses no register or memory state from the BIOS (it sets SR to `0x500000F0`, turns the cache off, clears the upper area, copies the exception handler to 0xAC00F400 and dcload to 0xAC004000 and jumps). dcload's `start` (`dcload-crt0.s`) also sets up SR, cache, its own stack and .bss itself. KOS's `arch_exec` copies to 0xAC010000 and jumps to the same address where the BIOS places 1ST_READ.BIN. Neither KOS nor the menu writes the BIOS area (0x8C000000–0x8C003FFF, the GD-ROM system calls), so the same things remain as when `02` is started from GDmenu.
- ライセンス：**GPL-2.0-or-later**（`COPYING` は GPL 版 2、ソースの見出しは "either version 2 ... or any later version"）。DC TOOLBOX の CDI を人に渡すときは、dcload-ip のソース（上の commit と `Makefile.cfg`）と `COPYING`（`build/tools/DCLOAD-COPYING.txt`）を一緒に渡すこと。

  Licence: **GPL-2.0-or-later** (`COPYING` is GPL version 2; the source headers say "either version 2 ... or any later version"). When giving the DC TOOLBOX CDI to someone, give the dcload-ip source (the commit above and `Makefile.cfg`) and `COPYING` (`build/tools/DCLOAD-COPYING.txt`) with it.
- 別の dcload-ip にしたいとき：`make tools-bins DCLOAD_SRC=<木> DCLOAD_IP=<IP>`。別の版の木（1.0.5、`f72d699`）は前の版のこのブランチ（`e6cf06fe`）で組み込んでいたが、`02` と違うのでやめた。1.0.5 は IP を各オクテット 3 桁で書く必要がある（`192.168.010.002`）。

  To use another dcload-ip: `make tools-bins DCLOAD_SRC=<tree> DCLOAD_IP=<IP>`. A tree of another version (1.0.5, `f72d699`) was built in by the earlier version of this branch (`e6cf06fe`), but was dropped because it differs from `02`. 1.0.5 needs each octet of the IP written with three digits (`192.168.010.002`).

### ビルド（DreamSDK のシェル） / Build (DreamSDK shell)

```
cd tools/netgd-menu
make tools-bins      # build/tools/NGMGR.BIN（tools/netgd-mgr を make して objcopy）と DCLOAD.BIN（上の dcload-ip 2.0.3）、BUILDINFO.txt
                     # NGMGR.BIN (make tools/netgd-mgr, then objcopy), DCLOAD.BIN (dcload-ip 2.0.3 above), BUILDINFO.txt
make toolsdisc       # netgd-tools.elf（build/tools/*.BIN を組み込み）→ DC-Toolbox.cdi（mkdcdisc -N、題名 DC TOOLBOX）と
                     # netgd-tools.elf (build/tools/*.BIN built in) -> DC-Toolbox.cdi (mkdcdisc -N, title DC TOOLBOX) and
                     # build/sd/dc-toolbox/（DC-Toolbox.cdi・name.txt「DC TOOLBOX」・NETGD-MGR.TAG・FONT-OFL.txt）
                     # build/sd/dc-toolbox/ (DC-Toolbox.cdi, name.txt "DC TOOLBOX", NETGD-MGR.TAG, FONT-OFL.txt)
make toolsdisc NM_TOOL_NGMGR=<…> NM_TOOL_DCLOAD=<…>    # 別のファイルを組み込む（片方だけでもよい） / build other files in (one of them is enough)
make toolsdisc TOOLS_CDI_VIA=ipbin TOOLS_CDI=DC-Toolbox-ipbin.cdi   # CDI を make cdi の道（makeip・scramble・mkisofs・cdi4dc）で作る / make the CDI the "make cdi" way
```

- `TOOLS=1` のオブジェクトは `build/kos-tools/`（`make`・`make tcpfix` とは別）。組み込みのファイルは `tools_embed.sh` が検査して（大きさ 1,024〜4,194,304、ELF でない）`tools_embed.S` を作る（中身が変わったときだけ書き直す）。入力が無ければ大きさ 0 の印だけで、その tool は組み込み無し。**`.bin`・`.cdi`・`IP.BIN` はコミットしない**（`build/` と `*.cdi` は `.gitignore` 済み）。

  The `TOOLS=1` objects go to `build/kos-tools/` (separate from `make` / `make tcpfix`). `tools_embed.sh` checks the files to build in (size 1,024–4,194,304, not ELF) and makes `tools_embed.S` (rewritten only when the contents change). Without an input it holds only a size-0 marker and that tool is not built in. **Do not commit `.bin`, `.cdi` or `IP.BIN`** (`build/` and `*.cdi` are in `.gitignore`).
- 2026-12-10 のビルド：`netgd-tools.elf` 3,806,448 B（text 991,560）、`DC-Toolbox.cdi` 4,131,017 B（sha256 `42c39effd0cd535cb9bf66c6fe6bdc2e3b4dded9eeea1d67e7263c436996ad80`）、組み込み `NGMGR.BIN` 524,788 B・`DCLOAD.BIN` 23,904 B（dcload-ip 2.0.3）。`make cdi`（`netgd-menu.cdi`、2,351,048 B）も通る（`ip.txt` の `Version` を makeip が受け付ける `V0.100` に直した）。新しい画面が入った版は、これより大きい。

  Build of 2026-12-10: `netgd-tools.elf` 3,806,448 B (text 991,560), `DC-Toolbox.cdi` 4,131,017 B (sha256 `42c39effd0cd535cb9bf66c6fe6bdc2e3b4dded9eeea1d67e7263c436996ad80`), built-in `NGMGR.BIN` 524,788 B and `DCLOAD.BIN` 23,904 B (dcload-ip 2.0.3). `make cdi` (`netgd-menu.cdi`, 2,351,048 B) passes too (`Version` in `ip.txt` was changed to `V0.100`, which makeip accepts). The newer screens make the files larger than these figures.
- **mkdcdisc を既定にした理由**：netgd-mgr の CDI（`tools/netgd-mgr` の `make cdi`）と同じ道具・同じ `-N` で、その CDI は GDmenu → NetGD のファームで実機で起動している（R219 など）。`make cdi` の道（音声 + データの 2 セッション、`-C 0,11702`）の CDI は NetGD で起動を確かめたものが無い。

  **Why mkdcdisc is the default**: it is the same tool with the same `-N` as for the netgd-mgr CDI (`make cdi` in `tools/netgd-mgr`), and that CDI boots on hardware through GDmenu → NetGD firmware (R219 etc.). No CDI made the `make cdi` way (two sessions, audio + data, `-C 0,11702`) has been confirmed to boot on NetGD.

### SD への置き方 / Placing it on the SD card

1. `build/sd/dc-toolbox/` を**フォルダごと**カードの空いている番号のフォルダ（例 `07`）に写す（中身：`DC-Toolbox.cdi`・`name.txt`・`NETGD-MGR.TAG`・`FONT-OFL.txt`）。BBA なら `py -3 -m netgd install-mgr <…>\tools\netgd-menu\DC-Toolbox.cdi --slot 4`（Dreamcast で A）。

   Copy `build/sd/dc-toolbox/` **as a whole folder** into a free numbered folder on the card (e.g. `07`; contents: `DC-Toolbox.cdi`, `name.txt`, `NETGD-MGR.TAG`, `FONT-OFL.txt`). Over the BBA: `py -3 -m netgd install-mgr <…>\tools\netgd-menu\DC-Toolbox.cdi --slot 4` (press A on the Dreamcast).
2. （任意）カードの `/NETGD/TOOLS/` に `NGMGR.BIN`・`DCLOAD.BIN`（`build/tools/`）。無くてもよい（組み込み版が使われる）。

   (Optional) `NGMGR.BIN` and `DCLOAD.BIN` (`build/tools/`) in `/NETGD/TOOLS/` on the card. Not needed (the built-in copies are used).
3. 実機で自分の手元の組み合わせを確かめるまでは、今の `02`（dcload-ip）と `03`（netgd-mgr）は**消さない**。入れ替えは実機の確認の後（そのとき GDmenu の番号が動くことに注意）。

   Until you have confirmed your own setup on hardware, **do not delete** the current `02` (dcload-ip) and `03` (netgd-mgr). Replace them after checking on hardware (note that GDmenu's numbering moves then).

### 制限（フェーズ 1） / Limits (phase 1)

- メニューは自分がどのフォルダから起動したかをファームから聞けない（b4 にそれを答えるコマンドが無い）。メニュー自身の取り込み（Y、NGTP）はこのフォルダを守らない（守るのは既定のイメージと `01` だけ）。

  The menu cannot ask the firmware which folder it was started from (b4 has no command that answers it). The menu's own take-in (Y, NGTP) does not protect this folder (only the default image and `01` are protected).

### 段階 2 / 2a の準備（`reset_goto` を DC TOOLBOX のフォルダにする構成、LOG R257。`TOOLS=1` のビルドだけ、実機未確認） / Preparation for stages 2 / 2a (`reset_goto` pointing at the DC TOOLBOX folder, LOG R257; `TOOLS=1` build only, not verified on hardware)

- **自分のフォルダを一覧に出さない**：カード全体で「`NETGD-MGR.TAG` があり、イメージ（.gdi → .cdi → .cue の順、ファームと同じ）の IP.BIN の題名が `DC TOOLBOX`」のフォルダがちょうど 1 つのときだけ（netgd-mgr の「戻る」が Toolbox を探す規則と同じ）。走査が終わってから決める（走査中は一瞬出る）。読めないフォルダ・一覧のあふれ・番号の重複・題名を読めない目印つきフォルダ（読み取りエラー、CUE）があれば分からないとして何も隠さない。フォルダ `01` も数える（`01` が Toolbox ならそれが自分）。CDI の IP.BIN は netgd-mgr の `mgr_cdi_boot` と同じ計算（`nm_scan.c`）。

  **Its own folder is not listed**: only when the whole card has exactly one folder that has `NETGD-MGR.TAG` and whose image (.gdi → .cdi → .cue order, as the firmware) has the IP.BIN title `DC TOOLBOX` (the same rule as netgd-mgr's "back" uses to find the Toolbox). Decided after the scan ends (it appears briefly while scanning). If there is an unreadable folder, a list overflow, a duplicate number or a marked folder whose title cannot be read (read error, CUE), it is treated as unknown and nothing is hidden. Folder `01` counts too (if `01` is the Toolbox, that is itself). The IP.BIN of a CDI is located the same way as netgd-mgr's `mgr_cdi_boot` (`nm_scan.c`).
- **Tools の「GDmenu (folder 01)」**：一覧から開いたとき、`01` に .gdi/.cdi/.cue があり、`01` が DC TOOLBOX（またはその疑い）でないときだけ出る。A でゲームの起動と同じ道（b4 の位置の計算 → SD セッションの終了 → `52 82` → 情報画面で選んだ引き渡し）。失敗はゲームと同じダイアログ。純正 GDEMU（NetGD でない）には出ず、送るのは `52 00` だけのまま。

  **"GDmenu (folder 01)" in Tools**: shown only when opened from the list, `01` has a .gdi/.cdi/.cue, and `01` is not DC TOOLBOX (nor suspected to be). A takes the same path as starting a game (b4 position calculation → end of the SD session → `52 82` → the hand-off chosen on the Information screen). Failures give the same dialog as for a game. It does not appear on stock GDEMU (not NetGD), where still only `52 00` is sent.
- **「Reset: ...」の文**：`reset_goto` が自分のフォルダなら `Reset: back to this menu`、`1` なら `Reset: goes to folder 01 (GDmenu)`（`01` が上の行を出す条件のとき。そうでなければ `(GDmenu)` なし）。自分のフォルダが分からないうちは番号のまま。`make`（フォルダ 01 用のメニュー）の文は変えていない（`1` = このメニュー）。

  **The "Reset: ..." text**: `Reset: back to this menu` if `reset_goto` is its own folder, `Reset: goes to folder 01 (GDmenu)` if it is `1` (when `01` meets the condition for the row above; otherwise without `(GDmenu)`). While its own folder is unknown it shows the number. The text in `make` (the folder-01 menu) is unchanged (`1` = this menu).
- 既定の引き渡し：`TOOLS=1` のビルドは**再起動**（`NM_HANDOFF_REBOOT`、`arch_reboot`。2026-12-12、LOG R271）。Toolbox を電源投入のメニューにすると GDmenu のフックが無く、`arch_menu` は純正の BIOS メニューで止まり、再起動ではゲームが自動で起動した（LOG R270 B-2・B-3、実機各 1 回）。情報画面の A で切り替えられる。START の「BIOS menu」はいつも `arch_menu`。再起動の引き渡しの前、Y（取り込み画面）で網を上げていたら、`52 82` の前に `nm_net_shutdown`（KOS の網と BBA を止める。netgd-mgr の「戻る」と同じ）。取り込み画面を B で出ても止まるのは受け付けだけで、BBA は動いたままのため（`arch_reboot` は何も止めない）。そのあと起動に失敗すると網はもう上がらない（KOS 2.3 は 2 回目の `net_init` ができない）ので、Y は `Network was stopped: restart the console` を出すだけ。BIOS の引き渡しと START は今までどおり網を止めない。再起動の引き渡しには rstgrace（R242）入りの NetGD ファームが要る。`make`（フォルダ 01 用）の既定は BIOS メニューのまま。GDmenu から起動した Toolbox（`reset_goto=1`）での再起動の引き渡しは実機では未確認。

  Default hand-off: the `TOOLS=1` build **restarts** (`NM_HANDOFF_REBOOT`, `arch_reboot`; 2026-12-12, LOG R271). With the Toolbox as the power-on menu there is no GDmenu hook, so `arch_menu` stopped at the stock BIOS menu, while with restart the game started by itself (LOG R270 B-2/B-3, once each on hardware). A on the Information screen switches it. START's "BIOS menu" is always `arch_menu`. Before a restart hand-off, if the network was brought up with Y (the take-in screen), `nm_net_shutdown` (stops KOS's network and the BBA, the same as netgd-mgr's "back") is called before `52 82`, because leaving the take-in screen with B only stops accepting and leaves the BBA running (`arch_reboot` stops nothing). If the start then fails, the network cannot be brought up again (KOS 2.3 cannot do a second `net_init`), so Y only says `Network was stopped: restart the console`. The BIOS hand-off and START still do not stop the network. The restart hand-off needs NetGD firmware with rstgrace (R242). The default of `make` (folder 01) is still the BIOS menu. The restart hand-off in a Toolbox started from GDmenu (`reset_goto=1`) is not verified on hardware.

- **別の地域のディスク（R297）**：`TOOLS=1` のビルド（`NM_REGION_BOOT=1`）は、起動の前に SD のイメージ（.gdi、`REM HIGH-DENSITY AREA` のある .cue）から IP.BIN の地域記号を読み、本体の地域（KOS `flashrom_get_region`）が入っていない GD-ROM だけを、`52 82` の後にメニュー自身が起動する：BIOS の GD-ROM 呼び出しで IP.BIN（高密度域の最初のトラックの 16 セクタ）とブートファイル（ISO9660 のルート）を読み、`arch_exec_at` で IP.BIN のブートストラップ 1（0x8C00B800。SEGA のライセンス画面のコード 0x8C008300 は、エミュレーターでこの道から入ると BIOS に戻ったので使わない）を走らせる。BIOS の地域の確認は通らない。ディスクは書き換えず、RAM に置いた IP.BIN の写しにだけ本体の地域の記号と文を足す。エミュレーター（日本の設定、ChuChu Rocket を途中で差し替え）では、ゲームがファイルを読み CD_PLAY を出した。画面は `Starting 03 (disc U, console J) ...`。途中で読めなければ `Direct start failed (step N)`（日本語表示では「直接の起動ができませんでした（step N）」）を 3 秒出して、今までの引き渡し（BIOS 画面に止まる）。ドライブが読み込みの途中で答えなくなった場合は、KOS の `cdrom_read_*` に時間切れが無いので「起動しています」の画面のまま止まる（リセットで戻る。実機未確認）。本体の地域が分からない・ディスクの地域記号が無い・CD（.cdi、CD の .cue）・本体の地域を含むディスクは、今までとまったく同じ引き渡し。`make`（フォルダ 01 用）は `NM_REGION_BOOT=0`。中身は `src/nm_region.[ch]`・`src/rboot_kos.c`。エミュレーターでの確認に使えたのは `make TOOLS=1 rbtest-cdi`（`rbtest.cdi` を CD として起動し、途中で ChuChu の cue に差し替える。ゲームがファイルを読み CD_PLAY を出した）。`test/rboot_emu_gdi.py`（自作の GDI を作る）は、エミュレーターの BIOS がその GDI を起動しなかったので確認にならなかった（原因は未特定、R297）。実機：日本の本体で米国版 1 本（ChuChu Rocket）が起動して BGM が鳴った（R298・R303）。欧州版（PAL、地域が E だけ）のディスクも J・U の本体では直接起動になる作りだが、PAL のゲームを NTSC の本体・テレビで動かすことを含めて実機では未確認。

  **Another region's disc (R297)**: the `TOOLS=1` build (`NM_REGION_BOOT=1`) reads the IP.BIN's area symbols from the card's image (.gdi, or a .cue with `REM HIGH-DENSITY AREA`) before the launch, and a GD-ROM whose area symbols leave out the console's region (KOS `flashrom_get_region`) is started by the menu itself after `52 82`: the IP.BIN (16 sectors at the high-density area's first track) and the boot file (ISO9660 root) are read through the BIOS GD-ROM calls and `arch_exec_at` runs the IP.BIN's bootstrap 1 (0x8C00B800; the SEGA license screen code at 0x8C008300 is not used: entered this way it went back to the BIOS in the emulator). The BIOS region check is not passed through. The disc is not changed; only the RAM copy of the IP.BIN gets the console's area symbol and text too. In the emulator (Japanese setting, ChuChu Rocket swapped in) the game read its files and sent CD_PLAY. The screen says `Starting 03 (disc U, console J) ...`; if a read fails it shows `Direct start failed (step N)` (in Japanese 「直接の起動ができませんでした（step N）」) for 3 s and hands off as before. If the drive stops answering in the middle of a read, the screen stays at the start message, because KOS's `cdrom_read_*` have no time-out (a reset gets out; not verified on hardware). An unknown console region, a disc without area symbols, a CD (.cdi, a CD's .cue) and a disc of the console's region hand off exactly as before. `make` (folder 01) has `NM_REGION_BOOT=0`. Code: `src/nm_region.[ch]`, `src/rboot_kos.c`. The emulator check that worked is `make TOOLS=1 rbtest-cdi` (`rbtest.cdi` booted as a CD, ChuChu's cue swapped in midway; the game read its files and sent CD_PLAY). `test/rboot_emu_gdi.py` (builds a GDI of its own) did not succeed: the emulator's BIOS did not boot that GDI (cause not found, R297). On hardware: one US disc (ChuChu Rocket) started with its music on a Japanese console (R298, R303). A European (PAL, area E only) disc also takes the direct start on a J or U console by design, but that, including running a PAL game on an NTSC console and TV, is not verified on hardware.
- tool からメニューに戻る道は無い（リセット。上の SD / VMU Manager の Y は別）。`TOOLS=1` と `TCPFIX=1` の組み合わせは作っていない。

  There is no way from a tool back to the menu other than a reset (except Y in SD / VMU Manager, above). The combination of `TOOLS=1` and `TCPFIX=1` is not built.

## スタックの最高水位を読む（ファームの機能 `stack-hw`、実機未検証） / Reading the stack high-water mark (firmware feature `stack-hw`, not verified on hardware)

`docs/PLAN.md` A-1 の実測用。ファームを cargo の機能 `stack-hw` 付きでビルドしたときだけ使える（既定のビルドには入らない。入れないときのイメージは従来と同じバイト列）。

For the measurement of `docs/PLAN.md` A-1. Usable only when the firmware is built with the cargo feature `stack-hw` (not in the default build; without it the image is byte-identical to before).

- ファーム：`main` がクロックの初期化の直後に、空いているスタック（`__sheap` から、そのときの SP の 32 バイト下まで）を `0xC5C5C5C5` で塗る。

  Firmware: right after initialising the clocks, `main` paints the free stack (from `__sheap` to 32 bytes below the current SP) with `0xC5C5C5C5`.

  `0xE0` のサブコマンド 9（STACK、読むだけ）が、下から見て最初に塗りが消えた語を探し、20 バイトの応答を返す：
  `"NGSK"`、形式 1、予約 3 バイト、`reserved`（スタック領域の大きさ）、`used`（リセット以降の最高水位）、`unpainted`（塗らなかった上端。`used` はこれより小さくならない）。すべて u32 リトルエンディアン、バイト数。
  VERSION の機能バイトの bit 3（`0x08`）が「STACK に答える」の印。形式の定義は `common/stackmark/src/lib.rs`。

  Subcommand 9 of `0xE0` (STACK, read only) looks from the bottom for the first word whose paint is gone and returns 20 bytes: `"NGSK"`, format 1, 3 reserved bytes, `reserved` (size of the stack area), `used` (high-water mark since reset), `unpainted` (the upper part not painted; `used` is never smaller than this). All u32 little-endian, in bytes. Bit 3 (`0x08`) of the VERSION feature byte means "answers STACK". The format is defined in `common/stackmark/src/lib.rs`.
- メニュー：情報画面（**X** → Information）に入るたびに 1 回だけ読み、`Stack         4816 of 7128 bytes used` の行（9 行目）を出す。`used` が `reserved` に届いていれば末尾に `OVERRUN`（スタックが静的変数の領域まで来た）。bit 3 の無いファームには送らず、行も出ない。

  Menu: reads it once each time the Information screen (**X** → Information) is entered and shows the line `Stack         4816 of 7128 bytes used` (line 9). If `used` has reached `reserved`, `OVERRUN` is appended (the stack reached the static variables). Nothing is sent to firmware without bit 3, and the line is not shown.

実機での手順：

Procedure on hardware:

1. ファームをビルドして書き込む（2E の常駐部レイアウトの例）：
   `DEFMT_LOG=off cargo build --profile release-z --features sam3u2e,resident,sd-fast,stack-hw`（4E は `cargo build --release --features stack-hw`）。封印・書き込みはいつもどおり。

   Build and write the firmware (example for the 2E resident layout): `DEFMT_LOG=off cargo build --profile release-z --features sam3u2e,resident,sd-fast,stack-hw` (4E: `cargo build --release --features stack-hw`). Sealing and writing as usual.
2. 電源を入れ、測りたい操作をする（ゲームの起動、ディスクの切り替え、CDDA、GDI の多いフォルダなど）。値は **MCU のリセット（電源投入）からの最大**で、電源を切ると消える。

   Power on and do what you want to measure (starting games, disc changes, CDDA, a folder with many GDIs, etc.). The value is **the maximum since the MCU reset (power-on)** and is lost at power-off.
3. 電源を切らずにメニュー（フォルダ `01`）へ戻る（`reset_goto=1` で本体のリセット、など）。**本体のリセットボタンで MCU までリセットされるかは未確認**：戻った直後に値が小さければ、リセットされている。

   Return to the menu (folder `01`) without turning the power off (e.g. reset the console with `reset_goto=1`). **Whether the console's reset button also resets the MCU is not verified**: if the value is small right after returning, it was reset.
4. 一覧で **X** → Information（A）。情報画面の `Stack` の行を読む。機能の欄が `features 0x0F` なら `stack-hw` のファーム。

   In the list, **X** → Information (A). Read the `Stack` line on the Information screen. `features 0x0F` in the features field means firmware with `stack-hw`.
5. BBA があれば `netgd-recv` でも読める：書き込みセッションの開始時、`NGD:HELLO` の次の行に `NGD:STACK fmt=1 reserved=… used=… free=… unpainted=…` が出る（`dc_auto` のログと `result.ngr`）。

   With a BBA it can also be read by `netgd-recv`: at the start of a write session, the line after `NGD:HELLO` is `NGD:STACK fmt=1 reserved=… used=… free=… unpainted=…` (in the `dc_auto` log and `result.ngr`).
6. defmt のログを有効にしたビルド（4E、プローブ）では、STACK を読むたびに `stack high-water … of … bytes` がログに出る。

   In a build with defmt logging enabled (4E, probe), `stack high-water … of … bytes` is logged every time STACK is read.

読み方の注意：塗りの方式なので、書き込まずに確保しただけのスタック（埋めなかったバッファ）は数えない（実際より小さく出ることがある）。静的見積もり（LOG R127・R131）の最深経路 5,200 B（release）／4,800 B（release-z resident）と比べる。

Note on reading it: because it works by painting, stack that was only reserved and never written (buffers not filled) is not counted (it may read lower than reality). Compare with the deepest path of the static estimate (LOG R127, R131): 5,200 B (release) / 4,800 B (release-z resident).

## テスト（この PC でできるもの） / Tests (those that run on the PC)

```
py -3 tools/netgd-menu/test/run_tests.py             # ホストでのメニュー中核の試験（要 gcc、215 件（2026-12-13 の数）。DC TOOLBOX の組み立て `-DNM_TOOLBOX=1` の試験を含む。取り込みは 127.0.0.1 のソケット）
                                                     # host tests of the menu core (needs gcc, 215 tests as of 2026-12-13, including the DC TOOLBOX build; take-in uses 127.0.0.1 sockets)
py -3 tools/netgd-recv/test/run_tests.py             # 受信コアの試験（既存 + 軽いマウントとメニュー用コマンド） / tests of the receive core (existing + light mount and the menu's commands)
```

`menu_host`（`test/menu_host.c`）はメニューの中核を仮想時計で動かす。`menu_host ui <img> <sectors> --script "scan D A t:2000 dump"` のように、ボタンの列を与えて画面とファームへのパケットを見られる。カードのイメージは `tools/netgd-recv` の `test_host mkimage`／`addfile`／`mkdirs` で作る（`run_tests.py` が両方をビルドする）。

`menu_host` (`test/menu_host.c`) runs the menu core on a virtual clock. As in `menu_host ui <img> <sectors> --script "scan D A t:2000 dump"`, you give a sequence of buttons and see the screens and the packets to the firmware. Card images are made with `test_host mkimage` / `addfile` / `mkdirs` of `tools/netgd-recv` (`run_tests.py` builds both).

実装したもの：一覧・走査・タイトル・起動（0x52／名前）・READY 待ち・情報画面・BIOS への渡し、BBA からの取り込み（NGTP 版 1）。**実機では一覧・番号の起動・BIOS への渡し・情報画面での切り替えを確認（R243・R245）。BBA からの取り込みは未確認。** UDP の探索（設計の手順 9）、箱絵（設計の手順 11）、ディスクの絵・言語・最後に遊んだゲーム・お気に入り・並び順・複数枚のまとめ（R274〜R279、下の「実装メモ」）。無いもの：ファーム更新の統合、実機の数字で決めるもの（設計の手順 10・12、任意）。

Implemented: list, scan, titles, start (0x52 / by name), READY wait, Information screen, hand-off to the BIOS, take-in over the BBA (NGTP version 1). **On hardware the list, start by number, hand-off to the BIOS and switching on the Information screen are verified (R243, R245). Take-in over the BBA is not verified.** Also UDP discovery (design step 9), box art (design step 11), disc art, language, last game played, favourites, sort and multi-disc grouping (R274–R279, "Implementation notes" below). Not there: integration of firmware updates, and things to be decided from hardware figures (design steps 10 and 12, optional).

## BBA からの取り込み（実機未検証） / Taking in games over the BBA (not verified on hardware)

1. 一覧で **Y**。メニューが BBA を**手で**起こし（DHCP なし。下の「BBA の立ち上げ」）、IP アドレス・ポート 20039・4 桁の合言葉を出して待つ。この間は SD カードの読み取り専用マウントを外している（書き込みセッションと同時には持たない）。

   Press **Y** on the list. The menu brings up the BBA **by hand** (no DHCP; see "Bringing up the BBA" below), shows the IP address, port 20039 and a 4-digit code, and waits. Meanwhile the read-only mount of the SD card is removed (it is not held at the same time as a write session).
2. PC：`python tools/netgd-send/netgd-send.py push game.gdi --host <IP> --code <合言葉> --slot auto`（詳しくは `tools/netgd-send/README_ja.md`）。最初の要求でファームの書き込みセッションが開く（メニューのイメージは排出される。メニューは RAM 上で動き続ける）。

   PC: `python tools/netgd-send/netgd-send.py push game.gdi --host <IP> --code <code> --slot auto` (details in `tools/netgd-send/README_ja.md`). The first request opens the firmware's write session (the menu's image is ejected; the menu keeps running in RAM).
3. 進捗は本体の画面と PC の両方に出る（同じ `NGD:` 行）。**B**：待機中は取り込み画面を出る、転送中は安全に止める（PC は終了コード 2。同じ `push` で続きから再開）。保護フォルダ（`GDEMU.CFG` の既定・`01`）への上書きは、PC の `--force` と本体で **A を 1 秒押し続ける** の両方が要る（B か 30 秒で拒否）。

   Progress is shown on both the console and the PC (the same `NGD:` lines). **B**: leaves the take-in screen while waiting, stops safely during a transfer (the PC exits with code 2; the same `push` resumes). Overwriting a protected folder (the default of `GDEMU.CFG`, `01`) needs both `--force` on the PC and **holding A for 1 s** on the console (refused with B or after 30 s).
4. PC が `FINISH` を送る、B で出る、または要求が 5 分来ないとセッションを閉じ（既定のイメージが戻る）、一覧を読み直す。新しいゲームが出る。閉じられなかったときは「Could not close the session: reset the console」と出て止まる（リセットでファームが戻す）。

   When the PC sends `FINISH`, you leave with B, or no request comes for 5 minutes, the session is closed (the default image comes back) and the list is read again. The new game appears. If it could not be closed, it says "Could not close the session: reset the console" and stops (a reset makes the firmware restore it).

構成：`src/ngtp.h`・`ngtp_frame.c`（フレーム）、`ngtp_srv.c`（サーバ。受信コア `tools/netgd-recv/src/recv_core.c` を変更せず呼ぶ）、`src/nm_net.h`（ネットワークの境界。KOS は `net_kos.c`、ホスト試験は `test/net_host.c` の 127.0.0.1 のソケット）。`net_kos.c` と `nm_netup.c` は **netgd-t2 と共用**（t2 の Makefile が `menu_net_kos.o`・`menu_nm_netup.o` としてコンパイルする。t2 の `src/net_kos.c` は無くなった）。

Structure: `src/ngtp.h` and `ngtp_frame.c` (frames), `ngtp_srv.c` (server; calls the receive core `tools/netgd-recv/src/recv_core.c` unchanged), `src/nm_net.h` (network boundary; `net_kos.c` for KOS, the 127.0.0.1 sockets of `test/net_host.c` for host tests). `net_kos.c` and `nm_netup.c` are **shared with netgd-t2** (t2's Makefile compiles them as `menu_net_kos.o` and `menu_nm_netup.o`; t2's `src/net_kos.c` is gone).

### BBA の立ち上げ（DHCP なし、実機未検証） / Bringing up the BBA (no DHCP, not verified on hardware)

以前の `net_init(0)`（DHCP を待つ）は PC と Dreamcast を直結したケーブルでは返ってこない。netgd-t2・`tools/g2bench` と同じ手順に替えた（手順と時間の上限は `src/nm_netup.c`、KOS の呼び出しは `src/net_kos.c`）：

The earlier `net_init(0)` (waiting for DHCP) does not return with a cable directly between the PC and the Dreamcast. It was replaced with the same procedure as netgd-t2 and `tools/g2bench` (steps and time limits in `src/nm_netup.c`, KOS calls in `src/net_kos.c`):

1. IP を決める：dcload-ip から起動したときはその IP と PC の IP、それ以外は固定 IP（既定 **192.168.10.2**、`make NM_IP=…`）。ネットマスク 255.255.255.0、PC（ゲートウェイ）は x.y.z.1。**PC 側は 192.168.10.1/24 などを手で設定する**。

   Decide the IP: when started from dcload-ip, its IP and the PC's IP; otherwise the fixed IP (default **192.168.10.2**, `make NM_IP=…`). Netmask 255.255.255.0; the PC (gateway) is x.y.z.1. **Set the PC side by hand, e.g. 192.168.10.1/24**.
2. `eth_init()` でドライバを登録し、すべての netif に IP を入れる（netif が 0 個 =「BBA not found」）。

   Register the driver with `eth_init()` and put the IP on every netif (0 netifs = "BBA not found").
3. `net_init(0)` をスレッドで動かし **30 秒まで**待つ（BBA のドライバ自身がリンクを 10 秒待つ）。`-1` が返ったら「No link: check the cable and restart the console」で**終わり**（Y の表示も消え、Y を押してもこのメッセージが出るだけ）。KOS 2.3 の `bba_if_start()` はリンク待ちに失敗しても rx スレッドを止めず `bba_rx_thread` を残すので、2 回目の `net_init()` は `assert(bba_rx_thread == NULL)` で abort する（`nm_netup.h` の `init_again`）。ケーブルを挿してから本体を再起動する。30 秒で返らなければ「No network link yet (Y: wait again)」：次の Y では 2 つ目の `net_init` を起こさず、同じスレッドをもう 30 秒待つ（それでも返らなければ「Network start hangs: restart the console」）。

   Run `net_init(0)` in a thread and wait **up to 30 s** (the BBA driver itself waits 10 s for the link). If it returns `-1`, "No link: check the cable and restart the console" and that is **the end** (the Y hint disappears, and pressing Y only shows this message). KOS 2.3's `bba_if_start()` leaves the rx thread running and `bba_rx_thread` set when the link wait fails, so a second `net_init()` aborts on `assert(bba_rx_thread == NULL)` (`init_again` in `nm_netup.h`). Plug the cable in and restart the console. If it does not return within 30 s, "No network link yet (Y: wait again)": the next Y does not start a second `net_init` but waits another 30 s for the same thread (if it still does not return, "Network start hangs: restart the console").
4. 既定のデバイスに IP を入れ直す（ドライバが flashrom の ISP 設定を読むことがあるため）。PC の ARP を **8 秒まで**（答えがなくても失敗にしない）。

   Put the IP on the default device again (the driver may read the ISP settings in flashrom). ARP the PC for **up to 8 s** (no answer is not a failure).
5. 各手順は「Starting network ...」の画面の 7 行目から 1 行ずつ出る。どの待ちにも上限があり、無限に待つループは無い。

   Each step is shown one line at a time from line 7 of the "Starting network ..." screen. Every wait has a limit; there is no loop that waits forever.

ホスト試験（`menu_host selftest` の U11）は、偽の KOS 操作と仮想時計で手順の順番・時間の上限・エラー文・やり直しを確かめる。KOS の呼び出し自体（`eth_init`・`net_init` のスレッド・`net_arp_lookup`）は netgd-t2 の実績（R175・R178 の g2netbench）と同じだが、**`net_init` が失敗した後の 2 回目の `net_init` は実機で試していない**。

The host test (U11 of `menu_host selftest`) checks the order of the steps, the time limits, the error texts and the retry with fake KOS operations and a virtual clock. The KOS calls themselves (`eth_init`, the `net_init` thread, `net_arp_lookup`) are as proven in netgd-t2 (g2netbench of R175/R178), but **a second `net_init` after a failed `net_init` has not been tried on hardware**.

## 初回確認リスト（実機、上から順に） / First-time checklist (on hardware, from the top)

最初は**捨てても困らない SD カード**で。

Use **an SD card you can afford to lose** at first.

1. 起動：`netgd-menu.cdi` を SD のフォルダ `01` に入れて電源を入れる。BIOS からメニューが起動するか（H1：`INIT_CDROM` を外した KOS アプリがイメージから起動でき、`fw_xfer`（生 ATAPI）と `g1ata` が両方動くか）。

   Start: put `netgd-menu.cdi` in SD folder `01` and power on. Does the menu boot from the BIOS (H1: can a KOS application without `INIT_CDROM` boot from an image, and do both `fw_xfer` (raw ATAPI) and `g1ata` work)?
2. 画面：53 桁が収まるか。PAL（50 Hz）・VGA でも（H10：`plat_kos.c` の `X0`・`Y0` で余白を調整。新しい画面は `view_kos.c` が描く）。右上に `fw 5.20.0` のようにファームの版が出るか。

   Screen: do 53 columns fit? On PAL (50 Hz) and VGA too (H10: adjust the margins with `X0` / `Y0` in `plat_kos.c`; the new screens are drawn by `view_kos.c`). Does the firmware version such as `fw 5.20.0` appear at the top right?
3. 一覧：番号フォルダが出るか。タイトルが正しいか。100 本で走査にかかる時間（H5）。

   List: do the numbered folders appear? Are the titles right? How long does the scan take with 100 games (H5)?
4. 起動：A で `0x52` が通り、READY になり、BIOS に戻って「プレイ」で起動するか（H2：BIOS が新しいディスクを認識するか。UNIT ATTENTION の扱い）。

   Start: does `0x52` succeed with A, become READY, return to the BIOS and start with "Play" (H2: does the BIOS recognise the new disc; handling of UNIT ATTENTION)?
   - **H2 の 2 変種（両方を試す）**：変種 A（既定、`make`）＝ `52 82` の成功の直後に BIOS へ渡す。変種 B ＝ `make NM_HANDOFF_TUR=1`（TEST UNIT READY で READY を確かめてから渡す。待ちが長引くと「Drive not ready」の画面が出る）。どちらで BIOS が新しいディスクを認識し、「プレイ」で起動するかを記録する。A で認識しなければ B、B で古い目次のままなら A が原因。ホスト試験は両方の組み立てで通る（`test/run_tests.py`）。実機では変種 A（既定）で dcload-ip からの起動後にゲームが起動した（R245 M1・M2、ファームは rstgrace）。変種 B は実機未確認。

     **The two H2 variants (try both)**: variant A (default, `make`) = hand over to the BIOS right after `52 82` succeeds. Variant B = `make NM_HANDOFF_TUR=1` (check READY with TEST UNIT READY first; if the wait drags on, the "Drive not ready" screen appears). Record with which the BIOS recognises the new disc and starts it with "Play". If A does not, B; if the table of contents stays old with B, A is the cause. The host tests pass with both builds (`test/run_tests.py`). On hardware, a game started with variant A (default) after starting from dcload-ip (R245 M1/M2, rstgrace firmware). Variant B is not verified on hardware.
5. 再起動方式（情報画面で切り替え）：`arch_reboot()` が G1 のハードリセットを出すか。`reset_goto=1` のカードでメニューに戻ってしまわないか（H3、ファームのログ「hard reset」）。

   Restart method (switched on the Information screen): does `arch_reboot()` issue a G1 hard reset? With a `reset_goto=1` card, does it come back to the menu (H3, "hard reset" in the firmware log)?
6. イメージをマウントしたまま、セカンダリの読み出しが正しく通るか（H4）。

   With the image mounted, do secondary reads work (H4)?
7. 同じ番号のフォルダが 2 つあるときにファームがどちらを選ぶか（H8）。

   When two folders have the same number, which does the firmware choose (H8)?
8. `reset_goto`・`open_time`・`detect_time` の表示が `GDEMU.INI` と合っているか。

   Do the displayed `reset_goto`, `open_time` and `detect_time` match `GDEMU.INI`?

9. 取り込み（H6、H7、H9）：BBA なしで Y を押して「BBA not found」がすぐ出るか。BBA ありでケーブルを抜いたまま Y：約 10 秒で「No link: check the cable and restart the console」が出て、もう一度 Y を押しても落ちない（net_init を再び呼ばない）か。挿して再起動すれば通るか。取り込み画面を何度も出入りしても空きメモリが減らないか（リッスンソケットは閉じずに使い回す）。直結ケーブル（PC 192.168.10.1/24）で 192.168.10.2 が出て、ARP の行が「PC 192.168.10.1 answered ARP」になるか。`netgd-send push` が最後まで通り、実効速度はどれくらいか（既定 16 KiB × 1 で約 2 MB/s の見込み（R178）、tcpfix 版（既定は同じ 16 KiB × 1）と比べる）。純正 GDEMU で起動したとき `52 00` だけで止まるか（ファームのログ、または gdprobe の記録と比べる）。セッションを閉じた後に `52 82` がすぐ通るか。`tools/netgd-recv/README_ja.md` の初回確認リスト（DMA・FLUSH・FNV 照合・マウント時間）も同じ経路。

   Take-in (H6, H7, H9): without a BBA, does Y show "BBA not found" at once? With a BBA and the cable unplugged, does Y show "No link: check the cable and restart the console" after about 10 s, and does pressing Y again not crash (net_init is not called again)? Does it work after plugging in and restarting? Does free memory stay the same after entering and leaving the take-in screen many times (the listen socket is reused, not closed)? With a direct cable (PC 192.168.10.1/24), does 192.168.10.2 appear and the ARP line say "PC 192.168.10.1 answered ARP"? Does `netgd-send push` complete, and what is the effective speed (about 2 MB/s expected with the default 16 KiB × 1 (R178); compare with the tcpfix build, whose default is the same 16 KiB × 1)? When started on stock GDEMU, does it stop after `52 00` only (firmware log, or compare with a gdprobe record)? Does `52 82` succeed right after the session is closed? The first-time checklist of `tools/netgd-recv/README_ja.md` (DMA, FLUSH, FNV check, mount time) is the same path.

KOS 2.3.0 のヘッダで確かめること（CI で通れば確認済み）：`arch_menu()`／`arch_reboot()`（K1）、`bfont` の色設定（netgd-fwupd が使用）、`maple`（netgd-recv が使用）、ネットワーク：`net_init`・`net_default_dev->ip_addr`・TCP の `listen`／`accept`・`O_NONBLOCK`（K2〜K4、`net_kos.c`）。

To check in the KOS 2.3.0 headers (confirmed if CI passes): `arch_menu()` / `arch_reboot()` (K1), `bfont` colour settings (used by netgd-fwupd), `maple` (used by netgd-recv), network: `net_init`, `net_default_dev->ip_addr`, TCP `listen` / `accept`, `O_NONBLOCK` (K2–K4, `net_kos.c`).

## 実装メモ（設計の任意の手順 9 と 11。設計書は書き換えていない） / Implementation notes (optional design steps 9 and 11, and later additions; the design document is not rewritten)

### 手順 9：UDP の探索（実機未検証） / Step 9: UDP discovery (not verified on hardware)

- 取り込み画面を開いている間（`NET_IDLE`／`NET_BUSY`）だけ、UDP 20039 で待つ。`net_start` で開き（開けなくても何も出さない。IP を手で指定すればよい）、`nm_net_stop` で閉じる。TCP のリッスンソケットは `nm_net_stop` では閉じず（accept しないだけ）、次の `nm_net_listen` で溜まった接続を捨ててから使い回す：KOS 2.3 の `net_tcp.c` はリッスン中のソケットを閉じるとき `SO_RCVBUF` で確保した受信バッファ（20 KiB）を解放しないため。

  Waits on UDP 20039 only while the take-in screen is open (`NET_IDLE` / `NET_BUSY`). Opened by `net_start` (nothing is shown if it cannot be opened; the IP can be given by hand) and closed by `nm_net_stop`. The TCP listen socket is not closed by `nm_net_stop` (it just does not accept), and the next `nm_net_listen` discards queued connections and reuses it: KOS 2.3's `net_tcp.c` does not free the receive buffer allocated by `SO_RCVBUF` (20 KiB) when a listening socket is closed.
- 要求は `NGTP-DISCOVER 1`（後ろに空白・改行が続いてもよい。`NGTP-DISCOVER 10` や別の版には答えない）。答えは `NGTP-HERE 1 name=NetGD app=<版> state=idle|busy`。`busy` は「PC が TCP でつながっている」（もう 1 台は入れない）。**合言葉と TCP のポートは答えに入れない**（ポートは NGTP の 20039 固定。PC は `--port`）。

  The request is `NGTP-DISCOVER 1` (trailing blanks and newlines are allowed; `NGTP-DISCOVER 10` or another version is not answered). The answer is `NGTP-HERE 1 name=NetGD app=<version> state=idle|busy`. `busy` means "a PC is connected over TCP" (no second one is accepted). **The code and the TCP port are not in the answer** (the port is NGTP's fixed 20039; the PC uses `--port`).
- 1 フレームに 1 通だけ見る（`nm_disc_service`）。操作の最中（`RECV_BUSY`）は 1 つの操作が終わるまで答えない。そのとき PC は 2 秒で諦めて `--host` を求める。

  Only one datagram per frame is looked at (`nm_disc_service`). During an operation (`RECV_BUSY`) it does not answer until that operation ends; the PC gives up after 2 s and asks for `--host`.
- 中核は `src/nm_disc.c`（文字列だけ。ソケットは持たない）。境界に `nm_net_udp_listen`／`nm_net_udp_recv`（待っていなければ 0 を返す）／`nm_net_udp_reply`（最後に受けた相手へ）を足した。KOS 側（`net_kos.c`）は `SOCK_DGRAM`・`recvfrom`・`sendto`・`socklen_t`・データグラムソケットの `O_NONBLOCK` が `KOS-API-UNVERIFIED`。

  The core is `src/nm_disc.c` (strings only; it holds no socket). `nm_net_udp_listen` / `nm_net_udp_recv` (returns 0 if not waiting) / `nm_net_udp_reply` (to the last sender) were added to the boundary. On the KOS side (`net_kos.c`), `SOCK_DGRAM`, `recvfrom`, `sendto`, `socklen_t` and `O_NONBLOCK` on a datagram socket are `KOS-API-UNVERIFIED`.

### 手順 11：箱絵（`NETGD.ART` は実機未検証） / Step 11: box art (`NETGD.ART` not verified on hardware)

- **形式**：ゲームのフォルダの `NETGD.ART`（大文字小文字は問わない）。無圧縮。ヘッダ 16 バイト（`"NGAR"`、版 u16 = 1、幅 u16 = 128、高さ u16 = 128、予約 6 バイト（見ない））＋ 128×128 の RGB565（リトルエンディアン、左上から行順）。計 32,784 バイト。デコーダ無し（読んで並べ替えるだけ）。後ろに余分なバイトがあってもよい。

  **Format**: `NETGD.ART` in the game's folder (case does not matter). Uncompressed. 16-byte header (`"NGAR"`, version u16 = 1, width u16 = 128, height u16 = 128, 6 reserved bytes (ignored)) + 128×128 RGB565 (little-endian, rows from the top left). 32,784 bytes in total. No decoder (only read and reorder). Extra bytes at the end are allowed.
- **無視するもの**（エラーにも一覧の停止にもしない。絵が出ないだけ）：ファイルが無い／短い／ヘッダの魔法数・版・大きさが違う／読み取りエラー。失敗したフォルダは、カーソルが別の所へ動くまで再試行しない。

  **Ignored** (neither an error nor a stop of the list; there is just no picture): no file / too short / wrong magic, version or size / read error. A folder that failed is not retried until the cursor moves elsewhere.
- **いつ読むか**：カーソルが同じゲームに 300 ms 止まったら（`nm_art.c`、`NM_ART_DEBOUNCE_MS`）、軽いマウントのまま 1 フレームに 4 KiB ずつ読む（全部で約 9 フレーム。1 回の読み取りで画面が止まらない）。完成するまで出さない。カーソルが動く、情報画面・確認・起動・取り込みに移ると、すぐ消す／読みかけを閉じる（起動・取り込み・BIOS への確認の前に `nm_art_cancel`：FatFs のファイルを閉じてからボリュームを外す）。

  **When it is read**: once the cursor has stayed on the same game for 300 ms (`nm_art.c`, `NM_ART_DEBOUNCE_MS`), it is read 4 KiB per frame on the light mount (about 9 frames in all; one read does not freeze the screen). Not shown until complete. When the cursor moves or you go to the Information screen, a confirmation, a start or the take-in screen, it is cleared / the partial read is closed at once (`nm_art_cancel` before a start, take-in or the BIOS confirmation: the FatFs file is closed before the volume is removed).
- **置き場所**：メモリは `nm_ui_t` の中の 32 KiB 1 枚（`nm_art_t`）だけ。文字のマス目では、53×20 のマス目の右端の 11 桁×6 行（桁 42〜52、行 2〜7）を空けて、その上に 128×128 を直接描く（`nm_plat_set_art()`。KOS は `vram_s` へ書く）。マス目の層に画像は混ぜない。絵が一度でも出たら、一覧の行は題名 30 桁（絵が無いゲームの上でも。行が伸び縮みしない）に狭め、絵のブロックのマスは空白・通常属性に保つ（ホスト試験が毎回検査：`dirty=0`）。プラットフォームは絵を変えるとき、そのブロックのマスを描き直してから絵を描く（消した絵が残らない）。絵が一度も出ていないとき（`NETGD.ART` が 1 つも無い SD カード）の画面は従来と同じ。（これはマス目の話。新しい画面では右の詳細パネルに絵を出す。）

  **Where**: the memory is one 32 KiB buffer in `nm_ui_t` (`nm_art_t`). In the text grid, the 11 columns × 6 rows at the right of the 53×20 grid (columns 42–52, rows 2–7) are left free and 128×128 is drawn directly over them (`nm_plat_set_art()`; KOS writes to `vram_s`). The picture is not mixed into the grid layer. Once a picture has appeared, list rows are narrowed to 30 title columns (also over games without a picture, so rows do not change length), and the cells of the picture block are kept blank with normal attribute (the host test checks every time: `dirty=0`). The platform redraws the block's cells before drawing the picture when it changes (no erased picture remains). When no picture has ever appeared (an SD card with no `NETGD.ART` at all), the screen is as before. (This describes the grid; on the new screens the picture is shown in the detail panel on the right.)
- **PC 側**：`netgd-send push --art` と `netgd-send art`（`tools/netgd-send/README_ja.md`）。絵の変換は PC で行い、Dreamcast は縮小も色変換もしない。

  **PC side**: `netgd-send push --art` and `netgd-send art` (`tools/netgd-send/README_ja.md`). The picture is converted on the PC; the Dreamcast neither scales nor converts colours.
- **画面の言語（R275。X での切り替えと保存は実機確認 2026-12-13）**：既定は「自動」：本体の言語の設定（フラッシュ ROM の syscfg、KOS `flashrom_get_syscfg`。起動時に 1 回、ほかの処理の前に読む）が日本語なら日本語、それ以外と読めないときは英語。情報画面の X で 自動 → 日本語 → English と切り替わる（手で切り替えられるのは DC TOOLBOX／このメニューだけ）。R277 から選んだ言語は SD カードの設定ファイル `/NETGD/MENU.DAT` に覚える（情報画面を B で出るとき、変わっていれば書く。SD に書けるファーム（`FW_CAP_SDW`）だけ。古いファームではその起動の間だけで、情報画面の「Settings」が「not kept」と出る。VMU には書かない）。英語では中核の英語の文をそのまま出す（訳の表を使わない）。SD / VMU Manager は本体の設定に従うだけ（メニューで選んだものは引き継がない）。

  **Screen language (R275; switching with X and its being kept verified on hardware 2026-12-13)**: the default is "auto": Japanese if the console's language setting (flash ROM syscfg, KOS `flashrom_get_syscfg`; read once at start before anything else) is Japanese, English otherwise or if it cannot be read. X on the Information screen switches auto → 日本語 → English (only DC TOOLBOX / this menu has the manual switch). Since R277 the chosen language is kept in the settings file `/NETGD/MENU.DAT` on the SD card (written when leaving the Information screen with B, if changed; only with firmware that can write the SD card (`FW_CAP_SDW`). With older firmware it lasts for that start only and "Settings" on the Information screen says "not kept". Nothing is written to a VMU). In English the core's English texts are shown as they are (the translation table is not used). SD / VMU Manager only follows the console setting (the choice made in the menu is not carried over).
- **設定の保存と最後に遊んだゲーム（R277。最後に遊んだゲームは実機確認 2026-12-13）**：SD カードの `/NETGD/MENU.DAT`（8 KiB、1 つの連続領域、4 KiB の枠 2 つ。形式は `src/nm_store.h`）。一覧から起動したゲームのフォルダ名（位置や番号の並びでなく名前）と言語を覚え、次の起動でカーソルをそのゲームに置く（フォルダが無くなっていれば先頭）。書くのは SD に書けるファーム（`FW_CAP_SDW`、b4 の SD セッション）だけで、ARM 中に書いて読み戻して比べ、ファームの VERIFY の CRC も合わせてから DISARM、その後に `52 82`。普段の保存は古い方の枠の 8 セクタをファイルの場所へ直接書くだけ（FAT もディレクトリも変えない。電源が切れてももう一方の枠＝前の値が残る）。最初の 1 回だけ `MENU.TMP` を連続で作って書き、読み戻してから 1 セクタの書き換えで `MENU.DAT` に改名する（できなければ保存しないだけ）。書き込みが断られても失敗しても起動は止まらない。古いファーム・純正 GDEMU では何も書かない（読める古いファームではファイルを読む）。Tools の「GDmenu」から起動しても最後のゲームは変えない。並べ方・お気に入り・最後のディスクも同じファイルに入る。

  **Keeping settings and the last game played (R277; last game played verified on hardware 2026-12-13)**: `/NETGD/MENU.DAT` on the SD card (8 KiB, one contiguous area, two 4 KiB slots; format in `src/nm_store.h`). It remembers the folder name (the name, not a position or number order) of the game started from the list and the language, and puts the cursor on that game at the next start (the top if the folder is gone). Only firmware that can write the SD card (`FW_CAP_SDW`, b4's SD session) writes: it writes while ARMed, reads back and compares, also matches the firmware's VERIFY CRC, then DISARMs, and only then sends `52 82`. A normal save just writes the 8 sectors of the older slot directly in place (neither the FAT nor a directory changes; if power is lost, the other slot, i.e. the previous value, remains). Only the first time, `MENU.TMP` is created contiguously, written, read back and renamed to `MENU.DAT` with a one-sector rewrite (if that is not possible, nothing is saved). A refused or failed write never stops a start. Nothing is written with older firmware or stock GDEMU (older firmware that can read does read the file). Starting from "GDmenu" in Tools does not change the last game. The sort order, favourites and last disc are in the same file.
- **お気に入りと並び順（R278。お気に入りが電源を切っても残ることと、並び順の設定の保存は実機確認 2026-12-13。名前順で順番が入れ替わることは実機未確認）**：一覧で B を押すとカーソルのゲームがお気に入りになり（新しい画面では ★、マス目では番号の後ろの `+`）、一覧の上にまとまる。もう一度 B で外す。Tools の「Sort」（並び順）の A で 番号順 ⇔ 名前順（題名、大文字小文字を区別しない）。お気に入りの中も同じ順。`nm_list` は走査の順（番号順）のまま、表示の順は別の配列（`src/nm_order.c`）。走査で題名が分かるたびに並べ直し、カーソルは同じフォルダに付いていく（起動直後でまだ動かしていなければ先頭のまま）。お気に入り（フォルダ名）と並び順は設定ファイルに覚える（B・A のたびにすぐ書く）。SD に書けないファーム（`FW_CAP_SDW` なし）ではその起動の間だけで、B のときに「(this start only)」、Sort の説明に「For this start only (not kept).」と出る。お気に入りは 128 件まで。

  **Favourites and sort (R278; favourites kept across a power-off and the sort setting being saved verified on hardware 2026-12-13; the order actually changing when sorted by name is not verified on hardware)**: B on the list makes the game under the cursor a favourite (★ on the new screens, `+` after the number in the grid), pinned at the top of the list; B again removes it. A on "Sort" in Tools switches number order ⇔ name order (title, case-insensitive). Favourites are in the same order among themselves. `nm_list` stays in scan order (number order); the display order is a separate array (`src/nm_order.c`). It is re-sorted each time the scan learns a title, and the cursor follows the same folder (it stays at the top if not yet moved after start). Favourites (folder names) and the sort order are kept in the settings file (written at once on each B / A). With firmware that cannot write the SD card (no `FW_CAP_SDW`) they last for that start only, and "(this start only)" appears on B and "For this start only (not kept)." in the Sort description. Up to 128 favourites.
- **複数枚のゲームをまとめる（R279、実機未検証）**：同じゲームのディスクを一覧の 1 行にまとめる（「Shenmue（3 枚）」）。A でディスクを選ぶ画面（カーソルは最後に遊んだディスク）、A でそのディスクを今までと同じ道（b4 は位置の `52 82`）で起動、B で一覧へ。まとめる条件（誤ってまとめないよう控えめ）：題名の**末尾**の「(Disc N)」「[Disc N]」「(Disc N of M)」「(Disc N/M)」「Disc N of M」「- Disc N」「(CD N)」「CD N」を除いた残り（2 字以上）が大文字小文字を除いて同じ、または走査が題名のために IP.BIN を読んだ GDI（GAME.CFG・NAME.TXT が無いもの）の装置情報（0x20 の「GD-ROMn/m」）で、題名が同じ・枚数 m が同じ。さらに：2〜8 枚、ディスク番号が重ならない、番号が枚数を超えない、どちらにも品番があれば同じ長さで最後の 2 字のほかが同じ、IP.BIN と題名の番号が食い違わない。どれかが外れればまとめない。グループのどれかがお気に入りならグループごと上に出る（B で全員を外す）。最後に遊んだゲームはグループの行に戻る。並び順は名前順なら元の題名（ディスクの部分を除いたもの）。

  **Grouping multi-disc games (R279, not verified on hardware)**: the discs of one game become one row in the list ("Shenmue (3 discs)"). A opens the disc chooser (cursor on the disc played last), A starts that disc by the same path as before (b4: `52 82` with the position), B returns to the list. Conditions for grouping (conservative, to avoid wrong groups): the rest of the title (2 or more characters) after removing a **trailing** "(Disc N)", "[Disc N]", "(Disc N of M)", "(Disc N/M)", "Disc N of M", "- Disc N", "(CD N)" or "CD N" is the same ignoring case, or, for GDIs whose IP.BIN the scan read for the title (no GAME.CFG / NAME.TXT), the device information ("GD-ROMn/m" at 0x20) with the same title and the same disc count m. In addition: 2–8 discs, no repeated disc number, no number above the count, product numbers (when both have one) of equal length and equal except for the last two characters, and no disagreement between the disc numbers of IP.BIN and title. If any fails, they are not grouped. If any disc of a group is a favourite, the whole group goes to the top (B removes all of them). The last game played returns to the group's row. In name order the group sorts by its base title (without the disc part).
- **ディスクの絵（R274。ゲーム 3 本で実機確認 2026-12-13）**：`NETGD.ART` が無い（または使えない）フォルダでは、ゲームのイメージの ISO9660 のルートにある `0GDTEX.PVR`（GDmenu が出す絵）を読んで 128×128 に縮小して出す（`nm_gdtex.c`・`nm_pvr.c`）。優先は `NETGD.ART` ＞ `0GDTEX.PVR` ＞ 仮の絵。イメージは GDI（2048／2352、データが複数のトラックにまたがってもよい）、CDI（v2・v3・v3.5、2048／2336／2352）、CUE/BIN（Redump の GD-ROM と CD）。PVR はツイドル（ミップマップ有無）、VQ（有無）、矩形・ストライド、RGB565／ARGB1555／ARGB4444（透明はパネルの色に合成）、一辺 512 まで（ミップマップ付きは 128 の段だけ読む）。それ以外・壊れたもの・短いものは仮の絵のまま。読むのは 1 フレームに約 16 セクタ（8 KiB、`NM_GT_UNITS`）まで。大きいファイルの奥へのシークはクラスタ 1 つずつ進め、FAT の読み込みもこの量に数える。カーソルが動く・起動・転送・アンマウントで即やめる。RAM は約 10.7 KiB 増。（形式の全部の組み合わせを実機で試したわけではない。）

  **Disc art (R274; verified on hardware with three games, 2026-12-13)**: in a folder with no (usable) `NETGD.ART`, `0GDTEX.PVR` in the ISO9660 root of the game's image (the picture GDmenu shows) is read and scaled to 128×128 (`nm_gdtex.c`, `nm_pvr.c`). Priority: `NETGD.ART` > `0GDTEX.PVR` > placeholder. Images: GDI (2048 / 2352; data may span several tracks), CDI (v2, v3, v3.5; 2048 / 2336 / 2352), CUE/BIN (Redump GD-ROM and CD). PVR: twiddled (with or without mipmaps), VQ (with or without), rectangle / stride, RGB565 / ARGB1555 / ARGB4444 (transparency blended onto the panel colour), up to 512 per side (with mipmaps only the 128 level is read). Anything else, broken or short stays as the placeholder. At most about 16 sectors (8 KiB, `NM_GT_UNITS`) are read per frame. Seeks deep into a large file advance one cluster at a time, and FAT reads count towards the same budget. Stops at once when the cursor moves, or on start, transfer or unmount. About 10.7 KiB more RAM. (Not every format combination has been tried on hardware.)
- KOS：新しい API は使っていない（`vram_s`・FatFs・`bfont` は既存の使い方のまま）。`KOS-API-UNVERIFIED` は増えない。

  KOS: no new API is used (`vram_s`, FatFs and `bfont` as before). No new `KOS-API-UNVERIFIED`.
- 実機で見ること：絵が出るまでの時間（32 KiB を 4 KiB ずつ読むので H5 の 1 コマンドの時間次第）、カーソルを速く動かしたときに読みかけで固まらないか、PAL・VGA で右端の 11 桁（132 px）に絵が収まるか（H10）。

  To watch on hardware: how long until the picture appears (32 KiB read 4 KiB at a time, so it depends on the per-command time of H5), whether moving the cursor quickly freezes it on a partial read, and whether the picture fits in the rightmost 11 columns (132 px) on PAL / VGA (H10).

## 独立レビュー（R104）の指摘への対応（実機未検証） / Response to the independent review (R104) (not verified on hardware)

- **指摘 1（BBA）**（※ fix/menu-net で手動の立ち上げに置き換え。上の「BBA の立ち上げ」）：`net_kos.c` が `net_init` の前に `bba_init()`（ヘッダがあれば `la_init()`）を呼ぶ。第 2 の Y で、IP が無ければ `net_dhcp_request` をやり直す。DHCP の前に「Starting network ...」を描く。`KOS-API-UNVERIFIED`：`bba_init`・`la_init`（と `__has_include` による有無の判定）・`net_dhcp_request`（引数の有無）・`net_init` の引数。

  **Point 1 (BBA)** (replaced by the manual bring-up in fix/menu-net; see "Bringing up the BBA" above): `net_kos.c` calls `bba_init()` (and `la_init()` if the header exists) before `net_init`. On a second Y without an IP, `net_dhcp_request` is retried. "Starting network ..." is drawn before DHCP. `KOS-API-UNVERIFIED`: `bba_init`, `la_init` (and the presence check by `__has_include`), `net_dhcp_request` (whether it takes arguments), the arguments of `net_init`.
- **指摘 3（TUR）**：上の `NM_HANDOFF_TUR`（既定 0 = TUR を送らない）と、初回確認リストの H2 の 2 変種を参照。ホスト試験は両方の組み立て（`menu_host`・`menu_host_tur`）で通る。

  **Point 3 (TUR)**: see `NM_HANDOFF_TUR` above (default 0 = no TUR) and the two H2 variants in the first-time checklist. The host tests pass with both builds (`menu_host`, `menu_host_tur`).
- **A**：待機中（要求が来ていないとき）に新しい接続が来たら、古い接続を閉じて新しい方に替える（`ngtp_srv.c`）。新しい接続は HELLO からやり直す。書き込みセッションはそのまま。

  **A**: if a new connection arrives while waiting (no request yet), the old connection is closed and replaced by the new one (`ngtp_srv.c`). The new one starts from HELLO. The write session stays.
- **B**：一覧で同じフレームに複数のボタンが来たら、遷移は 1 つだけ（優先順は A・Y・X・START。どれも無いときだけカーソルが動く）。情報画面は B が A より先。

  **B**: if several buttons arrive in the same frame on the list, only one transition happens (priority A, Y, X, START; the cursor moves only when there is none). On the Information screen B comes before A.
- **C**：セッションを閉じる命令が失敗しても、ファームの状態（`fw_status`）がセッション終了を示していれば、一覧に戻って「The end command failed, but the session is closed」と出す。まだ開いている、または答えが無いときは、これまでどおり「Could not close the session: reset the console」で止まる。

  **C**: even if the command that closes the session fails, if the firmware's state (`fw_status`) shows the session ended, it returns to the list with "The end command failed, but the session is closed". If it is still open or there is no answer, it stops with "Could not close the session: reset the console" as before.
- **D**：「Stop safely」の B で操作が止まったあと、その B が押されたままの間は B を無視する（取り込み画面まで閉じない）。

  **D**: after an operation is stopped with B in "Stop safely", B is ignored while it stays held (it does not also close the take-in screen).
- **E（直していない）**：`EWOULDBLOCK` のたびに `thd_sleep(1)` するので、速度の上限は約 800 KB/s とみられる。実機（H6）で測ってから、待ちを短くするか `select` 相当にするかを決める。

  **E (not fixed)**: `thd_sleep(1)` on every `EWOULDBLOCK` probably limits the speed to about 800 KB/s. Measure on hardware (H6) before deciding whether to shorten the wait or use something like `select`.
- **F（直していない）**：番号が重複するフォルダがあるとき、メニューの表示とファームがマウントするゲームが食い違いうる（H8）。実機でファームの選び方を確かめてから、メニュー側を合わせる。

  **F (not fixed)**: when folders have duplicate numbers, the menu's display and the game the firmware mounts can disagree (H8). Check on hardware how the firmware chooses, then align the menu.
