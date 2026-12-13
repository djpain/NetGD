"""The local VMU backup screen of netgd-mgr (src/mgr_vmul.c, LOG R276) on the host build: backups to /NETGD/VMU and
restores from it with the pad alone, driven through /api/test/vmul (the pad, faults, the VMUs' images) against the NetGD
b4 model.  A fresh card and server for every test; the card passes an independent FAT check after each.

    python test/test_vmul.py                       (after: make -f Makefile.host)
    NETGD_VMU_SHOTS=<dir> python test/test_vmul.py the screens as PNG files too (Pillow), e.g. H:/DC/netgd-design/shots/vmu
"""
import os
import shutil
import subprocess
import sys
import tempfile
import time
import unittest
from urllib.parse import quote

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)
from test_http import EXE, REPO, GAME, MANAGER, Srv, free_port, manifest, pattern   # noqa: E402

sys.path.insert(0, os.path.join(REPO, "tools", "netgd-recv", "test"))
import fatcheck   # noqa: E402

SHOTS = os.environ.get("NETGD_VMU_SHOTS", "")
IMG = 131072
DIR = "/NETGD/VMU"


class Card(object):
    """a card image (and the server on it)"""

    def __init__(self, test, extra=None, mode="standalone", stock=False, mib=96, cluster=1024):
        self.tmp = tempfile.mkdtemp(prefix="netgd_vmul_")
        test.addCleanup(shutil.rmtree, self.tmp, True)
        folders = {"01": {"gdmenu.cdi": GAME}, "03": {"netgd-mgr.cdi": MANAGER, "NETGD-MGR.TAG": b"tag\r\n"},
                   "05": {"game.cdi": GAME}}
        folders.update(extra or {})
        card = os.path.join(self.tmp, "card")
        for name, files in folders.items():
            os.makedirs(os.path.join(card, name.replace("/", os.sep)), exist_ok=True)
            for fn, data in files.items():
                with open(os.path.join(card, name.replace("/", os.sep), fn), "wb") as f:
                    f.write(data)
        self.img = os.path.join(self.tmp, "sd.img")
        subprocess.check_call([EXE, "mkimage", self.img, str(mib), str(cluster)], stdout=subprocess.DEVNULL)
        subprocess.check_call([EXE, "import", self.img, card], stdout=subprocess.DEVNULL)
        self.mode, self.stock, self.proc = mode, stock, None
        test.addCleanup(self.stop)

    def start(self):
        self.port = free_port()
        self.log = open(os.path.join(self.tmp, "server.log"), "a")
        self.proc = subprocess.Popen([EXE, "serve", self.img, "--port", str(self.port), "--mode", self.mode,
                                      "--keepalive-ms", "200", "--quiet"] + (["--stock"] if self.stock else []),
                                     stdout=self.log, stderr=subprocess.STDOUT)
        s = Srv(self.port)
        for _ in range(200):
            try:
                s.req("GET", "/api/info")
                return s
            except OSError:
                time.sleep(0.05)
        raise AssertionError("server did not start")

    def stop(self):
        if self.proc:
            self.proc.kill()
            self.proc.wait()
            self.log.close()
            self.proc = None


