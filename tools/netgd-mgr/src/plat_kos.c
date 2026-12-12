/* KOS platform glue: time, console, sockets, dcload /pc/ (off), screen (the new look: mgr_view.c + tools/netgd-ui), pad,
   FatFs clock, the exit to dcload. */
#include <stdio.h>
#include <stdlib.h>
#include <stdarg.h>
#include <string.h>
#include <time.h>
#include <fcntl.h>
#include <unistd.h>
#include <errno.h>
#include <kos.h>
#include <sys/socket.h>
#include <netinet/in.h>
#include <arpa/inet.h>
#include <dc/video.h>
#include <dc/maple.h>
#include <dc/maple/controller.h>
#include <dc/flashrom.h>
#include "ui_tr.h"
#include "mgr_plat.h"
#include "ng_btnguard.h"
#include "nm_net.h"                     /* ../netgd-menu: NM_NET_RCVBUF_DEFAULT, nm_net_shutdown */
#include "ff.h"
#include "mgr.h"
#include "mgr_view.h"
#include "ui.h"

uint32_t mgr_ms(void) { return (uint32_t)timer_ms_gettime64(); }
void mgr_sleep_ms(uint32_t ms) { thd_sleep((int)ms); }

void mgr_log(const char *fmt, ...)
{
    char line[200];
    va_list ap;
    va_start(ap, fmt);
    vsnprintf(line, sizeof line, fmt, ap);
    va_end(ap);
    printf("%s\n", line);                       /* one dcload console call per line */
    fflush(stdout);
}

/* ------------------------------------------------------------------ sockets */

static void set_nonblock(int fd)
{
    int fl = fcntl(fd, F_GETFL, 0);
    if (fl >= 0) fcntl(fd, F_SETFL, fl | O_NONBLOCK);
}

int mgr_sock_listen(int port)
{
    struct sockaddr_in a;
    int s = socket(PF_INET, SOCK_STREAM, 0);
    uint32_t rb = NM_NET_RCVBUF_DEFAULT;
    if (s < 0) return -1;
    /* BEFORE bind/listen: the accepted sockets inherit it; set later the window stays at the KOS default 8 KiB and a
       16 KiB piece does not fit (netgd-menu R175/R178).  KOS 2.3 never frees a listener's receive buffer, so the
       listener is made once (mgr_http_run) and never closed. */
    if (setsockopt(s, SOL_SOCKET, SO_RCVBUF, &rb, sizeof rb) != 0) mgr_log("netgd-mgr: SO_RCVBUF %u refused", (unsigned)rb);
    memset(&a, 0, sizeof a);
    a.sin_family = AF_INET;
    a.sin_port = htons((uint16_t)port);
    a.sin_addr.s_addr = htonl(INADDR_ANY);
    if (bind(s, (struct sockaddr *)&a, sizeof a) < 0 || listen(s, 4) < 0) { close(s); return -1; }
    set_nonblock(s);                            /* the accept loop sleeps between looks (mgr_http_run) */
    return s;
}

int mgr_sock_accept(int ls, char *peer, size_t n)
{
    struct sockaddr_in p;
    socklen_t pl = sizeof p;
    int c = accept(ls, (struct sockaddr *)&p, &pl);
    if (c >= 0) {
        const uint8_t *b = (const uint8_t *)&p.sin_addr.s_addr;
        snprintf(peer, n, "%d.%d.%d.%d", b[0], b[1], b[2], b[3]);
        set_nonblock(c);
    }
    return c;
}

/* KOS TCP has no SO_RCVTIMEO / SO_SNDTIMEO, and its poll() can deadlock the receive thread (mgr_plat.h): non-blocking
   calls and a 1 ms sleep, as netgd-menu's nm_net_recv_all (about 2 MB/s on hardware, R178) */
int mgr_sock_recv(int fd, void *buf, int n, uint32_t ms)
{
    uint32_t t0 = mgr_ms();
    for (;;) {
        int r = (int)recv(fd, buf, (size_t)n, 0);
        if (r >= 0) return r;
        if (errno != EAGAIN && errno != EWOULDBLOCK) return -1;
        if (mgr_ms() - t0 >= ms) return MGR_SOCK_TIMEOUT;
        thd_sleep(1);
    }
}

