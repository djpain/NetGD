/* mgr_view.h: the Manager's screen in the new look.  UTF-8: the Japanese strings here go into the font atlas
   (tools/netgd-ui/fonts/gen_font.py scans this file). */
#include <stdio.h>
#include <string.h>
#include "mgr_view.h"
#include "ui_tr.h"

/* the Japanese of the rows' fixed texts (one piece of a row each; anything not listed stays English) */
static const ui_tr_t TR[] = {
    /* notes (mgr_ui_note) */
    { "bringing up the BBA ...", "BBA を起動しています…" },
    { "ready: the first SD request arms the SD card", "準備完了：PC から最初に SD を使うときに SD カードを開きます" },
    { "SD session armed", "SD のセッションを開きました" },
    { "SD session armed, mounted *", "SD のセッションを開きました（マウント中：*）" },
    { "SD session ended: reset the Dreamcast now", "SD のセッションを終えました。Dreamcast をリセットしてください" },
    { "SD card write error: reset, check the card", "SD カードに書き込めませんでした。リセットしてカードを確かめてください" },
    { "SD session closed (nothing written, no reset)", "SD のセッションを閉じました（書き込みなし、リセットは不要）" },
    { "SD session lost (*): PC must re-arm", "SD のセッションが切れました（*）。PC からもう一度開いてください" },
    { "PC released: the next client owns this manager", "PC を解放しました。次につないだ PC が使えます" },
    { "ARM failed: *", "SD カードを開けません：*" },
    { "ARM refused: not NetGD (52 00)", "SD カードを開きません：NetGD ではありません（52 00）" },
    { "ARM refused: no answer to 52 00", "SD カードを開きません：52 00 に答えがありません" },
    { "Back to the DC Toolbox: looking for its folder ...", "DC TOOLBOX に戻ります：フォルダを探しています…" },
    { "Back to the DC Toolbox (*) ...", "DC TOOLBOX（*）に戻ります…" },
    { "Back refused: the PC is still busy, try again", "戻れません：PC がまだ使っています。もう一度どうぞ" },
    { "Back refused: the SD card is busy, try again", "戻れません：SD カードが使用中です。もう一度どうぞ" },
    { "Back failed (52 82 * refused): press RESET", "戻れませんでした（52 82 * を断られました）。RESET を押してください" },
    { "dcload mode: no back here (PC: netgd end --exit)", "dcload で起動：ここからは戻れません（PC で netgd end --exit）" },
    { "Back refused: answer the question (A / B) first", "戻れません：先に質問に答えてください（A / B）" },
    { "Back refused: an SD job or VMU write is running", "戻れません：SD の処理か VMU の書き込みの途中です" },
    { "Back refused: SD written, press RESET instead", "戻れません：SD に書き込んだので RESET を押してください" },
    { "Back: already on the way", "戻る途中です" },
    { "Network is off: press RESET", "ネットワークは止まっています。RESET を押してください" },
    { "Back refused: no NetGD answer to 52 00", "戻れません：52 00 に NetGD の答えがありません" },
    { "Back refused: GDEMU * is not NetGD", "戻れません：GDEMU * は NetGD ではありません" },
    { "Back failed: *", "戻れませんでした：*" },
    { "Back refused", "戻れません" },
    /* the network bring-up (nm_net_error, ../netgd-menu/src/nm_netup.h) */
    { "BBA not found", "BBA が見つかりません" },
    { "No IP address", "IP アドレスがありません" },
    { "No link: check the cable and restart the console", "リンクがありません。ケーブルを確かめて本体を再起動してください" },
    { "No network link: check the cable (Y: try again)", "リンクがありません。ケーブルを確かめてください" },
    { "Network was stopped: restart the console", "ネットワークは止めました。本体を再起動してください" },
    /* the session row */
    { "idle", "未使用" },
    { "armed", "使用中" },
    { "lost", "切れました" },
    { "ended", "終了" },
    { "ARMED (*s left)", "使用中（残り * 秒）" },
    { "(none yet)", "（まだありません）" },
    { "VMU: none", "VMU：なし" },
    { "VMU: *", "VMU：*" },
    /* the state row (14) */
    { "Network off after a failed back: press RESET", "戻れずネットワークを止めました。RESET を押してください" },
    { "RESET the Dreamcast now (NetGD reads the card)", "Dreamcast をリセットしてください（NetGD がカードを読み直します）" },
    { "no back here (NetGD not found): RESET to leave", "ここからは戻れません（NetGD がありません）。RESET で終わります" },
    { "dcload: 'netgd end --exit' on the PC ends it", "dcload：PC で netgd end --exit を実行すると終わります" },
    /* the end-of-session notice */
    { "SD session ended. The card was written:", "SD のセッションを終えました。カードに書き込みました：" },
    { "SD session LOST (*) after writing.", "書き込みの後で SD のセッションが切れました（*）。" },
    { "NetGD shows the new files only after a reset.", "NetGD はリセットするまで新しいファイルを見せません。" },
    { "Press RESET or power off/on, then pick the game.", "RESET を押すか電源を入れ直してから、ゲームを選んでください。" },
    { "PC: *", "PC：*" },                       /* "PC: x  (hold X 2 s: release)": two pieces (two blanks) */
    { "(hold X 2 s: release)", "（X を 2 秒押し続けると解放）" },
};

