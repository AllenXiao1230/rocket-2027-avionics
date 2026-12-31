"""把 Noto Sans TC 縮成網站用到的字。改文案後要重跑。撰寫：◆CC 2026-12-31"""
import pathlib
import string
from fontTools import subset
from fontTools.ttLib import TTFont

SITE = pathlib.Path(__file__).resolve().parents[1]
SRC = r"C:\Windows\Fonts\NotoSansTC-VF.ttf"
text = "".join((SITE / p).read_text(encoding="utf-8") for p in ("index.html", "assets/js/site.js"))
chars = {c for c in text if c.isprintable()} | set(string.printable) | set("，。、；：「」（）？！％")
font = TTFont(SRC)
print("授權:", font["name"].getDebugName(13))
opt = subset.Options()
opt.flavor = "woff"
opt.layout_features = ["*"]
opt.name_IDs = [0, 1, 2, 3, 4, 5, 6, 13, 14]
s = subset.Subsetter(opt)
s.populate(unicodes=[ord(c) for c in chars])
s.subset(font)
font.flavor = "woff"
out = SITE / "assets/fonts/notosanstc-site.woff"
font.save(out)
print(len(chars), "字", out.stat().st_size // 1024, "KB")
