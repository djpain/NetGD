/* nm_view.h: the view of one frame of the menu.  This file is UTF-8 (the Japanese of the screens); the strings in it are
   what tools/netgd-ui/fonts/gen_font.py puts into the font atlas. */
#include <stdio.h>
#include <string.h>
#include "nm_view.h"
#include "nm_ui.h"
#include "nm_art.h"
#include "nm_net.h"
#include "ngtp.h"
#include "ui_tr.h"

/* ------------------------------------------------------------------ the Japanese of the grid's fixed texts
   One entry per piece of a row: the grids separate their columns with two or more blanks, and ui_tr_line looks up each
   piece on its own.  Texts not listed stay English. */
static const ui_tr_t TR[] = {
    /* start, errors */
    { "Looking for the NetGD firmware ...", "NetGD ファームウェアを探しています…" },
    { "NetGD firmware not found", "NetGD ファームウェアが見つかりません" },
    { "The drive did not answer 52 00 (GDEMU version).", "ドライブが 52 00（GDEMU の版）に答えませんでした。" },
    { "GDEMU * is not NetGD: no NetGD command sent.", "GDEMU * は NetGD ではありません。NetGD のコマンドは送っていません。" },
    { "GDEMU 5.20.0, but no OGDM answer to E0 03.", "GDEMU 5.20.0 ですが、E0 03 に OGDM の答えがありません。" },
    { "This menu works with the NetGD firmware only", "このメニューは NetGD ファームウェアでだけ動きます" },
    { "(a stock GDEMU is not supported).", "（純正の GDEMU には対応していません）" },
    { "Nothing was read from the SD card.", "SD カードは読んでいません。" },
    { "SD card: *", "SD カード：*" },
    { "The menu needs a FAT32 card (first partition)", "FAT32 のカード（第 1 パーティション）を" },
    { "in the NetGD board's SD slot.", "NetGD 基板の SD スロットに入れてください。" },
    { "NetGD did not open the SD card for reading.", "NetGD が SD カードを読み取り用に開きませんでした。" },
    { "Reset the console to try again.", "やり直すには本体をリセットしてください。" },
    { "Could not close the session: reset the console", "セッションを閉じられませんでした。本体をリセットしてください" },
    { "The console is left as it is.", "本体はこのままにしてあります。" },
    { "Reset it: the firmware brings the card back.", "リセットするとファームウェアがカードを元に戻します。" },
    /* launching */
    { "Mounting * ...", "* をマウントしています…" },
    { "Waiting for the drive ... * s", "ドライブを待っています… * 秒" },
    { "Starting * (disc *, console *) ...", "* を起動しています（ディスク *、本体 *）…" },
    { "Direct start failed (step *)", "直接の起動ができませんでした（step *）" },
    { "Starting * ...", "* を起動しています…" },
    { "Returning to the BIOS menu ...", "BIOS メニューに戻ります…" },
    { "No image in folder *", "フォルダ * にイメージがありません" },
    { "The firmware found no disc image to mount there.", "ファームウェアはマウントできるディスクイメージを見つけませんでした。" },
    { "Image in folder * is incomplete", "フォルダ * のイメージは未完了です" },
    { "Send it again (netgd-send push, resume).", "もう一度送ってください（netgd-send push、続きから）。" },
    { "Cannot start * on this firmware", "このファームウェアでは * を起動できません" },
    { "NetGD b4 starts numbered folders only.", "NetGD b4 は番号のフォルダだけを起動します。" },
    { "SD read error while finding its position.", "位置を調べる途中で SD の読み取りエラーがありました。" },
    { "The firmware sees no GDI/CDI/CUE in it.", "ファームウェアにはそこの GDI/CDI/CUE が見えません。" },
    { "Too many numbered folders on the card.", "カードに番号のフォルダが多すぎます。" },
    { "Another folder has the same number: rename one.", "同じ番号のフォルダがあります。どちらかの名前を変えてください。" },
    { "Not a numbered folder for the firmware.", "ファームウェアから見て番号のフォルダではありません。" },
    { "Firmware error while mounting *", "* のマウント中にファームウェアのエラー" },
    { "sense key *", "センスキー *" },
    { "Drive not ready", "ドライブの準備ができません" },
    { "* did not become READY in * s.", "* は * 秒たっても READY になりませんでした。" },
    { "Go back to the BIOS menu?", "本体の BIOS メニューに戻りますか？" },
    /* the list's status row */
    { "Scanning * ...", "SD カードを読んでいます * …" },
    { "SD read error (scan stopped)", "SD の読み取りエラー（読み込みを中止）" },
    { "* games", "* 本" },
    { "* game", "* 本" },
    { "list truncated", "一覧が入りきりません" },
    { "duplicate number *", "番号 * が重複" },
    { "* unreadable", "* 件読めません" },
    { "No game folders on the card.", "SD カードにゲームのフォルダがありません。" },
    { "Reset: back to this menu", "リセット：この画面に戻る" },
    { "Reset: stays in the game (reset_goto off)", "リセット：ゲームのまま（reset_goto オフ）" },
    { "Reset: goes to folder 01 (GDmenu)", "リセット：フォルダ 01（GDmenu）へ" },
    { "Reset: goes to folder 01", "リセット：フォルダ 01 へ" },
    { "Reset: goes to *", "リセット：フォルダ * へ" },
    /* messages (set_msg) */
    { "No controller", "コントローラがありません" },
    { "Started from dcload: use netgd-recv", "dcload から起動しています。netgd-recv を使ってください" },
    { "No network: restart the console", "ネットワークがありません。本体を再起動してください" },
    { "BBA not found", "BBA が見つかりません" },
    { "No IP address", "IP アドレスがありません" },
    { "No link: check the cable and restart the console", "リンクがありません。ケーブルを確かめて本体を再起動してください" },
    { "No network link: check the cable (Y: try again)", "リンクがありません。ケーブルを確かめてください（Y でもう一度）" },
    { "Network was stopped: restart the console", "ネットワークは止めました。本体を再起動してください" },
    { "Cannot listen on the port", "ポートで待ち受けできません" },
    { "connection closed", "接続が切れました" },
    { "The end command failed, but the session is closed", "終了コマンドは失敗しましたが、セッションは閉じています" },
    { "SD / VMU Manager needs the NetGD firmware", "SD / VMU マネージャーには NetGD ファームウェアが必要です" },
    { "*: no built-in copy in this build", "*：この版には内蔵されていません" },
    { "*: not on the SD card, none built in", "*：SD カードになく、内蔵もされていません" },
    { "No information without the SD card list", "SD カードの一覧がないので情報はありません" },
    { "The console refused to start it (image too large?)", "本体が起動を断りました（イメージが大きすぎる？）" },
    { "The SD card is not mounted", "SD カードがマウントされていません" },
    { "Not enough memory for the SD copy", "SD カードの版を読むメモリが足りません" },
    { "* (Y: built-in)", "*（Y：内蔵の版）" },
    /* the network start and the transfer screen */
    { "Starting network ...", "ネットワークを起動しています…" },
    { "(static IP, no DHCP; up to 40 s without a link)", "（固定 IP、DHCP なし。リンクがないと最大 40 秒かかります）" },
    { "waiting for the PC (session open)", "PC を待っています（セッション中）" },
    { "waiting for the PC", "PC を待っています" },
    { "client connected", "PC がつながりました" },
    { "client *", "PC *" },
    { "session open", "セッション中" },
    { "Send with: *", "PC から送る：*" },
    { "The PC asks to overwrite a protected folder:", "PC が保護されたフォルダへの上書きを求めています：" },
    { "The PC asks to delete a protected folder:", "PC が保護されたフォルダの削除を求めています：" },
    { "The PC asks to * a protected folder:", "PC が保護されたフォルダに * を求めています：" },
    { "The folder is the card's default image or 01.", "カードの既定のイメージのフォルダか 01 です。" },
    /* the Tools menu */
    { "Tools", "ツール" },
    { "Information", "情報" },
    { "SD / VMU Manager", "SD / VMU マネージャー" },
    { "GDmenu (folder 01)", "GDmenu（フォルダ 01）" },
    { "Back", "戻る" },
    { "firmware, card, hand-off", "ファーム・カード・起動のしかた" },
    { "needs the SD card list", "SD カードの一覧が必要" },
    { "needs the NetGD firmware", "NetGD ファームが必要" },
    { "start it as a game", "ゲームとして起動" },
    { "to the list", "一覧へ" },
    { "SD card (differs) * bytes", "SD カード（内蔵と違う）* バイト" },
    { "SD card", "SD カード" },
    { "built-in", "内蔵" },
    { "not available", "使えません" },
    { "* bytes", "* バイト" },
    { "none", "なし" },
    { "not read (no SD access here)", "読んでいません（ここでは SD カードを使いません）" },
    { "* bytes: too small, ignored", "* バイト：小さすぎるので使いません" },
    { "* bytes: too large, ignored", "* バイト：大きすぎるので使いません" },
    { "an ELF file, ignored (needs the .BIN)", "ELF ファイルなので使いません（.BIN が必要）" },
    { "read error, ignored", "読み取りエラーのため使いません" },
    { "none in this build", "この版には内蔵されていません" },
    { "Not offered: the drive is not NetGD.", "使えません：ドライブが NetGD ではありません。" },
    { "A starts the SD card's copy (differs in size).", "A で SD カードの版を起動します（内蔵の版と大きさが違います）。" },
    { "A starts the SD card's copy.", "A で SD カードの版を起動します。" },
    { "A starts the built-in copy.", "A で内蔵の版を起動します。" },
    { "Put the .BIN on the card to use it.", "使うには .BIN を SD カードに入れてください。" },
    { "The menu stops; reset the console to come back.", "メニューは終わります。戻るには本体をリセットします。" },
    { "A mounts folder 01 (52 82) as a game start does.", "A でフォルダ 01 をゲームと同じように起動します（52 82）。" },
    { "restart (Information: A switches)", "再起動（情報画面の A で切り替え）" },
    { "BIOS menu (Information: A switches)", "BIOS メニュー（情報画面の A で切り替え）" },
    { "Loading * from the SD card ...", "SD カードから * を読み込んでいます…" },
    { "Preparing * (built-in copy) ...", "* を準備しています（内蔵の版）…" },
    { "from the SD card: *", "SD カードから：*" },
    { "the copy built into this menu", "このメニューに内蔵の版" },
    { "SD session ended, network stopped.", "SD のセッションを終え、ネットワークを止めました。" },
    /* Information */
    { "found", "あり" },
    { "not found", "なし" },
    { "restart the console", "本体を再起動" },
    { "BIOS menu", "BIOS メニュー" },
    { "* of * bytes used OVERRUN", "* / * バイト使用（あふれ）" },
    { "* of * bytes used", "* / * バイト使用" },
    { "back to this menu", "この画面に戻る" },
    { "stays in the game (reset_goto off)", "ゲームのまま（reset_goto オフ）" },
    { "goes to folder 01 (GDmenu)", "フォルダ 01（GDmenu）へ" },
    { "goes to folder 01", "フォルダ 01 へ" },
    { "goes to *", "フォルダ * へ" },
    { "auto (Japanese)", "自動（日本語）" },
    { "auto (English)", "自動（English）" },
    { "Japanese", "日本語" },
    { "English", "English" },
    /* favourites and the list order (R278) */
    { "Added to favourites", "お気に入りに入れました" },
    { "Removed from favourites", "お気に入りから外しました" },
    { "(this start only)", "（この起動の間だけ）" },
    { "Favourites full", "お気に入りがいっぱいです" },
    { "Sort", "並び順" },
    { "by number", "番号順" },
    { "by name", "名前順" },
    { "A switches the list order: number / name.", "A で一覧の並び順を切り替えます（番号順／名前順）。" },
    { "Favourites (B in the list) stay on top.", "お気に入り（一覧で B）はいつも上に出ます。" },
    { "Kept on the SD card.", "SD カードに保存します。" },
    { "For this start only (not kept).", "この起動の間だけです（保存しません）。" },
    /* the settings store (R277) */
    { "kept on the SD card", "SD カードに保存します" },
    { "not kept (firmware cannot write SD)", "保存しません（ファームが SD に書けません）" },
    { "not kept (file of a newer menu)", "保存しません（新しい版のメニューのファイル）" },
    { "not kept (SD card write failed)", "保存しません（SD への書き込みに失敗）" },
    { "not kept (SD card read error)", "保存しません（SD の読み取りエラー）" },
    { "not kept (no SD card)", "保存しません（SD カードなし）" },
    { "not kept (MENU.DAT unusable)", "保存しません（MENU.DAT が使えません）" },
};

