/* mgr_vmul_view.c: the local VMU backup screen (mgr_vmul.c) in the new look (docs/design/ui-a.md).  As mgr_view.c, it
   lays out the core's text rows (row 0 "VMU BACKUP: <screen>") and shows the Japanese of the texts its table knows, the
   English of everything else; in English (ui_lang, R275: the console's language) the core's English throughout.
   UTF-8: tools/netgd-ui/fonts/gen_font.py scans this file for the font atlas. */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "mgr_view.h"
#include "mgr_vmul.h"
#include "ui_tr.h"

/* the fixed texts of the screen (sentences of the messages, rows, hints); '*' is a part that varies */
static const ui_tr_t TR[] = {
    /* the screen names (row 0) */
    { "LIST", "一覧" },
    { "WORKING", "処理中" },
    { "DONE", "完了" },
    { "ERROR", "エラー" },
    { "TARGET", "書き戻す VMU" },
    { "UNREADABLE", "読めない VMU" },
    { "CONFIRM", "確認" },
    { "SAME", "同じ内容" },
    { "FAILED", "失敗" },
    { "UNAVAILABLE", "使えません" },
    /* the list */
    { "* backups in /NETGD/VMU", "/NETGD/VMU のバックアップ：* 件" },
    { "SD free * MiB", "SD の空き：* MiB" },
    { "No VMU plugged in and no backups yet.", "VMU が挿さっておらず、バックアップもまだありません。" },
    { "More than 100 backups: delete old ones on a PC", "バックアップが 100 件を超えました。PC で古いものを消してください" },
    { "Back up VMU *", "VMU * をバックアップ" },
    { "cannot be used", "使えません" },
    { "pre-restore", "復元前" },
    /* the target slots */
    { "Restore * (* files) to:", "* （* ファイル）の書き戻し先：" },
    { "No VMU plugged in: plug one in and press A.", "VMU が挿さっていません。挿して A を押してください。" },
    { "cannot be read", "読めません" },
    { "not formatted", "フォーマットされていません" },
    { "same VMU", "同じ VMU" },
    { "other VMU", "別の VMU" },
    /* the confirmation */
    { "Restore * to VMU *?", "* を VMU * に復元しますか？" },
    { "Put * back on VMU *?", "* を VMU * に書き戻しますか？" },
    { "Write * to VMU * again?", "* を VMU * にもう一度書きますか？" },
    { "VMU * cannot be read: what changes is unknown", "VMU * は読めません。何が変わるかは分かりません" },
    { "No pre-restore backup can be made of it.", "復元前のバックアップは作れません。" },
    { "VMU * now: * files, * free", "VMU * の今：* ファイル、空き * ブロック" },
    { "Backup: * files, * free", "バックアップ：* ファイル、空き * ブロック" },
    { "The VMU is not formatted now", "VMU は今フォーマットされていません" },
    { "Same VMU (same format date)", "同じ VMU（フォーマット日時が同じ）" },
    { "ANOTHER VMU (other format date)", "別の VMU（フォーマット日時が違います）" },
    { "* blocks change", "* ブロックが変わります" },
    { "A pre-restore backup is saved first.", "先に復元前のバックアップを保存します。" },
    { "The write still has to read it first.", "書き込む前に、もう一度読めなければなりません。" },
    { "hold *: * / 2.0 s", "* 長押し：* / 2.0 秒" },
    /* the work in progress */
    { "Opening the SD card ...", "SD カードを開いています…" },
    { "Reading the backup list ...", "バックアップの一覧を読んでいます…" },
    { "Reading VMU * back ...", "VMU * を読み直しています…" },
    { "Reading the VMU ...", "VMU を読んでいます…" },
    { "Reading the VMU again ...", "VMU をもう一度読んでいます…" },
    { "Writing VMU * ...", "VMU * に書き込んでいます…" },
    { "Saving the pre-restore backup * ...", "復元前のバックアップ * を保存しています…" },
    { "Checking * ...", "* を確かめています…" },
    { "Reading it back ...", "読み直して確かめています…" },
    { "Do not remove the VMU.", "VMU を抜かないでください。" },
    { "Do not remove the SD card.", "SD カードを抜かないでください。" },
    /* the heads */
    { "VMU backup is not available here", "ここでは VMU バックアップを使えません" },
    { "Backup failed", "バックアップできませんでした" },
    { "Cannot restore", "復元できません" },
    { "Not restored", "復元しませんでした" },
    { "Already the same", "すでに同じ内容です" },
    { "Restored", "復元しました" },
    { "Pre-restore backup is back", "復元前のバックアップに戻しました" },
    { "VMU write failed: the VMU was removed", "VMU に書き込めませんでした：VMU が抜かれました" },
    { "VMU write failed: the VMU cannot be read", "VMU に書き込めませんでした：VMU を読めません" },
    { "VMU write failed: the VMU cannot be read back", "VMU に書き込めませんでした：読み直せません" },
    { "VMU write failed: the VMU read back differs", "VMU に書き込めませんでした：読み直すと違います" },
    { "VMU write failed: write / verify failed", "VMU に書き込めませんでした：書き込みか確認に失敗" },
    /* the sentences of the messages (mgr_vmul.c; each ends in its period) */
    { "There is no VMU in *.", "* に VMU がありません。" },
    { "Nothing was saved.", "何も保存していません。" },
    { "VMU * was only read.", "VMU * は読んだだけです。" },
    { "VMU *: * files, * free blocks.", "VMU *：* ファイル、空き * ブロック。" },
    { "Written, read back and compared (CRC *).", "書き込み、読み直して比べました（CRC *）。" },
    { "Written, read back and compared.", "書き込み、読み直して比べました。" },
    { "The sequence numbers are used up (99999): move the backups off the card.", "通し番号（99999）を使い切りました。バックアップをカードから移してください。" },
    { "The sequence numbers are used up (99999).", "通し番号（99999）を使い切りました。" },
    { "The SD card is full.", "SD カードがいっぱいです。" },
    { "* is protected (*).", "* は保護されています（*）。" },
    { "* exists already.", "* はもうあります。" },
    { "* is a file.", "* はファイルです。" },
    { "Cannot make * (FatFs *).", "* を作れません（FatFs *）。" },
    { "Cannot create the file (FatFs *).", "ファイルを作れません（FatFs *）。" },
    { "SD write failed (FatFs *).", "SD に書き込めませんでした（FatFs *）。" },
    { "The file could not be read back (*).", "ファイルを読み直せませんでした（*）。" },
    { "The file read back differs (CRC *, not *).", "読み直したファイルが違います（CRC * で、* ではありません）。" },
    { "Rename failed (FatFs *).", "名前を変えられませんでした（FatFs *）。" },
    { "* is not there after the rename.", "名前を変えた後に * がありません。" },
    { "SD card write error: the backup may not be on the card.", "SD カードに書き込めませんでした。バックアップはカードにないかもしれません。" },
    { "The SD session was lost: the backup may not be on the card.", "SD のセッションが切れました。バックアップはカードにないかもしれません。" },
    { "No SD write session: *", "SD の書き込みセッションがありません：*" },
    { "The SD card could not be opened (*): *", "SD カードを開けませんでした（*）：*" },
    { "* is not a 131072-byte VMU image (or cannot be read): it is not restored.", "* は 131072 バイトの VMU イメージではない（または読めない）ので、復元しません。" },
    { "* has no valid root block (not a formatted VMU): it is not restored.", "* には正しいルートブロックがない（フォーマットされた VMU ではない）ので、復元しません。" },
    { "* fails the VMU consistency check (* problems): it is not restored.", "* は VMU の整合性の確認で問題が * 件あるので、復元しません。" },
    { "VMU * was removed.", "VMU * が抜かれました。" },
    { "Nothing was written.", "何も書き込んでいません。" },
    { "VMU * holds exactly what * holds.", "VMU * の中身は * とまったく同じです。" },
    { "VMU * still cannot be read.", "VMU * はまだ読めません。" },
    { "Nothing was written: the verified write has to read the VMU first.", "何も書き込んでいません。確かめながら書くには、先に VMU を読めなければなりません。" },
    { "No pre-restore backup (*).", "復元前のバックアップを作れません（*）。" },
    { "Nothing was written to the VMU.", "VMU には何も書き込んでいません。" },
    { "Nothing was written to it.", "VMU には何も書き込んでいません。" },
    { "The pre-restore backup failed: *.", "復元前のバックアップに失敗しました：*。" },
    { "VMU * already holds *.", "VMU * はすでに * の中身です。" },
    { "Nothing more was written.", "それ以上は書き込んでいません。" },
    { "VMU * fails the VMU consistency check (* problems).", "VMU * は VMU の整合性の確認で問題が * 件あります。" },
    { "Saved as it is, but this backup cannot be restored here.", "そのまま保存しましたが、このバックアップはここでは復元できません。" },
    { "VMU * is not formatted.", "VMU * はフォーマットされていません。" },
    { "VMU * is not the VMU that was being written (* blocks are neither image).", "VMU * は書いていた VMU ではありません（* ブロックがどちらのイメージとも違います）。" },
    { "Plug that VMU back in and retry or put back.", "書いていた VMU を挿し直して、やり直すか元に戻してください。" },
    { "Plug that VMU back in and retry.", "書いていた VMU を挿し直して、やり直してください。" },
    { "Another VMU: B, then restore it from the list.", "別の VMU に書くときは B で一覧に戻り、そこから復元してください。" },
    { "Not written: another VMU in the slot", "書き込みませんでした：別の VMU が挿さっています" },
    { "It fails the check: undo only on a failure (X)", "整合性に問題あり：元に戻せるのは失敗のときの X だけ" },
    { "The Dreamcast is going back to the DC Toolbox menu.", "Dreamcast は DC TOOLBOX のメニューに戻るところです。" },
    { "* is back on VMU *: * blocks written, the VMU read back and equal.", "* を VMU * に戻しました。* ブロックを書き込み、読み直して一致しました。" },
    { "VMU * holds *: * blocks written, the VMU read back and equal.", "VMU * を * の中身にしました。* ブロックを書き込み、読み直して一致しました。" },
    { "Pre-restore backup: *.", "復元前のバックアップ：*。" },
    { "VMU * may be inconsistent now.", "VMU * は今、中身が食い違っているかもしれません。" },
    { "Retry, or put that backup back.", "やり直すか、そのバックアップに戻してください。" },
    { "There is no pre-restore backup of it.", "復元前のバックアップはありません。" },
    { "VMU * could not be read.", "VMU * を読めませんでした。" },
    { "VMU * changed or was swapped since the check.", "VMU * は確認の後で変わったか、差し替えられました。" },
    /* the hints (row 13) */
    { "A: choose", "選ぶ" },
    { "B: close", "閉じる" },
    { "B: back", "戻る" },
    { "UP/DOWN: move", "移動" },
    { "A: back to the list", "一覧に戻る" },
    { "hold A 2 s: write", "2 秒長押しで書き込む" },
    { "hold A 2 s: go on", "2 秒長押しで続ける" },
    { "hold A 2 s: retry", "2 秒長押しでやり直す" },
    { "hold X 2 s: put back", "2 秒長押しで元に戻す" },
    { "DOWN: VMU backup", "VMU バックアップ" },
    /* the notes on the main screen (mgr_ui_note) */
    { "VMU backup refused: answer the question first", "VMU バックアップは開けません：先に質問に答えてください" },
    { "VMU backup refused: a PC job is running", "VMU バックアップは開けません：PC の処理の途中です" },
    { "VMU backup refused: the PC is busy, try again", "VMU バックアップは開けません：PC が使用中です。もう一度どうぞ" },
    { "VMU backup refused: the Manager is leaving", "VMU バックアップは開けません：終わるところです" },
    { "VMU backup closed: the SD card was written", "VMU バックアップを閉じました。SD カードに書き込みました" },
    { "VMU backup closed", "VMU バックアップを閉じました" },
    { "VMU backup closed: the PC's upload goes on, then RESET", "VMU バックアップを閉じました。PC の転送の続きの後で RESET してください" },
    { "VMU * may be inconsistent: restore it again", "VMU * の中身が食い違っているかもしれません。もう一度復元してください" },
    /* the general patterns last: the table is tried in order, and these would take whole rows that end the same way */
    { "Reading VMU * ...", "VMU * を読んでいます…" },
    { "Saving * ...", "* を保存しています…" },
    { "VMU * cannot be read.", "VMU * は読めません。" },
    { "VMU * cannot be read", "VMU * は読めません" },
    { "* of *", "* / *" },
    { "* files", "* ファイル" },
    { "* free", "空き *" },
    { "Saved * (not restorable)", "* を保存しました（ここでは復元できません）" },
    { "Saved *", "* を保存しました" },
    { "VMU write failed: *", "VMU に書き込めませんでした：*" },
};
#define NTR (sizeof TR / sizeof TR[0])