static const ui_tr_t REPL[] = {
    { "(!=cannot be read)", "（! は読めない VMU）" },
};

#define NTR(t) (sizeof(t) / sizeof((t)[0]))

void mgr_view_tr(const char *en, char *out, size_t n)
{
    char a[256];
    if (!ui_tr_line(TR, NTR(TR), en, a, sizeof a)) mgr_vmul_view_tr(en, a, sizeof a);   /* its notes (mgr_vmul_view.c) */
    ui_tr_replace(REPL, NTR(REPL), a, out, n);
}

/* the text after a prefix ("" when the row does not start with it) */
static const char *after(const char *row, const char *prefix)
{
    size_t l = strlen(prefix);
    return strncmp(row, prefix, l) ? NULL : row + l;
}

static void header(ui_view_t *v, const mgr_view_in_t *in)
{
    char right[64];
    const char *mode = strstr(in->rows[0], "(dcload)") ? "dcload" : strstr(in->rows[0], "(standalone)") ? UI_L("単体で起動", "standalone") : "";
    ui_add_rect(v, UI_MX, 31, 8, 26, 4, UI_C_ACCENT);
    ui_add_text(v, UI_F_TITLE, 52, UI_HEAD_Y, 400, 36, UI_C_WHITE, UI_AL_LEFT, UI_L(UI_T("SD / VMU マネージャー"), "SD / VMU Manager"));
    snprintf(right, sizeof right, "%s%s%s", mode, mode[0] ? "  ·  " : "", "v" MGR_VERSION);
    ui_add_text(v, UI_F_SMALL, 400, UI_HEAD_Y + 2, UI_W - UI_MX - 400, 34, UI_C_DIM, UI_AL_RIGHT, right);
}

/* the heartbeat line (row MGR_HB_ROW once the network is up) in its box; nothing when another thread paints it */
static void hb_line(const mgr_view_in_t *in, ui_view_t *v)
{
    if (!in->hb_on || in->hb_external || !in->rows[MGR_HB_ROW][0]) return;
    ui_add_text(v, UI_F_SMALL, MGR_VIEW_HB_X, MGR_VIEW_HB_Y, MGR_VIEW_HB_W, MGR_VIEW_HB_H, UI_C_FAINT, UI_AL_LEFT, in->rows[MGR_HB_ROW]);
}