/* the labels of "label  value" rows (Information, the Tools details) */
static const ui_tr_t KV[] = {
    { "Default image", "既定のイメージ" },
    { "Firmware", "ファームウェア" },
    { "Protocol", "プロトコル" },
    { "GDEMU.INI", "GDEMU.INI" },
    { "Games", "ゲームの数" },
    { "Stack", "スタック" },
    { "Hand-off", "起動のしかた" },
    { "Reset:", "リセット" },
    { "SD card", "SD カード" },
    { "Built-in", "内蔵" },
    { "Folder", "フォルダ" },
    { "Language", "言語" },
    { "Settings", "設定" },
};

/* replaced wherever they appear (after the pieces) */
static const ui_tr_t REPL[] = {
    { " (default)", "（既定）" },
    { "SD / VMU Manager", "SD / VMU マネージャー" },        /* a tool's name inside a message */
};

/* the hints: "Key:Label" pieces of rows 18 and 19 */
static const ui_tr_t HINT[] = {
    { "Start", "起動" },
    { "Tools", "ツール" },
    { "Network", "転送" },
    { "BIOS menu", "本体メニュー" },
    { "Select", "選択" },
    { "Page", "ページ" },
    { "Favourite", "お気に入り" },
    { "Switch hand-off", "起動のしかたを切り替え" },
    { "Language", "言語" },
    { "Hand-off", "起動のしかた" },
    { "Back", "戻る" },
    { "Back (B is stuck)", "戻る（B が押されたまま）" },
    { "Choose", "決定" },
    { "Start the built-in copy", "内蔵の版を起動" },
    { "Back to the list", "一覧に戻る" },
    { "Wait again", "もう一度待つ" },
    { "Yes, go to the BIOS menu", "はい、BIOS メニューへ" },
    { "No, stay in the menu", "いいえ、メニューに残る" },
    { "No, stay in the menu (B is stuck)", "いいえ、メニューに残る（B が押されたまま）" },
    { "Stop safely (a later push resumes)", "安全に止める（あとで続きから送れます）" },
    { "Leave this screen", "この画面を出る" },
    { "Leave this screen (B is stuck)", "この画面を出る（B が押されたまま）" },
};
/* whole hint pieces that are not "Key:Label" */
static const struct { const char *en, *key, *ja; } HINT_WHOLE[] = {
    { "Hold A for 1 second: allow", "A", "1 秒押し続けて許可" },
    { "Release A, then hold it for 1 second", "A", "いったん離して 1 秒押し続ける" },
    { "B (or 30 seconds): refuse", "B", "拒否（30 秒たっても拒否）" },
    { "B is stuck: 30 seconds refuses", NULL, "B が押されたまま：30 秒で拒否します" },
    { "B is stuck: stop from the PC", NULL, "B が押されたまま：PC から止めてください" },
};