/* 1 = the table knew it (out = the Japanese), 0 = out = in */
static int tr(const char *en, char *out, size_t n) { return ui_tr_one(TR, NTR, en, out, n); }

/* tests: every entry is the one the table picks for its own English (a '*' filled with "Q1", "Q2", ...), so that no
   earlier pattern takes another's text; the count of entries that are not, the last of them in bad */
int mgr_vmul_view_selfcheck(char *bad, size_t bn)
{
    int nbad = 0, lang = ui_lang;
    ui_lang = UI_LANG_JA;                       /* the table itself, whatever the screens show */
    for (size_t i = 0; i < NTR; i++) {
        char en[256], want[384], got[384];
        size_t o = 0, w = 0;
        int k = 0, kj = 0;
        for (const char *p = TR[i].en; *p && o + 4 < sizeof en; p++) {
            if (*p == '*') o += (size_t)snprintf(en + o, sizeof en - o, "Q%d", ++k);
            else en[o++] = *p;
        }
        en[o] = 0;
        for (const char *p = TR[i].ja; *p && w + 4 < sizeof want; p++) {
            if (*p == '*') w += (size_t)snprintf(want + w, sizeof want - w, "Q%d", ++kj);
            else want[w++] = *p;
        }
        want[w] = 0;
        tr(en, got, sizeof got);
        if (strcmp(got, want)) { nbad++; snprintf(bad, bn, "%s", TR[i].en); }
    }
    ui_lang = lang;
    return nbad;
}

