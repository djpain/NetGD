"""Screenshots of every netgd-menu screen in the new look, from the real UI core on the host (menu_host, the DC TOOLBOX
build): each frame's view goes through tools/netgd-ui's renderer into a 640 x 480 RGB565 back buffer, exactly the code the
Dreamcast runs, and is written as PPM, then PNG.

    py -3 tools/netgd-ui/shots/menu_shots.py [OUTDIR] [MenuShots.test_...]     (default OUTDIR: tools/netgd-ui/shots/out)

Uses netgd-menu's test harness (test/run_tests.py: the card images, menu_host, netgd-send).  Screens drawn inside a blocking
call (the network start, the transfer, the force question, a launch) are caught with NM_SHOT_ALL (every frame that differs,
written to OUTDIR/auto/ to pick from).
Needs Pillow for the PNG files (the PPM files are kept otherwise)."""
import glob
import os
import shutil
import sys
import unittest

HERE = os.path.dirname(os.path.abspath(__file__))
TOOLS = os.path.dirname(os.path.dirname(HERE))
sys.path.insert(0, os.path.join(TOOLS, "netgd-menu", "test"))
import run_tests as rt  # noqa: E402

OUT = os.path.abspath(sys.argv[1]) if len(sys.argv) > 1 and not sys.argv[1].startswith("-") else os.path.join(HERE, "out")


def to_png(ppm, png):
    try:
        from PIL import Image
    except ImportError:
        shutil.copy(ppm, png[:-4] + ".ppm")
        return
    Image.open(ppm).save(png)