#define NTR(t) (sizeof(t) / sizeof((t)[0]))

void nm_view_tr(const char *en, char *out, size_t n)
{
    char a[256];
    ui_tr_line(TR, NTR(TR), en, a, sizeof a);
    ui_tr_replace(REPL, NTR(REPL), a, out, n);
}

/* ------------------------------------------------------------------ the grid */

static void row_text(const nm_ui_t *ui, int r, char *out)
{
    nm_screen_row_text(&ui->scr, r, out);
}

static int row_attr(const nm_ui_t *ui, int r)
{
    for (int c = 0; c < NM_COLS; c++)
        if (ui->scr.ch[r][c] != ' ') return ui->scr.attr[r][c];
    return NM_ATTR_NORMAL;
}

static int lead(const char *s)
{
    int n = 0;
    while (s[n] == ' ') n++;
    return n;
}

/* ------------------------------------------------------------------ header, status, hints */

static void header(ui_view_t *v, const nm_ui_t *ui, const char *screen, const char *right)
{
    int tw;
    ui_add_rect(v, UI_MX, 31, 8, 26, 4, UI_C_ACCENT);
    ui_add_text(v, UI_F_TITLE, 52, UI_HEAD_Y, 300, 36, UI_C_WHITE, UI_AL_LEFT, NM_APP_TITLE);
    tw = ui_text_width(UI_F_TITLE, NM_APP_TITLE);
    if (screen && screen[0]) ui_add_text(v, UI_F_LIST, 52 + tw + 14, UI_HEAD_Y + 2, 200, 34, UI_C_DIM, UI_AL_LEFT, screen);
    if (right && right[0]) ui_add_text(v, UI_F_SMALL, 380, UI_HEAD_Y + 2, 640 - UI_MX - 380, 34, UI_C_DIM, UI_AL_RIGHT, right);
}

/* "fw 5.20.0" from the grid's title row (the core chose which version to show) */
static void fw_text(const nm_ui_t *ui, char *out, size_t n)
{
    char t[NM_COLS + 1], *p;
    row_text(ui, 0, t);
    p = strstr(t, " fw ");
    if (p) ui_trim(p, out, n); else out[0] = 0;
}

static const char *key_icon(const char *k)
{
    static const char *const keys[] = { "A", "B", "X", "Y", "START" };
    for (unsigned i = 0; i < sizeof keys / sizeof keys[0]; i++)
        if (!strcmp(k, keys[i])) return keys[i];
    if (!strcmp(k, "Up/Down")) return "↑↓";
    if (!strcmp(k, "Left/Right, L/R")) return "←→ L R";
    return NULL;
}

typedef struct { const char *key; char label[128]; } hint_t;

/* the pieces of one hint row */
static int hint_pieces(const char *row, hint_t *h, int max)
{
    int n = 0;
    const char *s = row;
    while (*s == ' ') s++;
    while (*s && n < max) {
        char piece[128];
        const char *e = strstr(s, "  "), *colon;
        size_t len = e ? (size_t)(e - s) : strlen(s);
        unsigned i;
        if (len >= sizeof piece) len = sizeof piece - 1;
        memcpy(piece, s, len);
        piece[len] = 0;
        s += len;
        while (*s == ' ') s++;
        for (i = 0; i < NTR(HINT_WHOLE); i++)
            if (!strcmp(piece, HINT_WHOLE[i].en)) break;
        if (i < NTR(HINT_WHOLE)) {
            h[n].key = HINT_WHOLE[i].key;
            snprintf(h[n].label, sizeof h[n].label, "%s", UI_L(HINT_WHOLE[i].ja, HINT_WHOLE[i].en));
            n++;
            continue;
        }
        colon = strchr(piece, ':');
        if (colon) {
            char k[64];
            size_t kl = (size_t)(colon - piece);
            if (kl < sizeof k) {
                memcpy(k, piece, kl);
                k[kl] = 0;
                if (key_icon(k)) {
                    h[n].key = key_icon(k);
                    ui_tr_one(HINT, NTR(HINT), colon + 1, h[n].label, sizeof h[n].label);
                    n++;
                    continue;
                }
            }
        }
        h[n].key = NULL;
        nm_view_tr(piece, h[n].label, sizeof h[n].label);
        n++;
    }
    return n;
}

static int hint_width(const hint_t *h)
{
    return (h->key ? ui_key_width(h->key) + 6 : 0) + ui_text_width(UI_F_BODY, h->label) + 18;
}

static int draw_hint(ui_view_t *v, int x, int y, const hint_t *h)
{
    if (h->key) return ui_add_hint(v, x, y, h->key, h->label, UI_C_HINT);
    ui_add_text(v, UI_F_BODY, x, y, 640 - UI_MX - x, 22, UI_C_HINT, UI_AL_LEFT, h->label);
    return x + ui_text_width(UI_F_BODY, h->label) + 18;
}

/* rows 18 and 19 of the grid: the first on the first line of hints, the second on the second; what does not fit the
   first line moves to the front of the second */