void mgr_vmul_view_tr(const char *en, char *out, size_t n)
{
    char t[256];
    ui_trim(en, t, sizeof t);
    ui_tr_line(TR, NTR, t, out, n);
}

/* a message broken into rows again: joined, cut into sentences (". "), each through the table */
static void message(const mgr_view_in_t *in, int r0, int r1, char *out, size_t n)
{
    char all[512] = "", *p;
    size_t o = 0;
    int prev_known = 1;
    for (int r = r0; r <= r1; r++)
        if (in->rows[r][0]) snprintf(all + strlen(all), sizeof all - strlen(all), "%s%s", all[0] ? " " : "", in->rows[r]);
    out[0] = 0;
    p = all;
    while (*p) {
        char s[256], t[256];
        const char *e = strstr(p, ". ");
        size_t len = e ? (size_t)(e - p) + 1 : strlen(p);
        int known;
        if (len >= sizeof s) len = sizeof s - 1;
        memcpy(s, p, len);
        s[len] = 0;
        known = tr(s, t, sizeof t);
        if (o && (!known || !prev_known) && o + 1 < n) out[o++] = ' ';
        for (const char *q = t; *q && o + 1 < n; q++) out[o++] = *q;
        out[o] = 0;
        prev_known = known;
        p += len;
        while (*p == ' ') p++;
    }
}