class VmulBase(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        if not os.path.exists(EXE):
            raise unittest.SkipTest("build the host server first: make -f Makefile.host")

    def setUp(self):
        self.cards = []

    def card(self, **kw):
        c = Card(self, **kw)
        self.cards.append(c)
        return c

    def tearDown(self):
        for c in self.cards:
            c.stop()
            if getattr(c, "damaged", False):        # writes were dropped on purpose (a card error)
                continue
            fc = fatcheck.Fat32(c.img)
            self.assertEqual(fc.errors, [], "FAT check after %s" % self.id())
            self.assertEqual(fc.fat_mismatch(), 0, "FAT copies differ after %s" % self.id())
            self.assertEqual(fc.lost_clusters(), 0, "lost clusters after %s" % self.id())

    # ------------------------------------------------------------ helpers

    def vl(self, s, op, body=None, **q):
        qs = "".join("&%s=%s" % (k, quote(str(v))) for k, v in q.items())
        st, b = s.req("PUT" if body is not None else "GET", "/api/test/vmul?op=" + op + qs, body)
        self.assertEqual(st, 200, b)
        self.assertEqual(b["overflow"], 0, b["overflow_text"])
        return b

    def key(self, s, k):
        return self.vl(s, "key", b=k)

    def hold(self, s, k="A", ms=2000, keep=False):
        return self.vl(s, "hold", b=k, ms=ms, **({"keep": 1} if keep else {}))

    def vmu(self, s, slot="a1"):
        st, data, h = s.req("GET", "/api/test/vmul?op=vmu_get&slot=" + slot, raw=True)
        self.assertEqual(st, 200)
        self.assertEqual(len(data), IMG)
        return data

    def vmu_files(self, s, slot, names, seed=1):
        """a formatted VMU in slot holding these files (through the API, START = allow all)"""
        s.req("POST", "/api/test/vmu?slot=" + slot)
        s.req("POST", "/api/test/button?b=START")
        for i, n in enumerate(names):
            st, body, h = s.req("GET", "/api/vmu/" + slot, raw=True)
            st, r = s.req("PUT", "/api/vmu/%s/file/%s?fmt=raw" % (slot, n), pattern(512 * (1 + i % 3), seed + i),
                          {"If-Match": h["etag"]})
            self.assertEqual(st, 200, r)
        s.req("POST", "/api/test/button?b=START")
        return self.vmu(s, slot)

    def sd_file(self, s, path):
        st, i = s.req("GET", "/api/info")
        if i["session"]["state"] != "armed":
            self.assertEqual(s.req("POST", "/api/session/arm")[0], 200)
        st, data, h = s.req("GET", "/api/sd/file?path=" + quote(path), raw=True)
        return st, data

    def sd_names(self, s):
        st, i = s.req("GET", "/api/info")
        if i["session"]["state"] != "armed":
            self.assertEqual(s.req("POST", "/api/session/arm")[0], 200)
        st, ls = s.req("GET", "/api/sd/ls?path=" + quote(DIR))
        if st == 404:
            return []
        self.assertEqual(st, 200, ls)
        return sorted(e["name"] for e in ls["entries"])

    def shot(self, s, name, **rows):
        q = "".join("&%s=%s" % (k, quote(v)) for k, v in rows.items())
        path = ""
        if SHOTS:
            tmp = tempfile.mkdtemp(prefix="vmulshot_")
            self.addCleanup(shutil.rmtree, tmp, True)
            path = os.path.join(tmp, name + ".ppm").replace("\\", "/")
        st, b = s.req("GET", "/api/test/shot?path=" + quote(path, safe="") + q)
        self.assertEqual(st, 200, b)
        self.assertEqual(b["missing"], 0, "characters missing in the font atlas: %s" % b)
        self.assertEqual(b["cut"], [], "texts that do not show whole: %s" % b["cut"])
        if SHOTS:
            os.makedirs(SHOTS, exist_ok=True)
            from PIL import Image
            Image.open(path).save(os.path.join(SHOTS, name + ".png"))
        return b

    def open_list(self, s):
        b = self.vl(s, "open")
        self.assertEqual((b["code"], b["state"]), (0, "LIST"), b)
        return b

    def backup(self, s, slot_index=0):
        b = self.vl(s, "state")
        while b["cursor"] != slot_index:
            b = self.key(s, "DOWN")
        b = self.key(s, "A")
        self.assertEqual(b["state"], "DONE", b)
        return b

    def close(self, s):
        b = self.vl(s, "state")
        while b["state"] != "off":
            b = self.key(s, "B")
        return b

    def to_item(self, s, name):
        b = self.vl(s, "state")
        idx = [i for i, t in enumerate(b["list"]) if t.startswith(name)]
        self.assertTrue(idx, (name, b["list"]))
        for _ in range(len(b["list"]) + 1):
            if b["cursor"] == idx[0]:
                return b
            b = self.key(s, "DOWN")
        self.fail("cursor never reached %s" % name)


def changed(a, b):
    """the blocks two VMU images differ in"""
    return [k for k in range(256) if a[k * 512:(k + 1) * 512] != b[k * 512:(k + 1) * 512]]


class VmulTest(VmulBase):
    def test_01_backup_equals_vmu(self):
        c = self.card()
        s = c.start()
        img = self.vmu_files(s, "a1", ["SAVE1", "SAVE2", "SAVE3"])
        self.shot(s, "vmu_00_main_hint")
        st, i = s.req("GET", "/api/info")
        self.assertEqual(i["session"]["state"], "idle")
        b = self.vl(s, "main_down")                 # D-pad DOWN through the main screen's pad code
        self.assertTrue(b["active"], b)
        self.assertEqual(b["state"], "LIST", b)
        self.assertEqual(b["list"], ["Back up VMU A1"])
        self.assertTrue(b["rows"][0].startswith("VMU BACKUP: LIST"), b["rows"])
        self.shot(s, "vmu_01_list_empty")
        b = self.backup(s)
        self.assertEqual(b["last_file"], "A1_00001.BIN")
        self.assertTrue(b["wrote"])
        self.assertIn("Saved A1_00001.BIN", b["rows"][1])
        self.shot(s, "vmu_03_backup_done")
        b = self.key(s, "A")
        self.assertEqual(b["state"], "LIST")
        self.assertEqual(b["list"][1].split()[0], "00001")
        self.assertIn(" A1   3 files", b["list"][1])
        self.shot(s, "vmu_02_list")
        self.key(s, "DOWN")
        b = self.backup(s)                          # the cursor is on the backup: DOWN wraps to the VMU item
        self.assertEqual(b["last_file"], "A1_00002.BIN")
        self.close(s)
        # the screen wrote the card: the session ended, the red notice asks for a reset
        st, i = s.req("GET", "/api/info")
        self.assertEqual((i["session"]["state"], i["session"]["reset_required"]), ("ended", True), i)
        st, scr = s.req("GET", "/api/test/screen")
        self.assertTrue(scr["banner"], scr)
        for n in ("A1_00001.BIN", "A1_00002.BIN"):
            st, data = self.sd_file(s, DIR + "/" + n)
            self.assertEqual((st, data == img), (200, True), n)
        self.assertEqual(self.sd_names(s), ["A1_00001.BIN", "A1_00002.BIN"])

    def test_01b_card_error_is_not_saved(self):
        # NetGD counts a write the card refused in INFO's io_err; the fake drops it and answers success (as KOS g1ata's PIO
        # write did).  Whichever write of a backup is dropped, the screen must not say "Saved"
        c = self.card()
        c.damaged = True
        s = c.start()
        self.vmu_files(s, "a1", ["SAVE1"])
        self.open_list(s)
        self.backup(s)                              # makes /NETGD/VMU: the next backups write the same way
        self.key(s, "A")
        w0 = s.req("GET", "/api/test/sim")[1]["cmd_writes"]
        b = self.backup(s, 0)
        self.key(s, "A")
        n = s.req("GET", "/api/test/sim")[1]["cmd_writes"] - w0
        self.assertGreater(n, 0)
        for k in range(1, n + 1):
            with self.subTest(k=k):
                s.req("POST", "/api/test/sim?ioerr=%d&ioerr_n=1" % k)
                b = self.vl(s, "state")
                while b["cursor"] != 0:
                    b = self.key(s, "DOWN")
                b = self.key(s, "A")
                s.req("POST", "/api/test/sim?ioerr=0")
                self.assertNotEqual(b["state"], "DONE", b)
                self.assertFalse(any("Saved" in r for r in b["rows"]), b["rows"])
                b = self.key(s, "A")
                if b["state"] != "LIST":
                    b = self.key(s, "B")
                self.assertEqual(b["state"], "LIST", b)
        self.close(s)

    def test_02_http_busy_while_open(self):
        c = self.card()
        s = c.start()
        s.req("POST", "/api/test/vmu?slot=a1")
        self.open_list(s)
        for m, p in (("GET", "/api/sd/ls?path=/"), ("GET", "/api/vmu/a1"), ("POST", "/api/session/arm"),
                     ("GET", "/api/sd/statfs"), ("POST", "/api/session/end")):
            st, b = s.req(m, p, {} if m == "POST" else None)
            self.assertEqual((st, b["error"]), (409, "busy"), (p, b))
        self.assertEqual(s.req("GET", "/api/info")[0], 200)
        b = self.vl(s, "open")
        self.assertEqual(b["code"], 5)              # already open
        b = self.close(s)
        st, scr = s.req("GET", "/api/test/screen")
        self.assertFalse(scr["banner"])
        self.assertIn("VMU backup closed", scr["lines"][5])
        st, i = s.req("GET", "/api/info")
        self.assertEqual(i["session"]["state"], "idle", i)     # armed only by the screen, nothing written: idle again
        self.assertEqual(s.req("GET", "/api/sd/ls?path=/")[0], 200)

    def test_03_refused_while_approval_or_job(self):
        c = self.card()
        s = c.start()
        s.req("POST", "/api/test/vmu?slot=a1")
        st, body, h = s.req("GET", "/api/vmu/a1", raw=True)
        st, a = s.req("PUT", "/api/vmu/a1/file/X?fmt=raw", pattern(512, 1), {"If-Match": h["etag"]})
        self.assertEqual(st, 202, a)
        b = self.vl(s, "open")
        self.assertEqual((b["code"], b["active"]), (1, False), b)
        st, scr = s.req("GET", "/api/test/screen")
        self.assertIn("VMU backup refused: answer the question first", scr["lines"][5])
        self.shot(s, "vmu_20_refused_question")
        s.req("POST", "/api/test/button?b=B")
        s.wait_approval(a["approval"])
        # an image job waiting for its data
        files = [("disc.gdi", b"3\n1 0 4 2352 track01.bin 0\n"), ("track01.bin", pattern(30000, 1))]
        st, j = s.req("POST", "/api/sd/image", {"manifest": manifest("20", files, "disc.gdi")})
        self.assertIn(st, (200, 201, 202), j)
        b = self.vl(s, "open")
        self.assertEqual((b["code"], b["active"]), (2, False), b)
        st, scr = s.req("GET", "/api/test/screen")
        self.assertIn("VMU backup refused: a PC job is running", scr["lines"][5])
        self.assertEqual(s.req("POST", "/api/session/end", {"abort": True})[0], 200)
        self.assertEqual(s.req("POST", "/api/session/arm")[0], 200)
        b = self.vl(s, "open")
        self.assertEqual((b["code"], b["state"]), (0, "LIST"), b)
        self.close(s)

    def test_04_unavailable_without_sdw(self):
        c = self.card()
        s = c.start()
        s.req("POST", "/api/test/sim?caps=0")       # a NetGD without the SD write session
        b = self.vl(s, "open")
        self.assertEqual(b["state"], "UNAVAILABLE", b)
        self.assertIn("No SD write session", " ".join(b["rows"][2:8]))
        self.shot(s, "vmu_10_unavailable")
        b = self.key(s, "A")                        # nothing but B
        self.assertEqual(b["state"], "UNAVAILABLE")
        b = self.key(s, "B")
        self.assertEqual((b["state"], b["active"]), ("off", False))
        # a stock GDEMU: 52 00 only, nothing else, and the screen says why
        c2 = self.card(stock=True)
        s2 = c2.start()
        b = self.vl(s2, "open")
        self.assertEqual(b["state"], "UNAVAILABLE", b)
        self.assertIn("not NetGD", " ".join(b["rows"][2:8]))
        st, sim = s2.req("GET", "/api/test/sim")
        self.assertEqual(sim["arm_calls"], 0)
        self.key(s2, "B")

    def test_05_restore_makes_prebackup_then_equals_backup(self):
        c = self.card()
        s = c.start()
        old = self.vmu_files(s, "a1", ["KEEP1", "KEEP2"])
        self.open_list(s)
        self.backup(s)
        self.key(s, "A")
        self.close(s)
        # the VMU changes (a game saved), then the backup is put back
        new = self.vmu_files(s, "a1", ["NEWSAVE"], seed=9)
        self.assertNotEqual(old, new)
        self.assertEqual(s.req("POST", "/api/session/arm")[0], 200)
        self.open_list(s)
        self.to_item(s, "00001")
        b = self.key(s, "A")
        self.assertEqual(b["state"], "TARGET", b)
        self.assertIn("same VMU", b["rows"][2])
        self.shot(s, "vmu_04_target")
        b = self.key(s, "A")
        self.assertEqual(b["state"], "CONFIRM", b)
        self.assertGreater(b["changed"], 0)
        self.assertTrue(any(("%d blocks change" % b["changed"]) in r for r in b["rows"]), b["rows"])
        self.assertIn("A pre-restore backup is saved first.", b["rows"])
        self.shot(s, "vmu_05_confirm")
        b = self.hold(s, "A", 1200, keep=True)      # not long enough
        self.assertEqual(b["state"], "CONFIRM")
        self.assertIn("hold A: 1.2 / 2.0 s", b["rows"][12])
        self.shot(s, "vmu_06_confirm_holding")
        self.assertEqual(self.vmu(s), new)
        b = self.hold(s, "A", 2000)
        self.assertEqual(b["state"], "DONE", b)
        self.assertEqual(b["pre_file"], "A1R00002.BIN")
        self.assertEqual(b["blocks"], b["changed"])
        self.assertEqual(b["fresh_commits"], 1)      # the VMU read again right before the commit (R276 addendum)
        self.shot(s, "vmu_07_restore_done")
        self.assertEqual(self.vmu(s), old)           # the VMU holds the backup
        self.close(s)
        st, data = self.sd_file(s, DIR + "/A1R00002.BIN")
        self.assertEqual((st, data == new), (200, True))   # the pre-restore backup is the VMU as it was
        st, data = self.sd_file(s, DIR + "/A1_00001.BIN")
        self.assertEqual(data, old)

    def test_05b_cursor_stays_on_the_restored_backup(self):
        """back on the list after a restore (or a failed backup), the cursor is on the same item: the list was read again
        names-only before the write (vl_scan(0)), so the row's text then differs from the same item's text after the full
        read; the item is found by its name"""
        c = self.card()
        s = c.start()
        self.vmu_files(s, "a1", ["KEEP1", "KEEP2"])
        self.open_list(s)
        self.backup(s)
        self.key(s, "A")
        self.close(s)
        self.vmu_files(s, "a1", ["NEWSAVE"], seed=9)
        self.assertEqual(s.req("POST", "/api/session/arm")[0], 200)
        self.open_list(s)
        self.backup(s)                              # 00002
        self.key(s, "A")
        b = self.to_item(s, "00001")
        self.assertEqual(b["list"][b["cursor"]].split()[0], "00001", b)
        self.key(s, "A")
        self.key(s, "A")
        b = self.hold(s, "A", 2000)
        self.assertEqual((b["state"], b["pre_file"]), ("DONE", "A1R00003.BIN"), b)
        b = self.key(s, "A")
        self.assertEqual(b["state"], "LIST", b)
        self.assertEqual(b["list"][1].split()[0], "00003R", b["list"])  # the new pre-restore backup, newest first
        self.assertEqual(b["list"][b["cursor"]].split()[0], "00001", (b["cursor"], b["list"]))
        self.close(s)

    def test_05c_hold_starting_at_clock_zero(self):
        """a hold of A that starts when the 32-bit millisecond clock reads 0 still needs its 2 s (it used to count as held
        for 2^32 - 1 ms: the VMU write started on one press)"""
        c = self.card()
        s = c.start()
        old, new = self._prepare(s)
        self._restore_to_confirm(s)
        # "hold" first sees A released for 8 looks of 20 ms, then A down 20 ms later: that look at 0
        self.vl(s, "clock", vt=2 ** 32 - 180)
        b = self.hold(s, "A", 0, keep=True)
        self.assertEqual(b["state"], "CONFIRM", b)
        self.assertIn("hold A: 0.0 / 2.0 s", b["rows"][12])
        self.assertEqual(self.vmu(s), new)
        b = self.vl(s, "raw", b="A", ms=1000)
        self.assertEqual(b["state"], "CONFIRM", b)
        self.assertIn("hold A: 1.0 / 2.0 s", b["rows"][12])
        b = self.vl(s, "raw", b="A", ms=1000)
        self.assertEqual(b["state"], "DONE", b)       # 2 s across the wrap
        self.assertEqual(self.vmu(s), old)
        self.close(s)

    def test_06_identical_writes_nothing(self):
        c = self.card()
        s = c.start()
        img = self.vmu_files(s, "a1", ["SAME"])
        self.open_list(s)
        self.backup(s)
        self.key(s, "A")
        reads = self.vl(s, "state")["vmu_reads"]
        self.to_item(s, "00001")
        self.key(s, "A")
        b = self.key(s, "A")
        self.assertEqual(b["state"], "SAME", b)
        self.assertFalse(b["pre_done"])
        self.assertEqual(b["vmu_reads"], reads + 1)
        self.shot(s, "vmu_08_same")
        self.close(s)
        self.assertEqual(self.vmu(s), img)
        self.assertEqual(self.sd_names(s), ["A1_00001.BIN"])

    def _restore_to_confirm(self, s, item="00001"):
        if not self.vl(s, "state")["active"]:
            self.open_list(s)
        self.to_item(s, item)
        b = self.key(s, "A")
        self.assertEqual(b["state"], "TARGET", b)
        b = self.key(s, "A")
        self.assertEqual(b["state"], "CONFIRM", b)
        return b

    def _prepare(self, s):
        old = self.vmu_files(s, "a1", ["A", "B", "C"])
        self.open_list(s)
        self.backup(s)
        self.key(s, "A")
        self.close(s)
        new = self.vmu_files(s, "a1", ["D", "E"], seed=20)
        self.assertEqual(s.req("POST", "/api/session/arm")[0], 200)
        return old, new

    def test_07_write_failure_at_block_k(self):
        c = self.card()
        s = c.start()
        old, new = self._prepare(s)
        conf = self._restore_to_confirm(s)
        k = 3
        self.assertGreater(conf["changed"], k + 1)
        self.vl(s, "fault", fail_block=k)
        b = self.hold(s)
        self.assertEqual(b["state"], "FAILED", b)
        self.assertTrue(b["pre_done"])
        self.assertEqual(b["pre_file"], "A1R00002.BIN")
        text = " ".join(b["rows"][1:8])
        self.assertIn("may be inconsistent", text)
        self.assertIn("A1R00002.BIN", text)
        self.assertIn("hold X 2 s: put back", b["rows"][13])
        self.shot(s, "vmu_09_failed")
        part = self.vmu(s)
        self.assertNotIn(part, (old, new))           # k blocks went in
        # put the pre-restore backup back (hold X)
        b = self.hold(s, "X")
        self.assertEqual(b["state"], "DONE", b)
        self.assertIn("Pre-restore backup is back", b["rows"][1])
        self.shot(s, "vmu_11_putback_done")
        self.assertEqual(self.vmu(s), new)
        self.close(s)
        st, data = self.sd_file(s, DIR + "/A1R00002.BIN")
        self.assertEqual(data, new)                  # the pre-restore backup was good before the VMU was touched

    def test_08_failure_retry_and_pulled_vmu(self):
        c = self.card()
        s = c.start()
        old, new = self._prepare(s)
        self._restore_to_confirm(s)
        self.vl(s, "fault", fail_block=0)
        b = self.hold(s)
        self.assertEqual(b["state"], "FAILED", b)
        k = changed(old, new)[-1]                    # one torn block (neither image) the commit was writing:
        torn = bytearray(self.vmu(s))                # still the same VMU
        torn[k * 512:(k + 1) * 512] = bytes([0xA5]) * 512
        self.vl(s, "vmu_set", body=bytes(torn), slot="a1")
        b = self.hold(s, "A")                        # retry
        self.assertEqual(b["state"], "DONE", b)
        self.assertEqual(self.vmu(s), old)
        self.key(s, "A")
        # the VMU pulled out in the middle of a write
        self.vl(s, "vmu_set", body=new, slot="a1")
        self._restore_to_confirm(s)
        self.vl(s, "fault", pull_block=2)
        b = self.hold(s)
        self.assertEqual(b["state"], "FAILED", b)
        self.assertIn("A1R00003.BIN", " ".join(b["rows"][1:8]))
        b = self.hold(s, "A")                        # retry without a VMU: still the failure screen
        self.assertEqual(b["state"], "FAILED", b)
        self.assertIn("removed", b["rows"][1])
        self.close(s)
        st, data = self.sd_file(s, DIR + "/A1R00003.BIN")
        self.assertEqual(data, new)

    def test_09_unreadable_target_needs_second_confirmation(self):
        c = self.card()
        s = c.start()
        self.vmu_files(s, "a1", ["A"])
        self.open_list(s)
        self.backup(s)
        self.key(s, "A")
        self.close(s)
        s.req("POST", "/api/test/vmu?slot=b1&op=bad")
        self.assertEqual(s.req("POST", "/api/session/arm")[0], 200)
        self.open_list(s)
        self.to_item(s, "00001")
        b = self.key(s, "A")
        self.assertIn("cannot be read", b["rows"][3])
        b = self.key(s, "DOWN")
        b = self.key(s, "A")
        self.assertEqual(b["state"], "UNREADABLE", b)
        self.shot(s, "vmu_12_unreadable")
        b = self.hold(s)                             # the second confirmation ...
        self.assertEqual(b["state"], "CONFIRM", b)
        self.assertIn("cannot be read", b["rows"][2])
        self.shot(s, "vmu_13_confirm_unreadable")
        b = self.hold(s)                             # ... and the write still needs a read: nothing written
        self.assertEqual(b["state"], "ERROR", b)
        self.assertIn("still cannot be read", " ".join(b["rows"][2:8]))
        self.assertFalse(b["pre_done"])
        self.shot(s, "vmu_14_unreadable_error")
        self.close(s)
        self.assertEqual(self.sd_names(s), ["A1_00001.BIN"])

    def test_10_swapped_vmu_refused(self):
        c = self.card()
        s = c.start()
        old, new = self._prepare(s)
        self._restore_to_confirm(s)
        other = bytearray(new)
        other[0] = (other[0] + 1) & 0xFF            # another VMU's contents in the slot after the check
        self.vl(s, "vmu_set", body=bytes(other), slot="a1")
        b = self.hold(s)
        self.assertEqual(b["state"], "ERROR", b)
        self.assertIn("changed or was swapped", " ".join(b["rows"][2:8]))
        self.shot(s, "vmu_15_swapped")
        self.assertEqual(self.vmu(s), bytes(other))  # nothing written to it
        self.close(s)
        st, data = self.sd_file(s, DIR + "/A1R00002.BIN")
        self.assertEqual(data, new)                  # what was checked was saved first

    def test_11_corrupt_or_short_backups_refused(self):
        # a valid image with a directory entry whose size does not match its chain (vc_check: SIZE)
        c0 = self.card()
        s0 = c0.start()
        good = self.vmu_files(s0, "a1", ["ONE", "TWO"])
        c0.stop()
        bad = bytearray(good)
        ent = 253 * 512
        bad[ent + 0x18] = (bad[ent + 0x18] + 5) & 0xFF
        c = self.card(extra={"NETGD/VMU": {"A1_00005.BIN": good[:1000], "A1_00006.BIN": bytes(IMG),
                                           "A1_00007.BIN": bytes(bad), "README.TXT": b"not a backup"}})
        s = c.start()
        s.req("POST", "/api/test/vmu?slot=a1")
        before = self.vmu(s)
        b = self.open_list(s)
        self.assertEqual(b["files_total"], 3)
        self.assertTrue(all("cannot be used" in t for t in b["list"][1:]), b["list"])
        self.shot(s, "vmu_16_list_bad_files")
        for name, why in (("00005", "is not a 131072-byte VMU image"), ("00006", "has no valid root block"),
                          ("00007", "fails the VMU consistency check")):
            self.to_item(s, name)
            b = self.key(s, "A")
            self.assertEqual(b["state"], "ERROR", b)
            self.assertIn(why, " ".join(b["rows"][2:8]), b["rows"])
            if name == "00007":
                self.shot(s, "vmu_17_refused_file")
            self.key(s, "A")
        self.assertEqual(self.vmu(s), before)
        self.assertFalse(self.vl(s, "state")["wrote"])
        self.close(s)

    def test_12_many_backups_warning_and_pages(self):
        files = {"A1_%05u.BIN" % n: b"x" for n in range(1, 102)}
        c = self.card(extra={"NETGD/VMU": files})
        s = c.start()
        s.req("POST", "/api/test/vmu?slot=a1")
        b = self.open_list(s)
        self.assertEqual((b["files_total"], b["next_seq"]), (101, 102))
        self.assertIn("More than 100 backups", b["rows"][11])
        self.assertTrue(b["list"][1].startswith("00101"), b["list"][:3])
        b = self.key(s, "RIGHT")
        self.assertEqual(b["cursor"], 9)
        self.shot(s, "vmu_18_list_many")
        b = self.key(s, "LEFT")
        self.assertEqual(b["cursor"], 0)
        b = self.backup(s)
        self.assertEqual(b["last_file"], "A1_00102.BIN")
        self.close(s)

    def test_12b_held_dpad_repeats(self):
        """UP / DOWN held on the list moves the cursor again and again (as netgd-menu's list: after 300 ms, then every
        80 ms); one press moves it once; LEFT / RIGHT (pages) do not repeat"""
        files = {"A1_%05u.BIN" % n: b"x" for n in range(1, 31)}
        c = self.card(extra={"NETGD/VMU": files})
        s = c.start()
        s.req("POST", "/api/test/vmu?slot=a1")
        b = self.open_list(s)
        self.assertEqual(b["cursor"], 0)
        b = self.key(s, "DOWN")
        self.assertEqual(b["cursor"], 1)
        b = self.hold(s, "DOWN", ms=200)            # shorter than the delay: one step
        self.assertEqual(b["cursor"], 2)
        b = self.hold(s, "DOWN", ms=1000)           # 1 + (1000 - 300) / 80 steps or so
        self.assertGreaterEqual(b["cursor"], 2 + 8, b["cursor"])
        self.assertLessEqual(b["cursor"], 2 + 11, b["cursor"])
        top = b["cursor"]
        b = self.hold(s, "UP", ms=1000)
        self.assertLessEqual(b["cursor"], top - 8, b["cursor"])
        b = self.hold(s, "RIGHT", ms=1000)
        here = b["cursor"]
        b = self.key(s, "LEFT")
        self.assertEqual(b["cursor"], max(0, here - 9))
        self.close(s)

    def test_14_translation_table_order(self):
        # every entry of the screen's table is the one picked for its own text (no earlier pattern takes it)
        c = self.card()
        s = c.start()
        st, b = s.req("GET", "/api/test/vmul?op=trcheck")
        self.assertEqual((st, b["bad"]), (200, 0), b)

    # ------------------------------------------------------------ the review's fixes (R276 addendum)

    def test_15_retry_and_putback_refuse_another_vmu(self):
        c = self.card()
        s = c.start()
        old, new = self._prepare(s)
        other = self.vmu_files(s, "b1", ["OTHER1", "OTHER2", "OTHER3", "OTHER4"], seed=50)
        self._restore_to_confirm(s)
        self.vl(s, "fault", fail_block=3)
        b = self.hold(s)
        self.assertEqual(b["state"], "FAILED", b)
        part = self.vmu(s)
        self.vl(s, "vmu_set", body=other, slot="a1")    # another VMU plugged in on the failure screen
        b = self.hold(s, "A")                        # retry: refused, the failure screen stays (review of R276)
        self.assertEqual(b["state"], "FAILED", b)
        self.assertIn("another VMU in the slot", b["rows"][1])
        text = " ".join(b["rows"][2:8])
        self.assertIn("is not the VMU that was being written", text)
        self.assertIn("Plug that VMU back in and retry or put back.", text)
        self.assertIn("hold X 2 s: put back", b["rows"][13])
        self.assertTrue(b["pre_done"])
        self.shot(s, "vmu_21_retry_other_vmu")
        self.assertEqual(self.vmu(s), other)
        b = self.hold(s, "X")                        # put back: refused the same way
        self.assertEqual(b["state"], "FAILED", b)
        self.assertEqual(self.vmu(s), other)
        # the half-written VMU back in its slot: the retry goes on from the same screen
        self.vl(s, "vmu_set", body=part, slot="a1")
        b = self.hold(s, "A")
        self.assertEqual(b["state"], "DONE", b)
        self.assertEqual(self.vmu(s), old)
        self.key(s, "A")
        # the same for "put back" (X)
        self.vl(s, "vmu_set", body=new, slot="a1")
        self._restore_to_confirm(s)
        self.vl(s, "fault", fail_block=1)
        b = self.hold(s)
        self.assertEqual(b["state"], "FAILED", b)
        part = self.vmu(s)
        self.vl(s, "vmu_set", body=other, slot="a1")
        b = self.hold(s, "X")
        self.assertEqual(b["state"], "FAILED", b)
        self.assertIn("another VMU in the slot", b["rows"][1])
        self.assertEqual(self.vmu(s), other)
        self.vl(s, "vmu_set", body=part, slot="a1")
        b = self.hold(s, "X")
        self.assertEqual(b["state"], "DONE", b)
        self.assertIn("Pre-restore backup is back", b["rows"][1])
        self.assertEqual(self.vmu(s), new)
        self.key(s, "A")
        self.close(s)

    def test_20_odd_block_only_where_the_commit_wrote(self):
        # the one block allowed to be neither image must be one the two images differ in (review of R276)
        c = self.card()
        s = c.start()
        old, new = self._prepare(s)
        same = [k for k in range(256) if old[k * 512:(k + 1) * 512] == new[k * 512:(k + 1) * 512]]
        self.assertTrue(same)
        self._restore_to_confirm(s)
        self.vl(s, "fault", fail_block=2)
        b = self.hold(s)
        self.assertEqual(b["state"], "FAILED", b)
        part = self.vmu(s)
        odd = bytearray(part)
        k = same[len(same) // 2]
        odd[k * 512:(k + 1) * 512] = bytes([0x5A]) * 512
        self.vl(s, "vmu_set", body=bytes(odd), slot="a1")
        for btn in ("A", "X"):
            b = self.hold(s, btn)
            self.assertEqual(b["state"], "FAILED", (btn, b))
            self.assertIn("(1 blocks are neither image)", " ".join(b["rows"][2:8]))
            self.assertEqual(self.vmu(s), bytes(odd))
        # a torn block the commit was writing is still allowed
        odd = bytearray(part)
        k = changed(old, new)[0]
        odd[k * 512:(k + 1) * 512] = bytes([0x5A]) * 512
        self.vl(s, "vmu_set", body=bytes(odd), slot="a1")
        b = self.hold(s, "A")
        self.assertEqual(b["state"], "DONE", b)
        self.assertEqual(self.vmu(s), old)
        self.key(s, "A")
        self.close(s)

    def test_16_inconsistent_vmu_warned(self):
        c = self.card()
        s = c.start()
        good = self.vmu_files(s, "a1", ["ONE", "TWO"])
        bad = bytearray(good)
        bad[253 * 512 + 0x18] = (bad[253 * 512 + 0x18] + 5) & 0xFF
        self.open_list(s)
        self.backup(s)                               # a good backup of the good VMU
        self.key(s, "A")
        self.vl(s, "vmu_set", body=bytes(bad), slot="a1")
        b = self.backup(s)
        self.assertIn("(not restorable)", b["rows"][1])
        self.assertIn("cannot be restored here", " ".join(b["rows"][2:8]))
        self.shot(s, "vmu_22_backup_not_restorable")
        b = self.key(s, "A")
        self.assertIn("cannot be used", b["list"][1])          # the newest: the inconsistent one
        b = self._restore_to_confirm(s, "00001")
        self.assertIn("It fails the check: undo only on a failure (X)", b["rows"][7])
        self.shot(s, "vmu_23_confirm_target_fails_check")
        self.key(s, "B")
        self.close(s)

    def test_17_buttons_released_after_work(self):
        c = self.card()
        s = c.start()
        self._prepare(s)
        self._restore_to_confirm(s)
        b = self.hold(s, "A", 2000, keep=True)      # A still down when the work ends
        self.assertEqual(b["state"], "DONE", b)
        self.assertEqual(self.vl(s, "raw", b="A")["state"], "DONE")
        self.vl(s, "raw", ms=20)                    # one look with nothing down is not a release
        self.assertEqual(self.vl(s, "raw", b="A")["state"], "DONE")
        self.assertEqual(self.key(s, "A")["state"], "LIST")     # a real release, then a press
        self.close(s)

    def test_18_newest_kept_past_the_list_limit(self):
        files = {"A1_%05u.BIN" % n: b"x" for n in range(1, 406)}
        c = self.card(extra={"NETGD/VMU": files})
        s = c.start()
        b = self.open_list(s)
        self.assertEqual((b["files_total"], b["backups"], b["next_seq"]), (405, 400, 406))
        self.assertTrue(b["list"][0].startswith("00405"), b["list"][:2])
        self.assertTrue(b["list"][-1].startswith("00006"), b["list"][-2:])
        self.close(s)

    def test_19_paused_pc_upload_survives(self):
        c = self.card()
        s = c.start()
        s.req("POST", "/api/test/vmu?slot=a1")
        data = pattern(32768, 7)
        st, r = s.put_range("/api/sd/file?path=/05/up.bin&offset=0&size=32768", data[:16384])
        self.assertEqual((st, r["complete"]), (200, False), r)
        self.open_list(s)
        self.backup(s)
        self.close(s)
        st, i = s.req("GET", "/api/info")
        self.assertEqual(i["session"]["state"], "armed", i)     # not ended: the PC's upload goes on
        st, scr = s.req("GET", "/api/test/screen")
        self.assertIn("the PC's upload goes on", scr["lines"][5])
        st, r = s.put_range("/api/sd/file?path=/05/up.bin&offset=16384&size=32768", data[16384:])
        self.assertEqual(st, 201, r)
        st, got = self.sd_file(s, "/05/up.bin")
        self.assertEqual(got, data)
        self.assertEqual(s.req("POST", "/api/session/end", {})[0], 200)

    def test_21_english_follows_the_language(self):
        # R275 + R276: in English (the console's language is not Japanese) every VMU screen shows the core's English, no
        # Japanese; in Japanese the same screens are Japanese
        allowed = set("·…↑↓←→")
        c = self.card()
        s = c.start()

        def both(name, **rows):
            out = {}
            for lang in ("en", "ja"):
                b = self.shot(s, "%s_%s" % (name, lang), **dict(rows, lang=lang))
                texts = [t.encode("latin-1").decode("utf-8") for t in b["texts"]]
                if lang == "en":
                    bad = [t for t in texts if any(ord(ch) > 127 and ch not in allowed for ch in t)]
                    self.assertEqual(bad, [], "\n".join(texts))
                    self.assertIn("VMU Backup", texts)
                else:
                    self.assertIn("VMU バックアップ", texts)
                out[lang] = "\n".join(texts)
            return out

        both("vmu_en_working", row0="VMU BACKUP: WORKING", row1="Writing VMU A1 ...", row2="45%",
             row3="Do not remove the VMU.", row12="progress 450 / 1000", row13="", row14="")
        old, new = self._prepare(s)
        b = self.open_list(s)
        t = both("vmu_en_list")
        self.assertIn("Back up VMU A1", t["en"])
        self.assertIn("VMU A1 をバックアップ", t["ja"])
        self._restore_to_confirm(s)
        t = both("vmu_en_confirm")
        self.assertIn("Restore A1_00001.BIN to VMU A1?", t["en"])
        self.vl(s, "fault", fail_block=2)
        b = self.hold(s)
        self.assertEqual(b["state"], "FAILED", b)
        t = both("vmu_en_failed")
        self.assertIn("may be inconsistent", t["en"])
        self.assertIn("put back", t["en"])
        part = self.vmu(s)
        self.vl(s, "vmu_set", body=bytes(IMG), slot="a1")
        b = self.hold(s, "A")
        self.assertEqual(b["state"], "FAILED", b)
        t = both("vmu_en_refused")
        self.assertIn("Not written: another VMU in the slot", t["en"])
        self.assertIn("別の VMU が挿さっています", t["ja"])
        self.vl(s, "vmu_set", body=part, slot="a1")
        b = self.hold(s, "A")
        self.assertEqual(b["state"], "DONE", b)
        t = both("vmu_en_done")
        self.assertIn("Restored", t["en"])
        self.close(s)

    def test_13_busy_screen_shot(self):
        # the work in progress only exists while the UI thread works: its rows given to the shot route
        c = self.card()
        s = c.start()
        self.shot(s, "vmu_19_working", row0="VMU BACKUP: WORKING", row1="Writing VMU A1 ...", row2="45%",
                  row3="Do not remove the VMU.", row12="progress 450 / 1000", row13="", row14="")


class VmulPowerCut(VmulBase):
    """a power cut after each of the backup's SD writes (the folders made, the tmp, its data, the rename): the card passes
    the FAT check and the backup's name is either absent or the whole image"""

    def tearDown(self):
        pass                                        # each cut is checked in the test itself

    def test_powercut_sweep(self):
        base = self.card(mib=40, cluster=512)
        s = base.start()
        s.req("POST", "/api/test/vmu?slot=a1")
        img = self.vmu(s)
        base.stop()
        ref = os.path.join(base.tmp, "ref.img")

        def run(cut):
            shutil.copyfile(base.img + ".orig", ref)
            c = Card.__new__(Card)
            c.tmp, c.img, c.mode, c.stock, c.proc = base.tmp, ref, "standalone", False, None
            s = c.start()
            try:
                s.req("POST", "/api/test/vmu?slot=a1")
                self.open_list(s)
                w0 = s.req("GET", "/api/test/sim")[1]["sector_writes"]
                if cut is not None:
                    s.req("GET", "/api/test/sim?cut_after=%d" % cut)
                b = self.key(s, "A")
                w1 = s.req("GET", "/api/test/sim")[1]["sector_writes"]
            finally:
                c.stop()
            return b, w1 - w0

        shutil.copyfile(base.img, base.img + ".orig")
        b, total = run(None)
        self.assertEqual(b["state"], "DONE", b)
        fc = fatcheck.Fat32(ref)
        self.assertEqual((fc.errors, fc.lost_clusters()), ([], 0))
        self.assertGreater(total, IMG // 512)
        full = os.environ.get("NETGD_SWEEP", "").lower() == "full"
        pts = set(range(0, total + 1)) if full else set(range(0, 16)) | set(range(total - 16, total + 1)) | \
            set(range(0, total, max(1, total // 12)))
        allow = IMG // 512 + 2                      # the FIL path: the entry is written at the end (f_sync)
        seen = {"absent": 0, "whole": 0, "lost_max": 0}
        for n in sorted(pts):
            b, _ = run(n)
            what = "cut after %d of %d writes" % (n, total)
            if n < total:
                self.assertNotEqual(b["state"], "DONE", what)
            fc = fatcheck.Fat32(ref)
            self.assertEqual(fc.errors, [], what)
            self.assertLessEqual(fc.lost_clusters(), allow, what)
            files = {p.lower(): p for p in fc.files}
            p = files.get((DIR + "/A1_00001.BIN").lower())
            seen["lost_max"] = max(seen["lost_max"], fc.lost_clusters())
            if p is not None:
                self.assertEqual(fc.read_file(p), img, what + ": the backup's name holds a partial image")
                seen["whole"] += 1
            else:
                seen["absent"] += 1
        sys.stderr.write("\n  backup power-cut sweep: %d writes, %d cuts, %s\n" % (total, len(pts), seen))
        self.assertGreater(seen["absent"], 0)
        self.assertGreater(seen["whole"], 0)


if __name__ == "__main__":
    unittest.main(verbosity=2)