static void hints(ui_view_t *v, const nm_ui_t *ui)
{
    char r18[NM_COLS + 1], r19[NM_COLS + 1];
    hint_t a[8], b[8], line2[16];
    int na, nb, n2 = 0, x = UI_MX;
    row_text(ui, 18, r18);
    row_text(ui, 19, r19);
    na = hint_pieces(r18, a, 8);
    if (!strncmp(r19, "Send with: ", 11) && (ui->state == NM_S_NET_IDLE || ui->state == NM_S_NET_BUSY)) {
        /* the transfer screen's command line: the grid cut it at 53 columns; here whole, with this IP and code */
        nb = 1;
        b[0].key = NULL;
        snprintf(b[0].label, sizeof b[0].label, UI_L("PC から送る：netgd-send push <イメージ> --host %s --code %04u",
                                                     "Send from the PC: netgd-send push <image> --host %s --code %04u"), ui->ip, (unsigned)ui->code);
    } else nb = hint_pieces(r19, b, 8);
    ui_add_rect(v, UI_MX, UI_RULE_Y, 640 - 2 * UI_MX, 1, 0, UI_C_RULE);
    for (int i = 0; i < na; i++) {
        if (i && x + hint_width(&a[i]) - 18 > 640 - UI_MX) { line2[n2++] = a[i]; continue; }
        x = draw_hint(v, x, UI_HINT_Y, &a[i]);
    }
    for (int i = 0; i < nb && n2 < 16; i++) line2[n2++] = b[i];
    x = UI_MX;
    for (int i = 0; i < n2; i++) {
        if (line2[i].key) x = draw_hint(v, x, UI_HINT2_Y, &line2[i]);
        else {                                          /* plain notes: smaller, so that a long one fits */
            ui_add_text(v, UI_F_SMALL, x, UI_HINT2_Y, 640 - UI_MX - x, 22, UI_C_DIM, UI_AL_LEFT, line2[i].label);
            x += ui_text_width(UI_F_SMALL, line2[i].label) + 18;
        }
    }
}

/* the status row (17): warnings and messages in the warning colour */
static void status(ui_view_t *v, const nm_ui_t *ui, int hide_plain)
{
    char t[NM_COLS + 1], ja[256];
    int warn = !ui->controller || (ui->msg[0] && (int32_t)(ui->now - ui->msg_until) < 0) || ui->scan.state == NM_SCAN_ABORTED ||
               ui->list.truncated || ui->list.duplicate || ui->scan.failed;
    row_text(ui, 17, t);
    if (!t[0]) return;
    if (hide_plain && !warn && ui->scan.state != NM_SCAN_RUNNING) return;     /* the count and reset are in the header and panel */
    nm_view_tr(t, ja, sizeof ja);
    if (warn) ui_add_rect(v, UI_MX, UI_STATUS_Y + 5, 4, 14, 2, UI_C_WARN);
    ui_add_text(v, UI_F_BODY, warn ? UI_MX + 12 : UI_MX, UI_STATUS_Y, 640 - 2 * UI_MX - 12, 24, warn ? UI_C_WARN : UI_C_DIM, UI_AL_LEFT, ja);
}

/* ------------------------------------------------------------------ the list */

static const char *kind_text(int k)
{
    return k == NM_KIND_GDI ? "GDI" : k == NM_KIND_CDI ? "CDI" : k == NM_KIND_CUE ? "CUE" : "";
}

static void reset_short(const nm_ui_t *ui, char *out, size_t n)
{
    char t[NM_COLS + 1];
    nm_ui_reset_line(ui, t, sizeof t);
    if (!strcmp(t, "Reset: back to this menu")) snprintf(out, n, "%s", UI_L("この画面", "this menu"));
    else if (!strncmp(t, "Reset: stays", 12)) snprintf(out, n, "%s", UI_L("ゲームのまま", "stays in the game"));
    else if (!strcmp(t, "Reset: goes to folder 01 (GDmenu)")) snprintf(out, n, "GDmenu (01)");
    else if (!strncmp(t, "Reset: goes to folder ", 22)) snprintf(out, n, UI_L("フォルダ %s", "folder %s"), t + 22);
    else if (!strncmp(t, "Reset: goes to ", 15)) snprintf(out, n, UI_L("フォルダ %s", "folder %s"), t + 15);
    else snprintf(out, n, "%s", t);
}

/* a game's title as the view shows it: the scan names a folder without an image "(empty)" */
static const char *title_of(const nm_game_t *g)
{
    return !strcmp(g->title, "(empty)") ? UI_L("（空のフォルダ）", "(empty folder)") : g->title;
}