/* the screen's name in English (the core's row 0 has it in capitals) */
static const ui_tr_t EN_KIND[] = {
    { "LIST", "Backups" }, { "WORKING", "Working" }, { "DONE", "Done" }, { "ERROR", "Error" }, { "TARGET", "Restore to" },
    { "UNREADABLE", "Unreadable VMU" }, { "CONFIRM", "Confirm" }, { "SAME", "Same contents" }, { "FAILED", "Failed" },
    { "UNAVAILABLE", "Unavailable" },
};

static void header(ui_view_t *v, const char *kind)
{
    char k[64];
    if (!tr(kind, k, sizeof k))
        for (size_t i = 0; i < sizeof EN_KIND / sizeof EN_KIND[0]; i++)
            if (!strcmp(kind, EN_KIND[i].en)) snprintf(k, sizeof k, "%s", EN_KIND[i].ja);
    ui_add_rect(v, UI_MX, 31, 8, 26, 4, UI_C_ACCENT);
    ui_add_text(v, UI_F_TITLE, 52, UI_HEAD_Y, 330, 36, UI_C_WHITE, UI_AL_LEFT, UI_L(UI_T("VMU バックアップ"), "VMU Backup"));
    ui_add_text(v, UI_F_LIST, 380, UI_HEAD_Y + 2, UI_W - UI_MX - 380, 34, UI_C_DIM, UI_AL_RIGHT, k);
}

/* text broken into lines of at most w pixels (and fewer bytes than an element holds: UI_TEXT_MAX), one text element
   each: between any two characters, but not inside an ASCII word when the line has a blank to break at; the lines used */