int mgr_sock_send(int fd, const void *buf, int n, uint32_t ms)
{
    uint32_t t0 = mgr_ms();
    for (;;) {
        int r = (int)send(fd, buf, (size_t)n, 0);
        if (r > 0) return r;
        if (r == 0 || (errno != EAGAIN && errno != EWOULDBLOCK)) return -1;
        if (mgr_ms() - t0 >= ms) return -1;     /* the PC does not read */
        thd_sleep(1);
    }
}

void mgr_sock_close(int fd) { close(fd); }

/* ------------------------------------------------------------------ /pc/
   Never used on the KOS build (g_mgr.pc_sources = 0, main_kos.c): KOS networking owns the BBA, and dcload's /pc/
   syscalls (or fs_dclsocket's /pc/ over the KOS stack, untried) would share it.  Refused here as well. */

int mgr_pc_open(const char *pcpath) { (void)pcpath; return -1; }
int32_t mgr_pc_read(int fd, void *buf, uint32_t n) { return (int32_t)read(fd, buf, n); }
int mgr_pc_seek(int fd, uint32_t off) { return lseek(fd, (off_t)off, SEEK_SET) == (off_t)off ? 0 : -1; }
void mgr_pc_close(int fd) { close(fd); }

/* ------------------------------------------------------------------ screen + pad
   The BIOS font lives in the boot ROM, on the G1 bus with the drive's ATA registers (NetGD).  Drawing straight from it
   read the ROM from the screen thread in the middle of the handlers' PIO transfers and the firmware commands, and
   e9eaaac8 found that the bus-protection read-through must not be interleaved with ROM reads; the old screen therefore
   copied the font to RAM at start-up.  The screen now draws from tools/netgd-ui's font atlas, which is in RAM from the
   start: nothing here reads the boot ROM at all (only fw_bus_enable does).
   The rows mgr_ui_render draws are kept (mgr_plat_draw, mgr_plat_banner) and mgr_plat_present lays them out in the new
   look (src/mgr_view.c) and presents the view: only the rectangles that changed are repainted, into a RAM back buffer,
   and only those are copied to the frame buffer.  All of that runs on the UI thread (mgr_ui_render: main_kos.c's loop,
   the bring-up log, mgr_back_run).  The heartbeat thread paints its own line (mgr_plat_draw_hb) into a box that no view
   element touches, with ui_paint_line: no lock, no shared state but the back buffer inside that box. */

static char s_rows[MGR_VIEW_ROWS][MGR_UI_COLS + 1];
static char s_prompt[MGR_PROMPT_LEN];
static int s_banner, s_banner_jp;
static char s_big[2][24], s_small[5][MGR_UI_COLS + 1];
static uint16_t s_fb[UI_W * UI_H] __attribute__((aligned(32)));        /* 600 KiB */
static ui_ctx_t s_ui;
static ui_view_t s_view;
static volatile int s_ready, s_bg;

static void flush(void *c, const uint16_t *src, int x, int y, int w, int h)
{
    (void)c;
    for (int r = y; r < y + h; r++) memcpy(vram_s + r * UI_W + x, src + r * UI_W + x, (size_t)w * 2);
}

/* The screens' language from the console's setting (flash ROM syscfg, a BIOS syscall): English unless it says Japanese, and
   English when it cannot be read.  Once, from main, while it is the only thread (after the G1 check). */
void mgr_plat_lang_init(void)
{
    flashrom_syscfg_t sc;
    ui_lang = flashrom_get_syscfg(&sc) >= 0 && sc.language == FLASHROM_LANG_JAPANESE ? UI_LANG_JA : UI_LANG_EN;
}

void mgr_plat_font_init(void)
{
    if (s_ready) return;
    ui_init(&s_ui, s_fb, flush, NULL);
    s_ready = 1;
}

/* a row as the 50 columns the old screen showed (the tests keep every row within MGR_UI_COLS) */
void mgr_plat_draw(int row, const char *text)
{
    if (row < 0 || row >= MGR_VIEW_ROWS) return;
    snprintf(s_rows[row], sizeof s_rows[row], "%s", text ? text : "");
}

int mgr_plat_rows(void) { return MGR_VIEW_ROWS; }

void mgr_plat_prompt(const char *prompt) { snprintf(s_prompt, sizeof s_prompt, "%s", prompt ? prompt : ""); }