static void list_view(nm_view_state_t *vs, const nm_ui_t *ui, ui_view_t *v)
{
    char right[64], fw[32], t[160];
    const nm_list_t *l = &ui->list;
    const nm_order_t *o = &ui->order;               /* the rows in display order (R278) */
    const int x0 = UI_MX, rowh = 42, lw = 380;
    fw_text(ui, fw, sizeof fw);
    if (ui->scan.state == NM_SCAN_DONE || l->count)
        snprintf(right, sizeof right, UI_L("%d 本%s%s%s", "%d game%s%s%s"), l->count, ui_lang == UI_LANG_EN && l->count != 1 ? "s" : "",
                 fw[0] ? "  ·  " : "", fw);
    else snprintf(right, sizeof right, "%s", fw);
    header(v, ui, NULL, right);
    /* the rows shown: a page step (Left / Right, L / R) moves the window by the same page, so the next 7 games are the
       ones shown; otherwise the cursor stays inside and the window moves as little as it can */
    if (ui->cursor - vs->last_cursor == NM_PAGE_ROWS || vs->last_cursor - ui->cursor == NM_PAGE_ROWS) vs->top += ui->cursor - vs->last_cursor;
    vs->last_cursor = ui->cursor;
    if (ui->cursor < vs->top) vs->top = ui->cursor;
    if (ui->cursor >= vs->top + NM_VIEW_ROWS) vs->top = ui->cursor - NM_VIEW_ROWS + 1;
    if (vs->top > o->count - NM_VIEW_ROWS) vs->top = o->count - NM_VIEW_ROWS;
    if (vs->top < 0) vs->top = 0;
    if (l->count == 0) {
        char ja[160];
        if (ui->scan.state == NM_SCAN_DONE) {
            nm_view_tr("No game folders on the card.", ja, sizeof ja);
            ui_add_text(v, UI_F_LIST, x0 + 12, UI_BODY_Y + 8, 560, 30, UI_C_INK, UI_AL_LEFT, ja);
        }
    }
    for (int r = 0; r < NM_VIEW_ROWS; r++) {
        int i = vs->top + r, y = UI_BODY_Y + r * rowh, sel;
        const nm_game_t *g;
        char tag[32];
        uint16_t ink;
        if (i >= o->count) break;
        g = &l->items[o->item[i]];
        sel = i == ui->cursor;
        if (sel) ui_add_grad(v, x0 - 4, y, lw + 4, rowh - 2, 12, UI_C_SEL0, UI_C_SEL1);
        if (o->group[i] >= 0)                                       /* R279: one row for the discs of a game */
            snprintf(t, sizeof t, UI_L("%s（%u 枚）", "%s (%u discs)"), o->grp[o->group[i]].base, (unsigned)o->grp[o->group[i]].n);
        else snprintf(t, sizeof t, "%s%s", title_of(g), g->state == NM_ST_PARTIAL ? UI_L("（未完了）", " (incomplete)") :
                                                   g->state == NM_ST_ERROR ? UI_L("（読み取りエラー）", " (read error)") : "");
        ink = sel ? UI_C_WHITE : (g->state == NM_ST_COMPLETE ? UI_C_INK : UI_C_FAINT);
        /* the folder number and the image type, small at the right: what the old rows showed in their columns */
        snprintf(tag, sizeof tag, "%s", o->fav[i] ? "★" : "");                  /* a favourite (R278) */
        if (g->number) snprintf(tag + strlen(tag), sizeof tag - strlen(tag), "%s%02u", tag[0] ? " " : "", g->number);
        if (g->state == NM_ST_COMPLETE && kind_text(g->kind)[0])
            snprintf(tag + strlen(tag), sizeof tag - strlen(tag), "%s%s", tag[0] ? " · " : "", kind_text(g->kind));
        if (g->flags & NM_F_DEFAULT) snprintf(tag + strlen(tag), sizeof tag - strlen(tag), " *");
        {
            int tagw = tag[0] ? ui_text_width(UI_F_SMALL, tag) + 12 : 0;
            ui_add_text(v, sel ? UI_F_LISTB : UI_F_LIST, x0 + 14, y, lw - 26 - tagw, rowh - 2, ink, UI_AL_LEFT, t);
            if (tag[0]) ui_add_text(v, UI_F_SMALL, x0 + lw - 12 - tagw, y, tagw, rowh - 2, sel ? UI_C_WHITE : UI_C_DIM, UI_AL_RIGHT, tag);
        }
    }
    /* where the window is in a longer list */
    if (o->count > NM_VIEW_ROWS) {
        int track = NM_VIEW_ROWS * rowh - 8, th = track * NM_VIEW_ROWS / o->count, ty;
        if (th < 16) th = 16;
        ty = UI_BODY_Y + 2 + (track - th) * vs->top / (o->count - NM_VIEW_ROWS);
        ui_add_rect(v, x0 + lw + 6, UI_BODY_Y + 2, 4, track, 2, UI_C_PANEL);
        ui_add_rect(v, x0 + lw + 6, ty, 4, th, 2, UI_C_DIM);
    }
    /* the detail panel: box art (NETGD.ART) or a generated tile, the title, folder, type, reset */
    if (ui->cursor >= 0 && ui->cursor < o->count) {
        const nm_game_t *g = &l->items[o->item[ui->cursor]];
        const nm_group_t *G = o->group[ui->cursor] >= 0 ? &o->grp[o->group[ui->cursor]] : NULL;
        const uint16_t *px = nm_art_pixels(&ui->art);
        const int px0 = 428, pw = 640 - UI_MX - 428, ax = px0 + (pw - NM_ART_PW) / 2, ay = UI_BODY_Y + 12;
        char val[64];
        int ry = ay + NM_ART_PH + 58;
        ui_add_rect(v, px0, UI_BODY_Y, pw, UI_BODY_END - UI_BODY_Y, 16, UI_C_PANEL);
        if (px && !strcmp(ui->art.folder, g->folder)) ui_add_image(v, ax, ay, NM_ART_PW, NM_ART_PH, 10, px, ui_hash(g->folder));
        else ui_add_tile(v, ax, ay, NM_ART_PW, NM_ART_PH, G ? G->base : title_of(g));
        ui_add_wrap(v, UI_F_LISTB, px0 + 14, ay + NM_ART_PH + 6, pw - 28, 44, 22, UI_C_WHITE, G ? G->base : title_of(g));
        if (G) snprintf(val, sizeof val, UI_L("%u 枚（A で選ぶ）", "%u discs (A: choose)"), (unsigned)G->n);
        else if (g->number) snprintf(val, sizeof val, "%02u", g->number); else snprintf(val, sizeof val, "%s", g->folder);
        ui_add_text(v, UI_F_SMALL, px0 + 14, ry, 70, 24, UI_C_DIM, UI_AL_LEFT, G ? UI_L("ディスク", "Discs") : UI_L("フォルダ", "Folder"));
        ui_add_text(v, UI_F_BODY, px0 + 70, ry, pw - 84, 24, UI_C_INK, UI_AL_RIGHT, val);
        ry += 24;
        if (g->state == NM_ST_COMPLETE) {
            ui_add_text(v, UI_F_SMALL, px0 + 14, ry, 70, 24, UI_C_DIM, UI_AL_LEFT, UI_L("形式", "Type"));
            snprintf(val, sizeof val, "%s%s", kind_text(g->kind)[0] ? kind_text(g->kind) : "?",
                     (g->flags & NM_F_DEFAULT) ? UI_L("（既定）", " (default)") : "");
        } else {
            ui_add_text(v, UI_F_SMALL, px0 + 14, ry, 70, 24, UI_C_DIM, UI_AL_LEFT, UI_L("状態", "Status"));
            snprintf(val, sizeof val, "%s", g->state == NM_ST_PARTIAL ? UI_L("未完了", "incomplete") :
                                            g->state == NM_ST_EMPTY ? UI_L("イメージなし", "no image") :
                                            g->state == NM_ST_ERROR ? UI_L("読み取りエラー", "read error") : UI_L("読み込み中", "reading"));
        }
        ui_add_text(v, UI_F_BODY, px0 + 56, ry, pw - 70, 24, g->state == NM_ST_COMPLETE ? UI_C_INK : UI_C_WARN, UI_AL_RIGHT, val);
        ry += 24;
        reset_short(ui, val, sizeof val);
        ui_add_text(v, UI_F_SMALL, px0 + 14, ry, 70, 24, UI_C_DIM, UI_AL_LEFT, UI_L("リセット", "Reset"));
        ui_add_text(v, UI_F_BODY, px0 + 70, ry, pw - 84, 24, UI_C_INK, UI_AL_RIGHT, val);
    }
    status(v, ui, 1);
    hints(v, ui);
}

/* ------------------------------------------------------------------ the other screens: the grid's rows */

enum { L_HEAD, L_BODY, L_DIM, L_KV, L_BAR, L_GAP };

typedef struct {
    int kind;
    char a[160], b[200];        /* text (L_KV: label, value) */
    int pct;
} line_t;

/* a "label  value" row: the label is one of KV's, followed by a blank (or it ends in ':') */
static int kv_split(const char *t, char *label, size_t ln, char *value, size_t vn)
{
    for (unsigned i = 0; i < NTR(KV); i++) {
        size_t l = strlen(KV[i].en);
        if (strncmp(t, KV[i].en, l) || (t[l] != ' ' && KV[i].en[l - 1] != ':')) continue;
        if (ui_lang == UI_LANG_EN) snprintf(label, ln, "%.*s", (int)(KV[i].en[l - 1] == ':' ? l - 1 : l), KV[i].en);
        else snprintf(label, ln, "%s", KV[i].ja);
        {
            char raw[200];
            ui_trim(t + l, raw, sizeof raw);
            nm_view_tr(raw, value, vn);
        }
        return 1;
    }
    return 0;
}

