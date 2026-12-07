# Helper used while authoring the 3D templates: writes the asset list of a template's ps1project.json.
#   python tools/gen-assets/template-assets.py <template-dir> <spec.json>
import json, sys, os

def mesh(id, src, **o):
    opts = {"scale": 100, "axis": "y-up", "origin": "keep", "texture": "", "lighting": "baked",
            "shading": "flat", "ambient": 45, "doubleSided": False, "bones": False, "frames": "none"}
    opts.update(o)
    return {"id": id, "type": "mesh", "source": src, "embed": True, "disc": False,
            "discName": id.upper()[:8] + ".PSM", "options": opts}

def tim(id, src, bpp=8, transparency="none"):
    return {"id": id, "type": "tim", "source": src, "embed": True, "disc": False,
            "discName": id.upper()[:8] + ".TIM",
            "options": {"bpp": bpp, "placement": "auto", "transparency": transparency,
                        "semiTransparent": False, "dither": False}}

def vag(id, src, loop=False):
    return {"id": id, "type": "vag", "source": src, "embed": True, "disc": False,
            "discName": id.upper()[:8] + ".VAG", "options": {"rate": 22050, "loop": loop}}

tdir, spec = sys.argv[1], json.load(open(sys.argv[2], encoding="utf-8"))
assets = []
for a in spec["assets"]:
    kind = a.pop("kind")
    assets.append({"mesh": mesh, "tim": tim, "vag": vag}[kind](**a))
proj = {"assets": assets}
if spec.get("defines"):
    proj["defines"] = spec["defines"]
json.dump(proj, open(os.path.join(tdir, "ps1project.json"), "w", encoding="utf-8"), indent=2, ensure_ascii=False)
print(len(assets), "assets")