void mgr_plat_banner(int on, const char *big0, const char *big1, const char *const small[5], int jp)
{
    s_banner = on;
    if (!on) return;
    s_banner_jp = jp;
    snprintf(s_big[0], sizeof s_big[0], "%s", big0 ? big0 : "");
    snprintf(s_big[1], sizeof s_big[1], "%s", big1 ? big1 : "");
    for (int i = 0; i < 5; i++) snprintf(s_small[i], sizeof s_small[i], "%s", small && small[i] ? small[i] : "");
}

void mgr_plat_present(void)
{
    static mgr_view_in_t in;
    if (!s_ready) return;
    memcpy(in.rows, s_rows, sizeof in.rows);
    memcpy(in.prompt, s_prompt, sizeof in.prompt);
    in.banner = s_banner;
    in.jp = s_banner_jp;
    memcpy(in.big, s_big, sizeof in.big);
    memcpy(in.small, s_small, sizeof in.small);
    in.hb_on = g_hb_on;
    in.hb_external = 1;
    mgr_view_build(&in, &s_view);
    s_bg = s_view.bg;
    ui_present(&s_ui, &s_view);
}

void mgr_plat_draw_hb(const char *line)
{
    if (!s_ready) return;
    ui_paint_line(&s_ui, s_bg, MGR_VIEW_HB_X, MGR_VIEW_HB_Y, MGR_VIEW_HB_W, MGR_VIEW_HB_H, UI_F_SMALL, UI_C_FAINT, line);
}

uint32_t mgr_plat_pad(uint32_t *buttons, int *odd)
{
    maple_device_t *cont = maple_enum_type(0, MAPLE_FUNC_CONTROLLER);
    cont_state_t *st = cont ? (cont_state_t *)maple_dev_status(cont) : NULL;
    *buttons = 0;
    *odd = 0;
    if (!st) return 0;
    *odd = ng_pad_implausible(st->buttons, CONT_DPAD_UP, CONT_DPAD_DOWN, CONT_DPAD_LEFT, CONT_DPAD_RIGHT,
                              CONT_A | CONT_B | CONT_X | CONT_Y | CONT_START);
    if (st->buttons & CONT_A) *buttons |= MGR_BTN_A;
    if (st->buttons & CONT_B) *buttons |= MGR_BTN_B;
    if (st->buttons & CONT_START) *buttons |= MGR_BTN_START;
    if (st->buttons & CONT_X) *buttons |= MGR_BTN_X;
    if (st->buttons & CONT_Y) *buttons |= MGR_BTN_Y;
    if (st->buttons & CONT_DPAD_UP) *buttons |= MGR_BTN_UP;
    if (st->buttons & CONT_DPAD_DOWN) *buttons |= MGR_BTN_DOWN;
    if (st->buttons & CONT_DPAD_LEFT) *buttons |= MGR_BTN_LEFT;
    if (st->buttons & CONT_DPAD_RIGHT) *buttons |= MGR_BTN_RIGHT;
    return (uint32_t)cont->port * MAPLE_UNIT_COUNT + (uint32_t)cont->unit + 1u;
}

/* back to dc-tool-ip: the response has been sent; give it a moment on the wire, then nm_net_shutdown sends dcload's
   DC00 (fs_dclsocket, started only for this) and stops the KOS network, as netgd-t2 does */
void mgr_plat_exit(void)
{
    thd_sleep(300);
    nm_net_shutdown();
    exit(0);
}

/* "back" (mgr_back.c), right after the GOOD `52 82 n` and mgr_plat_back_irqoff: the restart, as the DC TOOLBOX build of
   netgd-menu now launches by default (nm_plat_handoff NM_HANDOFF_REBOOT).  Its only caller is mgr_back_run.  Not arch_menu
   any more: that is a reset only under GDmenu's boot (its vector hook, R242/R243); with the Toolbox as the power-on menu
   (GDEMU.ini reset_goto = its folder) it stayed in the stock BIOS menu (LOG R270 B-2, B-5), while arch_reboot from the
   Toolbox started the mounted game (R270 B-3).  rstgrace keeps the reset's first DC_RSTn from going to reset_goto, and
   the BIOS boots the disc mounted now.  No delay before it: rstgrace's window is 8 s from the GOOD.
   KOS 9ba0350f arch_reboot (kernel/arch/dreamcast/kernel/init.c): dbglog, irq_disable, then a jump to 0xA0000000 (P2,
   the BIOS reset entry).  Like arch_menu (dbglog, then syscall_system_bios_menu through 0x8C0000E0) it runs no
   arch_shutdown / atexit / dtors and stops nothing (no wdt_disable, ubc_shutdown, maple_dma_stop, PVR or SPU reset as
   arch_abort does), so the preparation stays as it was: the network in mgr_plat_back_netdown, the interrupts and a
   maple DMA in flight in mgr_plat_back_irqoff.  What differs: the jump target, and a second irq_disable (no effect).
   Unverified on hardware for "back" (only netgd-menu's launch with the restart was seen, R270 B-3). */