static int bar_pct(const char *t, char *rest, size_t rn)
{
    const char *e;
    int fill = 0, inner = 0;
    if (t[0] != '[' || !(e = strchr(t, ']'))) return -1;
    for (const char *p = t + 1; p < e; p++) {
        if (*p == '#') fill++;
        else if (*p != ' ') return -1;
        inner++;
    }
    if (inner < 4) return -1;
    ui_trim(e + 1, rest, rn);
    return fill * 100 / inner;
}

static int collect(const nm_ui_t *ui, int r0, int r1, line_t *out, int max)
{
    int n = 0, prev_kv = 0;
    for (int r = r0; r <= r1 && n < max; r++) {
        char t[NM_COLS + 1], tt[NM_COLS + 1];
        line_t *L = &out[n];
        int at = row_attr(ui, r), ld;
        row_text(ui, r, t);
        memset(L, 0, sizeof *L);
        if (!t[0]) {
            if (n && out[n - 1].kind != L_GAP) { L->kind = L_GAP; n++; }
            prev_kv = 0;
            continue;
        }
        ld = lead(t);
        ui_trim(t, tt, sizeof tt);
        if ((L->pct = bar_pct(tt, L->b, sizeof L->b)) >= 0) { L->kind = L_BAR; n++; continue; }
        if (at == NM_ATTR_WARN) { L->kind = L_HEAD; nm_view_tr(tt, L->a, sizeof L->a); n++; prev_kv = 0; continue; }
        if (at == NM_ATTR_DIM) { L->kind = L_DIM; nm_view_tr(tt, L->a, sizeof L->a); n++; continue; }
        if (ld <= 2 && kv_split(tt, L->a, sizeof L->a, L->b, sizeof L->b)) { L->kind = L_KV; n++; prev_kv = 1; continue; }
        if (!strncmp(tt, "open_time ", 10) && n + 1 < max) {    /* Information: the grid cut it at 51 columns; both values */
            L->kind = L_KV;
            snprintf(L->a, sizeof L->a, "open_time");
            snprintf(L->b, sizeof L->b, "%u ms%s", ui->ini.open_time, ui->scan.ini.open_time_set ? "" : UI_L("（既定）", " (default)"));
            L = &out[++n];
            memset(L, 0, sizeof *L);
            L->kind = L_KV;
            snprintf(L->a, sizeof L->a, "detect_time");
            snprintf(L->b, sizeof L->b, "%u ms%s", ui->ini.detect_time, ui->scan.ini.detect_time_set ? "" : UI_L("（既定）", " (default)"));
            n++;
            continue;
        }
        if (ld > 4 && prev_kv) { L->kind = L_KV; L->a[0] = 0; nm_view_tr(tt, L->b, sizeof L->b); n++; continue; }
        L->kind = L_BODY;
        nm_view_tr(tt, L->a, sizeof L->a);
        n++;
        prev_kv = 0;
    }
    while (n && out[n - 1].kind == L_GAP) n--;
    return n;
}

static int line_h(int kind, int tight)
{
    switch (kind) {
    case L_HEAD: return tight ? 26 : 34;
    case L_DIM: return tight ? 18 : 22;
    case L_GAP: return tight ? 4 : 12;
    case L_BAR: return tight ? 20 : 28;
    default: return tight ? 21 : 26;
    }
}

/* the lines in a card from y0 to the end of the body; x_in: where the text starts (a picture may be left of it).  A short
   message (a few lines) sits in the middle of the card. */
static void lines_card(ui_view_t *v, const line_t *L, int n, int y0, int card, int x_in)
{
    int total = 0, tight = 0, y, x = x_in, w = 640 - UI_MX - 22 - x_in, avail = UI_BODY_END - y0, nl[24];
    /* a line wider than the card takes two (the third and later are cut) */
    for (int i = 0; i < n && i < 24; i++) {
        int f = L[i].kind == L_HEAD ? UI_F_LISTB : L[i].kind == L_DIM ? UI_F_SMALL : UI_F_BODY;
        nl[i] = (L[i].kind == L_HEAD || L[i].kind == L_BODY || L[i].kind == L_DIM) && ui_wrap_lines(f, w, L[i].a) > 1 ? 2 : 1;
        total += line_h(L[i].kind, 0) * nl[i];
    }
    if (total > avail - 24) tight = 1;
    if (card) ui_add_rect(v, UI_MX, y0, 640 - 2 * UI_MX, avail, 16, UI_C_PANEL);
    y = y0 + (tight ? 8 : 16);
    if (card && total < avail / 2) y = y0 + (avail - total) / 2;
    for (int i = 0; i < n && i < 24; i++) {
        int h = line_h(L[i].kind, tight);
        switch (L[i].kind) {
        case L_HEAD: ui_add_wrap(v, UI_F_LISTB, x, y, w, h * nl[i], h, UI_C_WARN, L[i].a); break;
        case L_BODY: ui_add_wrap(v, UI_F_BODY, x, y, w, h * nl[i], h, UI_C_INK, L[i].a); break;
        case L_DIM: ui_add_wrap(v, UI_F_SMALL, x, y, w, h * nl[i], h, UI_C_DIM, L[i].a); break;
        case L_KV:
            ui_add_text(v, UI_F_SMALL, x, y, 150, h, UI_C_DIM, UI_AL_LEFT, L[i].a);
            ui_add_text(v, UI_F_BODY, x + 160, y, w - 160, h, UI_C_INK, UI_AL_LEFT, L[i].b);
            break;
        case L_BAR:
            ui_add_bar(v, x, y + h / 2 - 5, 300, 10, L[i].pct * 10);
            if (L[i].b[0]) ui_add_text(v, UI_F_BODY, x + 316, y, w - 316, h, UI_C_INK, UI_AL_LEFT, L[i].b);
            break;
        default: break;
        }
        y += h * nl[i];
    }
}

/* the game a launch, its dialog or the hand-off is about: its title from the list (GDmenu's folder 01 is not in it) */
static const char *launch_title(const nm_ui_t *ui)
{
    int i = ui->dlg_folder[0] ? nm_list_find_folder(&ui->list, ui->dlg_folder) : -1;
    if (i >= 0) return title_of(&ui->list.items[i]);
    if (ui->dlg_number == 1) return "GDmenu";
    return ui->dlg_folder[0] ? ui->dlg_folder : NULL;
}

static void page_view(const nm_ui_t *ui, ui_view_t *v, const char *screen, int r1)
{
    line_t L[20];
    char fw[32];
    int n, x = UI_MX + 22;
    const char *game = NULL;
    fw_text(ui, fw, sizeof fw);
    header(v, ui, screen, fw);
    n = collect(ui, 2, r1, L, 20);
    if (ui->state == NM_S_LAUNCH || ui->state == NM_S_DIALOG || (ui->state == NM_S_HANDOFF && !strncmp(ui->start_msg, "Starting ", 9)))
        game = launch_title(ui);                    /* not START's "Returning to the BIOS menu" */
    if (n) lines_card(v, L, n, UI_BODY_Y, 1, game ? UI_MX + 22 + NM_ART_PW + 24 : x);
    if (game) {                                     /* the game's tile left of the text, as in the list's panel */
        int ty = UI_BODY_Y + (UI_BODY_END - UI_BODY_Y - NM_ART_PH - 30) / 2;
        ui_add_tile(v, UI_MX + 22, ty, NM_ART_PW, NM_ART_PH, game);
        ui_add_text(v, UI_F_SMALL, UI_MX + 22, ty + NM_ART_PH + 4, NM_ART_PW, 24, UI_C_DIM, UI_AL_CENTER, game);
    }
    if (r1 < 17) status(v, ui, 1);
    hints(v, ui);
}