static void banner_view(const mgr_view_in_t *in, ui_view_t *v)
{
    int y = 40;
    ui_view_begin(v, UI_BG_ALERT);
    for (int i = 0; i < 2; i++, y += 50)
        ui_add_text(v, UI_F_BIG, UI_MX, y, UI_W - 2 * UI_MX, 50, UI_RGB(255, 230, 90), UI_AL_CENTER, in->big[i]);
    if (in->jp && ui_lang == UI_LANG_JA) ui_add_text(v, UI_F_TITLE, UI_MX, y + 8, UI_W - 2 * UI_MX, 40, UI_C_WHITE, UI_AL_CENTER, UI_T("Dreamcast をリセットしてください"));
    y += 64;
    ui_add_rect(v, UI_MX, y, UI_W - 2 * UI_MX, 5 * 30 + 20, 16, UI_C_ALERT);
    y += 10;
    for (int i = 0; i < 5; i++, y += 30) {
        char ja[256];
        mgr_view_tr(in->small[i], ja, sizeof ja);
        ui_add_text(v, UI_F_BODY, UI_MX + 20, y, UI_W - 2 * UI_MX - 40, 30, UI_C_WHITE, UI_AL_LEFT, ja);
    }
    hb_line(in, v);
}

typedef struct { const char *key; char label[96]; } hint_t;

