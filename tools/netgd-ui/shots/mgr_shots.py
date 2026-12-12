"""Screenshots of netgd-mgr's DC screen in the new look, from the host server (build/netgd-mgr-host, make -f Makefile.host)
driven over HTTP as tools/netgd-mgr/test/test_http.py does: /api/test/shot draws the current screen with mgr_view.c and
tools/netgd-ui's renderer (the code the Dreamcast runs) into a 640 x 480 RGB565 buffer and writes a PPM, made PNG here.

    py -3 tools/netgd-ui/shots/mgr_shots.py [OUTDIR]       (default: tools/netgd-ui/shots/out)

The network bring-up exists only on the Dreamcast: its shot gives the rows the KOS build draws then (main_kos.c) to the
route.  Needs Pillow for the PNG files (the PPM files are kept otherwise)."""
import os
import shutil
import sys
import tempfile
import unittest
from urllib.parse import quote

HERE = os.path.dirname(os.path.abspath(__file__))
TOOLS = os.path.dirname(os.path.dirname(HERE))
sys.path.insert(0, os.path.join(TOOLS, "netgd-mgr", "test"))
import test_http as th  # noqa: E402

OUT = os.path.abspath(sys.argv[1]) if len(sys.argv) > 1 and not sys.argv[1].startswith("-") else os.path.join(HERE, "out")