void mgr_plat_back_reboot(void)
{
    arch_reboot();
}

/* Before `52 82`: the network as netgd-menu's tool teardown and mgr_plat_exit give it back (nm_net_shutdown: client,
   listener, fs_dclsocket if up, then KOS net_shutdown - kernel/net/net_core.c: net_thd_kill, the TCP/UDP/socket layers,
   then per netif if_stop + if_shutdown = broadband_adapter.c bba_if_stop (the RX thread joined) and bba_hw_shutdown
   (RT_RXCONFIG = 0: the receiver off, the ASIC_EVT_EXP_PCI G2 interrupt disabled and its handler removed)).  The HTTP
   handlers have ended their connections already (mgr_http_quiesce): none is inside a socket call meanwhile.
   When the bring-up failed (main_kos.c's no-network loop) nm_net_shutdown does not call net_shutdown (net_kos.c: only
   when up), and that is right: the only failure after the BBA was touched is net_init's -1, and KOS's net_dev_init
   (kernel/net/net_core.c) then calls if_shutdown itself = bba_hw_shutdown (receiver off, the G2 interrupt disabled and
   its handler removed) and returns before net_thd_init and the socket layers.  Left over is bba_if_start's RX thread
   blocked on its semaphore (if_stop is not called for a netif that never ran), with nothing to wake it; interrupts go
   off before the reboot anyway (mgr_plat_back_irqoff).  No BBA / no address / no net_init: nothing was started.
   main_kos.c's loop runs only once the bring-up is final (net_init returned): never under a running net_init. */
void mgr_plat_back_netdown(void)
{
    nm_net_shutdown();
}

/* Right after the GOOD `52 82`, right before the reboot (mgr_plat_back_reboot: arch_reboot).  Kept from the arch_menu
   days: KOS 9ba0350f arch_menu (kernel/arch/dreamcast/kernel/init.c) is only syscall_system_bios_menu
   (hardware/syscalls.c: a jump through the BIOS system vector at 0x8C0000E0) - no irq_disable - so KOS's timer, vblank
   (maple) and other interrupts could be taken on KOS's VBR while the BIOS (or GDmenu's hook, R242) takes the machine
   over.  arch_reboot does irq_disable itself (twice now, harmless); arch_abort and arch_shutdown (arch_auto_shutdown) as
   well.  The maple wait below is what arch_reboot does not do.  Only the interrupts go off here, nothing is shut down.
   A maple DMA already started (maple_dma_in_progress, hardware/maple/maple_utils.c) is left to finish: no new one
   starts without the vblank interrupt, and stopping one in the middle (maple_dma_stop) is what arch_abort does in a
   panic, not needed here.  The wait is bounded. */
void mgr_plat_back_irqoff(void)
{
    irq_disable();
    for (int i = 0; i < 2000000 && maple_dma_in_progress(); i++) {}
}

/* FatFs clock (FF_FS_NORTC = 0) */
DWORD get_fattime(void)
{
    time_t t = time(NULL);
    struct tm *tm = localtime(&t);
    if (!tm || tm->tm_year < 80) return ((DWORD)(2025 - 1980) << 25) | (1u << 21) | (1u << 16);
    return ((DWORD)(tm->tm_year - 80) << 25) | ((DWORD)(tm->tm_mon + 1) << 21) | ((DWORD)tm->tm_mday << 16) |
           ((DWORD)tm->tm_hour << 11) | ((DWORD)tm->tm_min << 5) | ((DWORD)tm->tm_sec >> 1);
}