void mgr_view_build(const mgr_view_in_t *in, ui_view_t *v)
{
    char ja[256], url[64];
    const char *p;
    hint_t h[3];
    int nh = 0, y, approval = in->rows[7][0] != 0, x, ch, rx;
    if (in->banner) { banner_view(in, v); return; }
    if (mgr_vmul_view(in, v)) return;           /* the local VMU backup screen (mgr_vmul_view.c) */
    ui_view_begin(v, UI_BG_NAVY);
    header(v, in);

    /* the card: the address to open on the PC (row 1), the owning PC (2), the SD session (3) and, the whole width, the last
       request (4: method, path and HTTP status).  With a question on the screen it is drawn shorter (no label line), so
       that the question, the notes and the logs fit above the status line. */
    ch = approval ? 80 : 112;
    ui_add_rect(v, UI_MX, UI_BODY_Y, UI_W - 2 * UI_MX, ch, 16, UI_C_PANEL);
    y = UI_BODY_Y + (approval ? 2 : 26);
    if (!approval) ui_add_text(v, UI_F_SMALL, UI_MX + 20, UI_BODY_Y + 6, 300, 20, UI_C_DIM, UI_AL_LEFT, UI_L("PC のブラウザーで開くアドレス", "Open this address in a browser on the PC"));
    snprintf(url, sizeof url, "%s", in->rows[1]);
    {
        char *gap = strstr(url, "   ");
        const char *mac = "";
        if (gap) { *gap = 0; mac = gap + 1; while (*mac == ' ') mac++; }
        ui_add_text(v, UI_F_TITLE, UI_MX + 20, y, 330, 34, UI_C_WHITE, UI_AL_LEFT, url);
        if (mac[0]) {
            char m[48];
            snprintf(m, sizeof m, "MAC %s", mac);
            ui_add_text(v, UI_F_SMALL, UI_MX + 20, y + 34, 300, 18, UI_C_DIM, UI_AL_LEFT, m);
        }
    }
    x = UI_MX + 350;
    rx = UI_W - UI_MX - 20 - x - 50;
    ui_add_text(v, UI_F_SMALL, x, UI_BODY_Y + (approval ? 6 : 12), 60, 24, UI_C_DIM, UI_AL_LEFT, "PC");
    p = after(in->rows[2], "PC: ");
    mgr_view_tr(p ? p : in->rows[2], ja, sizeof ja);
    ui_add_text(v, UI_F_BODY, x + 50, UI_BODY_Y + (approval ? 6 : 12), rx, 24, UI_C_INK, UI_AL_LEFT, ja);
    ui_add_text(v, UI_F_SMALL, x, UI_BODY_Y + (approval ? 30 : 40), 60, 24, UI_C_DIM, UI_AL_LEFT, "SD");
    p = after(in->rows[3], "SD session: ");
    mgr_view_tr(p ? p : in->rows[3], ja, sizeof ja);
    ui_add_text(v, UI_F_BODY, x + 50, UI_BODY_Y + (approval ? 30 : 40), rx, 24,
                p && !strncmp(p, "ARMED", 5) ? UI_C_OK : p && (!strcmp(p, "lost") || !strcmp(p, "ended")) ? UI_C_WARN : UI_C_INK, UI_AL_LEFT, ja);
    ui_add_text(v, UI_F_SMALL, UI_MX + 20, UI_BODY_Y + ch - 24, 50, 20, UI_C_DIM, UI_AL_LEFT, UI_L("要求", "Last"));
    p = after(in->rows[4], "last: ");
    ui_add_text(v, UI_F_SMALL, UI_MX + 70, UI_BODY_Y + ch - 24, UI_W - 2 * UI_MX - 90, 20, UI_C_INK, UI_AL_LEFT, p ? p : in->rows[4]);
    y = UI_BODY_Y + ch + 6;

    /* The approval question (rows 7..10; the whole question from mgr_plat_prompt): A approves, B denies, no answer denies.
       What A approves is shown whole and in order: broken between any characters (a long name without blanks is not cut or
       reordered) in a box that holds the longest question (MGR_PROMPT_LEN - 1 bytes) in the widest character, never "...". */
    if (approval) {
        unsigned left = 0;
        char head[96], q[MGR_PROMPT_LEN + MGR_UI_COLS];
        const int qw = UI_W - 2 * UI_MX - 40, lh = 19;
        int lines = ((MGR_PROMPT_LEN - 1) * ui_max_advance(UI_F_BODY) + qw - 1) / qw, bh;
        if (in->prompt[0]) snprintf(q, sizeof q, "%s", in->prompt);
        else snprintf(q, sizeof q, "%s%s", in->rows[8], in->rows[9]);          /* no whole question given: the rows */
        bh = 4 + 24 + lines * lh + 2 + 22 + 4;
        ui_add_rect(v, UI_MX, y, UI_W - 2 * UI_MX, bh, 16, UI_C_ALERT);
        ui_add_rect(v, UI_MX, y, 6, bh, 3, UI_C_ACCENT);
        if (sscanf(in->rows[7], "APPROVAL NEEDED (%u s left):", &left) == 1) snprintf(head, sizeof head, UI_L("承認が必要です（残り %u 秒）", "Approval needed (%u s left)"), left);
        else snprintf(head, sizeof head, "%s", in->rows[7]);
        ui_add_text(v, UI_F_LISTB, UI_MX + 20, y + 4, UI_W - 2 * UI_MX - 40, 24, UI_C_WARN, UI_AL_LEFT, head);
        ui_add_wrap_chars(v, UI_F_BODY, UI_MX + 20, y + 28, qw, lines * lh, lh, UI_C_WHITE, q);
        if (strstr(in->rows[10], "A: approve")) {
            int hx = ui_add_hint(v, UI_MX + 20, y + 30 + lines * lh, "A", UI_L("許可", "Approve"), UI_C_WHITE);
            hx = ui_add_hint(v, hx, y + 30 + lines * lh, "B", UI_L("拒否", "Deny"), UI_C_WHITE);
            ui_add_text(v, UI_F_SMALL, hx, y + 30 + lines * lh, UI_W - UI_MX - 20 - hx, 22, UI_C_HINT, UI_AL_LEFT, UI_L("答えないと拒否になります", "No answer denies"));
        } else ui_add_text(v, UI_F_SMALL, UI_MX + 20, y + 30 + lines * lh, UI_W - 2 * UI_MX - 40, 22, UI_C_HINT, UI_AL_LEFT, in->rows[10]);
        y += bh + 4;
    }

    /* notes: the status message (5) and the G1 diagnostics (6, 11) */
    {
        static const int rows[3] = { 5, 6, 11 };
        int nlh = approval ? 19 : 24;
        for (int k = 0; k < 3; k++) {
            const char *t = in->rows[rows[k]];
            if (!t[0]) continue;
            mgr_view_tr(t, ja, sizeof ja);
            ui_add_rect(v, UI_MX, y + nlh / 2 - 6, 4, 12, 2, k ? UI_C_DIM : UI_C_ACCENT);
            ui_add_text(v, k ? UI_F_SMALL : UI_F_BODY, UI_MX + 12, y, UI_W - 2 * UI_MX - 12, nlh, k ? UI_C_DIM : UI_C_INK, UI_AL_LEFT, ja);
            y += nlh;
        }
    }
    /* the logs: the network bring-up (15..17), later the last network line (16) and the VMUs (17).  Bottom-aligned in
       the body; with a question on the screen they share one line, so that nothing reaches the status line. */
    {
        int first = in->hb_on ? 16 : 15, ly;
        if (approval) {
            char line[3 * (MGR_UI_COLS + 4)] = "";
            for (int r = first; r < MGR_VIEW_ROWS; r++) {
                if (!in->rows[r][0]) continue;
                mgr_view_tr(in->rows[r], ja, sizeof ja);
                snprintf(line + strlen(line), sizeof line - strlen(line), "%s%s", line[0] ? "   " : "", ja);
            }
            ly = y > UI_BODY_END - 18 ? y : UI_BODY_END - 18;
            ui_add_text(v, UI_F_SMALL, UI_MX, ly, UI_W - 2 * UI_MX, 18, UI_C_DIM, UI_AL_LEFT, line);
        } else {
            ly = UI_BODY_END - (18 - first) * 18;
            if (ly < y + 2) ly = y + 2;
            for (int r = first; r < MGR_VIEW_ROWS; r++, ly += 18) {
                if (!in->rows[r][0]) continue;
                mgr_view_tr(in->rows[r], ja, sizeof ja);
                ui_add_text(v, UI_F_SMALL, UI_MX, ly, UI_W - 2 * UI_MX, 18, r == 17 && in->hb_on ? UI_C_INK : UI_C_DIM, UI_AL_LEFT, ja);
            }
        }
    }

    /* the hints in pad order: START "allow all" (row 12), X held (13), Y held (14, when "back" is offered) */
    if ((p = after(in->rows[12], "START: allow all this boot ")) != NULL) {
        h[nh].key = "START";
        snprintf(h[nh].label, sizeof h[nh].label, UI_L("すべて許可：%s", "Allow all: %s"),
                 strstr(p, "ON") ? UI_L("オン", "on") : UI_L("オフ", "off"));
        nh++;
    }
    if (!strncmp(in->rows[13], "hold X 2 s: ", 12)) {
        h[nh].key = "X";
        snprintf(h[nh].label, sizeof h[nh].label, "%s", UI_L("2 秒長押しで PC を解放", "Hold 2 s: release the PC"));
        nh++;
    }
    /* the state row (14): the Y hint, or a note in the status line */
    p = in->rows[14];
    if (!strncmp(p, "hold Y 1 s: ", 12)) {
        h[nh].key = "Y";
        snprintf(h[nh].label, sizeof h[nh].label, "%s", UI_L("1 秒長押しでメニューに戻る", "Hold 1 s: back to the menu"));
        nh++;
    } else if (p[0]) {
        int warn = strstr(p, "RESET") != NULL;
        mgr_view_tr(p, ja, sizeof ja);
        if (warn) ui_add_rect(v, UI_MX, UI_STATUS_Y + 5, 4, 14, 2, UI_C_WARN);
        ui_add_text(v, UI_F_BODY, warn ? UI_MX + 12 : UI_MX, UI_STATUS_Y, UI_W - 2 * UI_MX - 12, 24, warn ? UI_C_WARN : UI_C_DIM, UI_AL_LEFT, ja);
    }
    ui_add_rect(v, UI_MX, UI_RULE_Y, UI_W - 2 * UI_MX, 1, 0, UI_C_RULE);
    {
        int font = UI_F_BODY, w = 0;                /* one row (the next one is the heartbeat's): smaller when it must */
        for (int i = 0; i < nh; i++) w += ui_hint_width(h[i].key, h[i].label, UI_F_BODY);
        if (w - 18 > UI_W - 2 * UI_MX) font = UI_F_SMALL;
        x = UI_MX;
        for (int i = 0; i < nh; i++) x = ui_add_hint_font(v, x, UI_HINT_Y, h[i].key, h[i].label, UI_C_HINT, font);
    }
    if (!approval) mgr_vmul_main_hint(in, v);   /* DOWN: the VMU backup screen (mgr_vmul_view.c) */
    hb_line(in, v);
}