static int add_lines(ui_view_t *v, int font, int x, int y, int w, int lh, int maxl, uint16_t c, const char *text)
{
    const char *p = text;
    int n = 0;
    while (*p == ' ') p++;
    while (*p && n < maxl) {
        char line[UI_TEXT_MAX];
        size_t len = 0, sp_len = 0;
        const char *q = p, *sp = NULL, *last = NULL;
        while (*q) {
            const char *s0 = q;
            uint32_t cp = ui_utf8_next(&q);
            size_t cl = (size_t)(q - s0);
            if (len + cl >= sizeof line - 4) { q = s0; break; }
            memcpy(line + len, s0, cl);
            line[len + cl] = 0;
            if (ui_text_width(font, line) > w) { q = s0; break; }
            len += cl;
            last = s0;
            if (cp == ' ') { sp = q; sp_len = len; }
        }
        if (*q && sp && q > p && (unsigned char)*q < 0x80 && *q != ' ' && (unsigned char)q[-1] < 0x80 && q[-1] != ' ') {
            q = sp;                                 /* not inside the word: at the last blank */
            len = sp_len;
        } else if (*q && last && last > p) {
            const char *nx = q;
            uint32_t cp = ui_utf8_next(&nx);
            if (cp == 0x3001 || cp == 0x3002 || cp == 0xFF09 || cp == 0x300D || cp == 0xFF1A || cp == 0xFF0C) {
                q = last;                           /* no line starts with 、。）」：，: its character goes along */
                len = (size_t)(last - p);
            }
        }
        if (!len) break;
        while (len && line[len - 1] == ' ') len--;
        line[len] = 0;
        ui_add_text(v, font, x, y + n * lh, w, lh, c, UI_AL_LEFT, line);
        n++;
        p = q;
        while (*p == ' ') p++;
    }
    return n;
}

/* the pad hints of row 13 ("A: choose   B: close   UP/DOWN: move") */
static void hints(ui_view_t *v, const char *row13)
{
    char buf[MGR_UI_COLS + 1], *p = buf;
    int x = UI_MX;
    snprintf(buf, sizeof buf, "%s", row13);
    while (*p) {
        char item[MGR_UI_COLS + 1], label[96];
        const char *key = "A", *c;
        char *e = strstr(p, "   ");
        size_t len = e ? (size_t)(e - p) : strlen(p);
        memcpy(item, p, len);
        item[len] = 0;
        if (!strncmp(item, "hold ", 5)) key = item[5] == 'X' ? "X" : "A";
        else if (!strncmp(item, "UP/DOWN", 7)) key = "↑↓";
        else if (item[0] == 'B') key = "B";
        if (!tr(item, label, sizeof label)) {                       /* English: the text after the key */
            c = strchr(item, ':');
            if (!strncmp(item, "hold ", 5)) snprintf(label, sizeof label, "hold 2 s:%s", c ? c + 1 : "");
            else snprintf(label, sizeof label, "%s", c ? c + 2 : item);
        }
        x = ui_add_hint_font(v, x, UI_HINT_Y, key, label, UI_C_HINT, UI_F_BODY);
        p += len;
        while (*p == ' ') p++;
    }
}

static void status(ui_view_t *v, const char *text, int warn)
{
    char ja[256];
    if (!text[0]) return;
    mgr_vmul_view_tr(text, ja, sizeof ja);
    if (warn) ui_add_rect(v, UI_MX, UI_STATUS_Y + 5, 4, 14, 2, UI_C_WARN);
    ui_add_text(v, UI_F_BODY, warn ? UI_MX + 12 : UI_MX, UI_STATUS_Y, UI_W - 2 * UI_MX - 12, 24, warn ? UI_C_WARN : UI_C_DIM, UI_AL_LEFT, ja);
}

static void hb_line(const mgr_view_in_t *in, ui_view_t *v)
{
    if (!in->hb_on || in->hb_external || !in->rows[MGR_HB_ROW][0]) return;
    ui_add_text(v, UI_F_SMALL, MGR_VIEW_HB_X, MGR_VIEW_HB_Y, MGR_VIEW_HB_W, MGR_VIEW_HB_H, UI_C_FAINT, UI_AL_LEFT, in->rows[MGR_HB_ROW]);
}