/* the Tools menu: its rows (4..9, '>' marks the cursor) as a menu, the details below them */
static void tools_view(const nm_ui_t *ui, ui_view_t *v)
{
    char fw[32];
    line_t L[12];
    int y = UI_BODY_Y, r, n;
    const int rowh = 30;                            /* 6 rows and the longest card below them have to fit */
    fw_text(ui, fw, sizeof fw);
    header(v, ui, UI_L("ツール", "Tools"), fw);
    for (r = 4; r <= 9; r++) {                      /* up to 6 rows (R278: Sort) */
        char t[NM_COLS + 1], name[32], right[64], ja[96], jr[160];
        int sel, at = row_attr(ui, r);
        row_text(ui, r, t);
        if (!t[0]) break;
        sel = t[0] == '>';
        /* "> Name             summary": a name is %-16s, but "GDmenu (folder 01)" is longer and pushes the summary */
        {
            static const char *const names[] = { "Information", "SD / VMU Manager", "dcload-ip", "GDmenu (folder 01)", "Sort", "Back" };
            const char *p = strlen(t) > 2 ? t + 2 : "";
            size_t k, nl = 16;
            for (k = 0; k < sizeof names / sizeof names[0]; k++)
                if (!strncmp(p, names[k], strlen(names[k])) && (p[strlen(names[k])] == ' ' || !p[strlen(names[k])])) { nl = strlen(names[k]); break; }
            snprintf(name, sizeof name, "%.*s", (int)nl, p);
            ui_trim(name, name, sizeof name);
            ui_trim(strlen(p) > nl ? p + nl : "", right, sizeof right);
        }
        nm_view_tr(name, ja, sizeof ja);
        nm_view_tr(right, jr, sizeof jr);
        if (sel) ui_add_grad(v, UI_MX - 4, y, 640 - 2 * UI_MX + 8, rowh - 2, 12, UI_C_SEL0, UI_C_SEL1);
        ui_add_text(v, sel ? UI_F_LISTB : UI_F_LIST, UI_MX + 14, y, 300, rowh - 2, sel ? UI_C_WHITE : at == NM_ATTR_DIM ? UI_C_FAINT : UI_C_INK,
                    UI_AL_LEFT, ja);
        ui_add_text(v, UI_F_SMALL, UI_MX + 300, y, 640 - 2 * UI_MX - 314, rowh - 2, sel ? UI_C_WHITE : UI_C_DIM, UI_AL_RIGHT, jr);
        y += rowh;
    }
    n = collect(ui, 10, 15, L, 12);
    if (n) lines_card(v, L, n, y + 4, 1, UI_MX + 22);
    status(v, ui, 1);
    hints(v, ui);
}

/* R279: the disc chooser: the game's base title, one row per disc (number, folder, its own title), the tile of the disc */
static void discs_view(const nm_ui_t *ui, ui_view_t *v)
{
    const nm_group_t *G = &ui->order.grp[ui->disc_group];
    char fw[32], t[160], tag[32];
    int y = UI_BODY_Y + 40;
    /* up to NM_GROUP_MAX rows between the title and the end of the body (the status and hints stay clear) */
    int rowh = G->n ? (UI_BODY_END - y) / G->n : 40;
    if (rowh > 40) rowh = 40;
    fw_text(ui, fw, sizeof fw);
    header(v, ui, UI_L("ディスクを選ぶ", "Choose a disc"), fw);
    ui_add_text(v, UI_F_LISTB, UI_MX + 14, UI_BODY_Y, 640 - 2 * UI_MX - 28, 32, UI_C_WARN, UI_AL_LEFT, G->base);
    for (int k = 0; k < G->n; k++) {
        const nm_game_t *g = &ui->list.items[G->mem[k]];
        int sel = k == ui->disc_cursor;
        if (sel) ui_add_grad(v, UI_MX - 4, y, 640 - 2 * UI_MX + 8, rowh - 2, 12, UI_C_SEL0, UI_C_SEL1);
        snprintf(t, sizeof t, UI_L("ディスク %u", "Disc %u"), (unsigned)G->disc[k]);
        ui_add_text(v, sel ? UI_F_LISTB : UI_F_LIST, UI_MX + 14, y, 130, rowh - 2, sel ? UI_C_WHITE : UI_C_INK, UI_AL_LEFT, t);
        ui_add_text(v, UI_F_BODY, UI_MX + 150, y, 640 - 2 * UI_MX - 260, rowh - 2, sel ? UI_C_WHITE : UI_C_DIM, UI_AL_LEFT, title_of(g));
        if (g->number) snprintf(tag, sizeof tag, "%02u%s%s", g->number, kind_text(g->kind)[0] ? " · " : "", kind_text(g->kind));
        else snprintf(tag, sizeof tag, "%s", g->folder);
        ui_add_text(v, UI_F_SMALL, 640 - UI_MX - 110, y, 96, rowh - 2, sel ? UI_C_WHITE : UI_C_DIM, UI_AL_RIGHT, tag);
        y += rowh;
    }
    status(v, ui, 1);
    hints(v, ui);
}