class MgrShots(th.BackTest):
    def shot(self, s, name, extra=""):
        tmp = tempfile.mkdtemp(prefix="mgrshot_")
        self.addCleanup(shutil.rmtree, tmp, True)
        ppm = os.path.join(tmp, name + ".ppm").replace("\\", "/")
        st, b = s.req("GET", "/api/test/shot?path=" + quote(ppm, safe="") + extra)
        self.assertEqual(st, 200, b)
        self.assertEqual((b["written"], b["missing"]), (1, 0), b)
        os.makedirs(OUT, exist_ok=True)
        try:
            from PIL import Image
            Image.open(ppm).save(os.path.join(OUT, name + ".png"))
        except ImportError:
            shutil.copy(ppm, os.path.join(OUT, name + ".ppm"))
        return b

    def test_standalone(self):
        s = self.start()
        self.shot(s, "mgr_01_ready")
        self.assertEqual(s.req("GET", "/api/sd/ls?path=/")[0], 200)              # the first SD request arms
        self.shot(s, "mgr_02_armed")
        # a VMU write waits for A on the pad
        s.req("POST", "/api/test/vmu?slot=a1")
        st, body, h = s.req("GET", "/api/vmu/a1", raw=True)
        st, b = s.req("PUT", "/api/vmu/a1/file/TESTSAVE?fmt=raw", th.pattern(1024, 4), {"If-Match": h["etag"]})
        self.assertEqual(st, 202, b)
        self.shot(s, "mgr_03_approval")
        s.req("POST", "/api/test/button?b=B")
        s.wait_approval(b["approval"])
        s.req("POST", "/api/test/button?b=START")                                # allow all this boot: on
        self.shot(s, "mgr_04_allow_all")
        s.req("POST", "/api/test/button?b=START")
        # a write, then the session ends: the red notice
        st, b = s.put_range("/api/sd/file?path=/05/x.bin&offset=0&size=4096", th.pattern(4096, 3))
        self.assertIn(st, (200, 201), b)
        # with a VMU question open the notice waits: the normal screen with the reset line
        st, body, h = s.req("GET", "/api/vmu/a1", raw=True)
        st, b2 = s.req("PUT", "/api/vmu/a1/file/TESTSAV2?fmt=raw", th.pattern(1024, 5), {"If-Match": h["etag"]})
        self.assertEqual(s.req("POST", "/api/session/end", {})[0], 200)
        self.shot(s, "mgr_05_written_question")
        s.req("POST", "/api/test/button?b=B")
        s.wait_approval(b2["approval"])
        self.shot(s, "mgr_06_reset_notice")

    def test_long_question(self):
        # R273 review: the question A approves, whole and in order, with a long name without blanks in wide characters
        name = "W" * 17 + "M" * 17 + "-KEEP"         # the most the core puts in this question (%.40s with the "/")
        s = self.start(extra={name: {"netgd-mgr.cdi": th.MANAGER}})
        self.assertEqual(s.req("GET", "/api/sd/ls?path=/")[0], 200)
        st, b = s.req("POST", "/api/sd/selftag?path=/" + quote(name))
        self.assertEqual(st, 202, b)
        self.shot(s, "mgr_12_long_question")
        # the longest question there can be (99 bytes) in the widest characters, given to the route
        self.shot(s, "mgr_14_longest_question", "&prompt=" + "WM" * 49 + "?")
        name = "game-with-a-long-title-disc-1-of-3-jp"
        s = self.start(extra={name: {"netgd-mgr.cdi": th.MANAGER}})
        self.assertEqual(s.req("GET", "/api/sd/ls?path=/")[0], 200)
        st, b = s.req("POST", "/api/sd/selftag?path=/" + quote(name))
        self.assertEqual(st, 202, b)
        self.shot(s, "mgr_13_question_dashes")

    def test_english(self):
        # R275: a console whose language is not Japanese
        s = self.start()
        self.shot(s, "mgr_en_01_ready", "&lang=en")
        self.assertEqual(s.req("GET", "/api/sd/ls?path=/")[0], 200)
        s.req("POST", "/api/test/vmu?slot=a1")
        st, body, h = s.req("GET", "/api/vmu/a1", raw=True)
        st, b = s.req("PUT", "/api/vmu/a1/file/TESTSAVE?fmt=raw", th.pattern(1024, 4), {"If-Match": h["etag"]})
        self.assertEqual(st, 202, b)
        self.shot(s, "mgr_en_03_approval", "&lang=en")
        s.req("POST", "/api/test/button?b=B")
        s.wait_approval(b["approval"])
        st, b = s.put_range("/api/sd/file?path=/05/x.bin&offset=0&size=4096", th.pattern(4096, 3))
        self.assertEqual(s.req("POST", "/api/session/end", {})[0], 200)
        self.shot(s, "mgr_en_06_reset_notice", "&lang=en")

    def test_back(self):
        s = self.start()
        b = self.back(s)
        self.assertEqual(b["result"], "ok", b)
        self.shot(s, "mgr_07_leaving")
        self.back(s)
        self.shot(s, "mgr_08_network_off")

    def test_dcload(self):
        s = self.start(mode="dcload")
        self.shot(s, "mgr_09_dcload")

    def test_bringup(self):
        # what main_kos.c shows while the BBA comes up (the heartbeat is not running yet), and when it never does
        s = self.start()
        rows = {0: "DC Toolbox - SD / VMU Manager 0.1.0  (standalone)", 1: "http://192.168.10.2/   ", 2: "PC: (none yet)",
                3: "SD session: idle", 4: "last: ", 5: "bringing up the BBA ...", 6: "G1 bus (3=ok): boot 2->3",
                12: "START: allow all this boot [off]", 13: "hold X 2 s: release the PC (the next one owns)",
                14: "hold Y 1 s: back to the DC Toolbox menu",
                15: "net: dcload: no, static IP 192.168.10.2", 16: "net: eth_init: bba", 17: "net: net_init(0) started"}
        q = "".join("&row%d=%s" % (r, quote(rows.get(r, ""), safe="")) for r in range(18))
        self.shot(s, "mgr_10_bringup", "&norender=1&nohb=1" + q)
        rows[5] = "No link: check the cable and restart the console"
        rows[15], rows[16], rows[17] = "net: net_init(0) started", "net: no link after 30 s", "net: giving up (no second net_init)"
        q = "".join("&row%d=%s" % (r, quote(rows.get(r, ""), safe="")) for r in range(18))
        self.shot(s, "mgr_11_nonetwork", "&norender=1&nohb=1" + q)


for _n in [n for n in dir(th.BackTest) if n.startswith("test_")]:
    setattr(MgrShots, _n, None)                     # only the shots, not test_http's own tests

if __name__ == "__main__":
    unittest.main(argv=[sys.argv[0], "-v"])