/* one row of the list (rows 2..10): "> Back up VMU A1" or "> 00007R 2026-12-13 14:05 A1  12 files 38 free" */
static void list_row(ui_view_t *v, const char *r, int y, int h)
{
    int sel = r[0] == '>';
    const char *t = r + 2;
    uint16_t ink = sel ? UI_C_WHITE : UI_C_INK;
    char a[96], b[96];
    unsigned seq = 0;
    char pre = ' ', date[16] = "", tm[8] = "", slot[4] = "";
    int files = 0, freeb = 0, n;
    if (sel) ui_add_grad(v, UI_MX - 4, y, UI_W - 2 * UI_MX + 8, h - 2, 12, UI_C_SEL0, UI_C_SEL1);
    if (!strncmp(t, "Back up VMU ", 12)) {
        tr(t, a, sizeof a);
        ui_add_text(v, UI_F_KEY, UI_MX + 10, y + (h - 2 - 18) / 2, 22, 18, sel ? UI_C_WHITE : UI_C_ACCENT, UI_AL_CENTER, "+");
        ui_add_text(v, sel ? UI_F_LISTB : UI_F_LIST, UI_MX + 38, y, 400, h - 2, ink, UI_AL_LEFT, a);
        return;
    }
    n = sscanf(t, "%5u%c %15s %7s %3s %d files %d free", &seq, &pre, date, tm, slot, &files, &freeb);
    if (n < 5) {                                    /* not a backup row (a note): as it is */
        mgr_vmul_view_tr(t, a, sizeof a);
        ui_add_text(v, UI_F_LIST, UI_MX + 14, y, UI_W - 2 * UI_MX - 28, h - 2, UI_C_INK, UI_AL_LEFT, a);
        return;
    }
    snprintf(a, sizeof a, "#%05u", seq);
    ui_add_text(v, sel ? UI_F_LISTB : UI_F_LIST, UI_MX + 14, y, 90, h - 2, ink, UI_AL_LEFT, a);
    if (pre == 'R') {
        tr("pre-restore", b, sizeof b);
        ui_add_text(v, UI_F_SMALL, UI_MX + 104, y, 70, h - 2, sel ? UI_C_WHITE : UI_C_WARN, UI_AL_LEFT, b);
    }
    snprintf(a, sizeof a, "%s %s   %s", date, tm, slot);
    ui_add_text(v, UI_F_BODY, UI_MX + 176, y, 210, h - 2, ink, UI_AL_LEFT, a);
    if (n == 7) {
        char f1[32], f2[32], c1[48], c2[48];
        snprintf(f1, sizeof f1, "%d files", files);
        snprintf(f2, sizeof f2, "%d free", freeb);
        tr(f1, c1, sizeof c1);
        tr(f2, c2, sizeof c2);
        snprintf(a, sizeof a, "%s   %s", c1, c2);
        ui_add_text(v, UI_F_BODY, UI_MX + 390, y, UI_W - 2 * UI_MX - 400, h - 2, ink, UI_AL_RIGHT, a);
    } else {
        tr("cannot be used", b, sizeof b);
        ui_add_text(v, UI_F_BODY, UI_MX + 390, y, UI_W - 2 * UI_MX - 400, h - 2, sel ? UI_C_WHITE : UI_C_BAD, UI_AL_RIGHT, b);
    }
}

/* one target slot (rows 2..9): "> VMU A1   12 files  38 free  same VMU" */
static void target_row(ui_view_t *v, const char *r, int y, int h)
{
    int sel = r[0] == '>', files = 0, freeb = 0;
    const char *t = r + 2;
    char slot[8] = "", rest[64] = "", a[96], tag[48] = "";
    uint16_t ink = sel ? UI_C_WHITE : UI_C_INK, tc = UI_C_DIM;
    if (sel) ui_add_grad(v, UI_MX - 4, y, UI_W - 2 * UI_MX + 8, h - 2, 12, UI_C_SEL0, UI_C_SEL1);
    if (strncmp(t, "VMU ", 4)) {
        mgr_vmul_view_tr(t, a, sizeof a);
        ui_add_text(v, UI_F_LIST, UI_MX + 14, y, UI_W - 2 * UI_MX - 28, h - 2, UI_C_INK, UI_AL_LEFT, a);
        return;
    }
    sscanf(t + 4, "%2s", slot);
    snprintf(a, sizeof a, "VMU %s", slot);
    ui_add_text(v, sel ? UI_F_LISTB : UI_F_LIST, UI_MX + 14, y, 110, h - 2, ink, UI_AL_LEFT, a);
    snprintf(rest, sizeof rest, "%s", t + 4 + strlen(slot));
    ui_trim(rest, rest, sizeof rest);
    if (sscanf(rest, "%d files %d free", &files, &freeb) == 2) {
        char f1[32], f2[32], c1[48], c2[48];
        const char *same = strstr(rest, "same VMU") ? "same VMU" : "other VMU";
        snprintf(f1, sizeof f1, "%d files", files);
        snprintf(f2, sizeof f2, "%d free", freeb);
        tr(f1, c1, sizeof c1);
        tr(f2, c2, sizeof c2);
        snprintf(a, sizeof a, "%s   %s", c1, c2);
        ui_add_text(v, UI_F_BODY, UI_MX + 130, y, 250, h - 2, ink, UI_AL_LEFT, a);
        tr(same, tag, sizeof tag);
        tc = same[0] == 's' ? UI_C_OK : UI_C_WARN;
    } else {
        tr(rest, tag, sizeof tag);
        tc = UI_C_BAD;
    }
    ui_add_text(v, UI_F_BODY, UI_MX + 390, y, UI_W - 2 * UI_MX - 400, h - 2, sel ? UI_C_WHITE : tc, UI_AL_RIGHT, tag);
}