/* the transfer screen: the address to type on the PC big, the progress as a bar, the log small */
static void net_view(const nm_ui_t *ui, ui_view_t *v)
{
    char fw[32], t[NM_COLS + 1], ja[200], b[96];
    const ng_ui_t *u = &ui->prog;
    int y;
    fw_text(ui, fw, sizeof fw);
    header(v, ui, UI_L("転送", "Transfer"), fw);
    /* the card with what the PC needs */
    ui_add_rect(v, UI_MX, UI_BODY_Y, 640 - 2 * UI_MX, 84, 16, UI_C_PANEL);
    ui_add_text(v, UI_F_SMALL, UI_MX + 20, UI_BODY_Y + 8, 220, 20, UI_C_DIM, UI_AL_LEFT, UI_L("IP アドレス", "IP address"));
    ui_add_text(v, UI_F_SMALL, UI_MX + 260, UI_BODY_Y + 8, 120, 20, UI_C_DIM, UI_AL_LEFT, UI_L("ポート", "Port"));
    ui_add_text(v, UI_F_SMALL, UI_MX + 380, UI_BODY_Y + 8, 150, 20, UI_C_DIM, UI_AL_LEFT, UI_L("コード", "Code"));
    ui_add_text(v, UI_F_TITLE, UI_MX + 20, UI_BODY_Y + 28, 230, 34, UI_C_WHITE, UI_AL_LEFT, ui->ip);
    snprintf(b, sizeof b, "%u", (unsigned)NGTP_PORT);
    ui_add_text(v, UI_F_TITLE, UI_MX + 260, UI_BODY_Y + 28, 110, 34, UI_C_WHITE, UI_AL_LEFT, b);
    snprintf(b, sizeof b, "%04u", (unsigned)ui->code);
    ui_add_text(v, UI_F_TITLE, UI_MX + 380, UI_BODY_Y + 28, 150, 34, UI_C_ACCENT, UI_AL_LEFT, b);
    row_text(ui, 3, t);
    nm_view_tr(t, ja, sizeof ja);
    ui_add_text(v, UI_F_BODY, UI_MX + 20, UI_BODY_Y + 58, 360, 24, UI_C_INK, UI_AL_LEFT, ja);
    row_text(ui, 4, t);
    ui_trim(t, b, sizeof b);
    ui_add_text(v, UI_F_SMALL, UI_MX + 380, UI_BODY_Y + 58, 640 - 2 * UI_MX - 400, 24, UI_C_DIM, UI_AL_RIGHT, b);
    y = UI_BODY_Y + 96;
    if (ui->prog_valid) {
        static const ui_tr_t OPS[] = { { "put", "書き込み" }, { "verify", "読み返し" }, { "mount", "SD カードの準備" }, { "alloc", "空き領域を探す" } };
        int pct = u->total ? (int)(u->cum * 1000 / u->total) : 0;
        char op[64];
        ui_tr_one(OPS, NTR(OPS), ui->prog_op, op, sizeof op);
        snprintf(ja, sizeof ja, "%s  %d/%d", op, u->fi, u->fn);
        ui_add_text(v, UI_F_LISTB, UI_MX, y, 300, 26, UI_C_WHITE, UI_AL_LEFT, ja);
        snprintf(b, sizeof b, "%d.%d%%", pct / 10, pct % 10);
        ui_add_text(v, UI_F_LISTB, 640 - UI_MX - 120, y, 120, 26, UI_C_WHITE, UI_AL_RIGHT, b);
        ui_add_text(v, UI_F_SMALL, UI_MX, y + 26, 640 - 2 * UI_MX, 20, UI_C_DIM, UI_AL_LEFT, ui->prog_file);
        ui_add_bar(v, UI_MX, y + 50, 640 - 2 * UI_MX, 12, pct);
        snprintf(ja, sizeof ja, "%u KB/s   %u / %u MB", (unsigned)(u->rate / 1024), (unsigned)(u->cum >> 20), (unsigned)(u->total >> 20));
        ui_add_text(v, UI_F_BODY, UI_MX, y + 66, 300, 24, UI_C_INK, UI_AL_LEFT, ja);
        if (u->rate && u->total > u->cum) {
            unsigned left = (unsigned)((u->total - u->cum) / u->rate);
            snprintf(ja, sizeof ja, UI_L("残り 約 %u 分 %u 秒", "about %u min %u s left"), left / 60, left % 60);
            ui_add_text(v, UI_F_BODY, 640 - UI_MX - 260, y + 66, 260, 24, UI_C_INK, UI_AL_RIGHT, ja);
        }
    }
    /* the last NGD: lines (English, as the PC prints them) */
    y = UI_BODY_Y + 196;
    for (int i = 0; i < ui->nlog; i++) ui_add_text(v, UI_F_SMALL, UI_MX, y + i * 19, 640 - 2 * UI_MX, 19, UI_C_DIM, UI_AL_LEFT, ui->log[i]);
    status(v, ui, 0);
    hints(v, ui);
}

/* the force question: what the PC asks, the folder, A held as a bar */
static void confirm_view(const nm_ui_t *ui, ui_view_t *v)
{
    char fw[32];
    line_t L[12];
    int n;
    fw_text(ui, fw, sizeof fw);
    header(v, ui, UI_L("転送 · 確認", "Transfer · confirm"), fw);
    n = collect(ui, 2, 16, L, 12);
    ui_add_rect(v, UI_MX, UI_BODY_Y, 640 - 2 * UI_MX, UI_BODY_END - UI_BODY_Y, 16, UI_C_ALERT);
    if (n) lines_card(v, L, n, UI_BODY_Y, 0, UI_MX + 22);
    status(v, ui, 0);
    hints(v, ui);
}

static const char *screen_name(const nm_ui_t *ui)
{
    switch (ui->state) {
    case NM_S_BOOT: return UI_L("準備", "Starting");
    case NM_S_NOFW: case NM_S_NOSD: case NM_S_FATAL: return UI_L("エラー", "Error");
    case NM_S_INFO: return UI_L("情報", "Information");
    case NM_S_LAUNCH: case NM_S_HANDOFF: return UI_L("起動", "Start");
    case NM_S_DIALOG: return UI_L("起動できません", "Cannot start");
    case NM_S_CONFIRM_BIOS: return UI_L("確認", "Confirm");
    case NM_S_TOOL_LOAD: case NM_S_TOOL_EXEC: return UI_L("ツール", "Tools");
    default: return "";
    }
}

int nm_view_update(nm_view_state_t *vs, const nm_ui_t *ui, ui_view_t *v)
{
    if (vs->valid && nm_screen_equal(&vs->scr, &ui->scr) && vs->state == ui->state && vs->cursor == ui->cursor &&
        vs->art_state == ui->art.state && vs->net_starting == ui->net_starting && vs->scan_next == ui->scan.next &&
        vs->count == ui->list.count && !strcmp(vs->art_folder, ui->art.folder) && vs->english == nm_ui_english(ui) &&
        vs->order_gen == ui->order.gen)
        return 0;
    nm_view_build(vs, ui, v);
    vs->scr = ui->scr;
    vs->state = ui->state;
    vs->cursor = ui->cursor;
    vs->art_state = ui->art.state;
    vs->net_starting = ui->net_starting;
    vs->scan_next = ui->scan.next;
    vs->count = ui->list.count;
    vs->order_gen = ui->order.gen;
    vs->english = nm_ui_english(ui);
    snprintf(vs->art_folder, sizeof vs->art_folder, "%s", ui->art.folder);
    vs->valid = 1;
    return 1;
}

void nm_view_build(nm_view_state_t *vs, const nm_ui_t *ui, ui_view_t *v)
{
    ui_lang = nm_ui_english(ui) ? UI_LANG_EN : UI_LANG_JA;     /* the Information screen's choice, or the console's language */
    ui_view_begin(v, UI_BG_NAVY);
    if (ui->net_starting) { page_view(ui, v, UI_L("転送", "Transfer"), 17); return; }   /* the bring-up steps use rows 7..17 */
    switch (ui->state) {
    case NM_S_LIST: list_view(vs, ui, v); break;
    case NM_S_TOOLS: tools_view(ui, v); break;
    case NM_S_NET_IDLE: case NM_S_NET_BUSY: net_view(ui, v); break;
    case NM_S_NET_CONFIRM: confirm_view(ui, v); break;
    case NM_S_DISCS: discs_view(ui, v); break;
    default: page_view(ui, v, screen_name(ui), 16); break;
    }
}