class MenuShots(rt.TestPush):
    exe = rt.EXE_TB

    def shoot(self, img, script, prefix, *opts, auto=False):
        d = os.path.join(self.work, "shots_" + prefix)
        os.makedirs(d, exist_ok=True)
        env = dict(os.environ, NM_SHOT_DIR=d)
        if auto:
            env["NM_SHOT_ALL"] = "1"
        cmd = [self.exe, "ui", img, str(self.SECTORS), "--script", script] + list(opts)
        r = rt.run_child(cmd, env=env)
        self.collect(d, prefix, r.stdout)
        return r

    def collect(self, d, prefix, text):
        self.assertNotIn("missing=1", text)
        for line in text.splitlines():
            if line.startswith("SHOT") and "missing=0" not in line:
                self.fail("glyphs missing: " + line)
        os.makedirs(OUT, exist_ok=True)
        for p in sorted(glob.glob(os.path.join(d, "*.ppm"))):
            name = os.path.basename(p)[:-4]
            if name.startswith("auto_"):                # every frame of a blocking call: OUT/auto/, to pick from
                os.makedirs(os.path.join(OUT, "auto"), exist_ok=True)
                to_png(p, os.path.join(OUT, "auto", prefix + "_" + name + ".png"))
            else:
                to_png(p, os.path.join(OUT, name + ".png"))

    def library(self):
        return {
            "/02/DISC.GDI": rt.GDI3, "/02/GAME.CFG": b'title = "SAMPLE GAME A"\r\n', "/02/NETGD.ART": rt.art_file(3),
            "/03/DISC.CDI": b"cdi", "/03/NAME.TXT": b"SAMPLE GAME B\r\n",
            "/04/DISC.GDI": rt.GDI3, "/04/TRACK03.BIN": rt.ipbin("SAMPLE SHOOTER C"),
            "/05/DISC.NGP": b"x", "/05/NAME.TXT": b"HOMEBREW PUZZLE D\r\n",
            "/06/README.TXT": b"nothing to boot",
            "/07/DISC.GDI": rt.GDI3, "/07/NAME.TXT": b"SAMPLE RACER E (Disc 1)\r\n",
            "/08/DISC.GDI": rt.GDI3, "/08/NAME.TXT": b"SAMPLE RACER E (Disc 2)\r\n",
            "/09/DISC.CDI": b"cdi", "/09/NAME.TXT": b"TEST PATTERN TOOL WITH A VERY LONG NAME THAT DOES NOT FIT\r\n",
            "/10/DISC.GDI": rt.GDI3, "/10/NAME.TXT": b"ANOTHER GAME F\r\n",
            "/01/MENU.CDI": b"menu",
            "/GDEMU.INI": b"reset_goto=1\r\n",
            "/GDEMU.CFG": b"image=04\n",
        }

    SLOTS = ("--slots", "1,2,3,4,5,6,7,8,9,10")

    def test_list_screens(self):
        img = self.card(self.library())
        self.shoot(img, "scan t:500 shot:menu_02_list_art", "a", *self.SLOTS)
        self.shoot(img, "scan D t:400 shot:menu_03_list_tile D D D D shot:menu_04_list_incomplete D shot:menu_05_list_empty "
                        "D D D t:400 shot:menu_06_list_scrolled", "b", *self.SLOTS)
        self.shoot(img, "step shot:menu_01_boot", "c", *self.SLOTS)
        # R273 review: R (a page) moves by the 7 rows shown, the window too: the next games, none skipped
        self.shoot(img, "scan t:400 shot:menu_07_list_page1 RT t:400 shot:menu_08_list_page2", "page", *self.SLOTS)
        self.shoot(img, "scan X shot:menu_10_tools X D shot:menu_11_tools_manager D shot:menu_12_tools_dcload D shot:menu_13_tools_gdmenu "
                        "U U U A shot:menu_14_info A shot:menu_15_info_switched", "d", *self.SLOTS,
                   "--builtin", "ngmgr:543092", "--builtin", "dcload:24576")
        self.shoot(img, "scan S shot:menu_20_confirm_bios", "e", *self.SLOTS)
        self.shoot(img, "scan D D D D A shot:menu_21_dialog_incomplete", "f", *self.SLOTS)
        self.shoot(img, "scan D D D D D A shot:menu_22_dialog_noimage", "g", *self.SLOTS)
        self.shoot(img, "scan A t:3000", "launch", *self.SLOTS, auto=True)
        # "Drive not ready" exists only in the build that polls TEST UNIT READY before the hand-off (make NM_HANDOFF_TUR=1)
        self.exe = rt.EXE_TUR
        self.shoot(img, "scan D D A t:3000 shot:menu_23_launch_waiting t:30000 shot:menu_23_dialog_notready", "h", "--notready", "100000",
                   *self.SLOTS)
        self.exe = rt.EXE_TB
        self.shoot(img, "scan nocontroller step shot:menu_24_no_controller", "i", *self.SLOTS)
        self.shoot(img, "scan Y t:200 shot:menu_25_nobba", "nobba", "--nobba", *self.SLOTS, auto=True)
        self.shoot(img, "scan X D A t:1000", "tool", *self.SLOTS, "--builtin", "ngmgr:543092", auto=True)

    def test_disc_picture(self):
        # R274: no NETGD.ART, the picture is the 0GDTEX.PVR of the game's own (synthetic) GDI, as GDmenu shows it
        import gdtex_fixtures as fx
        lib = self.library()
        del lib["/02/NETGD.ART"]
        for name, data in fx.gdi_set(fx.iso_fs(45000, {"0GDTEX.PVR": fx.make_pvr("twmip", 2, 256, seed=6)}), ss=2352).items():
            lib["/02/" + name] = data
        del lib["/02/DISC.GDI"]
        img = self.card(lib)
        self.shoot(img, "scan t:2500 shot:menu_02c_list_disc_picture", "disc", *self.SLOTS)

    def test_english_screens(self):
        # R275: the same screens on a console whose language is not Japanese (auto -> English)
        import gdtex_fixtures as fx
        lib = self.library()
        del lib["/02/NETGD.ART"]
        for name, data in fx.gdi_set(fx.iso_fs(45000, {"0GDTEX.PVR": fx.make_pvr("twmip", 2, 256, seed=6)}), ss=2352).items():
            lib["/02/" + name] = data
        del lib["/02/DISC.GDI"]
        img = self.card(lib)
        en = ("--console-lang", "en") + self.SLOTS
        self.shoot(img, "scan t:2500 shot:menu_en_02_list_disc_picture D D D D shot:menu_en_04_list_incomplete", "en1", *en)
        self.shoot(img, "scan X shot:menu_en_10_tools D shot:menu_en_11_tools_manager U A shot:menu_en_14_info X shot:menu_en_15_info_japanese "
                        "X shot:menu_en_16_info_english", "en2", *en, "--builtin", "ngmgr:543092", "--builtin", "dcload:24576")
        self.shoot(img, "scan S shot:menu_en_20_confirm_bios", "en3", *en)
        self.shoot(img, "scan D D D D A shot:menu_en_21_dialog_incomplete", "en4", *en)
        self.shoot(img, "scan Y t:200 shot:menu_en_25_nobba", "en5", "--nobba", *en)
        self.shoot(img, "step step shot:menu_en_30_nofw", "en6", "--nofw", "--console-lang", "en")

    def test_settings_screens(self):
        # R277-R279: the settings on the card (a firmware that saves: --caps 48), favourites (B), the sort (Tools), a
        # multi-disc game on one row and its disc chooser; the same without saving ("not kept"); English
        img = self.card(self.library())
        b4 = ("--caps", "48") + self.SLOTS
        self.shoot(img, "scan t:500 shot:menu_60_list_groups", "s1", *b4)
        self.shoot(img, "scan D D B t:500 shot:menu_61_list_favourite B", "s2", *b4)
        self.shoot(img, "scan D D D D D A shot:menu_62_discs", "s3", *b4)
        self.shoot(img, "scan X D D D D shot:menu_63_tools_sort A B t:500 shot:menu_64_list_by_name X D D D D A B", "s4", *b4,
                   "--builtin", "ngmgr:543092", "--builtin", "dcload:24576")
        self.shoot(img, "scan X A shot:menu_65_info_settings", "s5", *b4, "--builtin", "ngmgr:543092", "--builtin", "dcload:24576")
        img2 = self.card(self.library(), name="nosave.img")
        self.shoot(img2, "scan D D B t:300 shot:menu_66_favourite_not_kept", "s6", *self.SLOTS)
        self.shoot(img2, "scan X A shot:menu_67_info_not_kept", "s7", *self.SLOTS, "--builtin", "ngmgr:543092")
        en = ("--console-lang", "en") + b4
        img3 = self.card(self.library(), name="en.img")
        self.shoot(img3, "scan D D B t:500 shot:menu_en_61_list_favourite B", "s8", *en)
        self.shoot(img3, "scan D D D D D A shot:menu_en_62_discs", "s9", *en)
        self.shoot(img3, "scan X D D D D shot:menu_en_63_tools_sort", "s10", *en, "--builtin", "ngmgr:543092", "--builtin", "dcload:24576")

    def test_error_screens(self):
        img = self.card(self.library())
        self.shoot(img, "step step shot:menu_30_nofw", "nofw", "--nofw")
        blank = os.path.join(self.work, "blank.img")
        with open(blank, "wb") as f:
            f.write(b"\0" * 512 * self.SECTORS)
        self.shoot(blank, "step step shot:menu_31_nosd X shot:menu_32_tools_nosd", "nosd", "--builtin", "ngmgr:543092")
        self.shoot(img, "step step shot:menu_33_nofw_stock", "stock", "--stock", "--gdemu-version", "0x05140000")

    def serve_shots(self, prefix, img, push_args, *opts):
        d = os.path.join(self.work, "shots_" + prefix)
        os.makedirs(d, exist_ok=True)
        os.environ["NM_SHOT_DIR"] = d
        os.environ["NM_SHOT_ALL"] = "1"
        try:
            srv = rt.NgtServe(self, img, *opts)
            r = self.push(srv, *push_args) if push_args else None
            srv.finish(check=False)
        finally:
            del os.environ["NM_SHOT_DIR"]
            del os.environ["NM_SHOT_ALL"]
        self.collect(d, prefix, srv.text)
        return r

    def test_transfer_screens(self):
        rt.EXE = rt.EXE_TB                                  # NgtServe runs the module's EXE: the DC TOOLBOX build
        img = self.card({"/02/DISC.GDI": rt.GDI3, "/01/MENU.CDI": b"menu"})
        gdi, _ = self.make_gdi(sizes=(400 * 2352, 300 * 2352, 2000 * 2048))
        self.serve_shots("net", img, (gdi, "--slot", "auto"), "--slots", "1,2,3,4")
        img2 = self.card({"/01/MENU.CDI": b"menu", "/02/DISC.GDI": rt.GDI3}, name="c2.img")
        gdi2, _ = self.make_gdi(sub="src2")
        self.serve_shots("confirm", img2, (gdi2, "--slot", "1", "--mode", "overwrite", "--force"), "--slots", "1,2", "--confirm", "allow")

    def test_fatal_screen(self):
        rt.EXE = rt.EXE_TB
        img = self.card({"/02/DISC.GDI": rt.GDI3})
        d = os.path.join(self.work, "shots_fatal")
        os.makedirs(d, exist_ok=True)
        os.environ["NM_SHOT_DIR"] = d
        os.environ["NM_SHOT_ALL"] = "1"
        try:
            srv = rt.NgtServe(self, img, "--idle-ms", "400", "--failend", "stuck")
            c = srv.client()
            c.hello()
            c.request(rt.NGT_STATFS)
            srv.finish(check=False)
        finally:
            del os.environ["NM_SHOT_DIR"]
            del os.environ["NM_SHOT_ALL"]
        self.collect(d, "fatal", srv.text)
        last = sorted(glob.glob(os.path.join(OUT, "auto", "fatal_auto_*.png")))
        self.assertTrue(last)
        shutil.copy(last[-1], os.path.join(OUT, "menu_34_fatal_session.png"))


MenuShots.__qualname__ = "MenuShots"
for _n in [n for n in dir(rt.TestPush) if n.startswith("test_")]:
    setattr(MenuShots, _n, None)            # only the shots below, not netgd-menu's push tests

if __name__ == "__main__":
    unittest.main(argv=[sys.argv[0], "-v"] + [a for a in sys.argv[1:] if a.startswith("MenuShots")])