/* "hold A: 1.2 / 2.0 s" -> the hold's bar */
static void hold_bar(ui_view_t *v, const char *r12, int y)
{
    unsigned s = 0, d = 0;
    char key = 'A', ja[96];
    if (sscanf(r12, "hold %c: %u.%u", &key, &s, &d) != 3) return;
    mgr_vmul_view_tr(r12, ja, sizeof ja);
    ui_add_bar(v, UI_MX + 24, y + 4, 300, 12, (int)((s * 10u + d) * 1000u / 20u));
    ui_add_text(v, UI_F_SMALL, UI_MX + 340, y, 220, 20, UI_C_HINT, UI_AL_LEFT, ja);
}

int mgr_vmul_view(const mgr_view_in_t *in, ui_view_t *v)
{
    const char *kind;
    char ja[512];
    size_t tl = strlen(MGR_VMUL_TAG);
    int y;
    if (strncmp(in->rows[0], MGR_VMUL_TAG ": ", tl + 2)) return 0;
    kind = in->rows[0] + tl + 2;
    ui_view_begin(v, !strcmp(kind, "FAILED") ? UI_BG_ALERT : UI_BG_NAVY);
    header(v, kind);
    if (!strcmp(kind, "LIST")) {
        const int rowh = 29;
        int n = 0, of = 0, top = 0;
        mgr_vmul_view_tr(in->rows[1], ja, sizeof ja);
        ui_add_text(v, UI_F_BODY, UI_MX, UI_BODY_Y, 440, 24, UI_C_DIM, UI_AL_LEFT, ja);
        if (in->rows[12][0]) {
            mgr_vmul_view_tr(in->rows[12], ja, sizeof ja);
            ui_add_text(v, UI_F_SMALL, UI_W - UI_MX - 120, UI_BODY_Y, 120, 24, UI_C_DIM, UI_AL_RIGHT, ja);
        }
        for (int r = 2; r <= 10; r++)
            if (in->rows[r][0]) list_row(v, in->rows[r], UI_BODY_Y + 28 + (r - 2) * rowh, rowh);
        /* where the window is in a longer list ("7 of 23") */
        if (sscanf(in->rows[12], "%d of %d", &n, &of) == 2 && of > MGR_VMUL_LIST_ROWS) {
            int track = MGR_VMUL_LIST_ROWS * rowh - 6, th = track * MGR_VMUL_LIST_ROWS / of, ty;
            for (int r = 2; r <= 10; r++) if (in->rows[r][0] == '>') top = n - 1 - (r - 2);
            if (th < 16) th = 16;
            ty = UI_BODY_Y + 30 + (track - th) * top / (of - MGR_VMUL_LIST_ROWS);
            ui_add_rect(v, UI_W - UI_MX + 6, UI_BODY_Y + 30, 4, track, 2, UI_C_PANEL);
            ui_add_rect(v, UI_W - UI_MX + 6, ty, 4, th, 2, UI_C_DIM);
        }
        if (in->rows[11][0]) status(v, in->rows[11], 1);
        else status(v, in->rows[14], 0);
    } else if (!strcmp(kind, "WORKING")) {
        int pm = 0;
        sscanf(in->rows[12], "progress %d", &pm);
        ui_add_rect(v, UI_MX, UI_BODY_Y + 40, UI_W - 2 * UI_MX, 150, 16, UI_C_PANEL);
        mgr_vmul_view_tr(in->rows[1], ja, sizeof ja);
        ui_add_text(v, UI_F_LISTB, UI_MX + 24, UI_BODY_Y + 58, UI_W - 2 * UI_MX - 48, 28, UI_C_WHITE, UI_AL_LEFT, ja);
        ui_add_bar(v, UI_MX + 24, UI_BODY_Y + 104, UI_W - 2 * UI_MX - 120, 14, pm);
        ui_add_text(v, UI_F_BODY, UI_W - UI_MX - 84, UI_BODY_Y + 100, 60, 22, UI_C_INK, UI_AL_RIGHT, in->rows[2]);
        if (in->rows[3][0]) {
            mgr_vmul_view_tr(in->rows[3], ja, sizeof ja);
            ui_add_text(v, UI_F_BODY, UI_MX + 24, UI_BODY_Y + 140, UI_W - 2 * UI_MX - 48, 24, UI_C_WARN, UI_AL_LEFT, ja);
        }
        status(v, in->rows[14], 0);
    } else if (!strcmp(kind, "TARGET")) {
        const int rowh = 34;
        mgr_vmul_view_tr(in->rows[1], ja, sizeof ja);
        ui_add_text(v, UI_F_LISTB, UI_MX, UI_BODY_Y, UI_W - 2 * UI_MX, 26, UI_C_WHITE, UI_AL_LEFT, ja);
        for (int r = 2; r <= 9; r++)
            if (in->rows[r][0]) target_row(v, in->rows[r], UI_BODY_Y + 34 + (r - 2) * rowh, rowh);
        status(v, in->rows[14], 0);
    } else {
        /* a card: the head, then the lines (the confirmation) or the message (the rest), and the hold's bar */
        int confirm = !strcmp(kind, "CONFIRM") || !strcmp(kind, "UNREADABLE");
        uint16_t hc = !strcmp(kind, "DONE") || !strcmp(kind, "SAME") ? UI_C_OK : confirm ? UI_C_WARN : !strcmp(kind, "FAILED") ? UI_C_WHITE : UI_C_BAD;
        ui_add_rect(v, UI_MX, UI_BODY_Y, UI_W - 2 * UI_MX, UI_BODY_END - UI_BODY_Y, 16, !strcmp(kind, "FAILED") ? UI_C_ALERT : UI_C_PANEL);
        ui_add_rect(v, UI_MX, UI_BODY_Y, 6, UI_BODY_END - UI_BODY_Y, 3, hc);
        mgr_vmul_view_tr(in->rows[1], ja, sizeof ja);
        y = UI_BODY_Y + 14 + 25 * add_lines(v, UI_F_LISTB, UI_MX + 24, UI_BODY_Y + 14, UI_W - 2 * UI_MX - 48, 25, 2, hc, ja) + 12;
        if (confirm) {
            for (int r = 2; r <= 7; r++) {
                int big = strstr(in->rows[r], "blocks change") != NULL, warn = !strncmp(in->rows[r], "ANOTHER", 7) || strstr(in->rows[r], "cannot be read") ||
                                                                         strstr(in->rows[r], "fails the check");
                if (!in->rows[r][0]) continue;
                mgr_vmul_view_tr(in->rows[r], ja, sizeof ja);
                ui_add_text(v, big ? UI_F_LISTB : UI_F_BODY, UI_MX + 24, y, UI_W - 2 * UI_MX - 48, big ? 30 : 26,
                            warn ? UI_C_WARN : big ? UI_C_WHITE : UI_C_INK, UI_AL_LEFT, ja);
                y += big ? 32 : 28;
            }
        } else {
            message(in, 2, 7, ja, sizeof ja);
            add_lines(v, UI_F_BODY, UI_MX + 24, y, UI_W - 2 * UI_MX - 48, 24, (UI_BODY_END - 46 - y) / 24, UI_C_WHITE, ja);
        }
        if (in->rows[12][0]) hold_bar(v, in->rows[12], UI_BODY_END - 38);
        status(v, in->rows[14], 0);
    }
    ui_add_rect(v, UI_MX, UI_RULE_Y, UI_W - 2 * UI_MX, 1, 0, UI_C_RULE);
    hints(v, in->rows[13]);
    hb_line(in, v);
    return 1;
}

/* the main screen's way in (D-pad DOWN), at the right end of its VMU row (the hint row is full) */
void mgr_vmul_main_hint(const mgr_view_in_t *in, ui_view_t *v)
{
    char label[64];
    if (strncmp(in->rows[13], "hold X 2 s: ", 12)) return;     /* the normal screen (not the notice) */
    if (!tr("DOWN: VMU backup", label, sizeof label)) snprintf(label, sizeof label, "VMU backup");
    ui_add_hint_font(v, UI_W - UI_MX - ui_hint_width("↓", label, UI_F_SMALL) + 18, UI_BODY_END - 20, "↓", label, UI_C_HINT, UI_F_SMALL);
}
